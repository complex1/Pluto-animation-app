#include "canvas.h"
#include <QApplication>
#include <QMouseEvent>
#include <QTabletEvent>
#include <cmath>
#include <iostream>
#include <stdexcept>

using namespace cel;

namespace {
#define CHECK(expr) do { if (!(expr)) throw std::runtime_error("Line " + std::to_string(__LINE__) + " " #expr); } while(false)
void near(double a,double b) { CHECK(std::abs(a-b)<1.e-8); }
void near(QPointF a,QPointF b) { CHECK(QLineF(a,b).length()<1.e-8); }

struct Fixture {
    Session s{Project{Document::create(false,{640,360}),{},0},{0,0,0},{},{},{},{}};
    Document &doc=s.project.doc;
    int views=0,previews=0,edits=0;
    Canvas c{s};
    QPointingDevice pen{"Test pen",145,QInputDevice::DeviceType::Stylus,QPointingDevice::PointerType::Pen,
        QInputDevice::Capability::Position|QInputDevice::Capability::Pressure,1,1};

    Fixture() {
        c.resize(688,404);
        c.prepare=c.monitor=[] {};
        c.changed=[this] { ++edits; };
        c.viewChanged=[this] { ++views; };
        c.previewChanged=[this] { ++previews; };
    }
    QPointF center() const { return QRectF(c.rect()).center(); }
    QPointF centeredPoint() const { return c.sceneTransform().inverted().map(center()); }
    void mouse(QEvent::Type type,QPointF pos,Qt::MouseButton button=Qt::LeftButton) {
        const auto edge=type==QEvent::MouseMove ? Qt::NoButton : button;
        const auto buttons=type==QEvent::MouseButtonRelease ? Qt::NoButton : button;
        QMouseEvent e(type,pos,pos,pos,edge,buttons,Qt::NoModifier,Qt::MouseEventNotSynthesized);
        QApplication::sendEvent(&c,&e);
    }
    void stylus(QEvent::Type type,QPointF pos) {
        const auto edge=type==QEvent::TabletMove ? Qt::NoButton : Qt::LeftButton;
        const auto buttons=type==QEvent::TabletRelease ? Qt::NoButton : Qt::LeftButton;
        QTabletEvent e(type,&pen,pos,pos,.8,0,0,0,0,0,Qt::NoModifier,edge,buttons);
        QApplication::sendEvent(&c,&e);
        CHECK(e.isAccepted());
    }
    void clean() const { CHECK(!edits && !s.dirty() && s.before.isEmpty() && s.after.isEmpty()); }
};

void navigation() {
    Fixture f;
    auto &c=f.c;
    CHECK(c.autoFit() && c.acceptsNavigation() && c.navigationSize()==f.doc.size);
    near(c.viewScale(),1.);
    const QPointF mark(175.5,81.25);
    const auto anchor=c.sceneTransform().map(mark);
    c.zoomBy(2.25,anchor);
    CHECK(!c.autoFit() && f.views==1);
    near(c.sceneTransform().map(mark),anchor);
    c.centerOnStage(mark);
    c.rotate(47);
    c.flip(true);
    c.flip(false);
    CHECK(f.views==5 && c.viewState().mirrorX && c.viewState().mirrorY);
    near(f.centeredPoint(),mark);
    near(c.viewScale(),2.25);
    near(c.magnification(),c.viewScale()/c.fitScale());
    c.setViewScale(3.);
    near(f.centeredPoint(),mark);
    near(QLineF(c.sceneTransform().map(mark),c.sceneTransform().map(mark+QPointF(1,0))).length(),3.);
    c.show();
    QApplication::processEvents();
    const auto saved=c.viewState();
    const int count=f.views;
    c.resize(573,527);
    CHECK(f.views>count);
    near(c.viewScale(),3.);
    near(f.centeredPoint(),mark);
    c.fitStage();
    near(c.viewScale(),c.fitScale());
    CHECK(!c.autoFit() && c.viewState().angle==47 && c.viewState().mirrorY);
    near(f.centeredPoint(),{320,180});
    const auto held=c.viewScale();
    c.resize(430,275);
    near(c.viewScale(),held);
    c.setAutoFit(true);
    c.rotate(-23);
    c.resize(640,410);
    const auto bounds=c.sceneTransform().mapRect(QRectF({},f.doc.size));
    CHECK(c.autoFit() && bounds.width()<=c.width()-48+1.e-8 && bounds.height()<=c.height()-44+1.e-8);
    near(c.magnification(),1.);
    near(bounds.center(),f.center());
    c.setAutoFit(false);
    c.resize(680,500);
    near(c.sceneTransform().mapRect(QRectF({},f.doc.size)).width(),bounds.width());
    c.resetView();
    CHECK(c.autoFit() && !c.viewState().angle && !c.viewState().mirrorX && !c.viewState().mirrorY);
    c.restoreView(saved);
    CHECK(!c.autoFit() && c.viewState().angle==47);
    near(f.centeredPoint(),mark);
    near(c.viewScale(),3.);
    c.setViewScale(10000.);
    near(c.magnification(),32.);
    c.setViewScale(.000001);
    near(c.magnification(),.1);
    f.clean();
}

void actualSize() {
    Fixture f;
    f.doc=Document::create(false,{8,8});
    CHECK(f.c.fitScale()>10.);
    f.c.setViewScale(1.);
    near(f.c.viewScale(),1.);
    f.doc=Document::create(false,{512,256});
    f.doc.frameRect={0,0,512,256};
    f.doc.size={16000,256};
    f.s.pixels().size=f.doc.size;
    f.c.resize(320,220);
    f.c.resetView();
    CHECK(f.doc.valid() && f.c.fitScale()*32.<1.);
    f.c.setViewScale(1.);
    near(f.c.viewScale(),1.);
    f.clean();
}

void handAndPen() {
    Fixture f;
    auto &c=f.c;
    c.tool=Tool::Hand;
    f.mouse(QEvent::MouseButtonPress,{145,123});
    CHECK(!c.acceptsNavigation());
    f.mouse(QEvent::MouseMove,{150,133});
    CHECK(!c.autoFit() && f.views>0);
    near(c.viewState().pan,{5,10});
    f.mouse(QEvent::MouseButtonRelease,{156,133});
    CHECK(c.acceptsNavigation());
    near(c.viewState().pan,{11,10});
    c.setAutoFit(true);
    f.stylus(QEvent::TabletPress,{200,180});
    f.stylus(QEvent::TabletMove,{120,200});
    near(c.viewState().pan,{-80,20});
    CHECK(!c.autoFit());
    // A stray mouse event cannot take ownership of a pen drag.
    f.mouse(QEvent::MouseButtonRelease,{250,133});
    CHECK(!c.acceptsNavigation());
    f.stylus(QEvent::TabletRelease,{119,219});
    near(c.viewState().pan,{-81,39});
    CHECK(c.acceptsNavigation());
    c.tool=Tool::Pen;
    c.resetView();
    f.mouse(QEvent::MouseButtonPress,{120,130},Qt::MiddleButton);
    f.mouse(QEvent::MouseButtonRelease,{165,103},Qt::MiddleButton);
    near(c.viewState().pan,{45,-27});
    f.clean();
}

void guardGestures() {
    Fixture f;
    auto &c=f.c;
    const auto locked=[&] {
        CHECK(!c.acceptsNavigation());
        const auto saved=c.sceneTransform();
        c.setViewScale(4.);
        c.rotate(36);
        c.flip(false);
        c.centerOnStage({0,0});
        c.fitStage();
        c.setAutoFit(false);
        CHECK(c.sceneTransform()==saved && c.autoFit());
    };
    c.playing=true;
    locked();
    c.playing=false;
    c.cameraPreview=true;
    locked();
    c.cameraPreview=false;
    c.onions.flipFrame=1;
    locked();
    c.onions.flipFrame=-1;
    f.mouse(QEvent::MouseButtonPress,{120,130});
    locked();
    CHECK(c.tracing);
    f.mouse(QEvent::MouseButtonRelease,{180,170});
    CHECK(c.acceptsNavigation() && f.s.before.size()==1);
    c.replay(true);
    locked();
    c.replay(false);
    CHECK(c.acceptsNavigation());
}

void cleanPreview() {
    Fixture f;
    auto &c=f.c;
    auto &doc=f.doc;
    const QSize pixels(160,90);
    doc.frameRect={160,90,320,180};
    doc.background=Qt::green;
    QImage ink(doc.size,QImage::Format_ARGB32_Premultiplied);
    ink.fill(Qt::transparent);
    QPainter(&ink).fillRect(doc.frameRect,Qt::red);
    f.s.pixels().importImage(ink);
    doc.layers.first().drawings.first().end=1;
    const auto original=doc.image(0);
    CHECK(c.navigatorPreview({}).isNull());
    const auto clean=c.navigatorPreview(pixels);
    CHECK(clean.size()==pixels && clean.pixelColor(80,45)==Qt::red && clean.pixelColor(4,3)==Qt::green);
    c.guide.visible=true;
    c.symmetry.enabled=true;
    c.onion=true;
    c.showBones=true;
    c.context=ink;
    c.context.fill(Qt::black);
    c.rotate(15);
    c.flip(true);
    c.setViewScale(3.);
    c.centerOnStage({20,40});
    auto view=c.viewState();
    QPainterPath path;
    path.addRect(120,100,120,90);
    view.selection.apply(doc.size,path,SelectionOptions::Operation::Replace,0);
    c.restoreView(view);
    CHECK(c.navigatorPreview(pixels)==clean);
    c.onions.flipFrame=1;
    CHECK(c.navigatorPreview(pixels).pixelColor(80,45)==Qt::green);
    c.onions.flipFrame=-1;
    c.cameraPreview=true;
    CHECK(c.navigationSize()==doc.outputSize() && c.navigatorPreview(pixels).pixelColor(4,3)==Qt::red);
    c.cameraPreview=false;
    c.playing=true;
    CHECK(c.navigatorPreview(pixels).pixelColor(4,3)==Qt::red);
    c.playing=false;
    auto draft=doc;
    draft.background=Qt::yellow;
    c.previewInspector(&draft);
    CHECK(f.previews==1 && c.navigatorPreview(pixels).pixelColor(4,3)==Qt::yellow);
    c.previewInspector(nullptr);
    CHECK(f.previews==2 && c.navigatorPreview(pixels)==clean);
    c.fx.active=true;
    c.fx.preview=draft;
    CHECK(c.navigatorPreview(pixels).pixelColor(4,3)==Qt::yellow);
    c.fx={};
    f.s.select({0,1});
    CHECK(c.navigatorPreview(pixels).pixelColor(80,45)==Qt::green);
    CHECK(doc.image(0)==original);
    f.clean();
}
}

int main(int argc,char **argv) {
    QApplication app(argc,argv);
    try {
        navigation();
        actualSize();
        handAndPen();
        guardGestures();
        cleanPreview();
    } catch (const std::exception &error) {
        std::cerr<<error.what()<<'\n';
        return 1;
    }
    return 0;
}
