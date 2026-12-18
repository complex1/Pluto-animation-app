#include "morph_editor.h"
#include "graphic_tools.h"
#include <QtWidgets>
#include <cmath>

namespace cel {
namespace {
const QColor mint("#71e3cc"),gold("#ffcb80");
struct State {
    VectorArt art;
    Morph tracks;
    bool operator==(const State &) const = default;
};
struct Node {
    int index,closing=-1,in=-1,out=-1;
    bool contains(int i) const { return i==index || i==in || i==out || i==closing; }
};
// A closed contour stores its first anchor twice. Treat it as one point.
QVector<Node> anchors(const QPainterPath &path) {
    QVector<Node> nodes;
    int start=0;
    for (int i=0;i<path.elementCount();++i) {
        const auto e=path.elementAt(i);
        Node node{i};
        if (e.isMoveTo()) start=nodes.size();
        if (e.isCurveTo()) {
            nodes.last().out=i;
            node.in=i+1;
            node.index=i+=2;
        }
        if ((i+1==path.elementCount() || path.elementAt(i+1).isMoveTo()) && start<nodes.size() &&
            QPointF(path.elementAt(i))==QPointF(path.elementAt(nodes[start].index))) {
            nodes[start].closing=i;
            nodes[start].in=node.in;
        } else nodes.append(node);
    }
    return nodes;
}

class Board final : public QWidget {
public:
    State state;
    QVector<State> undo,redo;
    QSize page;
    QImage scene;
    bool showScene=true,ghost=true,playing=false;
    int shape=0,frame=0,first=0;
    Ease ease=Ease::EaseInOut;
    QSet<int> selected;
    std::function<void()> refresh;
    double zoom=1;
    QPointF pan;
    void selectShape(int index) {
        shape=index;
        selected.clear();
        const auto &path=state.art.shapes.at(index).path;
        nodes=anchors(path);
        for (const auto &n : std::as_const(nodes)) {
            if (state.tracks.contains({shape,n.index}) || state.tracks.contains({shape,n.in}) ||
                state.tracks.contains({shape,n.out})) {selected.insert(n.index);break;}
        }
        if (selected.isEmpty() && !nodes.isEmpty()) selected.insert(nodes.first().index);
    }
    const QPainterPath &path() const { return state.art.shapes.at(shape).path; }
    QPointF point(int index) const {
        auto it=state.tracks.constFind({shape,index});
        return it==state.tracks.cend() ? QPointF(path().elementAt(index)) : pointAt(*it,frame);
    }
    QSet<int> targets() const {
        QSet<int> ids=selected;
        for (const auto &n : nodes) if (selected.contains(n.index)) {
            if (n.closing>=0) ids.insert(n.closing);
            if (n.in>=0) ids.insert(n.in);
            if (n.out>=0) ids.insert(n.out);
        }
        return ids;
    }
    void setPoint(int index,QPointF p) {
        auto &track=state.tracks[{shape,index}];
        if (track.isEmpty() && frame>first) track.insert(first,{path().elementAt(index),ease});
        track[frame]={p,track.contains(frame) ? track.value(frame).ease : ease};
    }
    void checkpoint(State previous) {
        if (previous==state) return;
        if (undo.size()>=48) undo.removeFirst();
        undo.append(std::move(previous));
        redo.clear();
    }
    void modify(const std::function<void()> &change) {
        auto previous=state;
        change();
        checkpoint(std::move(previous));
        refresh();
    }
    void history(bool back) {
        auto &from=back ? undo : redo;
        if (from.isEmpty()) return;
        (back ? redo : undo).append(state);
        state=from.takeLast();
        refresh();
    }
    void offset(const QPointF &delta) {
        if (delta.isNull()) return;
        for (int index : targets()) setPoint(index,point(index)+delta);
    }
    QTransform view() const {
        QTransform t;
        const double scale=zoom*std::min((width()-28.)/page.width(),(height()-28.)/page.height());
        t.translate(width()/2.+pan.x(),height()/2.+pan.y());
        t.scale(scale,scale);
        t.translate(-page.width()*.5,-page.height()*.5);
        return t;
    }
private:
    QVector<Node> nodes;
    bool moving=false,panning=false;
    QPointF start,origin;
    State baseline;
    void wheelEvent(QWheelEvent *event) override {
        const auto at=view().inverted().map(event->position());
        zoom=std::clamp(zoom*std::pow(1.0017,event->angleDelta().y()),.3,16.);
        pan+=event->position()-view().map(at);
        update();
    }
    void mousePressEvent(QMouseEvent *event) override {
        if (playing) return;
        start=event->position();
        if (event->button()==Qt::MiddleButton || event->button()==Qt::RightButton) {
            panning=true;
            origin=pan;
            return;
        }
        const auto transform=view();
        int hit=-1;
        double nearest=10;
        auto check=[&](int i) {
            if (i<0) return;
            const double d=QLineF(transform.map(point(i)),start).length();
            if (d<nearest) {nearest=d;hit=i;}
        };
        for (const auto &node : std::as_const(nodes)) {
            check(node.index);
            if (std::any_of(selected.cbegin(),selected.cend(),[&](int i){return node.contains(i);})) {
                check(node.in);check(node.out);
            }
        }
        if (hit<0) {
            const auto pos=transform.inverted().map(start);
            auto art=morphArt(state.art,state.tracks,frame);
            for (int i=art.shapes.size()-1;i>=0;--i) {
                const auto &s=art.shapes.at(i);
                QPainterPathStroker edge;
                edge.setWidth(std::max(s.width,10./transform.m11()));
                if (((s.gradient || s.fill.alpha()) && s.path.contains(pos)) || edge.createStroke(s.path).contains(pos)) {
                    selectShape(i);refresh();return;
                }
            }
            selected.clear();
        } else {
            if (event->modifiers().testFlag(Qt::ShiftModifier)) {
                if (!selected.remove(hit)) selected.insert(hit);
            } else if (!selected.contains(hit)) selected={hit};
            moving=selected.contains(hit);
            baseline=state;
        }
        refresh();
    }
    void mouseMoveEvent(QMouseEvent *event) override {
        if (panning) {pan=origin+event->position()-start;update();return;}
        if (!moving) return;
        const QPointF delta=(event->position()-start)/view().m11();
        state=baseline;
        offset(delta);
        refresh();
    }
    void mouseReleaseEvent(QMouseEvent *event) override {
        if (moving) {
            mouseMoveEvent(event);
            checkpoint(baseline);
            baseline={};
        }
        panning=moving=false;
        refresh();
    }
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.fillRect(rect(),QColor("#13151d"));
        p.setRenderHint(QPainter::Antialiasing);
        p.setRenderHint(QPainter::SmoothPixmapTransform);
        p.save();
        const auto transform=view();
        p.setTransform(transform);
        p.fillRect(QRectF({},page),QColor("#252837"));
        if (showScene) p.drawImage(0,0,scene);
        if (!playing && ghost) {
            const auto frames=morphFrames(state.tracks);
            int earlier=-1,later=-1;
            for (int f : frames) if (f<frame) earlier=f; else if (f>frame) {later=f;break;}
            for (int f : {earlier,later}) if (f>=0) {
                auto art=morphArt(state.art,state.tracks,f);
                p.setPen(QPen(f<frame ? QColor("#acfa819d") : QColor("#9f6ac7fe"),0,Qt::DashLine));
                p.drawPath(art.shapes[shape].path);
            }
        }
        const auto art=morphArt(state.art,state.tracks,frame);
        drawVector(p,art);
        p.restore();
        if (playing) return;
        const auto &activePath=art.shapes[shape].path;
        p.setPen(QPen(mint,1.1));
        p.drawPath(transform.map(activePath));
        auto loc=[&](int id){return transform.map(QPointF(activePath.elementAt(id)));};
        for (const auto &node : nodes) {
            const auto pos=loc(node.index);
            if (std::any_of(selected.cbegin(),selected.cend(),[&](int i){return node.contains(i);})) {
                for (int handle : {node.in,node.out}) if (handle>=0) {
                    p.setPen(QPen(gold,1.2));
                    p.drawLine(pos,loc(handle));
                    p.setBrush(selected.contains(handle) ? gold : QColor("#251f32"));
                    p.drawEllipse(loc(handle),4.4,4.4);
                }
            }
            p.setPen(QPen(QColor("#282336"),1.3));
            p.setBrush(selected.contains(node.index) ? gold :
                state.tracks.contains({shape,node.index}) ? mint : QColor("#f6f1ff"));
            const double w=selected.contains(node.index) ? 5.5 : 4;
            p.drawRect(QRectF(pos-QPointF(w,w),QSizeF(2*w,2*w)));
        }
    }
};
class Scrub final : public QSlider {
public:
    QVector<int> frames;
    Scrub():QSlider(Qt::Horizontal) {setMinimumHeight(36);}
    void paintEvent(QPaintEvent *e) override {
        QSlider::paintEvent(e);
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(Qt::NoPen);
        for (int f : frames) {
            double x=7.+(width()-14.)*f/std::max(1,maximum());
            p.setBrush(f==value() ? gold : mint);
            p.drawPolygon(QPolygonF{{x,0},{x-4,4},{x,8},{x+4,4}});
        }
    }
    void mousePressEvent(QMouseEvent *e) override {
        const double x=(e->position().x()-7)/std::max(width()-14,1);
        int f=qRound(x*maximum());
        for (int key : std::as_const(frames)) if (std::abs(key-x*maximum())<5.*maximum()/width()) {f=key;break;}
        setValue(f);
        QSlider::mousePressEvent(e);
    }
};
}

bool editMorph(QWidget *parent,Session &s,QString &error) {
    error.clear();
    const auto &row=s.row();
    if (!row.vectorArt || row.vectorArt->shapes.isEmpty() || stackLocked(s.project.doc.layers,s.target.row)) {
        error="Select an unlocked vector layer with at least one path.";
        return false;
    }
    QDialog window(parent);
    window.setWindowTitle("Morph paths");
    window.setObjectName("morphEditor");
    window.setStyleSheet(R"(
        QDialog#morphEditor {background:#1b1d23;}
        QFrame#morphInspector {background:#20232c;border:1px solid #363946;border-radius:8px;}
        QLabel[section="true"] {color:#aeb5c9;font-size:11px;font-weight:600;letter-spacing:1px;}
    )");
    auto *stack=new QVBoxLayout(&window);
    auto *toolbar=new QHBoxLayout;
    auto *middle=new QHBoxLayout;
    auto *transport=new QHBoxLayout;
    auto *footer=new QHBoxLayout;
    stack->addLayout(toolbar);
    stack->addLayout(middle,1);
    stack->addLayout(transport);
    stack->addLayout(footer);
    auto btn=[](QBoxLayout *container,const QString &text,const QString &name={}) {
        auto *b=new QPushButton(text);
        b->setObjectName(name);
        b->setAutoDefault(false);
        container->addWidget(b);
        return b;
    };
    auto *board=new Board;
    board->setObjectName("morphBoard");
    board->setMinimumSize(376,230);
    board->state={*row.vectorArt,row.morph};
    board->first=row.reveal.reverse ? 0 : row.reveal.start;
    board->page=s.project.doc.size;
    board->scene=graphicBackdrop(s,true);
    board->frame=std::max(0,s.sourceFrame());
    board->selectShape(row.morph.isEmpty() ? row.vectorArt->shapes.size()-1 : row.morph.firstKey().first);
    middle->addWidget(board,1);
    auto *panel=new QFrame;
    panel->setObjectName("morphInspector");
    panel->setFixedWidth(251);
    middle->addWidget(panel);
    auto *side=new QVBoxLayout(panel);
    side->setSpacing(7);
    auto line=[&]{
        auto *l=new QHBoxLayout;
        side->addLayout(l);
        return l;
    };
    auto section=[&](const QString &text) {
        auto *label=new QLabel(text);
        label->setProperty("section",true);
        side->addWidget(label);
        return label;
    };
    auto *fit=btn(toolbar,"Fit");
    auto *scene=new QCheckBox("Scene");
    scene->setChecked(true);
    toolbar->addWidget(scene);
    auto *ghost=new QCheckBox("Adjacent poses");
    ghost->setChecked(true);
    toolbar->addWidget(ghost);
    toolbar->addStretch();
    auto *summary=new QLabel;
    summary->setStyleSheet("color:#71e3cc");
    toolbar->addWidget(summary);
    auto *undo=btn(toolbar,"Undo");
    auto *redo=btn(toolbar,"Redo");
    section("PATH");
    auto *path=new QComboBox;
    path->setObjectName("morphPath");
    for (int i=0;i<row.vectorArt->shapes.size();++i)
        path->addItem(QString("Path %1    ·    %2 nodes").arg(i+1).arg(anchors(row.vectorArt->shapes.at(i).path).size()));
    side->addWidget(path);
    side->addSpacing(4);
    auto *position=section("POINT");
    auto *coords=line();
    auto coordinate=[&](const QString &prefix){
        auto *spin=new QDoubleSpinBox;
        spin->setObjectName("morph"+prefix);
        spin->setRange(-HandleLimit,HandleLimit);
        spin->setDecimals(2);
        spin->setPrefix(prefix+"  ");
        spin->setMinimumWidth(0);
        spin->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Fixed);
        spin->setKeyboardTracking(false);
        coords->addWidget(spin,1);
        return spin;
    };
    auto *x=coordinate("X"), *y=coordinate("Y");
    auto *keys=line();
    auto *set=btn(keys,"Key selection","keySelected");
    auto *all=btn(keys,"Key all","keyAll");
    all->setToolTip("Key every node and handle on the current path");
    auto *remove=btn(side,"Remove selected keys","removeSelected");
    side->addSpacing(5);
    section("TIMING");
    auto *ease=new QComboBox;
    for (int i=0;i<int(Ease::Custom);++i) ease->addItem(easeName(Ease(i)));
    ease->setToolTip("Set how selected keys move toward the next pose");
    ease->setObjectName("morphEase");
    side->addWidget(ease);
    auto *retime=line();
    auto *destination=new QSpinBox;
    const int length=std::max({s.project.doc.length,board->frame+1,board->first+1, row.morph.isEmpty() ? 1 : morphFrames(row.morph).last()+1});
    destination->setRange(1,length);
    destination->setValue(board->frame+1);
    destination->setObjectName("morphDestination");
    retime->addWidget(destination,1);
    auto *move=btn(retime,"Move pose","movePose");
    move->setToolTip("Move all keys on this frame across the layer to an empty frame");
    auto *drop=btn(side,"Delete pose","deletePose");
    drop->setToolTip("Remove all keys on this frame across the layer");
    side->addStretch();
    auto *hint=new QLabel("Drag a node or handle to key it. Shift-click to select more. The first edit anchors the starting pose.");
    hint->setStyleSheet("color:#adb6cb");
    hint->setWordWrap(true);
    side->addWidget(hint);
    auto *freeze=btn(side,"Freeze at this frame","freezeMorph");
    freeze->setToolTip("Keep this shape and remove the layer’s morph animation so you can cut paths");
    auto *play=btn(transport,"Play","playMorph");
    play->setCheckable(true);
    auto *prev=btn(transport,"‹  Key");
    auto *slider=new Scrub;
    slider->setObjectName("morphScrub");
    slider->setRange(0,length-1);
    transport->addWidget(slider,1);
    auto *next=btn(transport,"Key  ›");
    auto *at=new QSpinBox;
    at->setObjectName("morphFrame");
    at->setRange(1,length);
    at->setPrefix("Frame  ");
    at->setKeyboardTracking(false);
    transport->addWidget(at);
    auto *status=new QLabel;
    footer->addWidget(status,1);
    auto *cancel=btn(footer,"Cancel");
    auto *apply=btn(footer,"Apply","accent");
    QTimer timer;
    timer.setTimerType(Qt::PreciseTimer);
    auto &state=board->state;
    auto &tracks=state.tracks;
    auto &frame=board->frame;
    board->refresh=[&] {
        const QSignalBlocker a(at), b(slider), c(x), d(y), e(path), h(ease);
        path->setCurrentIndex(board->shape);
        const bool single=board->selected.size()==1;
        x->setEnabled(single); y->setEnabled(single);
        if (single) {
            const auto p=board->point(*board->selected.cbegin());
            x->setValue(p.x());y->setValue(p.y());
        } else { x->clear();y->clear(); }
        position->setText(single ? "POINT POSITION" : QString("%1 SELECTED").arg(board->selected.size()));
        bool has=false;
        for (int id : board->targets()) {
            auto it=tracks.constFind({board->shape,id});
            if (it!=tracks.cend() && it->contains(frame)) {
                board->ease=it->value(frame).ease;
                has=true;break;
            }
        }
        ease->setCurrentIndex(int(board->ease));
        remove->setEnabled(has);
        set->setEnabled(!board->selected.isEmpty());
        slider->frames=morphFrames(tracks);
        slider->setValue(frame);
        slider->update();
        at->setValue(frame+1);
        const auto &frames=slider->frames;
        const bool keyed=frames.contains(frame);
        move->setEnabled(keyed && !frames.contains(destination->value()-1));
        drop->setEnabled(keyed);
        prev->setEnabled(!frames.isEmpty() && frames.first()<frame);
        next->setEnabled(!frames.isEmpty() && frames.last()>frame);
        freeze->setEnabled(!tracks.isEmpty());
        summary->setText(QString("%1 poses   ·   %2 animated points").arg(frames.size()).arg(tracks.size()));
        undo->setEnabled(!board->undo.isEmpty());
        redo->setEnabled(!board->redo.isEmpty());
        const bool valid=validMorph(state.art,tracks);
        apply->setEnabled(valid);
        status->setText(valid ? "Scroll to zoom   ·   Right-drag to pan   ·   Gold marks the selection" :
                         "Too many point keys or a point is outside the coordinate limit. Undo to continue.");
        board->update();
    };
    auto click=[&](QPushButton *b,auto action) {QObject::connect(b,&QPushButton::clicked,&window,action);};
    auto bind=[&](const QKeySequence &key,auto action){
        QObject::connect(new QShortcut(key,&window),&QShortcut::activated,&window,action);
    };
    auto back=[&]{board->history(true);};
    auto forward=[&]{board->history(false);};
    click(undo,back);click(redo,forward);
    bind(QKeySequence::Undo,back);bind(QKeySequence::Redo,forward);
    click(fit,[&]{board->zoom=1;board->pan={};board->update();});
    QObject::connect(scene,&QCheckBox::toggled,&window,[&](bool on){board->showScene=on;board->update();});
    QObject::connect(ghost,&QCheckBox::toggled,&window,[&](bool on){board->ghost=on;board->update();});
    QObject::connect(path,&QComboBox::activated,&window,[&](int i){board->selectShape(i);board->refresh();});
    auto seek=[&](int f){frame=f;board->refresh();};
    QObject::connect(slider,&QSlider::valueChanged,&window,seek);
    QObject::connect(at,&QSpinBox::valueChanged,&window,[&](int f){seek(f-1);});
    QObject::connect(destination,&QSpinBox::valueChanged,&window,[&]{board->refresh();});
    click(prev,[&]{const auto frames=slider->frames;seek(*std::prev(std::lower_bound(frames.cbegin(),frames.cend(),frame)));});
    click(next,[&]{const auto frames=slider->frames;seek(*std::upper_bound(frames.cbegin(),frames.cend(),frame));});
    QObject::connect(play,&QPushButton::toggled,&window,[&](bool on){
        play->setText(on ? "Stop" : "Play");
        board->playing=on;
        panel->setEnabled(!on);
        if (on) timer.start(qRound(1000./s.project.doc.fps)); else timer.stop();
        board->update();
    });
    bind(Qt::Key_Space,[&]{play->click();});
    QObject::connect(&timer,&QTimer::timeout,&window,[&]{seek((frame+1)%s.project.doc.length);});
    for (auto *spin : {x,y}) QObject::connect(spin,&QDoubleSpinBox::valueChanged,&window,[&,spin](double value) {
        if (board->selected.size()!=1) return;
        const auto p=board->point(*board->selected.cbegin());
        board->modify([&]{board->offset(spin==x ? QPointF(value-p.x(),0) : QPointF(0,value-p.y()));});
    });
    click(set,[&]{board->modify([&]{for (int i : board->targets()) board->setPoint(i,board->point(i));});});
    click(all,[&]{board->modify([&]{for (int i=0;i<board->path().elementCount();++i) board->setPoint(i,board->point(i));});});
    QObject::connect(ease,&QComboBox::activated,&window,[&](int i){
        board->ease=Ease(i);
        board->modify([&]{
            for (int element : board->targets()) {
                auto it=tracks.find({board->shape,element});
                if (it!=tracks.end() && it->contains(frame)) (*it)[frame].ease=board->ease;
            }
        });
    });
    auto erase=[&](bool allPaths){
        board->modify([&]{
            const auto ids=board->targets();
            for (auto it=tracks.begin();it!=tracks.end();) {
                if (allPaths || (it.key().first==board->shape && ids.contains(it.key().second)))
                    it->remove(frame);
                if (it->isEmpty()) it=tracks.erase(it); else ++it;
            }
        });
    };
    click(remove,[&]{erase(false);});
    click(drop,[&]{erase(true);});
    click(move,[&]{board->modify([&]{
        const int to=destination->value()-1;
        for (auto &track : tracks) if (track.contains(frame)) track.insert(to,track.take(frame));
        frame=to;
    });});
    click(freeze,[&]{board->modify([&]{
        state.art=morphArt(state.art,tracks,frame);
        tracks.clear();
    });});
    click(cancel,[&]{window.reject();});click(apply,[&]{window.accept();});
    board->refresh();
    window.resize(QSize(1090,655).boundedTo(window.screen()->availableGeometry().size()-QSize(36,64)));
    if (window.exec()!=QDialog::Accepted) return false;
    Layer edited=row;
    edited.vectorArt=state.art;
    edited.morph=tracks;
    if (!putGraphic(s,std::move(edited),true,error)) return false;
    if (layerFrame(s.project.doc,s.target.row,frame)==frame) s.select({s.target.row,frame,0});
    return true;
}
}
