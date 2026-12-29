#include "canvas.h"
#include <QtWidgets>
#include <iostream>
#include <stdexcept>

using namespace cel;
namespace {
#define CHECK(expr) do { if (!(expr)) throw std::runtime_error("Line "+std::to_string(__LINE__)+" " #expr); } while (false)
constexpr QSize page(480,300);
using Cap=QInputDevice::Capability;

struct Fixture {
    Session s{Project{Document::create(false,page,24,"Figures",8),{},0},{0,0,0},{},{},{},{}};
    Canvas canvas{s};
    QPointingDevice pen{"Stylus",513,QInputDevice::DeviceType::Stylus,QPointingDevice::PointerType::Pen,
                        Cap::Position|Cap::Pressure,1,1};
    quint64 tick=1000;

    explicit Fixture(bool paths=false) {
        if (paths) {
            auto &doc=s.project.doc;
            Layer layer{doc.nextId++,"Paths",true,false,{}};
            layer.vectorArt=VectorArt{};
            doc.layers.prepend(layer);
            s.select({0,0});
        }
        canvas.prepare=canvas.changed=canvas.monitor=[] {};
        canvas.resize(page.width()+48,page.height()+44);
        canvas.tool=Tool::Figure;
        canvas.figureKind=FigureKind::Rectangle;
        canvas.figureStyle=FigureStyle::Outline;
        canvas.color=Qt::red;
        canvas.secondary=Qt::blue;
        canvas.penSize=8;
        CHECK(s.project.doc.valid());
    }
    void send(QEvent::Type type,QPointF scene,Qt::KeyboardModifiers mods=Qt::NoModifier,bool hover=false) {
        const auto pos=canvas.sceneTransform().map(scene);
        const bool up=type==QEvent::MouseButtonRelease || type==QEvent::TabletRelease;
        const auto button=type==QEvent::MouseMove || type==QEvent::TabletMove ? Qt::NoButton : Qt::LeftButton;
        const auto buttons=up || hover ? Qt::NoButton : Qt::LeftButton;
        tick+=8;
        if (type==QEvent::TabletPress || type==QEvent::TabletMove || type==QEvent::TabletRelease) {
            QTabletEvent e(type,&pen,pos,pos,up || hover ? 0. : .75,0,0,0,0,0,mods,button,buttons);
            e.setTimestamp(tick);
            QApplication::sendEvent(&canvas,&e);
        } else {
            QMouseEvent e(type,pos,pos,pos,button,buttons,mods,Qt::MouseEventNotSynthesized);
            e.setTimestamp(tick);
            QApplication::sendEvent(&canvas,&e);
        }
    }
    void drag(QPointF from,QPointF to,Qt::KeyboardModifiers mods=Qt::NoModifier) {
        send(QEvent::MouseButtonPress,from,mods);
        send(QEvent::MouseMove,(from+to)/2,mods);
        send(QEvent::MouseButtonRelease,to,mods);
    }
    void escape() {
        QKeyEvent esc(QEvent::KeyPress,Qt::Key_Escape,Qt::NoModifier);
        QApplication::sendEvent(&canvas,&esc);
    }
    QImage preview() {
        QImage image(canvas.size(),QImage::Format_ARGB32_Premultiplied);
        image.fill(Qt::transparent);
        canvas.render(&image);
        return image;
    }
};

void threePointArc(bool paths,bool tablet) {
    Fixture f(paths);
    f.canvas.figureKind=FigureKind::Arc;
    f.canvas.figureStyle=FigureStyle::Both;
    const auto down=tablet ? QEvent::TabletPress : QEvent::MouseButtonPress;
    const auto move=tablet ? QEvent::TabletMove : QEvent::MouseMove;
    const auto up=tablet ? QEvent::TabletRelease : QEvent::MouseButtonRelease;
    const auto blank=f.preview();
    f.send(down,{100,180});
    f.send(move,{250,165});
    f.send(up,{380,180});
    CHECK(f.canvas.figureActive() && !f.s.dirty() && f.s.before.isEmpty());
    const auto chord=f.preview();
    CHECK(chord!=blank);
    f.send(down,{380,180});
    f.send(move,{369,164});
    f.send(up,{354,157});
    CHECK(f.canvas.bendingArc() && !f.s.dirty() && f.preview()!=chord);
    f.send(down,{354,157});
    f.send(up,{380,180});
    CHECK(f.canvas.bendingArc() && !f.s.dirty());
    f.send(move,{240,80},Qt::NoModifier,true);
    CHECK(f.canvas.figureActive() && !f.s.dirty());
    CHECK(f.preview()!=chord);
    auto *back=f.canvas.findChild<QPushButton *>("arcBack");
    auto *apply=f.canvas.findChild<QPushButton *>("arcApply");
    CHECK(back && apply && !apply->isEnabled());
    f.send(down,{240,120});
    f.send(up,{240,120});
    CHECK(f.canvas.bendingArc() && !f.s.dirty() && back->isEnabled() && apply->isEnabled());
    back->click();
    CHECK(f.canvas.bendingArc() && !apply->isEnabled() && !f.s.dirty());
    f.send(down,{240,80});
    f.send(up,{240,80});
    f.send(move,{300,60},Qt::NoModifier,true);
    CHECK(f.canvas.bendingArc() && apply->isEnabled() && !f.s.dirty());
    apply->click();
    CHECK(!f.canvas.figureActive() && f.s.before.size()==1 && f.s.project.doc.valid());
    const auto image=f.s.project.doc.image(0);
    CHECK(image.pixelColor(240,80)==Qt::red);
    CHECK(!image.pixelColor(240,180).alpha() && !image.pixelColor(240,150).alpha());
    if (paths) {
        const auto &art=*f.s.row().vectorArt;
        CHECK(art.shapes.size()==1 && !art.shapes.first().fill.alpha());
        const auto &path=art.shapes.first().path;
        CHECK(path.elementCount()>=4 && path.elementAt(1).isCurveTo());
        CHECK(QLineF(path.elementAt(0),QPointF(100,180)).length()<.01);
        CHECK(QLineF(path.currentPosition(),QPointF(380,180)).length()<.01);
    }
    CHECK(f.canvas.history(true) && !f.s.dirty() && f.s.before.isEmpty());
    // Neither abandoning the third point nor leaving the tool consumes Redo.
    f.drag({100,180},{380,180});
    auto *cancel=f.canvas.findChild<QPushButton *>("arcCancel");
    CHECK(cancel && cancel->isEnabled());
    cancel->click();
    CHECK(!f.canvas.figureActive() && f.preview()==blank);
    f.drag({100,180},{380,180});
    f.escape();
    CHECK(!f.canvas.figureActive() && f.preview()==blank);
    f.drag({100,180},{380,180});
    f.canvas.finish();
    CHECK(!f.canvas.figureActive() && !f.s.dirty() && f.s.after.size()==1);
    CHECK(f.canvas.history(false) && f.s.project.doc.image(0)==image);
}

void constrainedWithoutShift() {
    Fixture f(true);
    f.canvas.figureKind=FigureKind::Line;
    f.canvas.figureAngleSnap=true;
    f.drag({50,50},{200,145});
    auto path=f.s.row().vectorArt->shapes.last().path;
    CHECK(std::abs(path.currentPosition().x()-path.currentPosition().y())<.01);
    f.canvas.figureKind=FigureKind::Polygon;
    f.canvas.figureRegular=true;
    f.canvas.figureSides=6;
    f.drag({100,60},{230,130});
    path=f.s.row().vectorArt->shapes.last().path;
    CHECK(std::abs(QLineF(path.elementAt(0),path.elementAt(1)).length()-
                   QLineF(path.elementAt(1),path.elementAt(2)).length())<.01);
}

void blankFrame() {
    Fixture f;
    f.s.project.doc.layers[0].drawings.clear();
    f.s.select({0,3});
    f.canvas.figureStyle=FigureStyle::Both;
    f.send(QEvent::MouseButtonPress,{90,60});
    f.send(QEvent::MouseMove,{280,190});
    CHECK(f.canvas.figureActive() && !f.s.drawing() && f.s.before.isEmpty());
    f.escape();
    f.send(QEvent::MouseButtonRelease,{280,190});
    CHECK(!f.canvas.figureActive() && !f.s.drawing() && !f.s.dirty());
    f.drag({280,190},{90,60});
    CHECK(f.s.drawing() && f.s.drawing()->begin==3 && f.s.drawing()->end==4);
    const auto image=f.s.project.doc.image(3);
    CHECK(image.pixelColor(150,60)==Qt::red && image.pixelColor(150,100)==Qt::blue);
    CHECK(!f.s.project.doc.image(2).pixelColor(150,100).alpha());
    CHECK(f.s.before.size()==1 && f.canvas.history(true) && !f.s.drawing());
    CHECK(f.canvas.history(false) && f.s.project.doc.image(3)==image);
}

void texturedDrag() {
    Fixture quick,paused;
    for (auto *f:{&quick,&paused}) {
        f->canvas.figureKind=FigureKind::Ellipse;
        f->canvas.brush=defaultBrush(2);
        f->send(QEvent::MouseButtonPress,{80,60});
        f->send(QEvent::MouseMove,{310,210});
    }
    const auto outline=paused.preview();
    quick.send(QEvent::MouseButtonRelease,{310,210});
    CHECK(quick.s.dirty() && !quick.canvas.figureActive());
    QEventLoop loop;
    paused.canvas.previewChanged=[&]{loop.quit();};
    QTimer::singleShot(1500,&loop,&QEventLoop::quit);
    loop.exec();
    paused.canvas.previewChanged={};
    CHECK(!paused.s.dirty() && paused.preview()!=outline);
    paused.send(QEvent::MouseButtonRelease,{310,210});
    CHECK(quick.s.project.doc.image(0)==paused.s.project.doc.image(0));
    CHECK(quick.s.before.size()==1 && paused.s.before.size()==1);
}

void constrainedPaths() {
    Fixture f(true);
    auto &tracks=f.s.project.doc.layers[0].motion.tracks;
    tracks[PositionX].base=30;
    tracks[PositionY].base=15;
    f.canvas.rotate(90);
    f.canvas.flip(true);
    f.canvas.zoomBy(1.15,{240,150});
    f.canvas.figureStyle=FigureStyle::Fill;
    for (auto kind:{FigureKind::Rectangle,FigureKind::Ellipse,FigureKind::Square,FigureKind::Circle}) {
        f.canvas.figureKind=kind;
        const bool constrain=kind==FigureKind::Rectangle || kind==FigureKind::Ellipse;
        f.drag({155,105},{265,185},constrain ? Qt::ShiftModifier : Qt::NoModifier);
        const auto &shape=f.s.row().vectorArt->shapes.constLast();
        CHECK(shape.fill==Qt::red && !shape.stroke.alpha());
        const auto box=shape.path.boundingRect();
        CHECK(QLineF(box.topLeft(),QPointF(125,90)).length()<.01);
        CHECK(box.width()>0 && qAbs(box.width()-box.height())<.01);
    }
    f.canvas.figureKind=FigureKind::Triangle;
    f.drag({145,110},{275,210});
    CHECK(f.s.row().vectorArt->shapes.constLast().path.elementCount()==4);
    f.canvas.figureKind=FigureKind::Polygon;
    f.canvas.figureSides=7;
    f.drag({150,100},{290,240});
    CHECK(f.s.row().vectorArt->shapes.constLast().path.elementCount()==8);
    CHECK(f.s.before.size()==6 && f.s.project.doc.valid());
}

void barriersAndCopies(bool paths) {
    Fixture f(paths);
    f.canvas.figureKind=FigureKind::Line;
    f.s.project.doc.layers[0].locked=true;
    f.drag({40,80},{350,80});
    CHECK(!f.canvas.figureActive() && !f.s.dirty() && f.s.before.isEmpty());
    f.s.project.doc.layers[0].locked=false;
    if (!paths) {
        auto view=f.canvas.viewState();
        QPainterPath region;
        region.addRect(130,40,150,220);
        view.selection.apply(page,region,SelectionOptions::Operation::Replace,2);
        f.canvas.restoreView(view);
        f.drag({40,80},{80,80});
        CHECK(!f.s.dirty() && f.s.before.isEmpty());
    }
    f.canvas.symmetry.enabled=true;
    f.canvas.symmetry.mode=SymmetryMode::Horizontal;
    f.drag({40,80},{350,80});
    const auto image=f.s.project.doc.image(0);
    for (int y:{80,220}) {
        CHECK(image.pixelColor(200,y)==Qt::red);
        CHECK(bool(image.pixelColor(70,y).alpha())==paths);
    }
    CHECK(f.s.before.size()==1 && f.canvas.history(true) && !f.s.dirty());
    CHECK(f.canvas.history(false) && f.s.project.doc.image(0)==image);
}
}

int main(int argc,char **argv) {
    QApplication app(argc,argv);
    try {
        for (bool paths:{false,true}) {
            threePointArc(paths,false);
            threePointArc(paths,true);
            barriersAndCopies(paths);
        }
        blankFrame();
        constrainedPaths();
        constrainedWithoutShift();
        texturedDrag();
        std::cout<<"Figure input, three-point previews, tablet, cancellation, locks, symmetry and history passed\n";
    } catch (const std::exception &error) {
        std::cerr<<error.what()<<'\n';
        return 1;
    }
}
