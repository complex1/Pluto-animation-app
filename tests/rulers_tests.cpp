#include "rulers.h"
#include <QGuiApplication>
#include <QImage>
#include <QPainter>
#include <array>
#include <cmath>
#include <iostream>
#include <limits>
#include <stdexcept>

using namespace cel;
namespace {
#define CHECK(expr) do { if (!(expr)) throw std::runtime_error("Line "+std::to_string(__LINE__)+" " #expr); } while (false)
using Kind=RulerKind;
constexpr std::array kinds{Kind::Straight,Kind::Curve,Kind::Ellipse,Kind::Parallel,Kind::Measure};
bool near(QPointF a,QPointF b,double epsilon=1.e-5) {return QLineF(a,b).length()<epsilon;}

void validation() {
    const Ruler box{Kind::Rectangle,{100,80},{180,80},{100,30}};
    CHECK(validRuler(box));
    CHECK(near(rulerPoint(box,{120,31},{120,37}),{120,30}));
    CHECK(near(rulerPoint(box,{174,90},{174,90}),{180,90}));
    CHECK(near(rulerPoint(box,{174,90},{200,180}),{180,130}));
    const double inf=std::numeric_limits<double>::infinity();
    for (auto kind:kinds) {
        for (auto page:{QSize(1,1),QSize(128,16384),QSize(1920,1080),QSize(120,800)})
            for (int i=0;i<16;++i) {
                const auto ruler=makeRuler(kind,page,i);
                CHECK(validRuler(ruler));
                for (auto p:{ruler.a,ruler.b,ruler.c}) CHECK(QRectF({},page).contains(p));
            }
        auto r=makeRuler(kind,{1024,768});
        r.a=r.b;
        CHECK(!validRuler(r));
        CHECK(rulerPoint(r,{15,10},{73,82})==QPointF(73,82));
        r.a.setX(inf);
        CHECK(!validRuler(r));
    }
    CHECK(!validRuler({Kind::Ellipse,{10,30},{20,30},{15,30}}));
    CHECK(!validRuler({Kind(99),{0,0},{15,20},{}}));
}

void attraction() {
    Ruler straight{Kind::Straight,{20,15},{80,60},{}};
    Ruler parallel{Kind::Parallel,{20,15},{80,15},{}};
    auto measure=makeRuler(Kind::Measure,{140,100});
    CHECK(!measure.assist);
    measure.assist=true;
    CHECK(snapRuler({measure},measure.a,10)==-1);
    CHECK(rulerPoint(measure,measure.a,{100,36})==QPointF(100,36));
    CHECK(snapRuler({straight,parallel},{42,31},3)==0);
    CHECK(snapRuler({straight,parallel},{52,75},3)==1);
    CHECK(snapRuler({straight},{52,75},3)==-1);
    CHECK(near(rulerPoint(straight,{42,31},{43,26}),{40,30}));
    CHECK(near(rulerPoint(straight,{42,31},{-40,-30}),{-40,-30}));
    CHECK(near(rulerPoint(parallel,{52,75},{-2,19}),{-2,75}));
    straight.assist=false;
    CHECK(snapRuler({straight,parallel},{42,31},3)==1);
    parallel.visible=false;
    CHECK(snapRuler({straight,parallel},{42,31},3)==-1);
    CHECK(near(rulerPoint(straight,{42,31},{43,26}),{43,26}));
    CHECK(near(rulerPoint(parallel,{52,75},{-2,19}),{-2,19}));
}

void curved() {
    const Ruler curve{Kind::Curve,{10,80},{110,80},{60,-20}};
    const QPointF start(60,33);
    CHECK(snapRuler({curve},start,4)==0);
    CHECK(snapRuler({curve},start,2)==-1);
    CHECK(near(rulerPoint(curve,start,start),{60,30}));
    CHECK(near(rulerPoint(curve,start,{-30,123}),curve.a));
    // Sample along the normals of the exact parabola, through a rotation and
    // a stage offset. The projected point must be on the Bézier itself.
    QTransform m;
    m.translate(13200,700).rotate(71);
    const Ruler rotated{Kind::Curve,m.map(curve.a),m.map(curve.b),m.map(curve.c)};
    for (int i=0;i<=100;++i) {
        const double t=i*.01;
        const QPointF edge(10+100*t,80-200*t*(1-t));
        const QPointF normal(2-4*t,1);
        const auto raw=edge+normal*3;
        CHECK(near(rulerPoint(rotated,m.map(start),m.map(raw)),m.map(edge)));
    }
    // The closest point to the interior of a tight bend is on an arm,
    // even though the first derivative also vanishes near its vertex.
    const auto arm=rulerPoint(curve,start,{61,80});
    CHECK(arm.x()>95 && arm.y()>55);
    const Ruler line{Kind::Curve,{0,10},{80,10},{40,10}};
    CHECK(near(rulerPoint(line,{},QPointF(52,32)),{52,10}));
    CHECK(near(rulerPoint(line,{},QPointF(101,10)),line.b));
}

void ellipses() {
    QTransform m;
    m.translate(400,255).rotate(32);
    for (auto radii:{QPointF(80,20),QPointF(20,80),QPointF(48,48),QPointF(500,3)}) {
        const auto a=radii.x(),b=radii.y();
        Ruler ring{Kind::Ellipse,m.map(QPointF()),m.map(QPointF(a,0)),m.map(QPointF(0,b))};
        for (int i=0;i<100;++i) {
            const auto t=i*.0673;
            const QPointF point(a*std::cos(t),b*std::sin(t));
            const QPointF normal(std::cos(t)/a,std::sin(t)/b);
            const auto raw=m.map(point+normal*35);
            const auto exact=m.map(point);
            CHECK(near(rulerPoint(ring,exact,raw),exact));
            CHECK(near(rulerPoint(ring,exact,exact),exact));
            CHECK(snapRuler({ring},exact,.01)==0);
        }
    }
    Ruler oval{Kind::Ellipse,{100,100},{180,100},{100,120}};
    CHECK(near(rulerPoint(oval,{100,70},{100,100}),{100,80}));
    CHECK(near(rulerPoint(oval,{100,130},{100,100}),{100,120}));
    CHECK(near(rulerPoint(oval,{185,100},{185,100}),{180,100}));
}

void editing() {
    Ruler line{Kind::Straight,{10,20},{60,20},{}};
    Ruler oval{Kind::Ellipse,{100,100},{180,100},{100,120}};
    Ruler curve{Kind::Curve,{10,20},{90,20},{55,81}};
    int handle=-2;
    CHECK(hitRuler({line,curve},{10,20},5,0,handle)==0 && handle==0);
    CHECK(hitRuler({line,curve},{10,20},5,1,handle)==1 && handle==0);
    CHECK(hitRuler({line,oval},{35,22},5,0,handle)==0 && handle==-1);
    CHECK(hitRuler({line,oval},{180,99},5,0,handle)==1 && handle==1);
    CHECK(hitRuler({line,oval},{20,100},5,0,handle)==1 && handle==-1);
    CHECK(hitRuler({curve,oval},{55,81},5,0,handle)==0 && handle==2);
    CHECK(hitRuler({line,oval},{230,170},5,0,handle)==-1);
    oval.visible=false;
    CHECK(hitRuler({oval},{100,102},5,0,handle)==-1);
    oval.visible=true;
    moveRuler(oval,0,{200,250},false);
    CHECK(oval.b==QPointF(280,250) && oval.c==QPointF(200,270));
    moveRuler(oval,1,{200,300},false);
    CHECK(oval.c==QPointF(180,250));
    moveRuler(oval,2,{187,370},false);
    CHECK(oval.c==QPointF(187,250));
    moveRuler(oval,2,{176,230},true);
    CHECK(oval.c==QPointF(150,250));
    const auto before=oval;
    moveRuler(oval,1,oval.a,false);
    CHECK(before==oval);
    moveRuler(line,1,{60,67},true);
    CHECK(std::abs(line.b.x()-10-(line.b.y()-20))<1.e-7);
    CHECK(std::abs(QLineF(line.a,line.b).length()-std::hypot(50,47))<1.e-7);
    moveRuler(curve,2,{33,101},false);
    CHECK(curve.c==QPointF(33,101));
}

void overlay() {
    const QSize stage(400,300);
    QImage image(1000,800,QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    const auto empty=image;
    for (auto kind:kinds) {
        auto ruler=makeRuler(kind,stage);
        image.fill(Qt::transparent);
        QPainter p(&image);
        p.translate(900,100);
        p.scale(-2,2);
        p.setOpacity(.8);
        const auto view=p.transform();
        ruler.visible=false;
        drawRulers(p,{ruler},stage,0,true);
        CHECK(image==empty);
        ruler.visible=true;
        drawRulers(p,{ruler},stage,0,true);
        CHECK(!p.hasClipping() && p.opacity()==.8 && p.transform()==view);
        p.end();
        CHECK(image!=empty);
        CHECK(image.copy(0,0,97,800)==empty.copy(0,0,97,800));
        CHECK(image.copy(0,703,1000,97)==empty.copy(0,703,1000,97));
        CHECK(qAlpha(image.pixel(view.map(ruler.a).toPoint()))>0);
    }
}
}
int main(int argc,char **argv) {
    QGuiApplication app(argc,argv);
    try {
        validation();
        attraction();
        curved();
        ellipses();
        editing();
        overlay();
        std::cout<<"Ruler snapping, curves, ellipses, editing, measurements and overlays passed\n";
    } catch(const std::exception &e) {std::cerr<<e.what()<<'\n';return 1;}
}
