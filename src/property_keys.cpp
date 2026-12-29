#include "property_keys.h"
#include "inline_curve.h"
#include "workspace_icons.h"
#include "store.h"
#include "rig.h"
#include <QMenu>
#include <algorithm>

namespace cel {
namespace {
// The same index routes both the read-only display and a single staged edit.
// Only the selected track's keys are materialized for the timeline.
struct PropertyBinding {
    QString name,type;
    int first=0,last=MaxFrames;
    bool discrete=false;
    const AudioClip *clip=nullptr;
    int fps=0;
    int display(int at) const {
        return clip ? int(std::llround(double(clip->start+at-clip->offset)*fps/SampleRate)) : at;
    }
    int source(int frame) const {
        return clip ? int(frameSample(frame,fps)-clip->start+clip->offset) : frame;
    }
};
template<class Doc,class Visitor>
void visit(Doc &doc,const Session &s,Visitor emitTrack) {
    const int row=s.target.row;
    if (row<0 || row>=doc.layers.size()) return;
    auto &layer=doc.layers[row];
    auto inspect=[&](auto &item,int first,int last,int channels) {
        auto scalar=[&](QString name,auto &track,bool discrete=false) {
            emitTrack(PropertyBinding{name,name,first,last,discrete},track.keys,[&](int f){return Key{track.value(f)};});
        };
        for (int i=0;i<channels;++i) scalar("Motion · "+channelName(i),item.motion.tracks[i]);
        int ordinal=0;
        for (auto &fx:item.effects) {
            const auto prefix=QString("%1 · %2 · ").arg(++ordinal).arg(fx.name.isEmpty()?fxName(fx.type):fx.name);
            const auto &params=fxParams(fx.type);
            for (int i=0;i<fx.params.size();++i)
                scalar(prefix+params.at(i).label,fx.params[i],!params.at(i).choices.isEmpty());
            if (fx.color.isValid()) emitTrack(PropertyBinding{prefix+"Color","Color",first,last},fx.colorKeys,
                [&](int f){return FxColorKey{fx.colorAt(f)};});
        }
        if (item.title) {
            scalar("Text · Trim start",item.title->trimStart);
            scalar("Text · Trim end",item.title->trimEnd);
        }
        if (item.vectorArt) {
            int n=0;
            for (auto &shape:item.vectorArt->shapes) {
                const auto prefix=QString("Path %1 · ").arg(++n);
                scalar(prefix+"Trim start",shape.trimStart);
                scalar(prefix+"Trim end",shape.trimEnd);
                scalar(prefix+"Corners",shape.corners);
            }
            for (auto it=item.morph.begin();it!=item.morph.end();++it)
                emitTrack(PropertyBinding{QString("Morph · Path %1 · Point %2").arg(it.key().first+1).arg(it.key().second+1),
                                  "Morph",first,last},it.value(),[&](int f){return PointKey{pointAt(it.value(),f)};});
        }
        if (!item.instance.time.isEmpty())
            emitTrack(PropertyBinding{"Symbol · Action","Action",first,last,true},item.instance.time,[](int){return TimeKey{};});
    };
    if (s.childTarget()) {
        auto &d=layer.drawings[layer.indexAt(s.target.frame)];
        auto &art=d.artwork[s.target.art];
        inspect(art,d.begin,d.end,ChannelCount);
        if (art.puppet) {
            int i=0;
            for (auto &pin:art.puppet->pins) {
                const auto prefix=QString("Pin %1 · ").arg(++i);
                auto add=[&](QString label,auto &track){
                    emitTrack(PropertyBinding{prefix+label,"Pin "+label,d.begin,d.end},track.keys,[&](int f){return Key{track.value(f)};});
                };
                add("X",pin.x);add("Y",pin.y);add("Rotation",pin.rotation);
            }
        }
    } else {
        inspect(layer,0,doc.length,layer.camera || layer.transformOnly ? Opacity : ChannelCount);
        if (layer.skeleton) {
            int n=0;
            for (auto &bone:layer.skeleton->bones) {
                const auto prefix=QString("Bone %1 · %2 · ").arg(++n).arg(bone.name);
                emitTrack(PropertyBinding{prefix+"Angle","Angle"},bone.rotation.keys,[&](int f){return Key{bone.rotation.value(f)};});
                emitTrack(PropertyBinding{prefix+"Offset","Offset"},bone.translation,[&](int f){return PointKey{pointAt(bone.translation,f)};});
            }
            n=0;
            for (auto &ik:layer.skeleton->chains) {
                ++n;
                if (!ik.targetBone)
                    emitTrack(PropertyBinding{QString("IK %1 · Target").arg(n),"IK"},ik.keys,
                        [&](int f){return PointKey{ik.keys.isEmpty()?ik.target:pointAt(ik.keys,f)};});
            }
        }
        if (layer.mesh) for (auto it=layer.mesh->offsets.begin();it!=layer.mesh->offsets.end();++it)
            emitTrack(PropertyBinding{QString("Mesh · Vertex %1").arg(it.key()+1),"Mesh"},it.value(),
                      [&](int f){return PointKey{pointAt(it.value(),f)};});
    }
    int i=0;
    for (auto &audio:doc.audio) {
        PropertyBinding desc{QString("Audio %1 · %2 · Gain").arg(++i).arg(audio.name),"Gain",audio.offset,
                     audio.offset+audio.count,true,&audio,doc.fps};
        emitTrack(desc,audio.gainKeys,[&](int source){return audio.gainAt(source);});
    }
}
}

class PropertyLane final : public QWidget {
    int from=-1,destination=-1;
    int frame(double x) const {return std::clamp(int(std::floor((x+offset)/step)),0,last);}
public:
    double step=1;
    int offset=0,current=0,last=0;
    int ghost=-1;
    QVector<int> frames;
    std::function<void(int,int)> moveKey;
    explicit PropertyLane() {
        setObjectName("propertyLane");
        setMinimumHeight(24);
        setToolTip("Click to seek · Drag a diamond to an empty frame");
    }
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        p.fillRect(rect(),QColor(ui::well));
        auto x=[&](int f){return (f+.5)*step-offset;};
        p.fillRect(QRectF(x(current)-step*.5,0,step,height()),QColor(ui::selected));
        p.setPen(QColor(ui::playhead));
        p.drawLine(QPointF(x(current),0),QPointF(x(current),height()));
        const auto first=std::lower_bound(frames.begin(),frames.end(),frame(0));
        for (auto it=first;it!=frames.end() && *it<=frame(width());++it) {
            p.save();
            p.translate(x(*it),height()/2.);
            p.rotate(45);
            p.fillRect(QRectF(-4,-4,8,8),QColor(*it==current?ui::playhead:ui::accent));
            p.restore();
        }
        if (destination>=0) {
            p.setPen(QColor(ui::accent));
            p.drawText(rect(),Qt::AlignCenter,QString("→ %1").arg(destination+1));
        }
        if (ghost>=0) {
            p.save();
            p.translate(x(ghost),height()/2.);
            p.rotate(45);
            p.setPen(QPen(QColor(frames.contains(ghost)?ui::danger:ui::accent),2));
            p.drawRect(QRectF(-6,-6,12,12));
            p.restore();
        }
    }
    void mousePressEvent(QMouseEvent *e) override {
        if (e->button()!=Qt::LeftButton) return;
        from=frame(e->position().x());
    }
    void mouseMoveEvent(QMouseEvent *e) override {
        if (from<0 || !frames.contains(from)) return;
        destination=frame(e->position().x());
        update();
    }
    void mouseReleaseEvent(QMouseEvent *e) override {
        if (from<0 || e->button()!=Qt::LeftButton) return;
        const int a=from,b=frame(e->position().x());
        from=destination=-1;
        update();
        moveKey(a,b);
    }
};

PropertyKeys::PropertyKeys(Session &session):s(session) {
    setObjectName("propertyKeys");
    auto *box=new QVBoxLayout(this);
    box->setContentsMargins(0,1,0,1);
    box->setSpacing(2);
    auto *bar=new QHBoxLayout;
    bar->setSpacing(3);
    box->addLayout(bar);
    list=new QComboBox;
    list->setObjectName("propertyTarget");
    list->setAccessibleName("Animated property");
    list->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    list->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Fixed);
    bar->addWidget(list,2);
    auto button=[&](Glyph glyph,QString id,QString label) {
        auto *b=new QPushButton;
        b->setObjectName("property"+id);
        iconButton(b,glyph,label,25);
        bar->addWidget(b);
        return b;
    };
    back=button(Glyph::Previous,"Back","Previous property key");
    toggle=button(Glyph::Key,"Toggle","Add or remove key");
    forward=button(Glyph::Next,"Forward","Next property key");
    copy=button(Glyph::Copy,"Copy","Copy key");
    paste=button(Glyph::Paste,"Paste","Paste key at playhead");
    ease=new QComboBox;
    ease->setObjectName("propertyEase");
    ease->setAccessibleName("Property easing");
    for (int i=0;i<int(Ease::Count);++i) ease->addItem(easeName(Ease(i)));
    bar->addWidget(ease);
    tune=button(Glyph::Curve,"Curve","Edit easing parameters");
    tune->setCheckable(true);
    auto *close=button(Glyph::Close,"Close","Hide property keys");
    connect(close,&QPushButton::clicked,this,&QWidget::hide);
    curve=new InlineCurve(box,"propertyCurve");
    auto *strip=new QHBoxLayout;
    strip->setSpacing(0);
    box->addLayout(strip);
    info=new QLabel;
    info->setAlignment(Qt::AlignCenter);
    strip->addWidget(info);
    lane=new PropertyLane;
    strip->addWidget(lane,1);
    lane->moveKey=[this](int a,int b){
        if (a!=b && lane->frames.contains(a)) edit(Move,a,b);
        else seek(b);
    };
    connect(list,&QComboBox::currentIndexChanged,this,[this]{sync();});
    connect(back,&QPushButton::clicked,this,[this]{jump(-1);});
    connect(forward,&QPushButton::clicked,this,[this]{jump(1);});
    connect(toggle,&QPushButton::clicked,this,[this]{edit(Toggle,s.target.frame,s.target.frame);});
    connect(copy,&QPushButton::clicked,this,[this]{edit(Copy,s.target.frame,s.target.frame);});
    connect(paste,&QPushButton::clicked,this,[this]{
        const int frame=s.target.frame;
        if (!lane->frames.contains(frame)) return edit(Paste,frame,frame);
        const auto selected=list->currentText();
        int free=-1;
        visit(std::as_const(s.project.doc),s,[&](const auto &desc,const auto &keys,auto){
            if (desc.name!=selected) return;
            for (int f=frame+1;f<s.project.doc.extent() && desc.source(f)<desc.last;++f) {
                if (!desc.clip && layerFrame(s.project.doc,s.target.row,f)!=f) continue;
                if (!keys.contains(desc.source(f)) && !std::binary_search(lane->frames.cbegin(),lane->frames.cend(),f)) {
                    free=f;break;
                }
            }
        });
        auto *choices=new QMenu(this);
        choices->setAttribute(Qt::WA_DeleteOnClose);
        auto add=[&](QString label,int at) {
            auto *a=choices->addAction(label);
            a->setEnabled(at>=0);
            connect(a,&QAction::hovered,this,[this,at]{lane->ghost=at;lane->update();});
            connect(a,&QAction::triggered,this,[this,at,selected,frame,where=s.target,version=s.version]{
                if (s.version==version && where.row==s.target.row && where.art==s.target.art &&
                    s.target.frame==frame && selected==list->currentText()) edit(Paste,at,at);
            });
        };
        add(QString("Replace 1  ·  F%1").arg(frame+1),frame);
        add(free>=0?QString("Move to empty  ·  F%1").arg(free+1):"No empty frame ahead",free);
        choices->addAction("Cancel",choices,&QMenu::close);
        connect(choices,&QMenu::aboutToHide,this,[this]{lane->ghost=-1;lane->update();});
        lane->ghost=frame;
        lane->update();
        choices->popup(paste->mapToGlobal(paste->rect().bottomLeft()));
    });
    connect(tune,&QPushButton::clicked,this,[this]{sync();});
    connect(ease,&QComboBox::activated,this,[this](int i){
        edit(Easing,s.target.frame,s.target.frame,Ease(i));
    });
    curve->changed=[this](EaseCurve c){edit(Easing,s.target.frame,s.target.frame,Ease(ease->currentIndex()),c);};
    hide();
}

void PropertyKeys::alignTimeline() {
    if (!unit || isHidden()) return;
    lane->step=std::max(.001,unit());
    lane->offset=scroll();
    lane->current=s.target.frame;
    lane->last=s.project.doc.extent()-1;
    info->setFixedWidth(labelWidth());
    lane->update();
}

void PropertyKeys::sync() {
    if (isHidden()) return;
    const int frame=s.target.frame;
    const auto selected=list->currentText();
    QStringList labels;
    const auto &doc=std::as_const(s.project.doc);
    bool matched=false;
    auto collect=[&](const PropertyBinding &desc,const auto &keys,auto) {
        labels.append(desc.name);
        if (selected!=desc.name || matched) return;
        matched=true;
        using K=typename std::decay_t<decltype(keys)>::mapped_type;
        lane->frames.clear();
        auto at=keys.cend();
        for (auto i=keys.cbegin();i!=keys.cend();++i) {
            if (i.key()<desc.first || i.key()>=desc.last) continue;
            const int f=desc.display(i.key());
            lane->frames.append(f);
            if (f==frame && at==keys.cend()) at=i;
        }
        const bool keyed=at!=keys.cend();
        const bool editable=desc.clip || (s.atSource() && !s.targetLocked());
        const int local=desc.source(frame);
        const bool legal=editable && (keyed || (local>=desc.first && local<desc.last));
        info->setText(QString("%1  ·  %2 keys").arg(frame+1).arg(lane->frames.size()));
        back->setEnabled(!lane->frames.isEmpty() && lane->frames.first()<frame);
        forward->setEnabled(!lane->frames.isEmpty() && lane->frames.last()>frame);
        toggle->setEnabled(legal && (keyed || !std::is_same_v<K,TimeKey>));
        toggle->setIcon(workspaceIcon(keyed?Glyph::Keyed:Glyph::Key));
        copy->setEnabled(keyed && !std::is_same_v<K,TimeKey>);
        paste->setEnabled(legal && clipboard && copiedType==desc.type && std::holds_alternative<K>(*clipboard));
        Ease mode=Ease::Linear;
        EaseCurve shape;
        if constexpr (requires (K k) {k.ease;k.curve;}) {
            if (keyed) {mode=at->ease;shape=at->curve;}
        }
        ease->setEnabled(keyed && !desc.discrete && editable);
        ease->setCurrentIndex(keyed?int(mode):-1);
        tune->setEnabled(ease->isEnabled() && mode>Ease::Hold);
        curve->showKey(tune->isEnabled() && tune->isChecked()?mode:Ease::Linear,shape);
    };
    visit(doc,s,collect);
    const QSignalBlocker quiet(list);
    bool same=list->count()==labels.size();
    for (int i=0;same && i<labels.size();++i) same=list->itemText(i)==labels[i];
    if (!same) {
        list->clear();
        list->addItems(labels);
        list->setCurrentIndex(std::max(0,int(labels.indexOf(selected))));
    }
    if (!matched && !labels.isEmpty()) return sync();
    alignTimeline();
}
void PropertyKeys::jump(int direction) {
    const auto &frames=lane->frames;
    if (direction<0) {
        auto at=std::lower_bound(frames.begin(),frames.end(),s.target.frame);
        if (at!=frames.begin()) seek(*std::prev(at));
    } else {
        auto at=std::upper_bound(frames.begin(),frames.end(),s.target.frame);
        if (at!=frames.end()) seek(*at);
    }
}
void PropertyKeys::edit(Op op,int from,int to,Ease easing,std::optional<EaseCurve> shape) {
    const auto selected=list->currentText();
    const auto version=s.version;
    if (!prepare() || version!=s.version || selected!=list->currentText()) return sync();
    Document doc=s.project.doc;
    bool applied=false;
    QString error;
    visit(doc,s,[&](const PropertyBinding &desc,auto &keys,auto sample) {
        if (desc.name!=selected || applied) return;
        using K=typename std::decay_t<decltype(keys)>::mapped_type;
        if (!desc.clip && (!s.atSource() || s.targetLocked())) {
            error="Select an unlocked original exposure.";
            return;
        }
        int a=desc.source(from),b=desc.source(to);
        if (desc.clip) for (auto i=keys.lowerBound(desc.first);i!=keys.end() && i.key()<desc.last;++i)
            if (desc.display(i.key())==from) {a=i.key();if (from==to) b=a;break;}
        if (b<desc.first || b>=desc.last || to<0 || to>=doc.extent()) {
            error="Keep the key inside the exposure or clip.";
            return;
        }
        if constexpr (std::is_same_v<K,TimeKey>) {
            auto &row=doc.layers[s.target.row];
            auto &instance=s.childTarget()?row.drawings[row.indexAt(s.target.frame)].artwork[s.target.art].instance:row.instance;
            if (op==Move) applied=moveTime(instance,a,b,doc.extent());
            else if (op==Toggle) applied=removeTime(instance,a);
        } else if (op==Toggle) {
            if (keys.contains(a)) keys.remove(a); else keys.insert(a,sample(a));
            applied=true;
        } else if (op==Copy && keys.contains(a)) {
            clipboard=keys.value(a);
            copiedType=desc.type;
        } else if (op==Paste && clipboard && desc.type==copiedType && std::holds_alternative<K>(*clipboard)) {
            const auto &value=std::get<K>(*clipboard);
            if (!keys.contains(b) || keys.value(b)!=value) {keys.insert(b,value);applied=true;}
        } else if (op==Move && keys.contains(a)) {
            if (lane->frames.contains(to) || keys.contains(b)) {error="There is already a key on this frame.";return;}
            auto value=keys.take(a);
            keys.insert(b,value);
            applied=true;
        } else if (op==Easing && keys.contains(a) && !desc.discrete) {
            if constexpr (requires (K k) {k.ease;k.curve;}) {
                auto &key=keys[a];
                applied=key.ease!=easing || (shape && key.curve!=*shape);
                key.ease=easing;
                if (shape) key.curve=*shape;
            }
        }
    });
    if (applied) {
        auto &row=doc.layers[s.target.row];
        if (row.mesh) row.mesh->offsets.removeIf([](auto it){return it.value().isEmpty();});
        auto *points=&row.morph;
        if (s.childTarget()) points=&row.drawings[row.indexAt(s.target.frame)].artwork[s.target.art].morph;
        points->removeIf([](auto it){return it.value().isEmpty();});
        auto where=s.target;
        if (op==Move || op==Paste) where.frame=to;
        if (fitsStorage(doc,error) && s.commit(std::move(doc),where)) {changed();return;}
        if (error.isEmpty()) error="Linked keys must move together. Use the property’s full timeline lanes.";
    }
    if (!error.isEmpty() && notice) notice(error);
    sync();
}
}
