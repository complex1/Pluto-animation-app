#include "canvas.h"
#include "shape_assist.h"
#include <QtWidgets>
#include <iostream>
#include <stdexcept>

using namespace cel;
namespace {
#define CHECK(expr) do { if (!(expr)) throw std::runtime_error("Line "+std::to_string(__LINE__)+" " #expr); } while (false)
constexpr QSize page(480,300);
constexpr QPointF endPoint(420,110);
using Caps=QInputDevice::Capability;

struct Fixture {
    Session s{Project{Document::create(false,page,24,"Shapes",8),{},0},{0,0},{},{},{},{}};
    Canvas canvas{s};
    QPointingDevice pen{"Stylus",511,QInputDevice::DeviceType::Stylus,QPointingDevice::PointerType::Pen,
                        Caps::Position|Caps::Pressure|Caps::XTilt|Caps::YTilt,1,1};
    quint64 tick=1000;
    Fixture() {
        canvas.prepare=canvas.changed=canvas.monitor=[] {};
        canvas.resize(page.width()+48,page.height()+44);
        canvas.shapeAssist=true;
        canvas.penSize=8;
        canvas.color=Qt::red;
    }
    void send(QEvent::Type type,QPointF point,double pressure=1) {
        const auto pos=canvas.sceneTransform().map(point);
        const bool up=type==QEvent::TabletRelease || type==QEvent::MouseButtonRelease;
        const auto button=type==QEvent::TabletMove || type==QEvent::MouseMove ? Qt::NoButton : Qt::LeftButton;
        const auto buttons=up ? Qt::NoButton : Qt::LeftButton;
        tick+=6;
        if (type==QEvent::TabletPress || type==QEvent::TabletMove || type==QEvent::TabletRelease) {
            QTabletEvent e(type,&pen,pos,pos,pressure,20,-15,0,0,0,Qt::NoModifier,button,buttons);
            e.setTimestamp(tick);
            QApplication::sendEvent(&canvas,&e);
        } else {
            QMouseEvent e(type,pos,pos,pos,button,buttons,Qt::NoModifier,Qt::MouseEventNotSynthesized);
            e.setTimestamp(tick);
            QApplication::sendEvent(&canvas,&e);
        }
    }
    void key(int code) {
        QKeyEvent e(QEvent::KeyPress,code,Qt::NoModifier);
        QApplication::sendEvent(&canvas,&e);
    }
    void line(bool tablet=false) {
        send(tablet ? QEvent::TabletPress : QEvent::MouseButtonPress,{60,110},.2);
        int i=0;
        for (int y:{112,108,111,107,110,113,109,110}) {
            ++i;
            send(tablet ? QEvent::TabletMove : QEvent::MouseMove,{60.+45*i,double(y)},.2+.1*i);
        }
    }
    void replay() {
        const auto parsed=Stroke::parse(s.trace.toJson());
        CHECK(parsed);
        Surface result{TileEdge,{},page};
        result.replay(*parsed);
        CHECK(!result.tiles.isEmpty() && result.tiles==s.pixels().tiles);
    }
};

void holdAndCancel() {
    Fixture quick,disabled,held;
    for (auto *f:{&quick,&disabled,&held}) f->canvas.shapeHoldMs=40;
    disabled.canvas.shapeAssist=false;
    quick.line();
    quick.send(QEvent::MouseButtonRelease,endPoint);
    disabled.line();
    held.line();
    CHECK(!held.canvas.editingShape());
    // Run the real single-shot timer. An early lift disarms it, and disabling
    // the feature must leave even a prolonged pause completely freehand.
    QEventLoop wait;
    QTimer::singleShot(160,&wait,&QEventLoop::quit);
    wait.exec();
    CHECK(!quick.canvas.editingShape() && !disabled.canvas.editingShape());
    disabled.send(QEvent::MouseButtonRelease,endPoint);
    CHECK(disabled.s.trace.toJson()==quick.s.trace.toJson());
    CHECK(disabled.s.pixels().tiles==quick.s.pixels().tiles);
    CHECK(held.canvas.editingShape() && held.canvas.detectedShape()==AssistKind::Line);
    held.send(QEvent::MouseButtonRelease,endPoint);
    CHECK(held.canvas.editingShape());
    held.key(Qt::Key_Escape);
    CHECK(!held.canvas.editingShape() && !held.canvas.tracing);
    CHECK(held.s.trace.toJson()==quick.s.trace.toJson());
    CHECK(held.s.pixels().tiles==quick.s.pixels().tiles);
    held.replay();
    CHECK(held.s.before.size()==1 && held.canvas.history(true) && !held.s.dirty());
    CHECK(held.s.pixels().tiles.isEmpty());
    CHECK(held.canvas.history(false) && held.s.pixels().tiles==quick.s.pixels().tiles);
}

void adjustOnEmptyFrame() {
    Fixture f;
    f.s.project.doc.layers[0].drawings.clear();
    f.s.select({0,3});
    CHECK(!f.s.drawing() && f.s.project.doc.valid());
    f.line();
    CHECK(f.canvas.recognizeNow() && f.canvas.detectedShape()==AssistKind::Line);
    f.send(QEvent::MouseMove,{320,210});
    f.send(QEvent::MouseButtonRelease,{320,210});
    f.key(Qt::Key_Return);
    CHECK(!f.canvas.editingShape() && f.s.drawing() && f.s.project.doc.valid());
    CHECK(f.s.drawing()->begin==3 && f.s.drawing()->end==4);
    const auto image=f.s.project.doc.image(3);
    CHECK(image.pixelColor(190,160).alpha()>0 && !image.pixelColor(190,110).alpha());
    f.replay();
    CHECK(f.s.before.size()==1 && f.canvas.history(true) && !f.s.drawing() && !f.s.dirty());
    CHECK(f.canvas.history(false) && f.s.project.doc.image(3)==image);
}

void selectedCopies() {
    Fixture f;
    auto view=f.canvas.viewState();
    QPainterPath region;
    region.addRect(130,40,150,220);
    view.selection.apply(page,region,SelectionOptions::Operation::Replace,2);
    f.canvas.restoreView(view);
    f.canvas.symmetry.enabled=true;
    f.canvas.symmetry.mode=SymmetryMode::Horizontal;
    f.line();
    CHECK(f.canvas.recognizeNow());
    f.send(QEvent::MouseButtonRelease,endPoint);
    f.canvas.applyShape();
    const auto image=f.s.project.doc.image(0);
    for (int y:{110,190}) {
        CHECK(image.pixelColor(210,y)==Qt::red);
        CHECK(!image.pixelColor(100,y).alpha() && !image.pixelColor(320,y).alpha());
    }
    CHECK(f.s.before.size()==1 && f.canvas.history(true) && f.s.pixels().tiles.isEmpty());
    CHECK(f.canvas.selectionMask()==view.selection.mask);
    CHECK(f.canvas.history(false) && f.s.project.doc.image(0)==image);
}

void penPressure() {
    Fixture f;
    f.canvas.penSize=32;
    f.canvas.pressureExponent=1.25;
    f.line(true);
    CHECK(f.canvas.recognizeNow());
    f.send(QEvent::TabletRelease,endPoint,0);
    f.canvas.applyShape();
    const auto &trace=f.s.trace;
    CHECK(trace.device=="pen" && trace.pressureExponent==1.25 && !trace.points.isEmpty());
    CHECK(trace.points.first().tiltX==20 && trace.points.first().tiltY==-15);
    const auto image=f.s.project.doc.image(0);
    CHECK(!image.pixelColor(105,118).alpha() && image.pixelColor(365,118).alpha());
    f.replay();
}

void texturedBrush() {
    Fixture f;
    f.canvas.brush=defaultBrush(11); // Ink spray uses seeded scatter.
    f.canvas.penSize=36;
    f.line();
    CHECK(f.canvas.recognizeNow());
    f.send(QEvent::MouseButtonRelease,endPoint);
    f.canvas.applyShape();
    CHECK(f.s.trace.brush==f.canvas.brush && f.s.before.size()==1);
    f.replay();
}

void editHandles() {
    Fixture f;
    f.line();
    CHECK(f.canvas.recognizeNow());
    f.send(QEvent::MouseButtonRelease,endPoint);
    auto drag=[&](QPointF from,QPointF to){
        f.send(QEvent::MouseButtonPress,from);
        f.send(QEvent::MouseMove,to);
        f.send(QEvent::MouseButtonRelease,to);
        CHECK(f.canvas.editingShape());
    };
    f.canvas.zoomBy(1.25,{240,150});
    CHECK(f.canvas.editingShape());
    f.canvas.zoomBy(.8,{240,150});
    drag(endPoint,{340,110});         // move one endpoint
    drag({200,110},{200,140});        // translate the line
    drag({200,110},{230,140});        // turn the top handle 90 degrees
    auto *apply=f.canvas.findChild<QToolButton *>("shapeApply");
    CHECK(apply);
    apply->click();
    CHECK(!f.canvas.editingShape() && f.s.before.size()==1);
    CHECK(QLineF(f.s.trace.points.first().position,QPointF(200,0)).length()<.01);
    CHECK(QLineF(f.s.trace.points.last().position,QPointF(200,280)).length()<.01);
    f.replay();
}
void refitAndResize() {
    Fixture f;
    f.send(QEvent::MouseButtonPress,{80,60});
    for (auto p:QPolygonF{{360,60},{360,220},{80,220},{80,60}}) f.send(QEvent::MouseMove,p);
    CHECK(f.canvas.recognizeNow());
    f.send(QEvent::MouseButtonRelease,{80,60});
    CHECK(f.canvas.detectedShape()==AssistKind::Rectangle);
    f.send(QEvent::MouseButtonPress,{360,220});
    f.send(QEvent::MouseMove,{380,240});
    f.send(QEvent::MouseButtonRelease,{380,240});
    auto *equal=f.canvas.findChild<QToolButton *>("shapeEqual");
    CHECK(equal && equal->text()=="Square");
    equal->click();
    f.canvas.applyShape();
    QPolygonF shape;
    for (auto p:f.s.trace.points) shape.append(p.position);
    auto bounds=shape.boundingRect();
    CHECK(std::abs(bounds.width()-bounds.height())<.01);
    CHECK(QLineF(bounds.center(),{230,150}).length()<1.);
    CHECK(f.canvas.history(true));
    f.line();
    CHECK(f.canvas.recognizeNow());
    f.send(QEvent::MouseButtonRelease,endPoint);
    for (int i=1;i<=6;++i) {
        f.key(Qt::Key_0+i);
        CHECK(f.canvas.detectedShape()==AssistKind(i-1));
    }
    CHECK(equal->text()=="Circle");
    equal->click();
    f.key(Qt::Key_Enter);
    shape.clear();
    for (auto p:f.s.trace.points) shape.append(p.position);
    bounds=shape.boundingRect();
    CHECK(std::abs(bounds.width()-bounds.height())<1.);
    CHECK(f.s.before.size()==1);
    f.replay();
}
void vectorBox() {
    Fixture f;
    auto &doc=f.s.project.doc;
    Layer layer{doc.nextId++,"Vector",true,false,{}};
    layer.vectorArt=VectorArt{};
    doc.layers.prepend(layer);
    f.s.select({0,0});
    f.canvas.flip(true);
    f.send(QEvent::MouseButtonPress,{80,60});
    for (auto point:QPolygonF{{220,61},{361,60},{360,149},{360,230},{221,231},{80,230},{79,145},{80,60}})
        f.send(QEvent::MouseMove,point);
    CHECK(f.canvas.recognizeNow() && f.canvas.detectedShape()==AssistKind::Rectangle);
    f.send(QEvent::MouseButtonRelease,{80,60});
    f.canvas.applyShape();
    CHECK(f.s.row().vectorArt->shapes.size()==1 && f.s.project.doc.valid());
    const auto shape=f.s.row().vectorArt->shapes.first();
    CHECK(shape.stroke==Qt::red && shape.width==8 && shape.path.contains({200,140}));
    CHECK(shape.path.boundingRect().width()>270 && shape.path.boundingRect().height()>160);
    CHECK(f.s.before.size()==1 && f.canvas.history(true) && f.s.row().vectorArt->shapes.isEmpty());
    CHECK(f.canvas.history(false) && f.s.row().vectorArt->shapes.first()==shape);
}
}

int main(int argc,char **argv) {
    QApplication app(argc,argv);
    try {
        holdAndCancel();
        adjustOnEmptyFrame();
        selectedCopies();
        penPressure();
        texturedBrush();
        editHandles();
        refitAndResize();
        vectorBox();
        std::cout<<"Shape Assist hold, freehand restoration, adjustment handles, six manual fits, circle, square, replay, selection, symmetry, pressure and vector history passed\n";
    } catch (const std::exception &e) {
        std::cerr<<e.what()<<'\n';
        return 1;
    }
}
