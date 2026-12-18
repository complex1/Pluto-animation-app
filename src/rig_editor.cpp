#include "rig_editor.h"
#include "rig.h"
#include "mesh_editor.h"
#include <QtWidgets>
#include <cmath>

namespace cel {
namespace {
const QColor mint("#65e8d4"),gold("#ffd079"),pink("#ff839b"),violet("#bca8ff");
struct State {
    Skeleton sk;
    QMap<int,Binding> bindings;
    bool operator==(const State &) const = default;
};
int chainAt(const Skeleton &sk,int id,bool tipOnly=true) {
    for (int i=0;i<sk.chains.size();++i)
        if (sk.chains[i].tip==id || (!tipOnly && chainIds(sk,sk.chains[i]).contains(id))) return i;
    return -1;
}
QPointF goal(const IK &ik,int frame) {return ik.keys.isEmpty() ? ik.target : pointAt(ik.keys,frame);}
double degrees(QPointF axis) {return qRadiansToDegrees(std::atan2(axis.y(),axis.x()));}

class Board final : public QWidget {
public:
    const Document &doc;
    const int row;
    State state;
    QVector<State> before,after;
    int index=-1,frame=0;
    bool animate=false,playing=false,overlay=true,add=false,newRoot=false;
    Ease timing=Ease::EaseInOut;
    std::function<void()> refresh;
    std::function<void(QString)> notice;
    std::function<void()> pickedGoal;
    explicit Board(const Document &doc,int row,int current) :doc(doc),row(row),frame(current) {
        setMinimumSize(392,260);
        setObjectName("rigBoard");
        setAccessibleName("Bone and target editor");
        setFocusPolicy(Qt::StrongFocus);
        if (doc.layers[row].skeleton) state.sk=*doc.layers[row].skeleton;
        for (int i=row;i<stackEnd(doc.layers,row);++i) {
            const auto &part=doc.layers[i];
            if (part.stack.group || stackGuide(part)) continue;
            const int owner=rigOwner(doc,i);
            if (owner==row || owner<0) state.bindings.insert(i,part.binding);
        }
        if (!state.sk.bones.isEmpty()) index=0;
        add=index<0;
    }
    void install(Document &document,bool active) const {
        auto &sk=document.layers[row].skeleton;
        if (active && !state.sk.bones.isEmpty()) sk=state.sk; else sk.reset();
        for (auto it=state.bindings.cbegin();it!=state.bindings.cend();++it)
            document.layers[it.key()].binding=sk ? it.value() : Binding{};
    }
    int local() const {return std::max(0,rigFrame(doc,row,frame));}
    int first=0;
    const Bone &current() const {return state.sk.bones.at(index);}
    int ikIndex() const {return index<0 ? -1 : chainAt(state.sk,current().id);}
    IK &ik() {return state.sk.chains[ikIndex()];}
    Bone &bone() {return state.sk.bones[index];}
    Pose posed() const {
        if (animate) return solve(state.sk,local());
        Pose out;
        for (const auto &b : state.sk.bones) out.append({b.id,b.head,b.tail,{}});
        return out;
    }
    void setPoint(PointTrack &track,QPointF rest,QPointF value) {
        if (track.isEmpty() && local()>first) track.insert(first,{rest,timing});
        const auto curve=track.contains(local()) ? track.value(local()).ease : timing;
        track.insert(local(),{value,curve});
    }
    void rotate(double value) {
        auto &b=bone();
        auto &keys=b.rotation.keys;
        if (keys.isEmpty() && local()>first) keys.insert(first,Key{b.rotation.base,timing});
        auto key=keys.value(local(),Key{0,timing});
        key.value=std::clamp(value,b.minAngle,b.maxAngle);
        keys.insert(local(),key);
    }
    void keyOffset(QPointF p) {setPoint(bone().translation,{},p);}
    void keyTarget(QPointF p) {auto &chain=ik();setPoint(chain.keys,chain.target,p);}
    void tail(QPointF p) {
        const auto old=bone().tail;
        bone().tail=p;
        for (auto &b : state.sk.bones) if (b.parent==current().id && b.head==old) b.head=p;
    }
    void head(QPointF p) {
        const int parent=boneIndex(state.sk,current().parent);
        const auto old=current().head;
        if (parent>=0 && state.sk.bones.at(parent).tail==old) {
            const int id=current().parent;
            state.sk.bones[parent].tail=p;
            for (auto &b : state.sk.bones) if (b.parent==id && b.head==old) b.head=p;
        } else bone().head=p;
    }
    void removeBone() {
        const auto b=current();
        auto &sk=state.sk;
        sk.chains.removeIf([&](const IK &ik){return chainIds(sk,ik).contains(b.id);});
        for (auto &child : sk.bones) if (child.parent==b.id) child.parent=b.parent;
        sk.bones.remove(index);
        for (auto &bind : state.bindings) {
            if (bind.bones.removeAll(b.id) && bind.bones.isEmpty()) bind.mode=BindMode::Off;
            if (sk.bones.isEmpty()) bind={};
        }
        index=std::min(index,int(sk.bones.size())-1);
    }
    void record(const State &old) {
        if (state==old) return;
        if (before.size()==64) before.removeFirst();
        before.append(old);
        after.clear();
        image={};
    }
    template<class F> void change(F f) {
        if (playing || drag!=Drag::None || (animate && rigFrame(doc,row,frame)<0)) return;
        auto old=state;
        const int id=index;
        f();
        const bool rejected=!state.sk.bones.isEmpty() && !validSkeleton(state.sk);
        if (rejected) {state=old;index=id;}
        else record(old);
        refresh();
        if (rejected) notice("Check bone lengths, parent cycles, joint limits and overlapping IK chains.");
    }
    void history(bool back) {
        auto &from=back ? before : after;
        if (from.isEmpty() || drag!=Drag::None) return;
        (back ? after : before).append(state);
        state=from.takeLast();
        index=std::min(std::max(0,index),int(state.sk.bones.size())-1);
        add=index<0;
        if (add) animate=false;
        image={};
        refresh();
    }
    void setFrame(int f) {frame=f;image={};refresh();}
    void fit() {pan={};zoom=1;update();}
    void redraw() {image={};update();}
    QTransform transform() const {
        QTransform t;
        const double s=zoom*std::min((width()-24.)/doc.size.width(),(height()-24.)/doc.size.height());
        t.translate(width()*.5+pan.x(),height()*.5+pan.y());
        t.scale(s,s);
        t.translate(-doc.size.width()*.5,-doc.size.height()*.5);
        return t;
    }
    QTransform screen() const {return worldTransform(doc,doc.size,row,frame)*transform();}
private:
    enum class Drag { None,Pan,Draw,Head,Tail,Rotate,Move,Goal };
    Drag drag=Drag::None;
    QImage image;
    double zoom=1;
    QPointF pan,last,start,cursor;
    State initial;
    Pose basis;
    int parentId=0;
    void wheelEvent(QWheelEvent *e) override {
        const auto at=transform().inverted().map(e->position());
        zoom=std::clamp(zoom*std::pow(1.0017,e->angleDelta().y()),.25,16.);
        pan+=e->position()-transform().map(at);
        update();
    }
    void mousePressEvent(QMouseEvent *e) override {
        if (playing || drag!=Drag::None) return;
        setFocus();
        last=e->position();
        if (e->button()!=Qt::LeftButton) {drag=Drag::Pan;return;}
        auto t=screen();
        if (!t.isInvertible() || rigFrame(doc,row,frame)<0) {
            notice("Choose a visible source frame with nonzero scale.");return;
        }
        start=cursor=t.inverted().map(last);
        initial=state;
        basis=posed();
        if (add && !animate) {
            parentId=(newRoot || index<0) ? 0 : current().id;
            if (parentId && QLineF(t.map(current().tail),last).length()<17) start=current().tail;
            drag=Drag::Draw;
            return;
        }
        if (!overlay) return;
        auto distance=[&](QPointF p){return QLineF(t.map(p),last).length();};
        if (animate) for (const auto &chain : std::as_const(state.sk.chains)) {
            if (distance(goal(chain,local()))<=13) {
                index=boneIndex(state.sk,chain.tip);
                drag=Drag::Goal;
                pickedGoal();
                refresh();return;
            }
        }
        double nearest=13;
        int hit=-1;
        bool atHead=false;
        for (int i=0;i<basis.size();++i) {
            const auto &b=basis.at(i);
            const QPointF line=t.map(b.tail)-t.map(b.head);
            const double u=std::clamp(QPointF::dotProduct(last-t.map(b.head),line)/
                std::max(.001,QPointF::dotProduct(line,line)),0.,1.);
            const double d=distance(b.head+(b.tail-b.head)*u)-(i==index ? 1. : 0.);
            if (d<nearest) {
                hit=i;nearest=d;
                atHead=distance(b.head)<10;
            }
        }
        if (hit<0) return;
        index=hit;
        if (!animate) drag=atHead ? Drag::Head : Drag::Tail;
        else if (atHead || e->modifiers().testFlag(Qt::ShiftModifier)) drag=Drag::Move;
        else if (ikIndex()>=0) { drag=Drag::Goal;pickedGoal(); }
        else if (chainAt(state.sk,current().id,false)<0) drag=Drag::Rotate;
        refresh();
        if (drag==Drag::None) notice("IK controls this joint. Drag its pink target to change the pose.");
    }
    void mouseMoveEvent(QMouseEvent *e) override {
        if (drag==Drag::None) return;
        const auto pos=e->position();
        if (drag==Drag::Pan) {pan+=pos-last;last=pos;update();return;}
        cursor=screen().inverted().map(pos);
        if (drag==Drag::Draw) {update();return;}
        state=initial;
        if (QLineF(last,pos).length()>1.) {
            const auto delta=cursor-start;
            const auto &b=initial.sk.bones[index];
            if (drag==Drag::Head) head(b.head+delta);
            if (drag==Drag::Tail) tail(b.tail+delta);
            if (drag==Drag::Move) {
                const int up=boneIndex(state.sk,b.parent);
                const auto inv=up<0 ? QTransform{} : basis[up].matrix.inverted();
                keyOffset(pointAt(b.translation,local())+inv.map(cursor)-inv.map(start));
            }
            if (drag==Drag::Rotate) {
                const auto pivot=basis[index].head;
                const double d=std::remainder(degrees(cursor-pivot)-degrees(start-pivot),360.);
                rotate(b.rotation.value(local())+d);
            }
            if (drag==Drag::Goal) keyTarget(goal(ik(),local())+delta);
            if (!validSkeleton(state.sk)) state=initial;
        }
        redraw();refresh();
    }
    void mouseReleaseEvent(QMouseEvent *e) override {
        if (drag==Drag::None) return;
        const auto mode=drag;
        mouseMoveEvent(e);
        drag=Drag::None;
        if (mode==Drag::Pan) return;
        if (mode==Drag::Draw) {
            if (QLineF(start,cursor).length()<1.) {notice("Drag from the joint to the tip to create a bone.");return;}
            if (state.sk.bones.size()>=MaxBones) {notice("A rig can contain 128 bones.");return;}
            int id=1;
            while (boneIndex(state.sk,id)>=0) ++id;
            Bone b;
            b.id=id;b.parent=parentId;b.name=QString("Bone %1").arg(id);
            b.head=start;b.tail=cursor;b.radius=std::max(10.,QLineF(start,cursor).length()*.75);
            state.sk.bones.append(b);
            if (!validSkeleton(state.sk)) {state=initial;notice("Draw a bone within the canvas coordinate limits.");return;}
            index=state.sk.bones.size()-1;
            newRoot=false;
        }
        record(initial);
        initial={};
        refresh();
    }
    void keyPressEvent(QKeyEvent *e) override {
        if (e->key()==Qt::Key_Escape && (drag!=Drag::None || add)) {
            if (drag!=Drag::None && drag!=Drag::Pan) state=initial;
            drag=Drag::None;
            add=newRoot=false;
            redraw();refresh();return;
        }
        QWidget::keyPressEvent(e);
    }
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.fillRect(rect(),QColor("#12141b"));
        p.setRenderHint(QPainter::Antialiasing);
        p.setRenderHint(QPainter::SmoothPixmapTransform);
        if (image.isNull()) {
            auto stage=doc;
            install(stage,animate);
            image=stage.stageImage(frame,true);
        }
        p.save();
        p.setTransform(transform());
        const QRect page({},doc.size);
        p.fillRect(page,QColor("#303440"));
        p.drawImage(page,image);
        if (overlay && !playing) p.fillRect(page,QColor(12,13,29,46));
        p.restore();
        if (!overlay || playing || rigFrame(doc,row,frame)<0) return;
        const auto t=screen();
        const auto pose=posed();
        auto drawBone=[&](QPointF a,QPointF b,QColor color,bool active) {
            const auto line=b-a;
            const QPointF normal(-line.y(),line.x());
            const auto mid=a+.24*line;
            const auto wing=normal*std::min(.14,7./std::max(1.,QLineF(a,b).length()));
            const QPolygonF points{a,mid-wing,b,mid+wing};
            p.setPen(QPen(QColor(12,18,37,180),4.));
            p.setBrush(QColor(32,40,52,172));
            p.drawPolygon(points);
            p.setPen(QPen(color,active ? 2.1 : 1.4));
            QColor fill=color;fill.setAlpha(active ? 206 : 115);
            p.setBrush(fill);
            p.drawPolygon(points);
            p.setPen(QPen(QColor("#161c2a"),1.3));
            p.setBrush(color);
            p.drawEllipse(b,3.,3.);
            p.drawEllipse(a,active ? 5. : 3.8,active ? 5. : 3.8);
        };
        for (int i=0;i<pose.size();++i) {
            const auto a=t.map(pose[i].head);
            const int parent=boneIndex(state.sk,state.sk.bones[i].parent);
            if (parent>=0) {
                p.setPen(QPen(QColor(236,243,252,145),1,Qt::DashLine));
                p.drawLine(a,t.map(pose[parent].tail));
            }
            if (i!=index) drawBone(a,t.map(pose[i].tail),mint,false);
        }
        if (index>=0 && index<pose.size()) {
            const auto &b=pose.at(index);
            drawBone(t.map(b.head),t.map(b.tail),gold,true);
            const auto mid=t.map((b.head+b.tail)/2);
            const auto name=p.fontMetrics().elidedText(current().name,Qt::ElideRight,145);
            const QRectF label(mid+QPointF(14,-27),QSizeF(p.fontMetrics().horizontalAdvance(name)+17,23));
            p.setPen(QPen(gold,1));p.setBrush(QColor(24,23,33,231));p.drawRoundedRect(label,5,5);
            p.drawText(label,Qt::AlignCenter,name);
        }
        if (animate) for (const auto &ik : state.sk.chains) {
            const auto target=t.map(goal(ik,local()));
            const auto tail=t.map(pose[boneIndex(state.sk,ik.tip)].tail);
            p.setPen(QPen(pink,1.6,Qt::DashLine));p.drawLine(tail,target);
            p.setPen(QPen(QColor("#18192a"),4));p.setBrush(Qt::NoBrush);p.drawEllipse(target,10,10);
            p.setPen(QPen(pink,2));p.drawEllipse(target,10,10);
            p.drawLine(target-QPointF(6,0),target+QPointF(6,0));
            p.drawLine(target-QPointF(0,6),target+QPointF(0,6));
        }
        if (drag==Drag::Draw) drawBone(t.map(start),t.map(cursor),gold,true);
    }
};
class TimeRuler final : public QSlider {
public:
    QVector<int> marks;
    TimeRuler():QSlider(Qt::Horizontal){setMinimumHeight(36);}
    void paintEvent(QPaintEvent *e) override {
        QSlider::paintEvent(e);
        QPainter p(this);p.setRenderHint(QPainter::Antialiasing);p.setPen(Qt::NoPen);
        for (int f : std::as_const(marks)) {
            double x=7.+(width()-14.)*f/std::max(1,maximum());
            p.setBrush(f==value() ? gold : mint);
            p.drawPolygon(QPolygonF{{x,0},{x-4,4},{x,8},{x+4,4}});
        }
    }
    void mousePressEvent(QMouseEvent *e) override {
        const double f=(e->position().x()-7.)*maximum()/std::max(1,width()-14);
        int target=qRound(f);
        for (int k : std::as_const(marks)) if (std::abs(k-f)<4.*maximum()/width()) {target=k;break;}
        setValue(target);
        QSlider::mousePressEvent(e);
    }
};
QPushButton *button(QBoxLayout *row,const QString &text,const QString &name,bool check=false) {
    auto *b=new QPushButton(text);
    b->setAutoDefault(false);
    b->setObjectName(name);
    b->setCheckable(check);
    row->addWidget(b);
    return b;
}
QHBoxLayout *line(QVBoxLayout *column) {
    auto *row=new QHBoxLayout;
    row->setSpacing(5);
    column->addLayout(row);return row;
}
QLabel *caption(QBoxLayout *row,const QString &text) {
    auto *label=new QLabel(text);
    label->setStyleSheet("color:#b4bbd1;font-size:11px;font-weight:600;letter-spacing:1px;");
    row->addWidget(label);
    return label;
}
QDoubleSpinBox *number(QBoxLayout *box,const QString &name,const QString &prefix={},double min=-HandleLimit,double max=HandleLimit) {
    auto *spin=new QDoubleSpinBox;
    spin->setObjectName(name);
    spin->setDecimals(2);spin->setRange(min,max);
    spin->setPrefix(prefix);
    spin->setKeyboardTracking(false);
    spin->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Fixed);
    box->addWidget(spin,1);
    return spin;
}
QLabel *info(QBoxLayout *box,const QString &text) {
    auto *l=new QLabel(text);
    l->setWordWrap(true);l->setStyleSheet("color:#aeb5c7;");
    box->addWidget(l);
    return l;
}
}
bool editRig(QWidget *parent,Session &s,RigPage page,QString &error) {
    error.clear();
    const auto &doc=s.project.doc;
    const int owner=rigOwner(doc,s.target.row);
    const int row=owner<0 ? s.target.row : owner;
    if (stackLocked(doc.layers,row) || stackGuide(doc.layers[row])) {
        error="Select an unlocked artwork layer or group.";return false;
    }
    QDialog window(parent);
    window.setObjectName("rigEditor");
    window.setWindowTitle("Character rig   ·   "+doc.layers[row].name);
    window.setStyleSheet(R"(
        QDialog#rigEditor { background:#1a1c24; }
        QFrame#rigPanel { background:#20232c; border:1px solid #393d49; border-radius:8px; }
        QDialog#rigEditor QScrollArea, QDialog#rigEditor QStackedWidget {border:0;background:transparent;}
        QDialog#rigEditor QScrollBar:vertical {width:8px;background:#20232c;}
        QDialog#rigEditor QScrollBar::handle:vertical {background:#64697c;border-radius:4px;}
        QDialog#rigEditor QListWidget { background:#191c24; border:1px solid #373b47; border-radius:4px; }
        QDialog#rigEditor QListWidget::item { padding:3px; }
        QDialog#rigEditor QPushButton {padding:4px 8px;}
        QDialog#rigEditor QPushButton:checked {background:#43375e;border:1px solid #8e73cb;color:#e1d3ff;}
    )");
    auto *body=new QVBoxLayout(&window);
    body->setSpacing(10);
    auto *toolbar=line(body);
    auto *setup=button(toolbar,"Setup","rigSetup",true);
    auto *animate=button(toolbar,"Animate","rigAnimate",true);
    toolbar->addSpacing(12);
    auto *draw=button(toolbar,"Draw chain","rigDraw",true);
    auto *root=button(toolbar,"New root","rigRoot");
    auto *remove=button(toolbar,"Delete bone","rigDelete");
    auto *summary=new QLabel;
    summary->setStyleSheet("color:#70dac9;");
    toolbar->addWidget(summary);toolbar->addStretch();
    auto *overlay=new QCheckBox("Show bones");overlay->setChecked(true);
    toolbar->addWidget(overlay);
    auto *fit=button(toolbar,"Fit","rigFit");
    auto *undo=button(toolbar,"Undo","rigUndo");
    auto *redo=button(toolbar,"Redo","rigRedo");
    auto *main=line(body);body->setStretch(1,1);
    auto *board=new Board(doc,row,s.target.frame);
    main->addWidget(board,1);
    auto &sk=board->state.sk;
    const auto original=board->state;
    board->animate=owner>=0 && page!=RigPage::Setup;
    if (page==RigPage::IK && !sk.chains.isEmpty()) board->index=boneIndex(sk,sk.chains.first().tip);
    auto *panel=new QFrame;panel->setObjectName("rigPanel");panel->setFixedWidth(288);
    main->addWidget(panel);
    auto *side=new QVBoxLayout(panel);
    side->setContentsMargins(10,10,10,10);
    auto *title=caption(side,"BONE");
    auto *list=new QComboBox;list->setObjectName("rigBone");side->addWidget(list);
    auto *tabs=line(side);
    auto *joint=button(tabs,"Joint","rigJoint",true);
    auto *target=button(tabs,"IK target","rigIK",true);
    auto *binding=button(tabs,"Bind","rigBind",true);
    auto *stack=new QStackedWidget;
    auto *scroll=new QScrollArea;
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll->setWidgetResizable(true);scroll->setWidget(stack);
    side->addWidget(scroll,1);
    auto newPane=[&] {
        auto *widget=new QWidget;
        auto *box=new QVBoxLayout(widget);box->setContentsMargins(1,6,6,4);box->setSpacing(7);
        stack->addWidget(widget);
        return box;
    };
    auto *rest=newPane();
    auto *name=new QLineEdit;name->setMaxLength(256);name->setObjectName("rigName");
    rest->addWidget(name);
    caption(rest,"PARENT");
    auto *parentBone=new QComboBox;parentBone->setObjectName("rigParent");rest->addWidget(parentBone);
    caption(rest,"REST JOINT   /   TIP");
    auto *headRow=line(rest);auto *hx=number(headRow,"headX","X  "),*hy=number(headRow,"headY","Y  ");
    auto *tailRow=line(rest);auto *tx=number(tailRow,"tailX","X  "),*ty=number(tailRow,"tailY","Y  ");
    caption(rest,"ROTATION LIMITS");
    auto *limits=line(rest);
    auto *minimum=number(limits,"minAngle","Min  ",-36000,36000), *maximum=number(limits,"maxAngle","Max  ",-36000,36000);
    for (auto *spin : {minimum,maximum}) spin->setSuffix("°");
    auto *independent=new QCheckBox("Independent rotation");independent->setObjectName("rigIndependent");
    rest->addWidget(independent);
    caption(rest,"INFLUENCE");
    auto *influence=line(rest);
    auto *radius=number(influence,"rigRadius","Radius  ",.01);
    auto *strength=number(influence,"rigStrength","Weight  ",0,100);
    strength->setSuffix("%");
    info(rest,"Weight zero removes direct influence. Children still follow the joint.");
    auto *clear=button(rest,"Clear skeleton","rigClear");
    clear->setToolTip("Remove every bone, IK target and binding. Undo or cancel to restore them.");
    rest->addStretch();
    auto *posed=newPane();
    caption(posed,"ROTATION");
    auto *turnRow=line(posed);
    auto *turn=number(turnRow,"rigAngle",{},-36000,36000);turn->setSuffix("°");
    auto *turnKey=button(turnRow,"Key angle","keyAngle");
    auto *ikMessage=info(posed,"An IK target drives this angle. Drag the pink ring to pose the chain.");
    caption(posed,"JOINT OFFSET");
    auto *shift=line(posed);
    auto *dx=number(shift,"offsetX","X  "),*dy=number(shift,"offsetY","Y  ");
    auto *shiftKey=button(posed,"Key offset","keyOffset");
    auto *deleteKey=button(posed,"Remove joint keys","removeJointKeys");
    info(posed,"Drag the tip to rotate. Shift-drag the bone to move its joint. The first edit anchors the starting pose.");
    posed->addStretch();
    auto *aim=newPane();
    auto *enable=new QCheckBox("Pin this tip with IK");enable->setObjectName("rigPin");aim->addWidget(enable);
    auto *chainLabel=info(aim,"");
    auto *config=line(aim);
    auto *count=new QSpinBox;count->setPrefix("Bones  ");count->setRange(1,MaxBones);
    count->setObjectName("chainLength");config->addWidget(count);
    auto *stretch=number(config,"stretch","Stretch  ",100,MaxIKStretch*100);stretch->setSuffix("%");
    auto *flip=new QCheckBox("Reverse bend");flip->setObjectName("flipJoint");aim->addWidget(flip);
    auto *targetLabel=caption(aim,"TARGET POSITION");
    auto *goalLine=line(aim);
    auto *gx=number(goalLine,"targetX","X  "),*gy=number(goalLine,"targetY","Y  ");
    auto *targetKey=button(aim,"Key target","keyTarget");
    auto *dropTarget=button(aim,"Remove target key","removeTargetKey");
    auto *reach=info(aim,"");
    auto *pinHelp=info(aim,"");
    aim->addStretch();
    auto *bind=newPane();
    caption(bind,"ARTWORK");
    auto *layer=new QComboBox;layer->setObjectName("rigLayer");bind->addWidget(layer);
    for (auto it=original.bindings.cbegin();it!=original.bindings.cend();++it)
        layer->addItem(doc.layers[it.key()].name,it.key());
    if (layer->findData(s.target.row)>=0) layer->setCurrentIndex(layer->findData(s.target.row));
    auto *kind=new QComboBox;kind->setObjectName("bindMode");
    kind->addItems({"Automatic","Smooth vectors","Local points","Rigid","Off"});bind->addWidget(kind);
    auto *partInfo=info(bind,"");
    caption(bind,"BONE INFLUENCES");
    auto *allowed=new QListWidget;allowed->setObjectName("bindBones");
    allowed->setSelectionMode(QAbstractItemView::NoSelection);
    allowed->setMinimumHeight(100);bind->addWidget(allowed,1);
    auto *buttons=line(bind);
    auto *only=button(buttons,"Only selected","bindOnly");
    auto *reset=button(buttons,"Automatic","bindAuto");
    info(bind,"Leave all unchecked to use every bone. Choose Off to keep the artwork still.");
    auto *ease=new QComboBox;ease->setObjectName("rigTiming");
    for (int i=0;i<int(Ease::Custom);++i) ease->addItem("Timing   ·   "+easeName(Ease(i)));
    ease->setToolTip("Easing from the selected control’s key to the following key.");
    side->addWidget(ease);
    auto *bottom=line(body);
    auto *play=button(bottom,"Play","rigPlay",true);
    auto *prev=button(bottom,"‹ Key","rigPrev");
    auto *slider=new TimeRuler;slider->setObjectName("rigSlider");
    slider->setRange(0,std::max({doc.length,s.target.frame+1,sk.bones.isEmpty() ? 0 : doc.extent()})-1);
    // The ruler uses scene time. Build the mapping once per editor visit,
    // including repeats of keys in nested loops and ping-pong groups.
    QVector<int> sourceFrames, previousKeys;
    for (int i=row;i>=0;i=stackParent(doc.layers,i)) {
        if (!doc.layers[i].playback) continue;
        bool started=false;
        for (int f=0;f<=slider->maximum();++f) {
            const int source=rigFrame(doc,row,f);
            sourceFrames.append(source);
            if (!started && source>=0) {board->first=source;started=true;}
        }
        break;
    }
    bottom->addWidget(slider,1);
    auto *next=button(bottom,"Key ›","rigNext");
    auto *frame=new QSpinBox;
    frame->setKeyboardTracking(false);frame->setObjectName("rigFrame");
    frame->setRange(1,slider->maximum()+1);frame->setPrefix("Frame  ");
    bottom->addWidget(frame);
    auto *footer=line(body);
    auto *status=new QLabel;
    status->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Fixed);
    footer->addWidget(status,1);
    auto *cancel=button(footer,"Cancel","rigCancel");
    auto *apply=button(footer,"Apply","accent");
    int tab=page==RigPage::IK ? 1 : page==RigPage::Bind ? 2 : 0;
    bool updating=false;
    QTimer timer;
    timer.setTimerType(Qt::PreciseTimer);
    board->notice=[&](QString text) {
        status->setStyleSheet("color:#ffc282");
        status->setText(text);
    };
    board->pickedGoal=[&]{tab=1;};
    auto rowIndex=[&]{return layer->currentIndex()<0 ? -1 : layer->currentData().toInt();};
    auto canBind=[&]{
        return board->state.bindings.contains(rowIndex()) && !stackLocked(doc.layers,rowIndex()) && panel->isEnabled();
    };
    auto &index=board->index;
    auto &anim=board->animate;
    auto &state=board->state;
    board->refresh=[&] {
        if (updating) return;
        QScopedValueRollback<bool> busy(updating,true);
        const bool has=index>=0 && index<sk.bones.size();
        const int f=board->local();
        const int chain=board->ikIndex();
        const bool pinned=chain>=0;
        const bool driven=has && chainAt(sk,board->current().id,false)>=0;
        setup->setChecked(!anim);animate->setChecked(anim);animate->setEnabled(has);
        draw->setVisible(!anim);root->setVisible(!anim);remove->setVisible(!anim);
        remove->setEnabled(has);
        draw->setChecked(board->add);
        summary->setText(anim ? QString("%1 bones    ·    %2 targets").arg(sk.bones.size()).arg(sk.chains.size()) : "Rest pose");
        undo->setEnabled(!board->before.isEmpty() && !board->playing);
        redo->setEnabled(!board->after.isEmpty() && !board->playing);
        panel->setEnabled(has && !board->playing && (!anim || rigFrame(doc,row,board->frame)>=0));
        if (state.bindings.isEmpty() && tab==2) tab=0;
        board->setCursor(board->add ? Qt::CrossCursor : Qt::ArrowCursor);
        title->setText(has ? QString("BONE    %1 / %2").arg(index+1).arg(sk.bones.size()) : "DRAW YOUR FIRST BONE");
        list->clear();
        for (const auto &b : std::as_const(sk.bones)) list->addItem(b.name,b.id);
        list->setCurrentIndex(index);
        joint->setChecked(tab==0);target->setChecked(tab==1);binding->setChecked(tab==2);
        binding->setEnabled(!state.bindings.isEmpty());
        stack->setCurrentIndex(tab==0 ? int(anim) : tab+1);
        ease->setVisible(anim && tab!=2);
        const int keyframe=board->frame;
        const auto keys=skeletonFrames(sk);
        if (keys!=previousKeys) {
            previousKeys=keys;
            if (sourceFrames.isEmpty()) slider->marks=keys;
            else {
                slider->marks.clear();
                const QSet<int> lookup(keys.cbegin(),keys.cend());
                for (int i=0;i<sourceFrames.size();++i)
                    if (lookup.contains(sourceFrames[i])) slider->marks.append(i);
            }
        }
        slider->setValue(keyframe);slider->update();
        frame->setValue(keyframe+1);
        prev->setEnabled(!slider->marks.isEmpty() && keyframe>slider->marks.first());
        next->setEnabled(!slider->marks.isEmpty() && keyframe<slider->marks.last());
        play->setEnabled(has);
        apply->setEnabled(has || owner>=0);
        apply->setText(has ? "Apply" : owner>=0 ? "Remove rig" : "Apply");
        if (has) {
            const auto &b=board->current();
            name->setText(b.name);
            parentBone->clear();parentBone->addItem("None   ·   Root",0);
            for (const auto &p : std::as_const(sk.bones)) {
                int ancestor=p.id;
                while (ancestor && ancestor!=b.id) ancestor=sk.bones.at(boneIndex(sk,ancestor)).parent;
                if (!ancestor) parentBone->addItem(p.name,p.id);
            }
            parentBone->setCurrentIndex(parentBone->findData(b.parent));
            hx->setValue(b.head.x());hy->setValue(b.head.y());tx->setValue(b.tail.x());ty->setValue(b.tail.y());
            radius->setValue(b.radius);strength->setValue(b.strength*100.);
            minimum->setValue(b.minAngle);maximum->setValue(b.maxAngle);
            independent->setChecked(b.independent);
            turn->setRange(b.minAngle,b.maxAngle);
            turn->setValue(b.rotation.value(f));turn->setEnabled(!driven);turnKey->setEnabled(!driven);
            ikMessage->setVisible(driven);
            const auto offset=pointAt(b.translation,f);
            dx->setValue(offset.x());dy->setValue(offset.y());
            deleteKey->setEnabled(b.rotation.keys.contains(f) || b.translation.contains(f));
            turnKey->setText(b.rotation.keys.contains(f) ? "◆  Angle" : "Key angle");
            shiftKey->setText(b.translation.contains(f) ? "◆  Offset keyed" : "Key offset");
            const QString tooltip="Change the chain in Setup. Pose and key its target in Animate.";
            enable->setToolTip(tooltip);enable->setEnabled(!anim && (!driven || pinned));
            enable->setChecked(pinned);
            count->setEnabled(pinned && !anim);stretch->setEnabled(pinned && !anim);
            flip->setEnabled(pinned && !anim);
            gx->setEnabled(pinned);gy->setEnabled(pinned);
            targetLabel->setText(anim ? "TARGET POSITION" : "REST TARGET");
            targetKey->setVisible(anim);dropTarget->setVisible(anim);
            targetKey->setEnabled(pinned);
            dropTarget->setEnabled(pinned && sk.chains.at(chain).keys.contains(f));
            chainLabel->setText(driven && !pinned ? "Part of another IK chain" : "No chain on this bone");
            pinHelp->setText(anim ? "Drag the pink ring to key its position. Change chain length and bend direction in Setup." :
                "Select the last bone of a chain. Set the number of joints to include, counting back from its tip.");
            reach->clear();
            if (pinned) {
                const auto &ik=sk.chains.at(chain);
                const auto ids=chainIds(sk,ik);
                int n=0;
                for (int id=b.id;id;id=sk.bones.at(boneIndex(sk,id)).parent) ++n;
                count->setMaximum(n);count->setValue(ik.count);
                flip->setChecked(ik.flip);stretch->setValue(ik.stretch*100);
                const auto p=anim ? goal(ik,f) : ik.target;
                gx->setValue(p.x());gy->setValue(p.y());
                chainLabel->setText(sk.bones.at(boneIndex(sk,ids.first())).name+"   →   "+b.name);
                if (anim) {
                    const double gap=QLineF(p,solve(sk,f).at(index).tail).length();
                    reach->setText(gap<.05 ? "Target reached" : QString("Target is %1 px beyond the solved tip.").arg(gap,0,'f',1));
                    reach->setStyleSheet(gap<.05 ? "color:#65e8d4" : "color:#ffc282");
                    if (tab==1 && ik.keys.contains(f)) board->timing=ik.keys.value(f).ease;
                }
            } else {count->setValue(1);stretch->setValue(100);flip->setChecked(false);gx->clear();gy->clear();}
            if (tab==0) {
                if (b.rotation.keys.contains(f)) board->timing=b.rotation.keys.value(f).ease;
                else if (b.translation.contains(f)) board->timing=b.translation.value(f).ease;
            }
            ease->setCurrentIndex(int(board->timing));
            if (tab==2 && layer->count()) {
                const auto &part=doc.layers[rowIndex()];
                const auto spec=state.bindings.value(rowIndex());
                kind->setCurrentIndex(int(spec.mode));
                allowed->clear();
                for (const auto &bone : std::as_const(sk.bones)) {
                    auto *item=new QListWidgetItem(bone.name,allowed);
                    item->setData(Qt::UserRole,bone.id);
                    item->setCheckState(spec.bones.contains(bone.id) ? Qt::Checked : Qt::Unchecked);
                }
                const bool locked=stackLocked(doc.layers,rowIndex());
                partInfo->setText(locked ? "Unlock this layer to change its binding." : part.mesh ? "Bones move the mesh vertices." :
                    part.vectorArt ? "Smooth keeps handles with their anchor. Local weights each point separately." :
                    "Rigid motion. Add a mesh for bending.");
                kind->setEnabled(!locked);only->setEnabled(!locked);reset->setEnabled(!locked);
                allowed->setEnabled(!locked);
            }
        }
        status->setStyleSheet("color:#b4bbd1");
        status->setText(!has || board->add ? "Drag from joint to tip. The next bone is a child. Use New root for a separate chain." :
            !anim ? "Setup changes the rest skeleton without keys. Right-drag to pan and scroll to zoom." :
            "Drag a bone to rotate, Shift-drag to move or drag a pink target. Edits create keys.");
        if (rigFrame(doc,row,keyframe)<0) board->notice("Outside group playback. Choose a source frame.");
        board->update();
    };
    auto on=[&](QPushButton *b,auto action){
        QObject::connect(b,&QPushButton::clicked,&window,[&,action]{
            if (!updating) action();
        });
    };
    auto numeric=[&](QDoubleSpinBox *spin,auto action){
        QObject::connect(spin,&QDoubleSpinBox::valueChanged,&window,[&,action](double n){
            if (!updating && index>=0) board->change([&]{action(n);});
        });
    };
    auto toggle=[&](QCheckBox *box,auto action){
        QObject::connect(box,&QCheckBox::clicked,&window,[&,action](bool on){
            if (!updating && index>=0) board->change([&]{action(on);});
        });
    };
    auto mode=[&](bool value) {
        anim=value;
        board->add=board->newRoot=false;
        board->redraw();
        board->refresh();
    };
    on(setup,[&]{mode(false);});
    on(animate,[&]{mode(true);});
    on(draw,[&]{board->add=draw->isChecked();board->newRoot=false;board->refresh();});
    on(root,[&]{board->add=board->newRoot=true;board->refresh();});
    on(remove,[&]{board->change([&]{board->removeBone();board->add=index<0;});});
    on(clear,[&]{board->change([&]{
        state.sk={};
        for (auto &link : state.bindings) link={};
        index=-1;
        board->add=true;
    });});
    on(undo,[&]{board->history(true);});
    on(redo,[&]{board->history(false);});
    on(joint,[&]{tab=0;board->refresh();});
    on(target,[&]{tab=1;board->refresh();});
    on(binding,[&]{tab=2;board->refresh();});
    on(fit,[&]{board->fit();});
    QObject::connect(overlay,&QCheckBox::clicked,&window,[&](bool on){board->overlay=on;board->update();});
    QObject::connect(list,&QComboBox::activated,&window,[&](int i){index=i;board->refresh();});
    QObject::connect(parentBone,&QComboBox::activated,&window,[&](int i){
        board->change([&]{board->bone().parent=parentBone->itemData(i).toInt();});
    });
    QObject::connect(name,&QLineEdit::editingFinished,&window,[&]{
        if (!updating && index>=0) board->change([&]{board->bone().name=name->text().trimmed();});
    });
    numeric(hx,[&](double x){board->head({x,board->current().head.y()});});
    numeric(hy,[&](double y){board->head({board->current().head.x(),y});});
    numeric(tx,[&](double x){board->tail({x,board->current().tail.y()});});
    numeric(ty,[&](double y){board->tail({board->current().tail.x(),y});});
    numeric(minimum,[&](double n){board->bone().minAngle=n;});
    numeric(maximum,[&](double n){board->bone().maxAngle=n;});
    numeric(radius,[&](double n){board->bone().radius=n;});
    numeric(strength,[&](double n){board->bone().strength=n/100.;});
    toggle(independent,[&](bool on){board->bone().independent=on;});
    numeric(turn,[&](double n){board->rotate(n);});
    auto offset=[&]{return pointAt(board->current().translation,board->local());};
    numeric(dx,[&](double n){board->keyOffset({n,offset().y()});});
    numeric(dy,[&](double n){board->keyOffset({offset().x(),n});});
    on(turnKey,[&]{board->change([&]{board->rotate(board->current().rotation.value(board->local()));});});
    on(shiftKey,[&]{board->change([&]{board->keyOffset(offset());});});
    on(deleteKey,[&]{board->change([&]{
        auto &b=board->bone();
        b.rotation.keys.remove(board->local());
        b.rotation.reconcileLoops();
        b.translation.remove(board->local());
    });});
    toggle(enable,[&](bool on) {
        if (on) {
            const auto &b=board->current();
            IK ik;
            ik.tip=b.id;
            ik.count=b.parent && chainAt(sk,b.parent,false)<0 ? 2 : 1;
            ik.target=b.tail;
            sk.chains.append(ik);
        } else if (board->ikIndex()>=0) sk.chains.remove(board->ikIndex());
    });
    QObject::connect(count,&QSpinBox::valueChanged,&window,[&](int n){
        if (!updating && board->ikIndex()>=0) board->change([&]{board->ik().count=n;});
    });
    numeric(stretch,[&](double n){board->ik().stretch=n/100.;});
    toggle(flip,[&](bool on){board->ik().flip=on;});
    for (auto *spin : {gx,gy}) numeric(spin,[&,spin](double n){
        auto p=anim ? goal(board->ik(),board->local()) : board->ik().target;
        if (spin==gx) p.setX(n);else p.setY(n);
        if (anim) board->keyTarget(p);else board->ik().target=p;
    });
    on(targetKey,[&]{board->change([&]{board->keyTarget(goal(board->ik(),board->local()));});});
    on(dropTarget,[&]{board->change([&]{board->ik().keys.remove(board->local());});});
    QObject::connect(ease,&QComboBox::activated,&window,[&](int i) {
        board->change([&]{
            const auto curve=board->timing=Ease(i);
            int f=board->local();
            if (tab==0) {
                auto &b=board->bone();
                if (b.translation.contains(f)) b.translation[f].ease=curve;
                if (b.rotation.keys.contains(f)) b.rotation.keys[f].ease=curve;
            } else if (board->ikIndex()>=0 && board->ik().keys.contains(f)) board->ik().keys[f].ease=curve;
        });
    });
    QObject::connect(layer,&QComboBox::activated,&window,[&]{board->refresh();});
    QObject::connect(kind,&QComboBox::activated,&window,[&](int i){
        if (canBind()) board->change([&]{state.bindings[rowIndex()].mode=BindMode(i);});
    });
    on(only,[&]{if (canBind()) board->change([&]{
        auto &link=state.bindings[rowIndex()];
        if (link.mode==BindMode::Off) link.mode=BindMode::Auto;
        link.bones={board->current().id};
    });});
    on(reset,[&]{if (canBind()) board->change([&]{state.bindings[rowIndex()]={};});});
    QObject::connect(allowed,&QListWidget::itemChanged,&window,[&](QListWidgetItem *item){
        if (updating || !item || !canBind()) return;
        const int id=item->data(Qt::UserRole).toInt();
        auto old=state;
        auto &ids=state.bindings[rowIndex()].bones;
        if (item->checkState()==Qt::Checked) {
            if (!ids.contains(id)) ids.append(id);
        } else ids.removeAll(id);
        board->record(old);
        board->update();
        undo->setEnabled(!board->before.isEmpty());redo->setEnabled(false);
    });
    auto seek=[&](int f){if (!updating) board->setFrame(f);};
    QObject::connect(slider,&QSlider::valueChanged,&window,seek);
    QObject::connect(frame,&QSpinBox::valueChanged,&window,[&](int f){seek(f-1);});
    on(prev,[&]{const auto keys=slider->marks;seek(*std::prev(std::lower_bound(keys.cbegin(),keys.cend(),board->frame)));});
    on(next,[&]{const auto keys=slider->marks;seek(*std::upper_bound(keys.cbegin(),keys.cend(),board->frame));});
    QElapsedTimer clock;
    int start=0;
    QObject::connect(play,&QPushButton::toggled,&window,[&](bool on) {
        board->playing=on;
        setup->setEnabled(!on);
        play->setText(on ? "Stop" : "Play");
        if (on) {
            mode(true);
            start=board->frame;
            clock.start();
            timer.start(qRound(1000./doc.fps));
        } else timer.stop();
        board->refresh();
    });
    QObject::connect(&timer,&QTimer::timeout,&window,[&]{
        seek((start+int(clock.elapsed()*doc.fps/1000))%doc.length);
    });
    auto shortcut=[&](QKeySequence keys,QPushButton *b){
        QObject::connect(new QShortcut(keys,&window),&QShortcut::activated,b,&QPushButton::click);
    };
    shortcut(QKeySequence::Undo,undo);
    shortcut(QKeySequence::Redo,redo);
    on(cancel,[&]{window.reject();});
    on(apply,[&]{window.accept();});
    board->refresh();
    window.resize(QSize(1150,685).boundedTo(window.screen()->availableGeometry().size()-QSize(36,62)));
    if (window.exec()!=QDialog::Accepted || state==original) return false;
    auto nextDoc=doc;
    board->install(nextDoc,true);
    if (!nextDoc.valid()) {error="Check bone hierarchy and bindings. No changes were applied.";return false;}
    if (!fitsStorage(nextDoc,error)) return false;
    return s.commit(std::move(nextDoc),{s.target.row,board->frame,s.target.art});
}

bool editLayerMesh(QWidget *parent,Session &s,QString &error) {
    error.clear();
    auto doc=s.project.doc;
    const int i=s.target.row;
    auto &row=doc.layers[i];
    const int local=s.sourceFrame();
    if (stackGuide(row) || row.stack.group || stackLocked(doc.layers,i) || local<0) {
        error="Select an unlocked artwork layer on a visible source frame.";
        return false;
    }
    const auto texture=layerTexture(doc,i,local,true);
    if (!editMesh(parent,row.mesh,texture,local,std::max(local+1,doc.length),doc.fps) || row.mesh==s.row().mesh) return false;
    if (!doc.valid()) {error="The mesh could not be applied. Check its triangles and vertex positions.";return false;}
    if (!fitsStorage(doc,error)) return false;
    return s.commit(std::move(doc),s.target);
}
}
