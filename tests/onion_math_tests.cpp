#include "onion_math.h"
#include <QDebug>
#include <QLineF>
#include <cmath>
#include <limits>
#include <stdexcept>

using namespace cel;
#define CHECK(expr) do { if (!(expr)) throw std::runtime_error("Line "+std::to_string(__LINE__)+" " #expr); } while (false)

namespace {
bool near(double a,double b) {return std::abs(a-b)<1.e-9;}
bool near(QPointF a,QPointF b) {return QLineF(a,b).length()<1.e-9;}

void shiftTrace() {
    CHECK(OnionPose{}.matrix().isIdentity());
    const OnionPose pose{{18,30},{-4,9},90,2.5};
    const auto m=pose.matrix();
    CHECK(near(m.map(pose.pivot),{14,39}));
    CHECK(near(m.map(QPointF(22,30)),{14,49}));
    CHECK(near(m.map(QPointF(18,28)),{19,39}));
    const auto view=QTransform().translate(150,-20).rotate(-31).scale(-.8,.8);
    CHECK(near((m*view).inverted().map(view.map(QPointF(14,49))),{22,30}));
}

void onePin() {
    const OnionPins before{{100,20}},after{{400,200}};
    const auto result=alignOnions(before,after,false,.25,{0,-60});
    CHECK(result && near(result->target,{175,5}));
    CHECK(near(result->before.matrix().map(before.a),result->target));
    CHECK(near(result->after.matrix().map(after.a),result->target));
    for (auto pose:{result->before,result->after}) {
        CHECK(pose.scale==1 && !pose.angle);
        CHECK(near(pose.matrix().map(QPointF(9,6)),QPointF(9,6)+pose.shift));
    }
    const auto pinned=alignOnions(before,after,false,.5,{5,-32},QPointF(72,44));
    CHECK(pinned && near(pinned->target,{72,44}));
    CHECK(near(pinned->before.matrix().map(before.a),pinned->after.matrix().map(after.a)));
}

void twoPins() {
    const OnionPins before{{48,19},{58,19}},after{{80,81},{80,111}};
    const auto r=alignOnions(before,after,true,.25);
    CHECK(r && near(r->target,{56,34.5}));
    CHECK(near(r->before.scale,1.5) && near(r->after.scale,.5));
    CHECK(near(r->before.angle,22.5) && near(r->after.angle,-67.5));
    CHECK(near(r->before.matrix().map(before.b),r->after.matrix().map(after.b)));
    for (double start:{0.,65.,170.,-170.}) {
        for (double finish:{180.,-170.,170.,0.}) {
            const OnionPins a{before.a,before.a+QLineF::fromPolar(21,start).p2()};
            const OnionPins b{after.a,after.a+QLineF::fromPolar(12,finish).p2()};
            for (double t:{0.,.25,.5,.875,1.}) {
                const auto aligned=alignOnions(a,b,true,t,{35,-19});
                CHECK(aligned);
                CHECK(std::abs(aligned->before.angle-aligned->after.angle)<=180.);
                const auto left=aligned->before.matrix(),right=aligned->after.matrix();
                CHECK(near(left.map(a.a),aligned->target) && near(right.map(b.a),aligned->target));
                CHECK(near(left.map(a.b),right.map(b.b)));
                CHECK(near(QLineF(left.map(a.b),aligned->target).length(),21-9*t));
            }
        }
    }
    // The two angles straddle the -180/180 boundary.
    const auto wrap=alignOnions({{0,0},{-4,1}},{{8,0},{4,-1}},true,.5);
    CHECK(wrap && near(wrap->before.matrix().map(QPointF(-4,1)),{4-std::sqrt(17.),0}));
    const auto opposite=alignOnions({{0,0},{4,0}},{{0,0},{-4,0}},true,.5);
    CHECK(opposite && near(std::abs(opposite->before.angle),90.) && opposite->before.scale==1);
}

void spacing() {
    // Unequal segment lengths and one free point followed by a long hold.
    SpacingPath path{2,99999,{{0,20},{30,20},{30,20},{30,90}},
        {{4,0,SpacingKind::Key},{10,.5,SpacingKind::Breakdown,{-2,3}},{14,1},{18,.3}}};
    const auto original=path;
    CHECK(!onionPathPosition(path,1) && !onionPathPosition(path,3));
    CHECK(onionPathPosition(path,9)==QPointF(0,20));
    for (int frame=10;frame<14;++frame) {
        const auto target=onionPathPosition(path,frame);
        CHECK(target && near(*target,{28,43}));
        const auto assist=alignOnions({{0,20},{30,20}},{{30,90},{30,120}},true,.5,{},target);
        CHECK(assist && near(assist->target,*target));
    }
    CHECK(onionPathPosition(path,14)==QPointF(30,90));
    CHECK(onionPathPosition(path,99999)==QPointF(30,20));
    CHECK(!onionPathPosition(path,100000));
    CHECK(path==original);
    path.line={{1,1},{1,1}};
    CHECK(!onionPathPosition(path,4));
    path.points.clear();
    CHECK(!onionPathPosition(path,4));
}

void invalid() {
    constexpr double nan=std::numeric_limits<double>::quiet_NaN();
    constexpr double inf=std::numeric_limits<double>::infinity();
    const OnionPins good{{0,0},{10,10}};
    for (double t:{nan,inf,-.01,1.01}) CHECK(!alignOnions(good,good,true,t));
    CHECK(!alignOnions({{inf,10}},good,false,.5));
    CHECK(!alignOnions(good,good,false,.5,{nan,0}));
    CHECK(!alignOnions(good,good,true,.5,{},QPointF(1,inf)));
    CHECK(!alignOnions({},good,true,.5));
    CHECK(!alignOnions(good,{{1,2},{1,2}},true,.5));
    CHECK(!alignOnions(good,{{1,2},{nan,2}},true,.5));
}
}

int main() {
    try {
        shiftTrace();onePin();twoPins();spacing();invalid();
        qInfo()<<"Onion skin transform, reference pin and spacing path tests passed";
        return 0;
    } catch (const std::exception &error) {
        qWarning()<<error.what();
        return 1;
    }
}
