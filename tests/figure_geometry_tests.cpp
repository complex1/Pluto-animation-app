#include "figure.h"
#include "canvas_limits.h"
#include <QDebug>
#include <QLineF>
#include <cmath>
#include <limits>
#include <numbers>
#include <stdexcept>

using namespace cel;
#define CHECK(expr) do { if (!(expr)) throw std::runtime_error("Line "+std::to_string(__LINE__)+" " #expr); } while (false)

namespace {
using Kind=FigureKind;
bool close(QPointF a,QPointF b,double tolerance=1.e-7) {return QLineF(a,b).length()<tolerance;}

void openFigures() {
    const QPointF a(10,20),b(110,50);
    const auto line=figurePath(Kind::Line,a,b);
    CHECK(line.elementCount()==2 && line.elementAt(0)==a && line.currentPosition()==b);
    CHECK(figurePath(Kind::Arc,a,b)==line);
    CHECK(figurePath(Kind::Arc,a,b,a)==line);
    CHECK(figurePath(Kind::Arc,a,b,b)==line);
    CHECK(figurePath(Kind::Arc,a,b,QPointF(60,35.001))==line);
    CHECK(figurePath(Kind::Arc,a,b,QPointF(210,80))==line);
    CHECK(!closedFigure(Kind::Line) && !closedFigure(Kind::Arc));
    for (int i=0;i<8;++i) {
        const double angle=i*std::numbers::pi/4;
        const auto expected=a+80.*QPointF(std::cos(angle),std::sin(angle));
        const auto raw=a+80.*QPointF(std::cos(angle-.1),std::sin(angle-.1));
        for (const auto kind:{Kind::Line,Kind::Arc})
            CHECK(close(figurePath(kind,a,raw,{},true).currentPosition(),expected));
    }
}

void circularArcs() {
    constexpr double pi=std::numbers::pi;
    const QPointF center(218,704);
    for (double radius:{5.,180.,8200.}) {
        auto point=[&](double angle){return center+radius*QPointF(std::cos(angle),std::sin(angle));};
        for (double sweep:{-1.87*pi,-pi,-1.3,.6,pi,1.75*pi}) {
            const auto a=point(.41),b=point(.41+sweep),bend=point(.41+.35*sweep);
            const auto path=figurePath(Kind::Arc,a,b,bend);
            CHECK(path.elementAt(1).isCurveTo() && close(path.elementAt(0),a));
            CHECK(close(path.currentPosition(),b));
            bool through=false;
            for (int i=3;i<path.elementCount();i+=3)
                if (close(path.elementAt(i),bend)) through=true;
            CHECK(through);
            double angle=.41,turn=0;
            for (int i=1;i<=100;++i) {
                const auto v=path.pointAtPercent(i/100.)-center;
                CHECK(std::abs(std::hypot(v.x(),v.y())-radius)<.04);
                const double next=std::atan2(v.y(),v.x());
                turn+=std::remainder(next-angle,2*pi);
                angle=next;
            }
            CHECK(std::abs(turn-sweep)<1.e-7);
            const auto line=figureSamples(path);
            CHECK(close(line.first(),a) && close(line.last(),b));
            CHECK(line.contains(bend));
        }
    }
    // The third point chooses which side of the chord to draw.
    for (double y:{-100.,100.}) {
        const auto curve=figurePath(Kind::Arc,{-100,0},{100,0},QPointF(0,y));
        CHECK(close(curve.pointAtPercent(.5),{0,y}));
    }
    const auto snapped=figurePath(Kind::Arc,{0,0},{60,8},QPointF(35,15),true);
    CHECK(close(snapped.currentPosition(),{std::hypot(60.,8.),0}));
    CHECK(figureSamples(snapped).contains({35,15}));
}

void closedFigures() {
    for (auto kind:{Kind::Rectangle,Kind::Square,Kind::Ellipse,Kind::Circle,Kind::Triangle,Kind::Polygon}) {
        CHECK(closedFigure(kind) && !figureName(kind).isEmpty());
        const QPointF a(120,90),b(20,15);
        const auto path=figurePath(kind,a,b);
        CHECK(path.contains({70,50}));
        CHECK(close(path.elementAt(0),path.currentPosition()));
        CHECK(close(path.boundingRect().bottomRight(),a));
        const bool equal=kind==Kind::Square || kind==Kind::Circle;
        CHECK(close(path.boundingRect().topLeft(),{20,equal ? -10. : 15.}));
        if (kind==Kind::Rectangle || kind==Kind::Square) CHECK(path.elementCount()==5);
        if (kind==Kind::Ellipse || kind==Kind::Circle) CHECK(path.elementAt(1).isCurveTo());
        if (kind==Kind::Triangle) {
            CHECK(path.elementCount()==4 && close(path.elementAt(0),{70,15}));
            CHECK(close(path.elementAt(1),{120,90}) && close(path.elementAt(2),{20,90}));
        }
        if (kind==Kind::Polygon) CHECK(path.elementCount()==7);
        const auto constrained=figurePath(kind,a,b,{},true);
        const auto bounds=constrained.boundingRect();
        CHECK(close(bounds.bottomRight(),a));
        if (kind==Kind::Polygon || kind==Kind::Triangle) {
            for (int i=1;i<constrained.elementCount();++i)
                CHECK(std::abs(QLineF(constrained.elementAt(i-1),constrained.elementAt(i)).length()
                    -QLineF(constrained.elementAt(0),constrained.elementAt(1)).length())<1.e-6);
        } else CHECK(std::abs(bounds.width()-bounds.height())<1.e-7);
    }
    for (int n:{3,4,5,10,32})
        CHECK(figurePath(Kind::Polygon,{0,0},{120,60},{},false,n).elementCount()==n+1);
    CHECK(figurePath(Kind::Polygon,{0,0},{100,100},{},false,0).elementCount()==4);
    CHECK(figurePath(Kind::Polygon,{0,0},{100,100},{},false,999999).elementCount()==33);
    CHECK(figurePath(Kind::Square,{0,0},{0,30}).boundingRect()==QRectF(0,0,30,30));
    CHECK(figurePath(Kind::Ellipse,{10,20},{30,20}).isEmpty());
    CHECK(figurePath(Kind::Rectangle,{0,0},{0,10}).isEmpty());
}

void samplingAndLimits() {
    const auto path=figurePath(Kind::Rectangle,{1,2},{88,71});
    const auto samples=figureSamples(path,5);
    CHECK(samples.isClosed() && samples.contains({88,2}) && samples.contains({1,71}));
    CHECK(figureSamples(path,1000).size()==5);
    for (int i=1;i<samples.size();++i) {
        const double spacing=QLineF(samples.at(i-1),samples.at(i)).length();
        CHECK(spacing>0 && spacing<=5.00001);
    }
    const auto tiny=figureSamples(path,1.e-90);
    CHECK(tiny.isClosed() && tiny.size()<=100000 && tiny.contains({88,71}));
    const auto bad=std::numeric_limits<double>::quiet_NaN();
    CHECK(figureSamples(path,bad).isEmpty() && figureSamples(path,0).isEmpty());
    CHECK(figureSamples({}).isEmpty());
    CHECK(figurePath(Kind::Line,{1,1},{1,1}).isEmpty());
    CHECK(figurePath(Kind::Arc,{0,0},{1,2},QPointF(bad,1)).isEmpty());
    CHECK(figurePath(Kind::Arc,{0,0},{bad,10}).isEmpty());
    CHECK(figurePath(Kind::Ellipse,{0,1.e8},{2,2}).isEmpty());
    CHECK(figurePath(static_cast<Kind>(77),{0,0},{1,1}).isEmpty());
    // A nearly collinear bend well beyond the endpoints would otherwise
    // create a multi-million-pixel circle.
    const auto huge=figurePath(Kind::Arc,{0,0},{100,0},QPointF(1000,.05));
    CHECK(huge==figurePath(Kind::Line,{0,0},{100,0}));
    const auto wide=figurePath(Kind::Arc,{0,0},{MaxCanvasDimension,0},QPointF(1000,.5));
    CHECK(wide.elementCount()>2 && wide.boundingRect().height()<4.);
}
}

int main() {
    try {
        openFigures();
        circularArcs();
        closedFigures();
        samplingAndLimits();
        qInfo("Figure geometry, circular arcs, constraints, brush samples and bounds passed");
        return 0;
    } catch (const std::exception &error) {
        qCritical("%s",error.what());
        return 1;
    }
}
