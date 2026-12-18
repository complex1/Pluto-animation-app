#include "timeline.h"
#include <QApplication>
#include <QContextMenuEvent>
#include <QMenu>
#include <QMouseEvent>
#include <QScrollArea>
#include <QScrollBar>
#include <iostream>
#include <stdexcept>

using namespace cel;
namespace {
#define CHECK(expr) do { if (!(expr)) throw std::runtime_error("Line " + std::to_string(__LINE__) + " " #expr); } while (false)

Document performance() {
    const QSize page(40,36);
    auto source=Document::create(false,page,12,"Face",10);
    source.markers={{"Open",0,1,false},{"Blink",1,6,false},{"Bounce",6,10,true}};
    auto doc=Document::create(false,page,12);
    doc.symbols.append({"face",source,page,12});
    Layer row{doc.nextId++,"Eyes",true,false,{}};
    row.instance.source="face";
    row.instance.mode=Playback::Once;
    CHECK(placeTime(row.instance,source.markers[0],0,12,12));
    CHECK(placeTime(row.instance,source.markers[1],8,12,12));
    CHECK(placeTime(row.instance,source.markers[2],20,12,12));
    row.motion.tracks[PositionX].keys={{8,{45}},{17,{64}}};
    doc.layers.prepend(row);
    CHECK(doc.valid());
    return doc;
}

struct Harness {
    Session session{Project{performance(),{},0},{},{},{},{},{}};
    Document &doc=session.project.doc;
    Timeline panel{doc};
    QString message;
    int opens=0;
    Harness() {
        panel.resize(156+20*36+12,320);
        panel.select=[&](int row,int frame) {
            session.select({row,frame});
            panel.sync(row,frame);
        };
        panel.commit=[&](Document next,int row,int frame) {
            CHECK(session.commit(std::move(next),{row,frame}));
            panel.sync(row,frame);
        };
        panel.showPoses=[&]{ ++opens; };
        panel.notice=[&](const QString &text){ message=text; };
        panel.select(0,0);
    }
    const QMap<int,TimeKey> &keys() const { return doc.layers.at(0).instance.time; }
    void send(QEvent::Type type,QPoint p) {
        QMouseEvent e(type,p,p,p,type==QEvent::MouseMove ? Qt::NoButton : Qt::LeftButton,
                      type==QEvent::MouseButtonRelease ? Qt::NoButton : Qt::LeftButton,Qt::NoModifier);
        QApplication::sendEvent(&panel,&e);
    }
    void drag(QPoint a,QPoint b) {
        send(QEvent::MouseButtonPress,a);
        send(QEvent::MouseMove,b);
        send(QEvent::MouseButtonRelease,b);
    }
    void click(QPoint p) { drag(p,p); }
    void undo() {
        panel.resetSelection();
        CHECK(session.history(true));
        panel.sync(session.target.row,session.target.frame);
    }
    QColor sample(QPoint at) {
        const auto pic=panel.grab();
        return pic.toImage().pixelColor(at*pic.devicePixelRatio());
    }
};
QPoint cell(int f,int y=43) { return {166+20*f,y}; }

void retime() {
    Harness h;
    const auto original=h.keys();
    const auto originalMotion=h.doc.layers.at(0).motion;
    h.send(QEvent::MouseButtonDblClick,cell(13));
    CHECK(h.opens==1 && h.session.target.frame==13 && h.session.before.isEmpty());
    h.drag(cell(2),cell(6));
    CHECK(h.session.target.frame==6 && h.keys()==original);
    h.send(QEvent::MouseButtonPress,cell(8));
    h.send(QEvent::MouseMove,cell(11));
    CHECK(h.keys()==original && !h.panel.grab().isNull());
    h.panel.cancelDrag();
    h.send(QEvent::MouseButtonRelease,cell(11));
    CHECK(h.session.before.isEmpty() && h.keys()==original);
    h.drag(cell(12),cell(15));
    CHECK(h.session.before.size()==1 && h.session.target.frame==15);
    CHECK(!h.keys().contains(8) && !h.keys().contains(12));
    CHECK(h.keys().value(11)==original.value(8) && h.keys().value(15)==original.value(12));
    CHECK(h.doc.layers[0].motion==originalMotion);
    h.undo();
    CHECK(h.keys()==original);
    h.drag(cell(8),cell(17));
    CHECK(h.keys()==original && h.session.before.isEmpty() && !h.message.isEmpty());
    h.doc.layers[0].locked=true;
    h.drag(cell(8),cell(11));
    CHECK(h.keys()==original && h.session.target.frame==11);
    h.doc.layers[0].locked=false;
    QContextMenuEvent context(QContextMenuEvent::Mouse,cell(23),cell(23));
    QApplication::sendEvent(&h.panel,&context);
    auto *popup=qobject_cast<QMenu *>(QApplication::activePopupWidget());
    CHECK(popup && popup->actions().last()->isEnabled());
    popup->actions().last()->trigger();
    popup->close();
    CHECK(!h.keys().contains(20) && !h.keys().contains(23) && h.keys().contains(12));
    h.undo();
    CHECK(h.keys()==original);
}

void motion() {
    Harness h;
    h.panel.setMotionMode(true);
    constexpr int time=64, position=88;
    const auto original=h.keys();
    h.send(QEvent::MouseButtonDblClick,cell(8,time));
    CHECK(h.opens==1 && h.session.target.frame==8 && h.session.before.isEmpty());
    h.click({54,time});
    CHECK(h.opens==2);
    h.drag(cell(8,time),cell(10,time));
    CHECK(h.keys().contains(10) && h.keys().value(14).endpoint && !h.keys().contains(8));
    h.panel.deleteSelectedKeys();
    CHECK(!h.keys().contains(10) && !h.keys().contains(14));
    CHECK(h.doc.layers.at(0).motion.tracks[PositionX].keys.size()==2);
    h.undo();
    h.undo();
    CHECK(h.keys()==original);
    h.drag(cell(8,position),cell(9,position));
    CHECK(h.doc.layers.at(0).motion.tracks[PositionX].keys.contains(9) && h.keys()==original);
    h.send(QEvent::MouseButtonDblClick,cell(13,position));
    CHECK(h.opens==2 && h.doc.layers.at(0).motion.tracks[PositionX].keys.contains(13));
    h.click(cell(8,time));
    h.panel.setProperty(PositionX);
    h.panel.deleteSelectedKeys();
    CHECK(h.keys()==original); // Returning focus to the same transform channel protects Time keys.
    h.click({118,12}); // The keyed-only filter keeps an authored Time lane.
    h.drag(cell(23,time),cell(26,time));
    CHECK(h.keys().contains(23) && !h.keys().value(23).endpoint && h.keys().value(26).endpoint);
}

void sourcesAndWindows() {
    Harness h;
    h.doc.layers[0].instance.inFrame=10;
    h.doc.layers[0].instance.outFrame=18;
    h.panel.sync(0,10);
    const auto original=h.keys();
    for (bool motion : {false,true}) {
        h.panel.setMotionMode(motion);
        const int y=motion ? 64 : 43;
        // A split through a blink retains the incoming action without
        // exposing the other half's hidden keys to the painter or mouse.
        h.drag(cell(8,y),cell(11,y));
        CHECK(h.session.target.frame==11 && h.keys()==original);
        const auto hidden=h.sample(cell(8,y)), visible=h.sample(cell(14,y));
        CHECK(visible.lightness()>hidden.lightness());
        h.drag(cell(20,y),cell(21,y));
        CHECK(h.session.target.frame==21 && h.keys()==original && h.session.before.isEmpty());
    }
    h.doc=symbolDocument(h.doc.symbols.first());
    h.panel.setMotionMode(false);
    h.panel.select(0,0);
    h.click({42,40});
    h.send(QEvent::MouseButtonDblClick,cell(7,40));
    CHECK(h.opens==2 && h.session.target.frame==7);
    h.drag(cell(8,40),cell(3,40));
    CHECK(h.session.target.frame==3 && h.session.before.isEmpty() && h.doc.markers.size()==3);
    CHECK(h.sample(cell(7,46))!=h.sample(cell(20,46)));
}

void lateActions() {
    auto doc=performance();
    doc.length=MaxFrames;
    doc.audio.append({"Cue",QByteArray(6,0),0,0,3});
    auto &instance=doc.layers[0].instance;
    CHECK(placeTime(instance,doc.symbols.at(0).scene.markers.at(1),MaxFrames-10,12,12));
    QScrollArea area;
    auto *panel=new Timeline(doc);
    area.resize(580,300);
    area.setWidgetResizable(true);
    area.setWidget(panel);
    area.show();
    panel->select=[&](int r,int f) { panel->sync(r,f); };
    panel->commit=[&](Document next,int r,int f){ doc=std::move(next); panel->sync(r,f); };
    QApplication::processEvents();
    panel->sync(0,MaxFrames-10);
    CHECK(area.horizontalScrollBar()->value()>0 && !area.grab().isNull());
    auto event=[&](QEvent::Type type,int frame){
        const QPointF p(156+(frame+.5)*(panel->width()-168)/MaxFrames,79);
        QMouseEvent mouse(type,p,p,p,type==QEvent::MouseMove ? Qt::NoButton : Qt::LeftButton,
                          type==QEvent::MouseButtonRelease ? Qt::NoButton : Qt::LeftButton,Qt::NoModifier);
        QApplication::sendEvent(panel,&mouse);
    };
    event(QEvent::MouseButtonPress,MaxFrames-10);
    event(QEvent::MouseMove,MaxFrames-5);
    event(QEvent::MouseButtonRelease,MaxFrames-5);
    CHECK(doc.layers.at(0).instance.time.value(MaxFrames-1).endpoint);
}

void trackUpdates() {
    auto doc=performance();
    Timeline panel(doc);
    panel.resize(156+20*36+12,250);
    panel.sync(0,0);
    const auto silent=panel.minimumHeight();
    doc.symbols.first().scene.audio.append({"Tone",QByteArray(1000,0),0,0,500});
    panel.sync(0,0);
    CHECK(panel.minimumHeight()==silent+36);
    doc.layers.first().audioMuted=true;
    panel.sync(0,0);
    CHECK(panel.minimumHeight()==silent);
    auto &row=doc.layers.last();
    row.drawings.clear();
    VectorShape shape;
    shape.path.addRect(0,0,24,24);
    row.vectorArt=VectorArt{{shape}};
    row.morph[{0,1}]={{2,{{15,5}}},{14,{{20,15}}}};
    CHECK(doc.valid());
    panel.sync(0,0);
    const auto poses=panel.grab().toImage();
    const auto original=row.morph;
    row.morph.first().remove(14);
    row.morph.first().insert(15,{{20,15}});
    panel.sync(0,0);
    CHECK(panel.grab().toImage()!=poses);
    row.morph=original;
    panel.sync(0,0);
    CHECK(panel.grab().toImage()==poses);
}
} // namespace
int main(int argc,char **argv) {
    QApplication app(argc,argv);
    try {
        retime();
        motion();
        sourcesAndWindows();
        lateActions();
        trackUpdates();
        std::cout<<"Pose timeline, split windows and marker strip passed.\n";
        return 0;
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
