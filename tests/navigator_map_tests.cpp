#include "navigator_map.h"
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

struct Fixture {
    NavigatorMap map;
    QPointF center{200,100};
    int moves=0,fits=0;
    double zoom=1.;
    QTransform orientation;
    QSize viewport{200,100};

    Fixture() {
        map.resize(210,140);
        map.center=[this](QPointF p){++moves;center=p;sync();};
        map.zoom=[this](double factor){zoom*=factor;};
        map.fit=[this]{++fits;};
        sync();
        map.show();
        QApplication::processEvents();
    }
    QTransform sync(bool active=true) {
        QTransform t;
        t.translate(viewport.width()*.5,viewport.height()*.5);
        t=orientation*t;
        t.translate(-center.x(),-center.y());
        map.setView({400,200},viewport,t,active);
        return t;
    }
    QImage frame() {
        QImage out(map.size(),QImage::Format_ARGB32_Premultiplied);
        map.render(&out);
        return out;
    }
    void mouse(QEvent::Type type,QPointF p) {
        QMouseEvent e(type,p,p,p,type==QEvent::MouseMove ? Qt::NoButton : Qt::LeftButton,
                      type==QEvent::MouseButtonRelease ? Qt::NoButton : Qt::LeftButton,Qt::NoModifier);
        QApplication::sendEvent(&map,&e);
        CHECK(e.isAccepted());
    }
    void pen(QEvent::Type type,QPointF p) {
        using Caps=QInputDevice::Capability;
        static QPointingDevice stylus("Test stylus",861,QInputDevice::DeviceType::Stylus,
                        QPointingDevice::PointerType::Pen,Caps::Position|Caps::Pressure,1,1);
        const bool lift=type==QEvent::TabletRelease;
        QTabletEvent e(type,&stylus,p,p,lift ? 0. : .6,0,0,0,0,0,Qt::NoModifier,
                       type==QEvent::TabletMove ? Qt::NoButton : Qt::LeftButton,lift ? Qt::NoButton : Qt::LeftButton);
        QApplication::sendEvent(&map,&e);
        CHECK(e.isAccepted());
    }
    void wheel(int angle,int pixels) {
        QWheelEvent e({105,70},{105,70},{0,pixels},{0,angle},Qt::NoButton,Qt::NoModifier,Qt::NoScrollPhase,false);
        QApplication::sendEvent(&map,&e);
        CHECK(e.isAccepted());
    }
};

void geometryAndPaint() {
    Fixture f;
    CHECK(f.map.objectName()=="navigatorMap");
    CHECK(f.map.imageRect()==QRectF(5,20,200,100));
    CHECK(f.map.viewportPolygon().boundingRect()==QRectF(55,45,100,50));
    QImage img(40,20,QImage::Format_ARGB32_Premultiplied);
    img.fill(Qt::white);
    f.map.setImage(img);
    auto frame=f.frame();
    CHECK(frame.pixelColor(100,70)==Qt::white);
    CHECK(frame.pixelColor(20,70).red()<155);
    CHECK(frame.pixelColor(55,70).blue()>frame.pixelColor(55,70).red()+50);

    f.viewport={800,500}; // Entire stage visible, including all the edges
    f.sync();
    frame=f.frame();
    for (auto p:{QPoint(5,70),QPoint(205,70),QPoint(105,20),QPoint(105,120)}) {
        const auto c=frame.pixelColor(p);
        CHECK(c.blue()>c.red()+50);
    }
    img.fill(Qt::transparent);
    QPainter(&img).fillRect(0,0,20,20,Qt::red);
    f.map.setImage(img);
    f.orientation.rotate(31).scale(-1,1);
    f.viewport={200,100};
    const auto transform=f.sync();
    const auto corners=f.map.viewportPolygon();
    CHECK(corners.size()==4);
    for (int i=0;i<4;++i) {
        const auto stagePoint=(corners[i]-f.map.imageRect().topLeft())*2;
        const QPointF expected((i==1 || i==2) ? 200 : 0,i>=2 ? 100 : 0);
        CHECK(QLineF(transform.map(stagePoint),expected).length()<.00001);
    }
    frame=f.frame();
    CHECK(frame.pixelColor(90,70)==Qt::red); // Artwork itself stays upright
    CHECK(frame.pixelColor(115,70)!=frame.pixelColor(121,70)); // Transparent squares
    f.center={1000,1000};
    f.sync();
    CHECK(f.frame().pixelColor(90,70).red()<155);
    f.mouse(QEvent::MouseButtonPress,{105,70});
    CHECK(f.center==QPointF(200,100));
    const int moves=f.moves;
    f.mouse(QEvent::MouseButtonRelease,{105,70});
    CHECK(f.moves==moves);
    f.orientation={};
    f.center={-40,100};
    f.sync();
    f.mouse(QEvent::MouseButtonPress,{15,70});
    f.mouse(QEvent::MouseMove,{25,70});
    CHECK(f.center==QPointF(-20,100));
    f.mouse(QEvent::MouseButtonRelease,{370,70});
    CHECK(f.center==QPointF(400,100));
    f.map.resize(243,135);
    CHECK(f.map.imageRect()==QRectF(5,9.25,233,116.5));
}

void input() {
    Fixture f;
    f.mouse(QEvent::MouseButtonPress,{120,70});
    CHECK(f.moves==0);
    f.mouse(QEvent::MouseMove,{130,75});
    CHECK(f.center==QPointF(220,110));
    f.mouse(QEvent::MouseButtonRelease,{140,80});
    CHECK(f.center==QPointF(240,120));
    CHECK(!f.map.cancel());
    f.wheel(120,0);
    CHECK(qFuzzyCompare(f.zoom,1.15));
    f.wheel(0,-70);
    CHECK(qFuzzyCompare(f.zoom,1.));
    f.mouse(QEvent::MouseButtonDblClick,{105,70});
    CHECK(f.fits==1);
    f.viewport={800,500};
    f.sync();
    f.mouse(QEvent::MouseButtonPress,{40,50});
    f.mouse(QEvent::MouseButtonRelease,{41,50});
    CHECK(f.center==QPointF(70,60)); // A tap can pan even at Fit
    f.viewport={200,100};
    f.orientation.rotate(-36).scale(1,-1);
    f.sync();
    f.pen(QEvent::TabletPress,{50,50});
    f.pen(QEvent::TabletMove,{70,55});
    CHECK(f.center==QPointF(110,70));
    f.mouse(QEvent::MouseButtonRelease,{0,0});
    f.pen(QEvent::TabletRelease,{75,60});
    CHECK(f.center==QPointF(120,80));
}

void interruptions() {
    Fixture f;
    int started=0,cancelled=0;
    f.map.dragStarted=[&] { CHECK(f.center==QPointF(200,100));++started; };
    f.map.dragCancelled=[&] { CHECK(f.center==QPointF(200,100));++cancelled; };
    f.pen(QEvent::TabletPress,{190,100});
    CHECK(f.center==QPointF(370,160));
    QKeyEvent escape(QEvent::KeyPress,Qt::Key_Escape,Qt::NoModifier);
    QApplication::sendEvent(&f.map,&escape);
    f.pen(QEvent::TabletRelease,{180,100});
    CHECK(escape.isAccepted() && f.center==QPointF(200,100));
    CHECK(started==1 && cancelled==1);
    f.mouse(QEvent::MouseButtonPress,{105,70});
    f.mouse(QEvent::MouseMove,{140,80});
    CHECK(f.map.cancel() && f.center==QPointF(200,100));
    f.mouse(QEvent::MouseButtonPress,{105,70});
    f.sync(false);
    const auto moves=f.moves;
    f.mouse(QEvent::MouseButtonRelease,{50,50});
    f.mouse(QEvent::MouseButtonDblClick,{105,70});
    f.pen(QEvent::TabletPress,{180,100});
    f.pen(QEvent::TabletRelease,{150,80});
    f.wheel(120,0);
    CHECK(f.moves==moves && f.fits==0 && f.zoom==1. && !f.map.cancel());
    CHECK(started==3 && cancelled==2);
    f.map.setView({400,200},{200,100},QTransform::fromScale(0,1),true);
    CHECK(f.map.viewportPolygon().isEmpty());
    f.mouse(QEvent::MouseButtonPress,{100,90});
    CHECK(f.moves==moves && !f.map.cancel());
}

void drawingFocus() {
    QWidget window;
    QWidget canvas(&window);
    canvas.setFocusPolicy(Qt::StrongFocus);
    NavigatorMap map(&window);
    map.resize(210,140);
    map.center=[](QPointF){};
    map.setView({400,200},{200,100},QTransform(),true);
    window.show();
    canvas.setFocus();
    QApplication::processEvents();
    CHECK(window.focusWidget()==&canvas);
    const QPointF point(65,50);
    QMouseEvent press(QEvent::MouseButtonPress,point,point,point,Qt::LeftButton,Qt::LeftButton,Qt::NoModifier);
    QMouseEvent release(QEvent::MouseButtonRelease,point,point,point,Qt::LeftButton,Qt::NoButton,Qt::NoModifier);
    QApplication::sendEvent(&map,&press);
    CHECK(window.focusWidget()==&canvas);
    QApplication::sendEvent(&map,&release);
    CHECK(window.focusWidget()==&canvas);
}
} // namespace

int main(int argc,char **argv) {
    QApplication app(argc,argv);
    try {
        geometryAndPaint();
        input();
        interruptions();
        drawingFocus();
    } catch (const std::exception &e) {
        std::cerr<<e.what()<<'\n';
        return 1;
    }
    std::cout<<"Navigator map checks passed\n";
}
