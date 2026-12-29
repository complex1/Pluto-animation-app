#include "ruler_bar.h"
#include <QtWidgets>
#include <cmath>
#include <iostream>
#include <stdexcept>
using namespace cel;

namespace {
#define CHECK(expr) do {if (!(expr)) throw std::runtime_error("Line "+std::to_string(__LINE__)+" " #expr);} while(false)
void near(QPointF a,QPointF b) {CHECK(QLineF(a,b).length()<.01);}
const QSize page(600,480);
struct Test {
    Session s{Project{Document::create(false,page),{},0},{0,0,0},{},{},{},{}};
    Canvas c{s};
    RulerBar bar{s,c};
    QPointingDevice pen{"Pencil",145,QInputDevice::DeviceType::Stylus,QPointingDevice::PointerType::Pen,
        QInputDevice::Capability::Position|QInputDevice::Capability::Pressure,1,1};
    quint64 tick=1000;
    Test() {
        c.resize(648,524);
        c.prepare=c.monitor=[] {};
        c.changed=[this]{bar.sync();};
        c.penSize=3;
        c.color=QColor("#8047f6");
        bar.resize(970,44);
        bar.sync();
    }
    void click(const char *name) {
        auto *b=bar.findChild<QPushButton *>(name);
        CHECK(b && b->isEnabled());b->click();
    }
    void event(QEvent::Type type,QPointF pos,bool shift=false) {
        const auto screen=c.sceneTransform().map(pos);
        auto edge=type==QEvent::MouseMove?Qt::NoButton:Qt::LeftButton;
        auto buttons=type==QEvent::MouseButtonRelease?Qt::NoButton:Qt::LeftButton;
        QMouseEvent e(type,screen,screen,screen,edge,buttons,shift?Qt::ShiftModifier:Qt::NoModifier,Qt::MouseEventNotSynthesized);
        e.setTimestamp(tick+=10);
        QApplication::sendEvent(&c,&e);
    }
    void tablet(QEvent::Type type,QPointF pos,double pressure) {
        const auto screen=c.sceneTransform().map(pos);
        const auto edge=type==QEvent::TabletMove?Qt::NoButton:Qt::LeftButton;
        const auto buttons=type==QEvent::TabletRelease?Qt::NoButton:Qt::LeftButton;
        QTabletEvent e(type,&pen,screen,screen,pressure,20,-13,0,0,0,Qt::NoModifier,edge,buttons);
        e.setTimestamp(tick+=10);
        QApplication::sendEvent(&c,&e);
    }
    void drag(QPointF from,QPointF to,bool shift=false) {
        event(QEvent::MouseButtonPress,from,shift);
        event(QEvent::MouseMove,(from+to)*.5,shift);
        event(QEvent::MouseButtonRelease,to,shift);
    }
    void key(int code) {
        QKeyEvent event(QEvent::KeyPress,code,Qt::NoModifier);
        QApplication::sendEvent(&c,&event);
    }
    void rulers(Rulers list) {
        DrawingTools setup=s.project.doc;
        setup.rulers=list;
        CHECK(c.commitTools(setup));
    }
};

void editing() {
    Test f;
    auto &doc=f.s.project.doc;
    const auto clean=doc.image(0);
    f.click("addStraight");
    CHECK(doc.rulers.size()==1 && f.c.editingRulers());
    const auto initial=doc.rulers[0];
    const auto middle=(initial.a+initial.b)*.5;
    f.drag(middle,middle+QPointF(30,20));
    auto moved=doc.rulers.first();
    near(moved.a,initial.a+QPointF(30,20));
    near(moved.b,initial.b+QPointF(30,20));
    CHECK(f.s.before.size()==2 && f.c.history(true) && doc.rulers[0]==initial);
    CHECK(f.c.history(false) && doc.rulers.first()==moved);
    f.event(QEvent::MouseButtonPress,moved.a);
    f.event(QEvent::MouseMove,{230,76});
    f.key(Qt::Key_Escape);
    CHECK(f.c.editingRulers() && doc.rulers[0]==moved);
    f.drag(moved.b,moved.a+QPointF(100,94),true);
    const auto delta=doc.rulers.first().b-moved.a;
    CHECK(std::abs(delta.x()-delta.y())<.001);
    f.click("addCurve");
    f.click("addEllipse");
    f.click("addParallel");
    f.click("addMeasure");
    CHECK(f.c.activeRuler()==4 && doc.rulers.size()==5 && !f.bar.findChild<QPushButton *>("rulerSnap")->isEnabled());
    f.drag({31,29},{109,80});
    near(doc.rulers.last().a,{31,29});
    near(doc.rulers.last().b,{109,80});
    f.key(Qt::Key_Backspace);
    CHECK(doc.rulers.size()==4 && f.c.activeRuler()==3);
    f.click("rulerVisible");
    CHECK(!doc.rulers.last().visible);
    f.click("rulerVisible");
    f.click("rulerSnap");
    CHECK(!doc.rulers.last().assist);
    f.click("removeRuler");
    CHECK(f.c.activeRuler()==2);
    f.click("rulerDimensions");
    auto *d=f.c.findChild<QFrame *>("rulerSettings");
    CHECK(d && !d->isWindow() && !QApplication::activeModalWidget());
    const auto beforeForm=doc.rulers[2];
    d->findChild<QDoubleSpinBox *>("rulerX")->setValue(285);
    d->findChild<QDoubleSpinBox *>("rulerY")->setValue(150);
    d->findChild<QDoubleSpinBox *>("rulerAngle")->setValue(90);
    d->findChild<QDoubleSpinBox *>("rulerLength")->setValue(124.5);
    d->findChild<QDoubleSpinBox *>("rulerRadius")->setValue(37);
    CHECK(f.c.rulerPreview && doc.rulers[2]==beforeForm);
    near(f.c.rulerPreview->b,{285,274.5});
    d->findChild<QPushButton *>("accent")->click();
    near(doc.rulers[2].a,{285,150});near(doc.rulers[2].b,{285,274.5});
    CHECK(std::abs(QLineF(doc.rulers[2].a,doc.rulers[2].c).length()-37)<.01);
    const auto before=f.s.version;
    QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);
    f.click("rulerDimensions");
    d=f.c.findChild<QFrame *>("rulerSettings");
    d->findChild<QDoubleSpinBox *>("rulerAngle")->setValue(32);
    d->findChild<QPushButton *>("rulerCancel")->click();
    CHECK(!f.c.rulerPreview);
    near(doc.rulers[2].b,{285,274.5});
    CHECK(f.s.version==before);
    f.key(Qt::Key_Return);
    CHECK(!f.c.editingRulers() && doc.image(0)==clean);
}

void strokes() {
    Test f;
    auto &doc=f.s.project.doc;
    doc.layers[0].motion.tracks[PositionX].base=41;
    f.c.rotate(15);f.c.flip(true);
    f.c.zoomBy(1.3,{315,245});
    f.c.guide.mode=GuideMode::Fisheye;
    f.c.guide.assist=true;
    f.rulers({{RulerKind::Straight,{90,185},{475,185},{}},
              {RulerKind::Straight,{222,60},{222,420},{}}});
    f.tablet(QEvent::TabletPress,{160,189},.2);
    f.tablet(QEvent::TabletMove,{222,129},.8);
    f.tablet(QEvent::TabletRelease,{369,157},.6);
    CHECK(f.s.trace.device=="pen" && f.s.trace.points.size()==3);
    near(f.s.trace.points[0].position,{119,185});
    near(f.s.trace.points[1].position,{181,185});
    near(f.s.trace.points[2].position,{328,185});
    CHECK(std::abs(f.s.trace.points[1].pressure-.8)<.01);
    CHECK(doc.image(0).pixelColor(273,185).alpha()>0);
    f.c.tool=Tool::Eraser;
    f.drag({165,184},{328,150});
    CHECK(doc.image(0).pixelColor(273,185).alpha()==0);
    f.c.tool=Tool::Pen;
    f.rulers({{RulerKind::Parallel,{90,185},{475,185},{}}});
    f.drag({146,112},{287,401});
    near(f.s.trace.points.last().position,{246,112});
    f.c.freehandOnce=true;
    f.drag({146,112},{287,401});
    near(f.s.trace.points.last().position,{246,401});
    CHECK(!f.c.freehandOnce && f.c.guide.assist && f.s.project.doc.rulers[0].assist);
    f.drag({146,112},{287,401});
    near(f.s.trace.points.last().position,{246,112});
    f.c.guide.assist=false;
    f.rulers({{RulerKind::Measure,{100,180},{400,180},{}}});
    f.drag({146,180},{287,401});
    near(f.s.trace.points.last().position,{246,401});
    f.c.cameraPreview=true;
    const auto saved=f.s.version;
    f.drag({146,180},{287,401});
    CHECK(f.s.version==saved);
}

void pauseMirror() {
    Test f;
    f.c.symmetry.enabled=true;
    f.c.symmetry.visible=false;
    const auto settings=f.c.symmetry;
    auto mirrored=[&](int y) {return f.s.project.doc.image(0).pixelColor(480,y).alpha()>0;};
    f.drag({100,60},{140,60});
    CHECK(mirrored(60));
    f.c.symmetryPaused=true;
    f.drag({100,90},{140,90});
    CHECK(!mirrored(90));
    f.c.symmetryPaused=false;
    f.drag({100,120},{140,120});
    CHECK(mirrored(120) && settings==f.c.symmetry);
}

void arcs(bool vector) {
    Test f;
    auto &doc=f.s.project.doc;
    if (vector) {
        auto &row=doc.layers[0];
        row.drawings.clear();
        row.vectorArt=VectorArt{};
    }
    f.rulers({{RulerKind::Ellipse,{300,240},{450,240},{300,390}}});
    f.event(QEvent::MouseButtonPress,{450,240});
    f.event(QEvent::MouseMove,{300,390});
    CHECK(!f.c.recognizeNow());
    f.event(QEvent::MouseButtonRelease,{150,240});
    CHECK(f.s.trace.points.size()>15 && f.s.trace.points.size()<=129);
    for (const auto &p:f.s.trace.points)
        CHECK(std::abs(QLineF({300,240},p.position).length()-150)<.01);
    if (vector) CHECK(f.s.row().vectorArt->shapes.size()==1);
    else CHECK(doc.image(0).pixelColor(406,346).alpha()>0);
    f.rulers({{RulerKind::Curve,{100,320},{500,320},{300,80}}});
    f.drag({100,320},{500,320});
    CHECK(f.s.trace.points.size()>8);
    for (const auto &p:f.s.trace.points) {
        const auto t=(p.position.x()-100)/400;
        CHECK(std::abs(p.position.y()-(320-480*t*(1-t)))<.05);
    }
    f.rulers({});
    f.c.guide.mode=GuideMode::Fisheye;
    f.c.guide.assist=true;
    f.c.guide.radius=.5;
    f.event(QEvent::MouseButtonPress,{300,120});
    f.event(QEvent::MouseMove,{320,120});
    f.event(QEvent::MouseButtonRelease,{495,130});
    CHECK(f.s.trace.points.size()>5);
    for (const auto &p:f.s.trace.points) CHECK(std::abs(QLineF(p.position,{300,420}).length()-300)<.05);
    CHECK(f.s.trace.points.last().position.y()>155);
    f.c.lensLock=0;
    f.drag({22,19},{111,122});
    near(f.s.trace.points.last().position,{111,122});
}
}

int main(int argc,char **argv) {
    QApplication app(argc,argv);
    try {
        editing();strokes();pauseMirror();arcs(false);arcs(true);
        std::cout<<"Ruler toolbar, keyboard, mouse, stylus, history, raster, vector and fisheye checks passed\n";
    } catch(const std::exception &e) {std::cerr<<e.what()<<'\n';return 1;}
}
