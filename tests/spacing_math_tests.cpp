#include "spacing_math.h"
#include "model.h"
#include <QDebug>
#include <QLineF>
#include <cmath>
#include <limits>
#include <stdexcept>

using namespace cel;
#define CHECK(expr) do { if (!(expr)) throw std::runtime_error("Line "+std::to_string(__LINE__)+" " #expr); } while (false)

namespace {
constexpr auto bad=std::numeric_limits<double>::quiet_NaN();
bool near(double a,double b) {return std::abs(a-b)<1.e-9;}

void curve() {
    QVector<QPointF> line{{0,0},{0,0},{2,0},{2,0},{2,8},{2,8}};
    const SpacingCurve path(line);
    line[0]={100,100};
    CHECK(path.length()==10);
    CHECK(path.at(-.2)==QPointF(0,0));
    CHECK(path.at(.2)==QPointF(2,0));
    CHECK(path.at(.5)==QPointF(2,3));
    CHECK(path.at(1.1)==QPointF(2,8));
    CHECK(path.at(bad)==QPointF(0,0));
    CHECK(path.nearest({-1,0})==0);
    CHECK(near(path.nearest({1,-5}),.1));
    CHECK(near(path.nearest({6,3}),.5));
    CHECK(path.nearest({1,12})==1);
    CHECK(path.nearest({0,bad})==0);
    CHECK(path.position({7,.65,SpacingKind::Breakdown,{-4,1}})==QPointF(-2,5.5));
    for (int i=0;i<=200;++i) CHECK(near(path.nearest(path.at(i/200.)),i/200.));

    const SpacingCurve empty({});
    CHECK(empty.at(.5).isNull() && !empty.length() && !empty.nearest({10,10}));
    const SpacingCurve point({{2,3},{2,3},{2,3}});
    CHECK(point.at(.7)==QPointF(2,3) && !point.length() && !point.nearest({2,3}));
    CHECK(SpacingCurve({{1,2},{3,bad}}).length()==0);
    const SpacingCurve loop({{0,0},{5,0},{0,0}});
    CHECK(near(loop.nearest({2,0}),.2)); // first occurrence wins a tie
}

void simplify() {
    CHECK(simplifySpacingLine({},0).isEmpty());
    CHECK(simplifySpacingLine({{1,1},{1,1}},.5).size()==1);
    CHECK(simplifySpacingLine({{0,0},{bad,1}},.5).isEmpty());
    const QVector<QPointF> straight{{0,0},{1,0},{2,0},{3,0}};
    CHECK(simplifySpacingLine(straight,0).size()==2);
    const QVector<QPointF> loop{{0,0},{1,0},{1,1},{0,1},{0,0}};
    CHECK(simplifySpacingLine(loop,.25)==loop);
    const QVector<QPointF> turn{{0,0},{100,0},{5,0}};
    CHECK(simplifySpacingLine(turn,1)==turn); // measure against a segment
    QVector<QPointF> wave;
    for (int i=0;i<=5000;++i) wave.append({i*.1,40*std::sin(i*.004)});
    const auto simplified=simplifySpacingLine(wave,.5);
    CHECK(simplified.first()==wave.first() && simplified.last()==wave.last());
    CHECK(simplified.size()<200 && simplified.size()>10);
    const SpacingCurve path(simplified);
    for (auto p:wave) CHECK(QLineF(p,path.at(path.nearest(p))).length()<=.5+1.e-9);
    QVector<QPointF> zigzag;
    for (int i=0;i<100000;++i) zigzag.append({double(i),double(i%2)});
    const auto limited=simplifySpacingLine(zigzag,.01);
    CHECK(limited.size()==MaxSpacingVertices);
    CHECK(limited.first()==zigzag.first() && limited.last()==zigzag.last());
    for (int i=1;i<limited.size();++i) CHECK(limited[i].x()>limited[i-1].x());
}

void timing() {
    using enum SpacingEase;
    SpacingPath shot;
    shot.first=24;
    shot.last=47;
    shot.points=spaceEvenly(shot.first,shot.last,2,Linear);
    CHECK(shot.points.size()==12);
    CHECK(shot.points.first().frame==24 && shot.points.first().distance==0);
    CHECK(shot.points.last().frame==46 && shot.points.last().distance==1);
    CHECK(shot.points.first().kind==SpacingKind::Key && shot.points.last().kind==SpacingKind::Key);
    CHECK(shot.points[5].kind==SpacingKind::Inbetween && near(shot.points[5].distance,5./11));
    CHECK(spacingIndexAt(shot,23)==-1 && spacingIndexAt(shot,48)==-1);
    for (int f=24;f<=47;++f) CHECK(spacingIndexAt(shot,f)==(f-24)/2);
    shot.points.removeFirst();
    CHECK(spacingIndexAt(shot,25)==-1 && spacingIndexAt(shot,26)==0);
    shot.points.clear();
    CHECK(spacingIndexAt(shot,47)==-1);
    const auto single=spaceEvenly(13,13,1,Linear);
    CHECK(single.size()==1 && single[0].kind==SpacingKind::Key && single[0].distance==0);
    CHECK(spaceEvenly(13,22,std::numeric_limits<int>::max(),Smooth)==single);
    CHECK(spaceEvenly(0,4,1,SlowIn)[1].distance==.0625);
    CHECK(spaceEvenly(0,4,1,SlowOut)[1].distance==.4375);
    CHECK(spaceEvenly(0,4,1,Smooth)[1].distance==.15625);
    CHECK(spaceEvenly(0,4,1,Smooth)[3].distance==.84375);
    auto eased=spaceEvenly(0,8,2,Custom,{.7,0.,.9,.5});
    CHECK(eased.size()==5 && eased[2].distance<.25 && eased.last().distance==1.);
    CHECK(spaceEvenly(0,8,2,Custom,{.7,0.,.9,1.1}).isEmpty());
    CHECK(spaceEvenly(0,8,2,Manual).isEmpty());
    SpacingPath grouped{0,10,{{0,0},{1,1}},{{2,0},{2,.3},{2,.5},{8,1}}};
    CHECK(spacingHoldEnd(grouped,0)==7 && spacingHoldEnd(grouped,2)==7 &&
          spacingIndexAt(grouped,7)==2 && spacingHoldEnd(grouped,3)==10);
    CHECK(spaceEvenly(-1,10,1,Linear).isEmpty());
    CHECK(spaceEvenly(7,6,1,Linear).isEmpty());
    CHECK(spaceEvenly(1,6,0,Linear).isEmpty());
    CHECK(spaceEvenly(0,MaxFrames,100,Linear).isEmpty());
    CHECK(spaceEvenly(0,MaxFrames-1,100,Linear).size()==1000);
    CHECK(spaceEvenly(0,MaxSpacingPoints-1,1,Linear).size()==MaxSpacingPoints);
    CHECK(spaceEvenly(0,MaxSpacingPoints,1,Linear).isEmpty());
    CHECK(spaceEvenly(0,2,1,static_cast<SpacingEase>(99)).isEmpty());
}
}

int main() {
    try {
        curve();
        simplify();
        timing();
        qInfo()<<"Spacing geometry and exposure tests passed";
        return 0;
    } catch (const std::exception &error) {
        qWarning()<<error.what();
        return 1;
    }
}
