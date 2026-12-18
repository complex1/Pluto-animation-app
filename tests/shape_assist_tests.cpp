#include "shape_assist.h"
#include <QDebug>
#include <QTransform>
#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>
#include <stdexcept>

using namespace cel;
#define CHECK(expr) do { if (!(expr)) throw std::runtime_error("Line "+std::to_string(__LINE__)+" " #expr); } while (false)

namespace {
using Kind=AssistKind;
constexpr double tau=2*std::numbers::pi;
double gap(QPointF a,QPointF b) {return QLineF(a,b).length();}

QPainterPath expect(const QPolygonF &input,Kind kind) {
    const auto result=recognizeShape(input);
    if (!result || result->kind!=kind)
        qWarning()<<"Expected"<<assistName(kind)<<"but got"<<(result ? assistName(result->kind) : "no shape")<<input.size();
    CHECK(result && result->kind==kind);
    CHECK(!result->path.isEmpty() && result->path.length()>0);
    const auto first=result->path.elementAt(0);
    CHECK(gap(first,input.first())<6.);
    if (kind>=Kind::Polygon) CHECK(gap(first,result->path.currentPosition())<1.e-5);
    else CHECK(gap(input.last(),result->path.currentPosition())<1.e-5);
    return result->path;
}
QPolygonF ring(int samples,double rx,double ry,double jitter=0) {
    QPolygonF points;
    for (int i=0;i<=samples;++i) {
        const double t=tau*i/samples+.61;
        points.append(QPointF(rx*std::cos(t)+jitter*std::sin(7*t),ry*std::sin(t)+jitter*std::cos(11*t)));
    }
    return points;
}

void openStrokes() {
    const QPolygonF line{{30,60},{30,60},{38,61},{75,60.5},{130,63},{140,61},{150,61},{150,61}};
    const auto clean=expect(line,Kind::Line);
    CHECK(clean.elementCount()==2 && clean.elementAt(0)==line.first());
    expect({{0,0},{15,15}},Kind::Line);
    QPolygonF arc,wave;
    for (int i=0;i<=100;++i) {
        // Uneven pen speed, jitter and a long pause before lifting.
        const double t=i*i/10000.,wiggle=.9*std::sin(28*t);
        arc.append(QPointF(220*t,240*t*(1-t)+wiggle));
        wave.append(QPointF(220*t,50*std::sin(t*tau)+wiggle));
    }
    for (int i=0;i<500;++i) arc.append({220+.1*std::cos(i),.1*std::sin(i)});
    const auto fitted=expect(arc,Kind::Curve);
    CHECK(fitted.elementCount()==4 && fitted.elementAt(1).isCurveTo());
    CHECK(gap(fitted.pointAtPercent(.5),{110,60})<4.);
    expect(wave,Kind::Curve);
    const auto angle=expect({{0,0},{50,50},{100,0}},Kind::Polyline);
    CHECK(angle.elementCount()==3 && gap(angle.elementAt(1),{50,50})<1.e-6);
    const auto zigzag=expect({{0,80},{19,57},{72,0},{153,82},{230,0}},Kind::Polyline);
    CHECK(zigzag.elementCount()==4);
}
void closedStrokes() {
    const QPolygonF rectangle{{85,0},{190,0},{190,120},{0,120},{0,0},{77,1}};
    const QPolygonF triangle{{0,0},{170,0},{80,130},{2,0}};
    for (bool clockwise:{true,false}) {
        for (double angle:{0.,18.,76.,121.,-133.}) {
            QTransform world;
            world.translate(740,440);world.rotate(angle);
            if (!clockwise) world.scale(-1,1);
            const auto local=world.inverted();
            // The gesture starts partway along a side, not at a corner.
            const auto box=local.map(expect(world.map(rectangle),Kind::Rectangle));
            CHECK(gap(box.boundingRect().topLeft(),{0,0})<1.);
            CHECK(gap(box.boundingRect().bottomRight(),{190,120})<1.);
            CHECK(box.pointAtPercent(.05).x()>box.pointAtPercent(0).x());
            expect(world.map(triangle),Kind::Polygon);
            expect(world.map(ring(6,90,90)),Kind::Polygon);
            const auto ellipse=local.map(expect(world.map(ring(100,140,62,1.6)),Kind::Ellipse));
            CHECK(gap(ellipse.boundingRect().topLeft(),{-140,-62})<5.);
            CHECK(gap(ellipse.boundingRect().bottomRight(),{140,62})<5.);
            CHECK(ellipse.elementAt(1).isCurveTo());
            CHECK(ellipse.pointAtPercent(.05).y()>ellipse.pointAtPercent(0).y());
            expect(world.map(ring(96,100,100,1)),Kind::Ellipse);
        }
    }
    expect(ring(12,100,50),Kind::Ellipse);
    expect({{0,0},{130,0},{130,70},{0,70},{0,-10}},Kind::Rectangle);
    expect({{0,0},{130,0},{130,70},{0,70},{0,14}},Kind::Rectangle);
    expect({{0,5},{5,0},{130,0},{140,10},{140,90},{130,100},{10,100},{0,90},{0,8}},Kind::Rectangle);
    auto almost=ring(80,120,80);
    almost.resize(78);
    expect(almost,Kind::Ellipse);
    expect({{0,0},{160,0},{200,140},{0,140},{0,0}},Kind::Polygon);
    expect({{30,20},{77,21},{181,18},{180,91},{111,92},{31,90},{30,19}},Kind::Rectangle);
}
void manualFits() {
    const QPolygonF line{{50,40},{100,60}};
    for (const auto &points:{line,ring(64,70,50),QPolygonF{{20,30},{140,40},{110,120},{50,100}}}) {
        for (auto kind:{Kind::Line,Kind::Curve,Kind::Polyline,Kind::Polygon,Kind::Rectangle,Kind::Ellipse}) {
            const auto forced=fitShape(points,kind);
            CHECK(forced && forced->kind==kind && forced->path.length()>1.);
            CHECK(!assistName(kind).isEmpty());
            if (kind>=Kind::Polygon) {
                CHECK(gap(forced->path.elementAt(0),forced->path.currentPosition())<1.e-6);
                CHECK(forced->path.boundingRect().isValid());
            }
        }
    }
    CHECK(!fitShape(line,static_cast<Kind>(42)));
}
void invalidAndScribbles() {
    const auto bad=std::numeric_limits<double>::quiet_NaN();
    CHECK(!recognizeShape({}));
    CHECK(!recognizeShape({{5,5}}));
    CHECK(!recognizeShape({{10,10},{11,9},{10,10}}));
    CHECK(!recognizeShape({{0,0},{45,0}},50));
    CHECK(recognizeShape({{0,0},{5,0}},4));
    CHECK(!recognizeShape({{0,0},{45,0}},bad));
    CHECK(!fitShape({{3,3},{3,3}},Kind::Rectangle));
    CHECK(!recognizeShape({{0,0},{80,20},{bad,5}}));
    CHECK(!recognizeShape({{0,0},{100,100},{100,0},{0,100},{0,0}}));
    CHECK(!recognizeShape({{0,0},{70,20},{0,0}}));
    CHECK(!recognizeShape({{0,0},{180,4},{140,2}}));
    QPolygonF scribble;
    for (int i=0;i<80;++i) scribble.append(QPointF(i*3,i%2 ? 90 : 4));
    CHECK(!recognizeShape(scribble));
    const auto loop=ring(120,125,100);
    CHECK(!recognizeShape(loop+loop));
}
}

int main() {
    try {
        openStrokes();
        closedStrokes();
        manualFits();
        invalidAndScribbles();
        qInfo("Shape Assist line, curve, polyline, polygon, rectangle, ellipse, winding, manual fits and rejection checks passed");
        return 0;
    } catch (const std::exception &e) {
        qCritical("%s",e.what());
        return 1;
    }
}
