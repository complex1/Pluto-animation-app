#include "reference_overlay.h"
#include <QApplication>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QTabletEvent>
#include <QWheelEvent>
#include <iostream>
#include <stdexcept>

using namespace cel;
namespace {
#define CHECK(expr) do { if (!(expr)) throw std::runtime_error("line " + std::to_string(__LINE__) + " " #expr); } while(false)

struct Canvas : QWidget {
    int presses=0,moves=0,releases=0,wheels=0;
    void mousePressEvent(QMouseEvent *) override {++presses;}
    void mouseMoveEvent(QMouseEvent *) override {++moves;}
    void mouseReleaseEvent(QMouseEvent *) override {++releases;}
    void wheelEvent(QWheelEvent *) override {++wheels;}
    void tabletEvent(QTabletEvent *e) override {
        if (e->type()==QEvent::TabletPress) ++presses;
        if (e->type()==QEvent::TabletMove) ++moves;
        if (e->type()==QEvent::TabletRelease) ++releases;
        e->accept();
    }
    void paintEvent(QPaintEvent *) override {QPainter(this).fillRect(rect(),Qt::white);}
};

ReferenceImage photo() {
    ReferenceImage r;
    r.name="Two colors";r.size=.5;
    r.pixels=QImage(100,50,QImage::Format_ARGB32_Premultiplied);
    r.pixels.fill(Qt::blue);
    QPainter(&r.pixels).fillRect(0,0,50,50,Qt::red);
    return r;
}

struct View {
    Canvas canvas;
    ReferenceBoards data{{{"Studio",{photo()}}}};
    int selected=0,commits=0,previews=0,cancels=0,picks=0;
    bool editing=false,sampling=false,hidden=false;
    QColor color;
    ReferenceOverlay layer{&canvas};

    ReferenceImage &image() {return data.boards[0].images[selected];}
    View() {
        canvas.resize(600,400);
        canvas.setStyleSheet("QWidget{background:#1b1d24;}");
        layer.select=[this](int index){selected=index;sync();};
        layer.change=[this](int index,const ReferenceImage &r,bool final) {
            CHECK(selected==index);
            if (final) {
                CHECK(!layer.dragging());
                ++commits;
                image()=r;
            } else {
                CHECK(layer.dragging());
                ++previews;
            }
            // During previews the editor can still supply its committed snapshot.
            sync();
        };
        layer.picked=[this](QColor c){++picks;color=c;sampling=false;sync();};
        layer.canceled=[this]{++cancels;sampling=false;sync();};
        sync();
        canvas.show();
        QApplication::processEvents();
    }
    void sync() {layer.sync(data,selected,editing,sampling,hidden);}
    QColor pixel(int x,int y) {
        QImage frame(canvas.size(),QImage::Format_ARGB32_Premultiplied);
        canvas.render(&frame);
        return frame.pixelColor(x,y);
    }
    void mouse(QEvent::Type type,QPointF p,Qt::KeyboardModifiers mods={}) {
        QMouseEvent e(type,p,p,p,type==QEvent::MouseMove ? Qt::NoButton : Qt::LeftButton,
                      type==QEvent::MouseButtonRelease ? Qt::NoButton : Qt::LeftButton,mods);
        QApplication::sendEvent(&canvas,&e);
    }
    void drag(QPointF a,QPointF b,Qt::KeyboardModifiers mods={}) {
        mouse(QEvent::MouseButtonPress,a,mods);
        mouse(QEvent::MouseMove,(a+b)*.5,mods);
        mouse(QEvent::MouseMove,b,mods);
        mouse(QEvent::MouseButtonRelease,b,mods);
    }
    void pen(QPointF a,QPointF b) {
        using Caps=QInputDevice::Capability;
        QPointingDevice stylus("Test stylus",861,QInputDevice::DeviceType::Stylus,
                              QPointingDevice::PointerType::Pen,Caps::Position|Caps::Pressure,1,1);
        for (auto type:{QEvent::TabletPress,QEvent::TabletMove,QEvent::TabletRelease}) {
            const auto p=type==QEvent::TabletPress?a:b;
            const bool lift=type==QEvent::TabletRelease;
            QTabletEvent e(type,&stylus,p,p,lift?0.:.6,0,0,0,0,0,Qt::NoModifier,
                type==QEvent::TabletMove?Qt::NoButton:Qt::LeftButton,lift?Qt::NoButton:Qt::LeftButton);
            QApplication::sendEvent(&canvas,&e);
        }
    }
    void escape() {
        QKeyEvent e(QEvent::KeyPress,Qt::Key_Escape,Qt::NoModifier);
        QApplication::sendEvent(&canvas,&e);
    }
    void wheel(QPointF p,int ticks,Qt::ScrollPhase phase=Qt::NoScrollPhase) {
        QWheelEvent e(p,p,QPoint(),QPoint(0,ticks*120),Qt::NoButton,Qt::NoModifier,phase,false);
        QApplication::sendEvent(&canvas,&e);
    }
};

void passThrough() {
    {
        View v;
        v.editing=true;v.sync();
        v.drag({272,276},{302,276});
        CHECK(v.commits==1 && v.image().opacity==50 && v.image().center==QPointF(.5,.5));
    }
    View v;
    CHECK(v.layer.testAttribute(Qt::WA_TransparentForMouseEvents) && !v.layer.isWindow());
    CHECK(v.pixel(50,50)==Qt::white);
    CHECK(v.pixel(250,200)==Qt::red && v.pixel(350,200)==Qt::blue);
    v.drag({250,200},{300,150});
    v.wheel({250,200},1);
    CHECK(v.canvas.presses==1 && v.canvas.moves==2 && v.canvas.releases==1 && v.canvas.wheels==1);
    v.drag({300,150},{360,190});
    CHECK(v.commits==1 && v.previews==2 && v.image().center==QPointF(.6,.6));
    CHECK(v.canvas.presses==1 && v.canvas.releases==1);
    v.editing=true;v.sync();
    v.drag({60,60},{360,240});
    v.pen({60,60},{360,240});
    CHECK(v.canvas.presses==3 && v.canvas.moves==5 && v.canvas.releases==3);
    v.pen({360,240},{300,200});
    CHECK(v.image().center==QPointF(.5,.5) && v.commits==2);
    v.pen({224,276},{224,276});
    CHECK(v.image().locked && v.commits==3);
    v.drag({300,200},{400,200});
    v.wheel({300,200},1);
    CHECK(v.commits==3 && v.canvas.presses==4 && v.canvas.wheels==2);
    v.editing=false;v.sync();
    v.drag({300,150},{360,190});
    CHECK(v.canvas.presses==5 && v.canvas.releases==5);
    v.canvas.resize(800,600);
    CHECK(v.layer.geometry()==v.canvas.rect() && v.pixel(490,300)==Qt::blue);
}

void transforms() {
    View v;
    v.editing=true;v.sync();
    v.drag({400,250},{500,300});
    CHECK(v.image().size==1. && v.commits==1);
    v.drag({300,76},{425,205},Qt::ShiftModifier);
    CHECK(v.image().angle==90 && v.commits==2 && v.pixel(300,110)==Qt::red);
    v.drag({300,200},{300,200});
    CHECK(v.commits==2);
    v.image().mirror=true;v.sync();
    CHECK(v.pixel(300,110)==Qt::blue);
    v.wheel({300,110},0,Qt::ScrollBegin);
    v.wheel({300,110},3,Qt::ScrollUpdate);
    v.wheel({300,110},2,Qt::ScrollUpdate);
    CHECK(v.commits==2 && v.layer.dragging());
    v.wheel({300,110},0,Qt::ScrollEnd);
    CHECK(v.commits==3 && v.image().zoom>2. && v.image().focus.x()>.5);
    CHECK(v.pixel(300,110)==Qt::blue);
    v.drag({300,200},{300,20},Qt::AltModifier);
    CHECK(v.image().focus.x()<.5 && v.commits==4);
    v.wheel({300,200},-80);
    CHECK(v.image().zoom==1 && v.image().focus==QPointF(.5,.5));
    v.drag({300,200},{-100,900});
    CHECK(v.image().center==QPointF(0,1));
    // A grip must remain reachable even with the photo's top edge offscreen.
    v.image().center={.5,.05};v.image().angle=0;
    v.editing=false;v.sync();
    v.drag({300,10},{300,190});
    CHECK(v.image().center==QPointF(.5,.5));
}

void sampling() {
    View v;
    auto upper=photo();
    upper.pixels.fill(Qt::green);
    upper.center={.6,.5};
    v.data.boards[0].images.append(upper);
    v.editing=true;v.sync();
    CHECK(v.pixel(275,200)==Qt::green && v.pixel(240,200)==Qt::red);
    v.drag({290,200},{290,200});
    CHECK(v.selected==1 && v.commits==0);
    v.image().locked=true;v.image().opacity=17;
    v.sampling=true;v.sync();
    v.drag({300,200},{300,200});
    CHECK(v.picks==1 && v.color==Qt::green);
    v.image().visible=false;v.selected=0;
    auto &r=v.image();
    r.angle=90;r.gray=true;r.mirror=true;r.visible=true;r.locked=true;r.opacity=10;
    v.sampling=true;v.sync();
    v.pen({300,145},{300,145});
    const int gray=qGray(QColor(Qt::blue).rgb());
    CHECK(v.color==QColor(gray,gray,gray) && v.picks==2);
    v.image().opacity=100;v.sync();
    CHECK(v.pixel(300,145)==v.color);
    v.image().gray=false;v.image().zoom=3;v.image().focus={.2,.5};
    v.sampling=true;v.sync();
    v.drag({300,145},{300,145});
    CHECK(v.color==Qt::red && v.picks==3);
    v.sampling=true;v.sync();
    v.drag({10,10},{300,200});
    CHECK(v.cancels==1 && v.picks==3 && v.canvas.presses==0 && v.canvas.releases==0);
    v.sampling=true;v.sync();v.escape();
    CHECK(v.cancels==2 && !v.sampling && !v.layer.dragging());
    v.data.boards[0].images[1].visible=true;
    v.data.boards[0].images[1].pixels.fill(Qt::transparent);
    v.sampling=true;v.sync();
    v.drag({300,180},{300,180});
    CHECK(v.color==Qt::red && v.picks==4);
}

void interruptions() {
    View v;
    v.editing=true;v.sync();
    for (int i=0;i<4;++i) {
        v.mouse(QEvent::MouseButtonPress,{300,200});
        v.mouse(QEvent::MouseMove,{460,200});
        CHECK(v.layer.dragging() && v.pixel(450,200)==Qt::red);
        if (i==0) v.escape();
        if (i==1) {QEvent e(QEvent::WindowDeactivate);QApplication::sendEvent(&v.canvas,&e);}
        if (i==2) {v.hidden=true;v.sync();CHECK(v.pixel(250,200)==Qt::white);v.hidden=false;v.sync();}
        if (i==3) {v.canvas.hide();v.canvas.show();}
        CHECK(!v.layer.dragging() && v.cancels==i+1 && v.pixel(250,200)==Qt::red);
        v.mouse(QEvent::MouseButtonRelease,{460,200});
        CHECK(v.commits==0);
    }
    v.data.visible=false;v.sync();
    v.drag({300,200},{400,200});
    CHECK(v.pixel(250,200)==Qt::white && v.canvas.presses==1 && v.commits==0);
    v.data.visible=true;v.sync();
    v.mouse(QEvent::MouseButtonPress,{300,200});
    v.mouse(QEvent::MouseMove,{460,200});
    v.data.boards.append({"Another",{photo()}});
    v.data.active=1;v.sync();
    v.mouse(QEvent::MouseButtonRelease,{460,200});
    CHECK(!v.layer.dragging() && v.cancels==5 && v.commits==0);
}
}

int main(int argc,char **argv) {
    QApplication app(argc,argv);
    try {
        passThrough();
        transforms();
        sampling();
        interruptions();
    } catch (const std::exception &e) {
        std::cerr<<e.what()<<'\n';
        return 1;
    }
    std::cout<<"Reference overlay checks passed\n";
}
