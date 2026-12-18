#include "canvas.h"
#include <QApplication>
#include <QMouseEvent>
#include <iostream>
#include <stdexcept>

using namespace cel;

namespace {
#define CHECK(expr) do { if (!(expr)) throw std::runtime_error("Line " + std::to_string(__LINE__) + " " #expr); } while(false)

struct Fixture {
    Session s{Project{Document::create(false,{820,360}),{},0},{0,0,0},{},{},{},{}};
    Canvas c{s};
    int property=-1;

    Fixture() {
        auto &doc=s.project.doc;
        doc.frameRect={100,80,320,180};
        QImage chart(doc.size,QImage::Format_ARGB32_Premultiplied);
        chart.fill(Qt::green);
        QPainter p(&chart);
        p.fillRect(doc.frameRect,Qt::red);
        p.fillRect(doc.frameRect.translated(320,0),Qt::blue);
        p.end();
        s.pixels().importImage(chart);
        CHECK(doc.valid());
        c.resize(868,404);
        c.shapeAssist=false;
        c.prepare=c.changed=c.monitor=[] {};
        c.propertySelected=[&](int channel) {property=channel;};
    }

    void camera(int frame=0) {
        auto &doc=s.project.doc;
        Layer row{doc.nextId++,"Camera",true,false,{}};
        row.camera=true;
        doc.layers.prepend(row);
        s.select({0,frame});
        c.setMotionMode(true);
    }

    void send(QEvent::Type type,QPointF point) {
        const auto pos=c.sceneTransform().map(point);
        const auto button=type==QEvent::MouseMove ? Qt::NoButton : Qt::LeftButton;
        const auto buttons=type==QEvent::MouseButtonRelease ? Qt::NoButton : Qt::LeftButton;
        QMouseEvent event(type,pos,pos,pos,button,buttons,Qt::NoModifier,Qt::MouseEventNotSynthesized);
        QApplication::sendEvent(&c,&event);
    }

    void drag(QPointF from,QPointF to) {
        send(QEvent::MouseButtonPress,from);
        send(QEvent::MouseMove,(from+to)/2.);
        send(QEvent::MouseButtonRelease,to);
    }

    QColor visible(QPointF point) {
        QImage image(c.size(),QImage::Format_ARGB32_Premultiplied);
        c.render(&image);
        return image.pixelColor(c.sceneTransform().map(point).toPoint());
    }

    double value(int channel) const { return s.row().motion.value(channel,s.target.frame); }
};

void stageAndPreview() {
    Fixture f;
    auto &doc=f.s.project.doc;
    CHECK(f.c.sceneTransform().mapRect(QRectF({},doc.size))==QRectF(24,22,820,360));
    CHECK(f.visible({260,170})==Qt::red);
    const auto outside=f.visible({580,170});
    CHECK(outside.blue()>100 && outside.blue()<255);
    const auto output=doc.image(0);
    f.c.color=Qt::black;
    f.drag({755,200},{790,200});
    CHECK(doc.stageImage(0).pixelColor(775,200)==Qt::black);
    CHECK(doc.image(0)==output);

    f.c.tool=Tool::Select;
    f.c.selectionOptions.shape=SelectionOptions::Shape::Rectangle;
    f.drag({750,180},{800,230});
    const auto selection=f.c.selectionMask();
    CHECK(selection.size()==doc.size && selection.constScanLine(200)[775]);
    f.c.zoomBy(2.,{120,150});
    f.c.rotate(15);
    f.c.flip(true);
    const auto workspace=f.c.sceneTransform();
    const auto zoom=f.c.magnification();
    CHECK(f.c.viewScale()==2.);
    const auto version=f.s.version;
    // J finishes the in-progress drag before switching coordinate systems.
    f.send(QEvent::MouseButtonPress,{200,150});
    CHECK(f.c.selectingPixels());
    f.c.finish();
    f.c.cameraPreview=true;
    f.send(QEvent::MouseButtonRelease,{240,100});
    const auto shot=f.c.sceneTransform();
    CHECK(shot.mapRect(QRectF({},doc.outputSize()))==QRectF(114,22,640,360));
    CHECK(f.c.magnification()==1. && f.visible({160,90})==Qt::red);
    CHECK(f.visible({330,90})==QColor("#121418"));
    f.drag({130,50},{230,100});
    CHECK(!f.c.selectingPixels() && f.c.selectionMask()==selection);
    CHECK(!f.c.clearSelectedPixels() && !f.c.canEditPixels({100,100}));
    f.c.tool=Tool::Pen;
    f.drag({120,80},{190,100});
    f.c.cameraPreview=false;
    f.c.playing=true;
    f.drag({120,80},{190,100});
    CHECK(f.c.sceneTransform()==shot && f.visible({160,90})==Qt::red);
    CHECK(f.s.version==version && doc.image(0)==output);
    f.c.playing=false;
    CHECK(f.c.sceneTransform()==workspace && f.c.magnification()==zoom);
    CHECK(f.c.selectionMask()==selection);
}

void cameraPan() {
    Fixture f;
    f.camera(10);
    f.drag({180,130},{500,130});
    CHECK(f.property==PositionX && f.value(PositionX)==320);
    f.c.focusArtwork();
    CHECK(f.c.sceneTransform().map(QPointF(580,170)).toPoint()==f.c.rect().center());
    f.c.cameraPreview=true;
    CHECK(f.visible({160,90})==Qt::blue);
    f.s.select({0,0});
    CHECK(f.visible({160,90})==Qt::red);
    f.s.select({0,5});
    CHECK(f.visible({80,90})==Qt::red && f.visible({240,90})==Qt::blue);
    f.drag({90,50},{120,60});
    CHECK(f.value(PositionX)==160 && f.s.before.size()==1);
    f.c.cameraPreview=false;
    f.c.playing=true;
    f.s.project.doc.layers[0].visible=false;
    CHECK(f.visible({80,90})==Qt::red && f.visible({240,90})==Qt::blue);
}

void cameraHandles() {
    Fixture f;
    f.camera();
    f.drag({100,80},{180,125});
    CHECK(f.property==ScaleX && f.value(ScaleX)==50 && f.value(ScaleY)==50);
    const auto zoomed=f.s.project.doc.cameraFrame(0);
    f.drag({260,170},{270,180});
    CHECK(f.value(PivotX)==20 && f.value(PivotY)==20);
    CHECK(f.s.project.doc.cameraFrame(0)==zoomed);
    CHECK(f.s.history(true) && f.s.history(true));
    f.drag({260,63},{367,170});
    CHECK(f.property==Rotation && qAbs(f.value(Rotation)-90.)<1.e-6);
    CHECK(f.s.history(true));
    auto &motion=f.s.project.doc.layers[0].motion;
    motion.tracks[PositionX].keys={{0,{0}},{10,{320}}};
    CHECK(motion.setPath(0,true) && motion.setPathHandle(0,false,{80,-50}));
    f.drag({340,120},{360,130});
    CHECK(f.s.row().motion.pathAt(0).outgoing==QPointF(100,-40));
}

void offCameraOnion() {
    Fixture f;
    f.s.project.doc.layers[0].motion.tracks[PositionX].keys={{0,{0}},{1,{20}}};
    f.s.select({0,1});
    f.c.onion=true;
    f.c.next.count=0;
    f.c.previous={Qt::yellow,1,1.};
    const auto ghost=f.visible({600,150});
    CHECK(ghost.red()>140 && ghost.green()>140 && ghost.blue()<30);
}

void distantStroke() {
    Fixture f;
    auto &doc=f.s.project.doc;
    doc.size={15000,360};
    f.s.pixels()=Surface{TileEdge,{},doc.size};
    CHECK(doc.valid());
    f.drag({14000,170},{14500,170});
    CHECK(!f.s.pixels().tiles.isEmpty() && !f.s.trace.points.isEmpty());
    CHECK(qAbs(f.s.trace.points.last().position.x()-14500)<.01);
}
}

int main(int argc,char **argv) {
    QApplication app(argc,argv);
    try {
        stageAndPreview();
        cameraPan();
        cameraHandles();
        offCameraOnion();
        distantStroke();
    } catch (const std::exception &error) {
        std::cerr<<error.what()<<'\n';
        return 1;
    }
    return 0;
}
