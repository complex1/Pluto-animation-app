#include "live_rig.h"
#include "ui_theme.h"
#include "rig.h"
#include "workspace_icons.h"
#include <QtWidgets>
#include <algorithm>
#include <cmath>

namespace cel {
namespace {
const QColor boneColor(ui::accent),activeColor(ui::playhead),pink("#ff839b");
enum class Section { Joint, IK, Bind };
enum class Property { Angle, Offset, Target };
enum class Handle { None, Draw, Head, Tail, Rotate, Move, Goal };

int chainFor(const Skeleton &sk,int id,bool tipOnly=true) {
    for (int i=0;i<sk.chains.size();++i)
        if (sk.chains[i].tip==id || (!tipOnly && chainIds(sk,sk.chains[i]).contains(id))) return i;
    return -1;
}
QPointF targetAt(const IK &ik,int frame) {
    return ik.keys.isEmpty() ? ik.target : pointAt(ik.keys,frame);
}
double direction(QPointF v) {return qRadiansToDegrees(std::atan2(v.y(),v.x()));}

// Joined endpoints share the same joint, even across multiple branches.
void moveTail(Skeleton &sk,int i,QPointF to) {
    const auto old=sk.bones.at(i).tail;
    const int id=sk.bones.at(i).id;
    sk.bones[i].tail=to;
    for (auto &b:sk.bones)
        if (b.parent==id && b.head==old) b.head=to;
}
void moveHead(Skeleton &sk,int i,QPointF to) {
    const auto &b=sk.bones.at(i);
    const int parent=boneIndex(sk,b.parent);
    if (parent>=0 && sk.bones.at(parent).tail==b.head) moveTail(sk,parent,to);
    else sk.bones[i].head=to;
}

QHBoxLayout *line(QVBoxLayout *column) {
    auto *r=new QHBoxLayout;
    r->setSpacing(5);
    column->addLayout(r);
    return r;
}
QLabel *label(QBoxLayout *box,QString text={}) {
    auto *l=new QLabel(std::move(text));
    l->setTextFormat(Qt::PlainText);
    l->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Preferred);
    l->setStyleSheet(ui::style("color:@muted;font-size:11px;font-weight:600;"));
    box->addWidget(l);
    return l;
}
QPushButton *icon(QBoxLayout *box,const char *id,Glyph glyph,QString hint,bool check=false) {
    auto *b=new QPushButton;
    b->setObjectName(id);
    iconButton(b,glyph,hint,27);
    b->setCheckable(check);
    box->addWidget(b);
    return b;
}
QPushButton *tab(QBoxLayout *box,const char *id,QString text,Glyph glyph,bool show=true) {
    auto *b=new QPushButton(text);
    b->setObjectName(id);
    b->setToolTip(text);
    b->setCheckable(true);
    if (show) b->setIcon(workspaceIcon(glyph));
    b->setCursor(Qt::PointingHandCursor);
    b->setMinimumHeight(27);
    b->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Fixed);
    box->addWidget(b,1);
    return b;
}
QComboBox *combo(QBoxLayout *box,const char *id,QString name) {
    auto *w=new QComboBox;
    w->setObjectName(id);
    w->setAccessibleName(name);
    w->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Fixed);
    box->addWidget(w,1);
    return w;
}
QCheckBox *check(QBoxLayout *box,const char *id,QString text) {
    auto *b=new QCheckBox(text);
    b->setObjectName(id);
    box->addWidget(b);
    return b;
}
QDoubleSpinBox *number(QBoxLayout *box,const char *id,QString name,QString prefix={},
                       double low=-HandleLimit,double high=HandleLimit,QString unit={}) {
    auto *n=new QDoubleSpinBox;
    n->setObjectName(id);
    n->setToolTip(name);
    n->setAccessibleName(name);
    n->setRange(low,high);
    n->setPrefix(prefix);
    n->setSuffix(unit);
    n->setDecimals(2);
    n->setKeyboardTracking(false);
    n->setButtonSymbols(QAbstractSpinBox::NoButtons);
    n->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Fixed);
    box->addWidget(n,1);
    return n;
}
void keyIcon(QPushButton *b,bool keyed,bool animated,QString name) {
    b->setChecked(keyed);
    b->setIcon(workspaceIcon(keyed?Glyph::Keyed:animated?Glyph::KeyBetween:Glyph::Key,animated?boneColor:QColor(ui::text)));
    const auto hint=(keyed?"Remove ":"Add ")+name+" key";
    b->setToolTip(hint);
    b->setAccessibleName(hint);
}
struct Hit {
    int bone=-1;
    Handle kind=Handle::None;
};
struct Drag {
    quint64 version;
    int row,frame;
    Handle kind;
    QPointF screen,start,cursor;
    Pose pose;
    Document doc;
};
} // namespace

struct LiveRig::Panel {
    LiveRig &ui;
    Session &s;
    RigPage requested=RigPage::Setup;
    Section section=Section::Joint;
    Property property=Property::Angle;
    bool anim=false,adding=false,root=false,updating=false;
    int scene=-1,ownerId=-1,layerId=-1,selected=0,partId=-1;
    Ease easing=Ease::EaseInOut;
    std::optional<Drag> drag;
    QLabel *heading,*summary,*status,*pinInfo,*reach,*partInfo,*tip;
    QPushButton *show,*setup,*animate,*draw,*newRoot,*erase,*joint,*ikTab,*bindTab;
    QPushButton *angleKey,*offsetKey,*deleteKeys,*targetKey,*only,*automatic,*source;
    QComboBox *list,*parents,*parts,*binding,*timing;
    QScrollArea *scroll;
    QWidget *setupTools,*details,*restPanel,*posePanel,*ikPanel,*bindPanel,*keyRow;
    QLineEdit *name;
    QDoubleSpinBox *hx,*hy,*tx,*ty,*minimum,*maximum,*radius,*weight,*angle,*dx,*dy,*stretch,*gx,*gy;
    QCheckBox *independent,*pin,*flip;
    QSpinBox *count;
    QListWidget *allowed;

    const Document &doc() const {return s.project.doc;}
    int owner() const {
        int row=rigOwner(doc(),s.target.row);
        return row>=0 ? row : s.target.row;
    }
    int frame() const {return rigFrame(doc(),owner(),s.target.frame);}
    int firstFrame() const {
        // A source frame before any enclosing group's start cannot be seen.
        int first=0;
        for (int i=owner();i>=0;i=stackParent(doc().layers,i)) {
            const auto &row=doc().layers[i];
            if (row.playback && i+1<stackEnd(doc().layers,i))
                first=std::max(first,row.playback->begin);
        }
        return first;
    }
    const Skeleton &sk() const {
        static const Skeleton empty;
        const auto &rig=(validDrag()?drag->doc:doc()).layers.at(owner()).skeleton;
        return rig?*rig:empty;
    }
    int index() const {return boneIndex(sk(),selected);}
    int chain() const {return chainFor(sk(),selected);}
    bool driven() const {return chainFor(sk(),selected,false)>=0;}
    bool validDrag() const {
        return drag && s.version==drag->version && s.target.row==drag->row && s.target.frame==drag->frame;
    }
    bool editable() const {
        return !stackGuide(s.row()) && !stackLocked(doc().layers,s.target.row) &&
               stackVisible(doc().layers,owner()) && frame()==s.target.frame;
    }
    QTransform mapping(const QTransform &view) const {
        return worldTransform(doc(),doc().size,owner(),s.target.frame)*view;
    }
    Pose pose() const {
        if (anim) return solve(sk(),frame());
        Pose out;
        for (const auto &b:sk().bones) out.append({b.id,b.head,b.tail,{}});
        return out;
    }
    void repaint() {
        if (ui.preview) ui.preview(validDrag()?&drag->doc:nullptr);
    }
    void warn(QString message) {
        if (ui.notice) ui.notice(message);
    }
    void changed() {sync();repaint();}
    bool cancel() {
        if (!drag) return false;
        drag.reset();
        changed();
        return true;
    }
    void apply(Document next) {
        const auto &before=doc().layers;
        const auto &after=std::as_const(next.layers);
        const int row=owner();
        bool different=before[row].skeleton!=after[row].skeleton;
        for (int i=row;i<stackEnd(before,row);++i) {
            if (before[i].binding==after[i].binding) continue;
            if (stackLocked(before,i)) {
                warn("Unlock "+before[i].name+" before changing its binding.");
                changed();
                return;
            }
            different=true;
        }
        if (different) {
            if (!validRigs(next)) warn("Check bone lengths, limits, parents and overlapping IK chains.");
            else if (ui.commit) ui.commit(std::move(next));
        }
        changed();
    }
    template<class Fn> void edit(Fn fn) {
        if (updating || drag || !editable() || index()<0) return;
        if (ui.prepare) ui.prepare();
        if (!editable() || index()<0) return;
        auto next=doc();
        const int i=index();
        auto &rig=*next.layers[owner()].skeleton;
        fn(rig,i);
        apply(std::move(next));
    }
    void remove(bool clear) {
        if (anim || updating || drag || !editable() || index()<0) return;
        if (ui.prepare) ui.prepare();
        const int row=owner(),i=index();
        auto next=doc();
        auto &rig=next.layers[row].skeleton;
        if (clear || rig->bones.size()==1) rig.reset();
        else {
            int parent=rig->bones.at(i).parent;
            rig->chains.removeIf([&](const IK &ik){return chainIds(*rig,ik).contains(selected);});
            for (auto &b:rig->bones) if (b.parent==selected) b.parent=parent;
            rig->bones.removeAt(i);
        }
        for (int j=row;j<stackEnd(doc().layers,row);++j) {
            if (rigOwner(doc(),j)!=row) continue;
            auto &link=next.layers[j].binding;
            if (!rig) link={};
            else if (link.bones.removeAll(selected) && link.bones.isEmpty()) link.mode=BindMode::Off;
        }
        apply(std::move(next));
    }
    void setPoint(PointTrack &track,QPointF initial,QPointF value) const {
        const int f=frame();
        if (track.isEmpty() && f>firstFrame()) track.insert(firstFrame(),{initial,easing});
        track.insert(f,{value,track.contains(f)?track.value(f).ease:easing});
    }
    void rotate(Bone &b,double value) const {
        const auto f=frame();
        auto &keys=b.rotation.keys;
        if (keys.isEmpty() && f>firstFrame()) keys.insert(firstFrame(),Key{b.rotation.base,easing});
        auto key=keys.value(f,Key{0,easing});
        key.value=std::clamp(value,b.minAngle,b.maxAngle);
        keys.insert(f,key);
    }
    void applyKey(Property p) {
        if (!anim || section==Section::Bind || (p==Property::Target && chain()<0) ||
            (p==Property::Angle && driven())) return;
        property=p;
        edit([&](Skeleton &rig,int i){
            auto &b=rig.bones[i];
            int f=frame();
            switch (p) {
            case Property::Target: {
                auto &ik=rig.chains[chain()];
                if (!ik.keys.remove(f)) setPoint(ik.keys,ik.target,targetAt(ik,f));
                break;
            }
            case Property::Angle:
                if (!b.rotation.keys.remove(f)) rotate(b,b.rotation.value(f));
                else b.rotation.reconcileLoops();
                break;
            case Property::Offset:
                if (!b.translation.remove(f)) setPoint(b.translation,{},pointAt(b.translation,f));
                break;
            }
        });
    }
    bool toggle() {
        if (!anim || section==Section::Bind || index()<0 || !editable()) return false;
        if (section==Section::IK && chain()<0) return false;
        applyKey(section==Section::IK?Property::Target:property);
        return true;
    }
    void setEase(int value) {
        if (updating || !anim || value<0 || value>=int(Ease::Custom)) return;
        easing=Ease(value);
        edit([&](Skeleton &rig,int i){
            int f=frame();
            auto &b=rig.bones[i];
            if (section==Section::IK) {
                if (chain()>=0 && rig.chains[chain()].keys.contains(f))
                    rig.chains[chain()].keys[f].ease=easing;
            } else {
                if (b.rotation.keys.contains(f) && !driven()) b.rotation.keys[f].ease=easing;
                if (b.translation.contains(f)) b.translation[f].ease=easing;
            }
        });
    }
    bool jump(int dir) {
        if (!dir || drag || sk().bones.isEmpty() || !ui.seek) return false;
        const auto marks=skeletonFrames(sk());
        if (marks.isEmpty()) return false;
        if (ui.prepare) ui.prepare();
        const int step=dir<0?-1:1,end=doc().extent();
        for (int f=s.target.frame+step;f>=0 && f<end;f+=step) {
            const int local=rigFrame(doc(),owner(),f);
            if (std::binary_search(marks.cbegin(),marks.cend(),local)) {
                ui.seek(f);
                return true;
            }
        }
        return false;
    }
    int part() const {
        const int row=owner();
        for (int i=row;i<stackEnd(doc().layers,row);++i) {
            const auto &l=doc().layers.at(i);
            if (l.id==partId && !l.stack.group && !stackGuide(l) && rigOwner(doc(),i)==row) return i;
        }
        return -1;
    }
    template<class Fn> void bind(Fn fn) {
        const int i=part();
        if (updating || drag || i<0 || !editable() || stackLocked(doc().layers,i)) return;
        if (ui.prepare) ui.prepare();
        auto next=doc();
        fn(next.layers[i].binding);
        apply(std::move(next));
    }
    void choose(Section value) {
        section=value;
        if (section==Section::Bind) anim=true;
        adding=root=false;
        property=section==Section::IK?Property::Target:driven()?Property::Offset:Property::Angle;
        scroll->verticalScrollBar()->setValue(0);
        changed();
    }
    void mode(bool animation) {
        if (drag) cancel();
        anim=animation;
        if (section==Section::Bind) section=Section::Joint;
        choose(section);
    }
    void open(RigPage page) {
        cancel();
        requested=page;
        const auto &rig=sk();
        const bool sameRig=scene==doc().activeScene && ownerId==doc().layers.at(owner()).id;
        if (!sameRig || index()<0) selected=rig.bones.isEmpty()?0:rig.bones.first().id;
        const bool goal=page==RigPage::IK;
        if (goal && !rig.chains.isEmpty() && chain()<0) selected=rig.chains.first().tip;
        anim=page==RigPage::Animate || (goal && !rig.chains.isEmpty()) || page==RigPage::Bind;
        section=goal ? Section::IK : page==RigPage::Bind ? Section::Bind : Section::Joint;
        adding=rig.bones.isEmpty();
        root=false;
        show->setChecked(true);
        partId=s.row().id;
        scene=doc().activeScene;
        ownerId=doc().layers.at(owner()).id;
        layerId=s.row().id;
        property=goal?Property::Target:driven()?Property::Offset:Property::Angle;
        scroll->verticalScrollBar()->setValue(0);
        changed();
    }

    // Only touch changed entries. Rebuilding a focused combo or list during
    // scrubbing loses its scroll position and can delete its emitting item.
    static void entry(QComboBox *box,int i,const QString &text,int id) {
        if (i>=box->count()) box->addItem(text,id);
        else {
            if (box->itemText(i)!=text) box->setItemText(i,text);
            if (box->itemData(i).toInt()!=id) box->setItemData(i,id);
        }
    }
    static void trim(QComboBox *box,int n,int selected) {
        while (box->count()>n) box->removeItem(box->count()-1);
        box->setCurrentIndex(box->findData(selected));
    }
    void bindingRows() {
        int n=0;
        const int row=owner();
        for (int i=row;i<stackEnd(doc().layers,row);++i) {
            const auto &l=doc().layers[i];
            if (l.stack.group || stackGuide(l) || rigOwner(doc(),i)!=row) continue;
            entry(parts,n++,l.name,l.id);
        }
        trim(parts,n,partId);
        if (n && parts->currentIndex()<0) {
            parts->setCurrentIndex(0);partId=parts->currentData().toInt();
        }
        bindTab->setEnabled(n>0);
        if (!n && section==Section::Bind) section=Section::Joint;
        if (!n || section!=Section::Bind) return;
        const int rowIndex=part();
        const bool locked=stackLocked(doc().layers,rowIndex);
        const auto &l=doc().layers[rowIndex];
        binding->setCurrentIndex(int(l.binding.mode));
        const auto &bones=sk().bones;
        while (allowed->count()>bones.size()) delete allowed->takeItem(allowed->count()-1);
        for (int i=0;i<bones.size();++i) {
            const auto &bone=bones.at(i);
            auto *item=i<allowed->count()?allowed->item(i):new QListWidgetItem(allowed);
            item->setText(bone.name);
            item->setData(Qt::UserRole,bone.id);
            item->setCheckState(l.binding.bones.contains(bone.id)?Qt::Checked:Qt::Unchecked);
        }
        partInfo->setText(locked?"Unlock this layer to bind it.":l.mesh?"Weighted mesh vertices":
                          l.vectorArt?"Smooth follows anchors. Local weights each point.":"Rigid attachment");
        binding->setEnabled(!locked);
        allowed->setEnabled(!locked);
        only->setEnabled(!locked);
        automatic->setEnabled(!locked);
    }
    void sync() {
        if (updating) return;
        QScopedValueRollback<bool> guard(updating,true);
        if (drag && !validDrag()) {
            drag.reset();
            repaint();
        }
        const int row=owner();
        const auto &ownerLayer=doc().layers.at(row);
        const auto &rig=sk();
        const bool has=!rig.bones.isEmpty();
        if (scene!=doc().activeScene || ownerId!=ownerLayer.id) {
            scene=doc().activeScene;ownerId=ownerLayer.id;
            anim=has && requested!=RigPage::Setup;
            selected=has?rig.bones.first().id:0;
            if (requested==RigPage::IK && !rig.chains.isEmpty()) selected=rig.chains.first().tip;
            root=false;adding=!has;
            section=requested==RigPage::IK?Section::IK:requested==RigPage::Bind?Section::Bind:Section::Joint;
            property=section==Section::IK?Property::Target:Property::Angle;
            partId=s.row().id;
        }
        if (layerId!=s.row().id) {layerId=s.row().id;partId=layerId;}
        if (!has) {
            selected=0;section=Section::Joint;anim=false;adding=true;root=false;
        } else if (index()<0) {
            selected=rig.bones.first().id;
            adding=root=false;
        }
        const bool canEdit=editable();
        const int local=frame();
        const int f=std::max(0,local);
        const auto title=ownerLayer.name;
        heading->setText(heading->fontMetrics().elidedText(title,Qt::ElideRight,168));
        heading->setToolTip(title);
        summary->setText(QString::number(rig.bones.size()));
        summary->setToolTip(QString("%1 bones · %2 IK chains").arg(rig.bones.size()).arg(rig.chains.size()));
        animate->setEnabled(has);animate->setChecked(anim);
        setup->setChecked(!anim);
        setupTools->setVisible(!anim);
        draw->setChecked(has && adding && !root);newRoot->setChecked(root || !has);
        draw->setEnabled(canEdit && has);newRoot->setEnabled(canEdit);
        erase->setEnabled(has && canEdit);
        details->setVisible(has);
        details->setEnabled(canEdit);
        joint->setEnabled(has);ikTab->setEnabled(has);
        list->setVisible(has);
        for (int i=0;i<rig.bones.size();++i)
            entry(list,i,rig.bones.at(i).name,rig.bones.at(i).id);
        trim(list,int(rig.bones.size()),selected);
        bindingRows();
        joint->setChecked(section==Section::Joint);
        ikTab->setChecked(section==Section::IK);
        bindTab->setChecked(section==Section::Bind);
        restPanel->setVisible(section==Section::Joint && !anim && has);
        posePanel->setVisible(section==Section::Joint && anim && has);
        ikPanel->setVisible(section==Section::IK && has);
        bindPanel->setVisible(section==Section::Bind && has);
        keyRow->setVisible(anim && section!=Section::Bind && has);
        QString message;
        if (stackGuide(s.row())) message="Select artwork or a group.";
        else if (stackLocked(doc().layers,s.target.row)) message="Unlock the layer or group to edit.";
        else if (!stackVisible(doc().layers,row)) message="Show this layer to edit bones.";
        else if (local<0) message="Outside group playback.";
        else if (local!=s.target.frame) message="Repeated pose";
        else if (!has || adding) message=root || !has?"Drag on the canvas to draw a root bone.":
            "Drag from the tip to extend. Click to finish.";
        status->setText(message);
        status->setVisible(!message.isEmpty());
        const bool repeated=local>=0 && local!=s.target.frame && rigFrame(doc(),row,local)==local;
        source->setVisible(repeated);
        source->setText(QString("Edit frame %1").arg(local+1));
        if (!has) return;
        const auto &b=rig.bones.at(index());
        const int c=chain();
        const bool pinned=c>=0,controlled=driven();
        if (section!=Section::IK && (property==Property::Target || (controlled && property==Property::Angle)))
            property=controlled?Property::Offset:Property::Angle;
        if (!name->hasFocus() || !name->isModified()) name->setText(b.name);
        int n=1;
        for (const auto &p:rig.bones) {
            int parent=p.id;
            while (parent && parent!=b.id) parent=rig.bones.at(boneIndex(rig,parent)).parent;
            if (!parent) entry(parents,n++,p.name,p.id);
        }
        trim(parents,n,b.parent);
        hx->setValue(b.head.x());hy->setValue(b.head.y());
        tx->setValue(b.tail.x());ty->setValue(b.tail.y());
        minimum->setValue(b.minAngle);maximum->setValue(b.maxAngle);
        radius->setValue(b.radius);weight->setValue(b.strength*100.);
        independent->setChecked(b.independent);
        angle->setRange(b.minAngle,b.maxAngle);
        angle->setValue(b.rotation.value(f));
        angle->setEnabled(!controlled);angleKey->setEnabled(!controlled);
        tip->setText(controlled?"IK drives rotation. Drag the pink target.":"Drag a tip to rotate. Shift-drag to move.");
        const auto offset=pointAt(b.translation,f);
        dx->setValue(offset.x());dy->setValue(offset.y());
        keyIcon(angleKey,b.rotation.keys.contains(f),!b.rotation.keys.isEmpty(),"rotation");
        keyIcon(offsetKey,b.translation.contains(f),!b.translation.isEmpty(),"offset");
        deleteKeys->setEnabled(b.rotation.keys.contains(f) || b.translation.contains(f));
        pin->setChecked(pinned);
        pin->setEnabled(!anim && (!controlled || pinned));
        count->setEnabled(!anim && pinned);stretch->setEnabled(!anim && pinned);
        flip->setEnabled(!anim && pinned);
        gx->setEnabled(pinned);gy->setEnabled(pinned);
        targetKey->setVisible(anim);
        targetKey->setEnabled(pinned);
        timing->setEnabled(canEdit && (section!=Section::IK || pinned));
        reach->setVisible(pinned && anim);
        pinInfo->setText(controlled && !pinned?"Another target drives this joint.":
                         anim ? "Use Setup to pin a tip." : "Choose the last bone of the chain.");
        if (pinned) {
            const auto &ik=rig.chains.at(c);
            int ancestors=0;
            for (int id=b.id;id;id=rig.bones.at(boneIndex(rig,id)).parent) ++ancestors;
            count->setMaximum(ancestors);count->setValue(ik.count);
            stretch->setValue(ik.stretch*100.);
            flip->setChecked(ik.flip);
            const auto goal=anim?targetAt(ik,f):ik.target;
            gx->setValue(goal.x());gy->setValue(goal.y());
            keyIcon(targetKey,ik.keys.contains(f),!ik.keys.isEmpty(),"target");
            const auto ids=chainIds(rig,ik);
            pinInfo->setText(rig.bones.at(boneIndex(rig,ids.first())).name+"  →  "+b.name);
            if (anim && section==Section::IK) {
                const auto gap=QLineF(goal,solve(rig,f).at(index()).tail).length();
                reach->setText(gap<.05?"Target reached":QString("%1 px beyond reach").arg(gap,0,'f',1));
                static const auto reached=ui::style("color:@accent;"),distant=ui::style("color:@playhead;");
                const auto &style=gap<.05?reached:distant;
                if (reach->styleSheet()!=style) reach->setStyleSheet(style);
                if (ik.keys.contains(f)) easing=ik.keys.value(f).ease;
            }
        } else {
            count->setValue(1);stretch->setValue(100);flip->setChecked(false);
            gx->clear();gy->clear();
            keyIcon(targetKey,false,false,"target");
        }
        if (section==Section::Joint) {
            if (property==Property::Offset && b.translation.contains(f)) easing=b.translation.value(f).ease;
            else if (b.rotation.keys.contains(f)) easing=b.rotation.keys.value(f).ease;
            else if (b.translation.contains(f)) easing=b.translation.value(f).ease;
        }
        if (easing==Ease::Custom) easing=Ease::EaseInOut;
        timing->setCurrentIndex(int(easing));
    }

    template<class F> void numeric(QDoubleSpinBox *box,F fn) {
        QObject::connect(box,&QDoubleSpinBox::valueChanged,&ui,[this,fn](double value){
            if (!updating) edit([&](Skeleton &rig,int i){fn(rig,i,value);});
        });
    }
    void buildRest(QVBoxLayout *box) {
        label(box,"NAME");
        name=new QLineEdit;
        name->setMaxLength(256);name->setObjectName("rigName");
        name->setAccessibleName("Bone name");
        box->addWidget(name);
        label(box,"PARENT");
        parents=combo(box,"rigParent","Parent bone");
        parents->addItem("None · Root",0);
        label(box,"JOINT");
        auto *head=line(box);
        hx=number(head,"headX","Joint X","X  ");
        hy=number(head,"headY","Joint Y","Y  ");
        label(box,"TIP");
        auto *tail=line(box);
        tx=number(tail,"tailX","Tip X","X  ");
        ty=number(tail,"tailY","Tip Y","Y  ");
        label(box,"ROTATION LIMITS");
        auto *limits=line(box);
        minimum=number(limits,"minAngle","Minimum rotation","Min  ",-36000,36000,"°");
        maximum=number(limits,"maxAngle","Maximum rotation","Max  ",-36000,36000,"°");
        independent=check(box,"rigIndependent","Independent rotation");
        label(box,"INFLUENCE");
        auto *influence=line(box);
        radius=number(influence,"rigRadius","Radius in pixels","Radius  ",.001);
        weight=number(influence,"rigStrength","Influence weight","Weight  ",0,100,"%");
        auto *clear=new QPushButton(workspaceIcon(Glyph::Trash),"Clear skeleton");
        clear->setObjectName("rigClear");
        clear->setToolTip("Remove this skeleton, its targets and bindings. Undo to restore.");
        box->addWidget(clear);
        QObject::connect(clear,&QPushButton::clicked,&ui,[this]{remove(true);});
        QObject::connect(name,&QLineEdit::editingFinished,&ui,[this]{
            if (!updating && name->isModified()) {
                name->setModified(false);
                edit([&](Skeleton &rig,int i){rig.bones[i].name=name->text().trimmed();});
            }
        });
        QObject::connect(parents,&QComboBox::currentIndexChanged,&ui,[this](int i){
            if (i>=0) edit([&](Skeleton &rig,int j){rig.bones[j].parent=parents->itemData(i).toInt();});
        });
        numeric(hx,[](Skeleton &rig,int i,double v){moveHead(rig,i,{v,rig.bones.at(i).head.y()});});
        numeric(hy,[](Skeleton &rig,int i,double v){moveHead(rig,i,{rig.bones.at(i).head.x(),v});});
        numeric(tx,[](Skeleton &rig,int i,double v){moveTail(rig,i,{v,rig.bones.at(i).tail.y()});});
        numeric(ty,[](Skeleton &rig,int i,double v){moveTail(rig,i,{rig.bones.at(i).tail.x(),v});});
        numeric(minimum,[](Skeleton &rig,int i,double v){rig.bones[i].minAngle=v;});
        numeric(maximum,[](Skeleton &rig,int i,double v){rig.bones[i].maxAngle=v;});
        numeric(radius,[](Skeleton &rig,int i,double v){rig.bones[i].radius=v;});
        numeric(weight,[](Skeleton &rig,int i,double v){rig.bones[i].strength=v/100.;});
        QObject::connect(independent,&QCheckBox::clicked,&ui,[this](bool on){
            edit([&](Skeleton &rig,int i){rig.bones[i].independent=on;});
        });
    }
    void buildPose(QVBoxLayout *box) {
        label(box,"ROTATION");
        auto *turn=line(box);
        angle=number(turn,"rigAngle","Bone rotation",{},-36000,36000,"°");
        angleKey=icon(turn,"keyAngle",Glyph::Key,"Key rotation",true);
        label(box,"JOINT OFFSET");
        auto *offset=line(box);
        dx=number(offset,"offsetX","Joint offset X","X  ");
        dy=number(offset,"offsetY","Joint offset Y","Y  ");
        offsetKey=icon(offset,"keyOffset",Glyph::Key,"Key offset",true);
        deleteKeys=new QPushButton(workspaceIcon(Glyph::Trash),"Remove joint keys");
        deleteKeys->setObjectName("removeJointKeys");
        box->addWidget(deleteKeys);
        tip=label(box);
        tip->setWordWrap(true);
        numeric(angle,[this](Skeleton &rig,int i,double v){
            if (!driven()) {property=Property::Angle;rotate(rig.bones[i],v);}
        });
        for (auto *axis:{dx,dy}) numeric(axis,[this,axis](Skeleton &rig,int i,double v){
            property=Property::Offset;
            auto &track=rig.bones[i].translation;
            auto p=pointAt(track,frame());
            if (axis==dx) p.setX(v);else p.setY(v);
            setPoint(track,{},p);
        });
        QObject::connect(angleKey,&QPushButton::clicked,&ui,[this]{applyKey(Property::Angle);});
        QObject::connect(offsetKey,&QPushButton::clicked,&ui,[this]{applyKey(Property::Offset);});
        QObject::connect(deleteKeys,&QPushButton::clicked,&ui,[this]{
            edit([&](Skeleton &rig,int i){
                auto &b=rig.bones[i];
                b.rotation.keys.remove(frame());
                b.rotation.reconcileLoops();
                b.translation.remove(frame());
            });
        });
    }
    void buildIK(QVBoxLayout *box) {
        pin=check(box,"rigPin","Pin tip with IK");
        pinInfo=label(box);
        pinInfo->setWordWrap(true);
        label(box,"CHAIN");
        auto *options=line(box);
        count=new QSpinBox;
        count->setObjectName("chainLength");count->setAccessibleName("Bones in chain");
        count->setPrefix("Bones  ");count->setRange(1,MaxBones);
        count->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Fixed);
        count->setKeyboardTracking(false);options->addWidget(count,1);
        stretch=number(options,"stretch","Maximum stretch","Stretch  ",100,MaxIKStretch*100,"%");
        flip=check(box,"flipJoint","Reverse bend");
        label(box,"TARGET");
        auto *pos=line(box);
        gx=number(pos,"targetX","Target X","X  ");
        gy=number(pos,"targetY","Target Y","Y  ");
        targetKey=icon(pos,"keyTarget",Glyph::Key,"Key target",true);
        reach=label(box);
        QObject::connect(pin,&QCheckBox::clicked,&ui,[this](bool on){
            edit([&](Skeleton &rig,int i){
                if (!on) {
                    if (chain()>=0) rig.chains.removeAt(chain());
                    return;
                }
                const auto &b=rig.bones.at(i);
                IK ik;
                ik.tip=b.id;
                ik.count=b.parent && chainFor(rig,b.parent,false)<0?2:1;
                ik.target=b.tail;
                rig.chains.append(ik);
            });
        });
        QObject::connect(count,&QSpinBox::valueChanged,&ui,[this](int n){
            if (!updating && chain()>=0) edit([&](Skeleton &rig,int){rig.chains[chain()].count=n;});
        });
        numeric(stretch,[this](Skeleton &rig,int,double v){if (chain()>=0) rig.chains[chain()].stretch=v/100.;});
        QObject::connect(flip,&QCheckBox::clicked,&ui,[this](bool on){
            if (chain()>=0) edit([&](Skeleton &rig,int){rig.chains[chain()].flip=on;});
        });
        for (auto *axis:{gx,gy}) numeric(axis,[this,axis](Skeleton &rig,int,double v){
            if (chain()<0) return;
            auto &ik=rig.chains[chain()];
            auto p=anim?targetAt(ik,frame()):ik.target;
            if (axis==gx) p.setX(v);else p.setY(v);
            if (anim) setPoint(ik.keys,ik.target,p);
            else ik.target=p;
        });
        QObject::connect(targetKey,&QPushButton::clicked,&ui,[this]{applyKey(Property::Target);});
    }
    void buildBind(QVBoxLayout *box) {
        label(box,"ARTWORK");
        parts=combo(box,"rigLayer","Bound artwork");
        binding=combo(box,"bindMode","Binding mode");
        binding->addItems({"Automatic","Smooth vectors","Local points","Rigid","Off"});
        partInfo=label(box);partInfo->setWordWrap(true);
        label(box,"BONE INFLUENCES");
        allowed=new QListWidget;
        allowed->setObjectName("bindBones");
        allowed->setAccessibleName("Allowed bones");
        allowed->setSelectionMode(QAbstractItemView::NoSelection);
        allowed->setMinimumHeight(116);
        allowed->setToolTip("Unchecked uses all bones. Choose Off to disable the binding.");
        box->addWidget(allowed,1);
        auto *pick=line(box);
        only=new QPushButton("Only selected");
        only->setObjectName("bindOnly");pick->addWidget(only);
        automatic=new QPushButton("Automatic");
        automatic->setObjectName("bindAuto");pick->addWidget(automatic);
        QObject::connect(parts,&QComboBox::currentIndexChanged,&ui,[this](int i){
            if (!updating && i>=0) {partId=parts->itemData(i).toInt();changed();}
        });
        QObject::connect(binding,&QComboBox::currentIndexChanged,&ui,[this](int i){
            if (i>=0) bind([&](Binding &link){link.mode=BindMode(i);});
        });
        QObject::connect(only,&QPushButton::clicked,&ui,[this]{
            bind([&](Binding &link){
                if (link.mode==BindMode::Off) link.mode=BindMode::Auto;
                link.bones={selected};
            });
        });
        QObject::connect(automatic,&QPushButton::clicked,&ui,[this]{bind([](Binding &link){link={};});});
        QObject::connect(allowed,&QListWidget::itemChanged,&ui,[this](QListWidgetItem *item){
            if (!item || updating) return;
            const int id=item->data(Qt::UserRole).toInt();
            const bool checked=item->checkState()==Qt::Checked;
            bind([&](Binding &link){
                if (!checked) link.bones.removeAll(id);
                else if (!link.bones.contains(id)) link.bones.append(id);
            });
        });
    }
    Panel(LiveRig &inspector,Session &session):ui(inspector),s(session) {
        ui.setObjectName("liveRig");
        ui.setStyleSheet(ui::style(R"(
            QWidget#liveRig QScrollArea {border:none;background:transparent;}
            QWidget#liveRig QScrollBar:vertical{width:8px;background:@panel;}
            QWidget#liveRig QScrollBar::handle:vertical{background:@hover;border-radius:4px;}
            QWidget#liveRig QListWidget{background:@well;border:1px solid @line;border-radius:5px;}
            QWidget#liveRig QListWidget::item{padding:3px;}
            QWidget#liveRig QCheckBox{padding:4px 0;}
            QWidget#liveRig QPushButton{padding:3px 6px;}
            QWidget#liveRig QDoubleSpinBox{padding:4px;}
        )"));
        auto *box=new QVBoxLayout(&ui);
        box->setContentsMargins(10,6,10,10);
        box->setSpacing(7);
        auto *header=line(box);
        heading=label(header);header->setStretch(0,1);
        heading->setStyleSheet(ui::style("font-weight:600;color:@text;font-size:12px;"));
        summary=new QLabel;header->addWidget(summary);summary->setFixedWidth(25);
        summary->setAlignment(Qt::AlignCenter);
        summary->setStyleSheet(ui::style("color:@accent;"));
        show=icon(header,"rigOverlay",Glyph::Eye,"Show bones on the canvas",true);
        show->setChecked(true);
        auto *close=icon(header,"rigClose",Glyph::Close,"Close rig editor");
        auto *modes=line(box);
        setup=tab(modes,"rigSetup","Setup",Glyph::Bones);
        animate=tab(modes,"rigAnimate","Animate",Glyph::Key);
        setupTools=new QWidget;box->addWidget(setupTools);
        auto *tools=new QHBoxLayout(setupTools);tools->setContentsMargins(0,0,0,0);tools->setSpacing(4);
        draw=tab(tools,"rigDraw","Chain",Glyph::Plus);
        newRoot=tab(tools,"rigRoot","Root",Glyph::Plus);
        draw->setToolTip("Draw a child of the selected bone");
        newRoot->setToolTip("Start a separate chain");
        erase=icon(tools,"rigDelete",Glyph::Trash,"Delete bone and affected IK chains");
        list=combo(box,"rigBone","Selected bone");
        list->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Fixed);
        auto *tabs=line(box);
        joint=tab(tabs,"rigJoint","Joint",Glyph::Bones,false);
        ikTab=tab(tabs,"rigIK","IK",Glyph::Target,false);
        bindTab=tab(tabs,"rigBind","Bind",Glyph::Grip,false);
        status=label(box);status->setWordWrap(true);
        status->setStyleSheet(ui::style("color:@playhead;"));
        source=new QPushButton;source->setObjectName("rigSource");box->addWidget(source);
        scroll=new QScrollArea;
        scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        scroll->setWidgetResizable(true);
        scroll->setMinimumHeight(100);
        box->addWidget(scroll,20);
        details=new QWidget;
        details->setStyleSheet("QWidget#rigContents {background:transparent;}");
        details->setObjectName("rigContents");
        scroll->setWidget(details);
        auto *body=new QVBoxLayout(details);
        body->setContentsMargins(0,3,4,4);
        auto sectionBox=[body](QWidget *&pane) {
            pane=new QWidget;
            body->addWidget(pane);
            auto *inside=new QVBoxLayout(pane);
            inside->setSpacing(7);
            inside->setContentsMargins(0,0,0,0);
            return inside;
        };
        buildRest(sectionBox(restPanel));
        buildPose(sectionBox(posePanel));
        buildIK(sectionBox(ikPanel));
        buildBind(sectionBox(bindPanel));
        body->addStretch();
        keyRow=new QWidget;box->addWidget(keyRow);
        auto *nav=new QHBoxLayout(keyRow);nav->setContentsMargins(0,0,0,0);
        auto *prev=icon(nav,"rigPrev",Glyph::Previous,"Previous rig key");
        timing=combo(nav,"rigTiming","Outgoing easing");
        for (int i=0;i<int(Ease::Custom);++i) timing->addItem(easeName(Ease(i)));
        timing->setToolTip("Outgoing easing for this joint or target");
        auto *next=icon(nav,"rigNext",Glyph::Next,"Next rig key");
        QObject::connect(close,&QPushButton::clicked,&ui,[this]{if (ui.closeRequested) ui.closeRequested();});
        QObject::connect(show,&QPushButton::toggled,&ui,[this](bool on){
            show->setIcon(workspaceIcon(on?Glyph::Eye:Glyph::EyeOff));repaint();
        });
        QObject::connect(setup,&QPushButton::clicked,&ui,[this]{requested=RigPage::Setup;mode(false);});
        QObject::connect(animate,&QPushButton::clicked,&ui,[this]{requested=RigPage::Animate;mode(true);});
        QObject::connect(draw,&QPushButton::clicked,&ui,[this](bool on){
            section=Section::Joint;root=false;adding=on;show->setChecked(true);changed();
        });
        QObject::connect(newRoot,&QPushButton::clicked,&ui,[this](bool on){
            section=Section::Joint;root=adding=on;show->setChecked(true);changed();
        });
        QObject::connect(erase,&QPushButton::clicked,&ui,[this]{remove(false);});
        QObject::connect(list,&QComboBox::currentIndexChanged,&ui,[this](int i){
            if (!updating && i>=0 && i<sk().bones.size()) {selected=sk().bones.at(i).id;choose(section);}
        });
        QObject::connect(joint,&QPushButton::clicked,&ui,[this]{choose(Section::Joint);});
        QObject::connect(ikTab,&QPushButton::clicked,&ui,[this]{choose(Section::IK);});
        QObject::connect(bindTab,&QPushButton::clicked,&ui,[this]{choose(Section::Bind);});
        QObject::connect(source,&QPushButton::clicked,&ui,[this]{
            if (ui.seek && frame()>=0) ui.seek(frame());
        });
        QObject::connect(prev,&QPushButton::clicked,&ui,[this]{jump(-1);});
        QObject::connect(next,&QPushButton::clicked,&ui,[this]{jump(1);});
        QObject::connect(timing,&QComboBox::activated,&ui,[this](int i){setEase(i);});
        sync();
    }

    Hit hit(QPointF point,const QTransform &matrix,const Pose &bones,Qt::KeyboardModifiers mods) const {
        if (!matrix.isInvertible() || !show->isChecked()) return {};
        if (!anim && adding) return {-1,Handle::Draw};
        auto distance=[&](QPointF p){return QLineF(point,matrix.map(p)).length();};
        if (section==Section::IK || (anim && section!=Section::Bind)) for (const auto &ik:sk().chains) {
            if (distance(anim?targetAt(ik,frame()):ik.target)<=13)
                return {boneIndex(sk(),ik.tip),Handle::Goal};
        }
        double best=13;
        int i=-1;
        for (int j=0;j<bones.size();++j) {
            const auto &b=bones.at(j);
            const auto a=matrix.map(b.head),delta=matrix.map(b.tail)-a;
            const double t=std::clamp(QPointF::dotProduct(point-a,delta)/
                std::max(.001,QPointF::dotProduct(delta,delta)),0.,1.);
            const auto d=QLineF(point,a+t*delta).length()-(b.id==selected?1.:0.);
            if (d<best) {i=j;best=d;}
        }
        if (i<0 || section==Section::Bind) return {i,Handle::None};
        const auto &b=bones.at(i);
        const bool atHead=distance(b.head)<10;
        if (!anim) return {i,atHead?Handle::Head:Handle::Tail};
        if (atHead || mods.testFlag(Qt::ShiftModifier)) return {i,Handle::Move};
        if (chainFor(sk(),b.id)>=0) return {i,Handle::Goal};
        return {i,chainFor(sk(),b.id,false)>=0?Handle::None:Handle::Rotate};
    }
    bool press(QPointF point,const QTransform &view,Qt::KeyboardModifiers mods) {
        if (drag || !editable()) return false;
        const auto matrix=mapping(view);
        const auto bones=pose();
        const auto hitResult=hit(point,matrix,bones,mods);
        const auto kind=hitResult.kind;
        if (hitResult.bone>=0) selected=bones.at(hitResult.bone).id;
        if (kind==Handle::None) {
            if (hitResult.bone>=0) {
                changed();
                if (anim && section!=Section::Bind) warn("Drag the pink IK target to pose this chain.");
            }
            return false;
        }
        if (kind==Handle::Draw && bones.size()>=MaxBones) {
            warn("A rig can contain 128 bones.");return false;
        }
        if (ui.prepare) ui.prepare();
        if (!editable()) return false;
        auto start=matrix.inverted().map(point);
        if (kind==Handle::Draw && !root && index()>=0) {
            const auto tail=sk().bones.at(index()).tail;
            if (QLineF(matrix.map(tail),point).length()<=17.) start=tail;
        }
        if (kind==Handle::Goal) {
            property=Property::Target;section=Section::IK;
        } else if (kind==Handle::Move || kind==Handle::Rotate) {
            property=kind==Handle::Rotate?Property::Angle:Property::Offset;
            section=Section::Joint;
        }
        drag=Drag{s.version,s.target.row,s.target.frame,kind,point,start,start,bones,doc()};
        changed();
        return true;
    }
    void move(QPointF point,const QTransform &view,Qt::KeyboardModifiers mods,bool final) {
        if (!drag) return;
        const auto matrix=mapping(view);
        if (!validDrag() || !editable() || !matrix.isInvertible()) {cancel();return;}
        auto &d=*drag;
        d.doc=doc();
        d.cursor=matrix.inverted().map(point);
        auto &rig=d.doc.layers[owner()].skeleton;
        const auto delta=d.cursor-d.start;
        const bool moved=QLineF(point,d.screen).length()>1.;
        if (d.kind==Handle::Draw) {
            if (mods.testFlag(Qt::ShiftModifier)) {
                const auto a=qDegreesToRadians(15.*std::round(direction(delta)/15.));
                d.cursor=d.start+QPointF(std::cos(a),std::sin(a))*QLineF(d.start,d.cursor).length();
            }
            if (!final) {repaint();return;}
            if (!moved && rig) {
                // A tap completes the chain and returns to joint editing.
                adding=root=false;
                const int tapped=hit(point,matrix,d.pose,mods).bone;
                if (tapped>=0) selected=d.pose.at(tapped).id;
                cancel();
                return;
            }
            if (!moved || QLineF(d.start,d.cursor).length()<1.) {
                cancel();
                warn("Drag from the joint to the tip to draw a bone.");
                return;
            }
            if (!rig) rig.emplace();
            Bone b;
            b.id=1;
            while (boneIndex(*rig,b.id)>=0) ++b.id;
            b.name=QString("Bone %1").arg(b.id);
            b.parent=root?0:selected;
            b.head=d.start;b.tail=d.cursor;
            b.radius=std::max(10.,QLineF(b.head,b.tail).length()*.75);
            rig->bones.append(b);
            selected=b.id;
            adding=true;root=false;
        } else if (moved && rig) {
            const int i=boneIndex(*rig,selected);
            if (i<0) {cancel();return;}
            auto &b=rig->bones[i];
            switch (d.kind) {
            case Handle::Head:moveHead(*rig,i,b.head+delta);break;
            case Handle::Tail:moveTail(*rig,i,b.tail+delta);break;
            case Handle::Move: {
                const auto up=boneIndex(*rig,b.parent);
                const auto inv=up<0 ? QTransform{}:d.pose.at(up).matrix.inverted();
                setPoint(b.translation,{},pointAt(b.translation,frame())+inv.map(d.cursor)-inv.map(d.start));
                break;
            }
            case Handle::Rotate: {
                const auto pivot=d.pose.at(i).head;
                auto turn=std::remainder(direction(d.cursor-pivot)-direction(d.start-pivot),360.);
                rotate(b,b.rotation.value(frame())+turn);
                break;
            }
            case Handle::Goal: {
                const int c=chainFor(*rig,selected);
                if (c<0) {cancel();return;}
                auto &ik=rig->chains[c];
                if (anim) setPoint(ik.keys,ik.target,targetAt(ik,frame())+delta);
                else ik.target+=delta;
                break;
            }
            default:break;
            }
        }
        if (rig && !validSkeleton(*rig)) {
            d.doc=doc();
            if (final) warn("Keep the joints distinct and within the coordinate limits.");
        }
        if (!final) {changed();return;}
        auto next=std::move(d.doc);
        drag.reset();
        repaint();
        apply(std::move(next));
    }

    void paint(QPainter &p,const QTransform &view) const {
        if (!show->isChecked() || stackGuide(s.row()) || frame()<0 ||
            !stackVisible(doc().layers,owner())) return;
        const auto transform=mapping(view);
        if (!transform.isInvertible()) return;
        const auto posed=pose();
        const auto active=index();
        const auto &rig=sk();
        p.save();
        p.setRenderHint(QPainter::Antialiasing);
        p.setClipping(false);
        auto bone=[&](QPointF a,QPointF b,QColor color,bool chosen) {
            const auto line=b-a;
            const QPointF normal(-line.y(),line.x());
            const auto wing=normal*std::min(.14,6./std::max(1.,QLineF(a,b).length()));
            const auto mid=a+.24*line;
            const QPolygonF points{a,mid+wing,b,mid-wing};
            p.setPen(QPen(ui::alpha(QColor(ui::well),185),4.));
            p.setBrush(ui::alpha(QColor(ui::panel),142));p.drawPolygon(points);
            p.setPen(QPen(color,chosen?2.:1.4));
            color.setAlpha(chosen?208:125);p.setBrush(color);p.drawPolygon(points);
            p.setPen(QPen(QColor(ui::well),1.5));color.setAlpha(255);p.setBrush(color);
            p.drawEllipse(b,3.5,3.5);
            p.drawEllipse(a,chosen?5.:4.,chosen?5.:4.);
        };
        QVector<int> marked;
        if (section==Section::IK && chain()>=0) marked=chainIds(rig,rig.chains.at(chain()));
        if (section==Section::Bind && part()>=0) marked=doc().layers.at(part()).binding.bones;
        for (int i=0;i<posed.size();++i) {
            const auto &b=posed.at(i);
            const auto a=transform.map(b.head);
            const auto parent=boneIndex(rig,rig.bones.at(i).parent);
            if (parent>=0) {
                p.setPen(QPen(ui::alpha(QColor(ui::text),185),1.1,Qt::DashLine));
                p.drawLine(a,transform.map(posed[parent].tail));
            }
            if (i!=active) bone(a,transform.map(b.tail),marked.contains(b.id)?pink:boneColor,false);
        }
        if (active>=0 && active<posed.size()) {
            const auto &b=posed.at(active);
            bone(transform.map(b.head),transform.map(b.tail),activeColor,true);
            const auto text=p.fontMetrics().elidedText(rig.bones.at(active).name,Qt::ElideRight,124);
            const auto mid=transform.map((b.head+b.tail)*.5);
            const QRectF tag(mid+QPointF(15,-28),QSizeF(p.fontMetrics().horizontalAdvance(text)+15,22));
            p.setPen(QPen(activeColor,1));p.setBrush(ui::alpha(QColor(ui::well),222));
            p.drawRoundedRect(tag,5,5);p.drawText(tag,Qt::AlignCenter,text);
        }
        if (section==Section::IK || (anim && section!=Section::Bind)) for (const auto &ik:rig.chains) {
            const auto goal=transform.map(anim?targetAt(ik,frame()):ik.target);
            const auto end=transform.map(posed.at(boneIndex(rig,ik.tip)).tail);
            p.setPen(QPen(pink,1.5,Qt::DashLine));p.drawLine(end,goal);
            p.setPen(QPen(ui::alpha(QColor(ui::well),207),4));p.setBrush(Qt::NoBrush);p.drawEllipse(goal,10,10);
            p.setPen(QPen(pink,2));p.drawEllipse(goal,10,10);
            p.drawLine(goal-QPointF(6,0),goal+QPointF(6,0));
            p.drawLine(goal-QPointF(0,6),goal+QPointF(0,6));
        }
        if (validDrag() && drag->kind==Handle::Draw)
            bone(transform.map(drag->start),transform.map(drag->cursor),activeColor,true);
        p.restore();
    }
};

LiveRig::LiveRig(Session &s,QWidget *parent):CanvasInspector(parent),panel(std::make_unique<Panel>(*this,s)) {}
LiveRig::~LiveRig()=default;
void LiveRig::open(RigPage page) {panel->open(page);}
RigPage LiveRig::page() const {
    if (panel->section==Section::IK) return RigPage::IK;
    if (panel->section==Section::Bind) return RigPage::Bind;
    return panel->anim ? RigPage::Animate : RigPage::Setup;
}
int LiveRig::restRig() const {return panel->anim ? -1:panel->owner();}
void LiveRig::sync() {panel->sync();}
void LiveRig::overlay(QPainter &p,const QTransform &view) const {panel->paint(p,view);}
bool LiveRig::press(QPointF point,const QTransform &view,Qt::KeyboardModifiers mods) {
    return panel->press(point,view,mods);
}
void LiveRig::move(QPointF point,const QTransform &view,Qt::KeyboardModifiers mods,bool final) {
    panel->move(point,view,mods,final);
}
bool LiveRig::cancel() {return panel->cancel();}
Qt::CursorShape LiveRig::cursorAt(QPointF point,const QTransform &view) const {
    if (!panel->editable() || !panel->show->isChecked()) return Qt::ArrowCursor;
    if (panel->adding) return Qt::CrossCursor;
    if (panel->drag) return Qt::ClosedHandCursor;
    return panel->hit(point,panel->mapping(view),panel->pose(),{}).bone>=0 ? Qt::OpenHandCursor:Qt::ArrowCursor;
}
bool LiveRig::keyPress(int key,Qt::KeyboardModifiers mods) {
    if (mods || panel->drag) return false;
    if ((key==Qt::Key_Return || key==Qt::Key_Enter) && panel->adding && panel->index()>=0) {
        panel->choose(Section::Joint);
        return true;
    }
    if (key!=Qt::Key_Backspace && key!=Qt::Key_Delete) return false;
    if (!panel->editable() || panel->index()<0 || panel->section==Section::Bind) return true;
    if (panel->section==Section::IK) {
        const auto i=panel->chain();
        if (i<0) return true;
        if (!panel->anim) panel->pin->click();
        else if (panel->sk().chains.at(i).keys.contains(panel->frame())) panel->toggle();
    } else if (!panel->anim) panel->remove(false);
    else panel->deleteKeys->click();
    return true;
}
bool LiveRig::toggleKey() {return panel->toggle();}
bool LiveRig::jumpKey(int direction) {return panel->jump(direction);}
} // namespace cel
