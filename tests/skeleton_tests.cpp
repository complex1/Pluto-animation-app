#include "model.h"
#include "skeleton.h"
#include <QCoreApplication>
#include <QJsonDocument>
#include <QRandomGenerator>
#include <cmath>
#include <iostream>
#include <stdexcept>

using namespace cel;
namespace {
#define CHECK(expr) do { if (!(expr)) throw std::runtime_error("Line "+std::to_string(__LINE__)+" " #expr); } while (false)
bool near(QPointF a,QPointF b,double tolerance=1.e-6) {return QLineF(a,b).length()<tolerance;}
double distance(QPointF a,QPointF b) {return QLineF(a,b).length();}

Skeleton arm() {
    // Deliberately keep the wrist before the shoulder in storage.
    Skeleton s;
    s.bones={{9,2,"Hand",{180,0},{192,6}},{5,0,"Shoulder",{0,0},{90,-25}},
             {2,5,"Elbow",{90,-25},{180,0}},{7,5,"Ribbon",{90,-25},{90,50}}};
    return s;
}
void fk() {
    auto s=arm();
    CHECK(validSkeleton(s) && skeletonFrames(s).isEmpty());
    auto pose=solve(s,0);
    for (const auto &p : pose) CHECK(p.matrix.isIdentity());
    CHECK(boneIndex(s,5)==1 && boneIndex(s,33)<0);
    auto &upper=s.bones[1];
    upper.rotation.keys={{0,Key{0}},{10,Key{90}}};
    upper.translation={{0,{{0,0},Ease::Linear}},{20,{{40,30}}}};
    CHECK(skeletonFrames(s)==QVector<int>({0,10,20}));
    pose=solve(s,10);
    CHECK(near(pose[1].head,{20,15}) && near(pose[1].tail,{45,105}));
    CHECK(near(pose[0].head,{20,195}));
    CHECK(near(pose[0].head,pose[2].tail));
    CHECK(near(pose[3].tail,{-30,105}));
    s.bones[0].independent=true;
    pose=solve(s,10);
    CHECK(near(pose[0].tail,{32,201}));
    s.bones[0].translation.insert(0,{{5,8}});
    pose=solve(s,10);
    CHECK(near(pose[0].head,{12,200}));
    upper.minAngle=-45;
    upper.maxAngle=45;
    upper.rotation.keys.insert(20,Key{-120});
    const auto f=solve(s,10),b=solve(s,20);
    CHECK(near(f[2].tail,QPointF{20,15}+QPointF(180,180)/std::sqrt(2.)));
    CHECK(near(b[2].tail,QPointF{40,30}+QPointF(180,-180)/std::sqrt(2.)));
    s.bones[0].parent=5;
    CHECK(validSkeleton(s) && solve(s,0).first().id==9);
    s.bones[0].parent=0;
    CHECK(near(solve(s,10).first().head,{185,8}));
}

void plantedHand() {
    auto s=arm();
    auto &upper=s.bones[1];
    upper.translation={{0,{{0,0}}},{22,{{45,-25}}},{46,{{15,20}}}};
    upper.rotation.keys={{0,Key{10}},{16,Key{-25}}};
    s.chains={{2,2,{154,9}}};
    auto &ik=s.chains.first();
    CHECK(chainIds(s,ik)==QVector<int>({5,2}));
    CHECK(validSkeleton(s));
    const auto start=solve(s,0);
    CHECK(start[1].tail.y()<0);
    ik.flip=true;
    CHECK(solve(s,0)[1].tail.y()>0);
    ik.flip=false;
    QVector<Pose> history;
    for (int frame=0;frame<=46;++frame) {
        const auto pose=solve(s,frame);
        CHECK(near(pose[2].tail,ik.target) && near(pose[0].head,ik.target));
        CHECK(near(pose[1].head,pointAt(upper.translation,frame)));
        CHECK(near(pose[1].tail,pose[2].head) && near(pose[1].tail,pose[3].head));
        CHECK(near(pose[1].matrix.map(s.bones[3].tail),pose[3].tail));
        for (int j=0;j<s.bones.size();++j)
            CHECK(std::abs(distance(s.bones[j].head,s.bones[j].tail)-distance(pose[j].head,pose[j].tail))<1.e-7);
        history.append(pose);
    }
    QRandomGenerator random(350);
    for (int i=0;i<400;++i) {
        const int f=random.bounded(47);
        CHECK(history[f]==solve(s,f));
    }
    ik.keys={{0,{{148,0},Ease::Linear}},{18,{{138,65}}}};
    CHECK(near(solve(s,9)[2].tail,{143,32.5}));
    CHECK(skeletonFrames(s)==QVector<int>({0,16,18,22,46}));
    // A separate goal on the hand follows its parent's solved pivot.
    s.chains.append({9,1,{148,82}});
    auto hand=solve(s,18);
    CHECK(near(hand[0].head,{138,65}));
    const auto goal=QPointF{148,82}-hand[0].head;
    CHECK(near(hand[0].tail-hand[0].head,goal*(distance({},{12,6})/distance({},goal))));
}

void limitsAndReach() {
    Skeleton s;
    s.bones={{1,0,"Thigh",{0,0},{100,0}},{2,1,"Shin",{100,0},{180,0}}};
    s.chains={{2,2,{270,0}}};
    auto &ik=s.chains[0];
    auto &top=s.bones.first();
    auto &lower=s.bones.last();
    CHECK(near(solve(s,0)[1].tail,{180,0}));
    ik.stretch=1.25;
    auto extended=solve(s,0);
    CHECK(near(extended[0].tail,{125,0}) && near(extended[1].tail,{225,0}));
    CHECK(near(extended[1].matrix.map(QPointF{180.,12.}),QPointF{225,12}));
    const auto attached=rigidTransform(s,extended,{180,0},{2});
    CHECK(near(attached.map(QPointF(180,0)),{225,0}) && std::abs(attached.determinant()-1)<1.e-10);
    ik.target={0,0};
    CHECK(std::abs(distance({},solve(s,0)[1].tail)-20.)<1.e-6);
    lower.tail={200,0};
    CHECK(near(solve(s,0)[1].tail,{}));
    ik.target={100,100};
    lower.minAngle=-100;
    lower.maxAngle=0;
    auto pose=solve(s,0);
    CHECK(near(pose[0].tail,{0,100}) && near(pose[1].tail,ik.target));
    top.minAngle=top.maxAngle=0;
    CHECK(near(solve(s,0)[0].tail,{100,0}));
    lower.maxAngle=45;
    pose=solve(s,0);
    CHECK(near(pose[1].tail,{100+std::sqrt(5000.),std::sqrt(5000.)}));
    // Independent orientation holds even when the root rotates.
    lower.minAngle=lower.maxAngle=0;
    lower.independent=true;
    top.maxAngle=180;
    pose=solve(s,0);
    CHECK(near(pose[1].head,{0,100}) && near(pose[1].tail,{100,100}));
    ik.count=1;
    ik.target={400,200};
    CHECK(near(solve(s,0)[1].tail,{225,0}));
    lower.independent=false;
    lower.minAngle=0;lower.maxAngle=200;
    ik.target={0,-1};
    CHECK(near(solve(s,0)[1].tail,ik.target));
}

void longChains() {
    Skeleton s;
    for (int i=0;i<6;++i) s.bones.append({i+1,i,"Link",QPointF(50*i,0),QPointF(50*i+50,0)});
    s.chains={{6,6,{60,0}}};
    auto &ik=s.chains[0];
    const auto first=solve(s,0);
    CHECK(near(first.last().tail,ik.target));
    ik.flip=true;
    CHECK(solve(s,0)[0].tail.y()*first[0].tail.y()<0);
    QRandomGenerator random(37);
    for (int i=0;i<200;++i) {
        const double t=random.generateDouble()*6.28;
        const double radius=i<2 ? 300.*i : random.generateDouble()*300;
        ik.target=QPointF(std::cos(t),std::sin(t))*radius;
        const auto pose=solve(s,i);
        CHECK(near(pose.last().tail,ik.target,1.e-5));
        for (int j=1;j<pose.size();++j) CHECK(near(pose[j-1].tail,pose[j].head));
    }
    ik.target={1000,0};
    ik.stretch=1.6;
    CHECK(near(solve(s,0).last().tail,{480,0},1.e-5));
    // A disconnected child attaches at an interior pivot.
    s.bones[5].head={251,12};
    ik.target={-123,77};
    auto pose=solve(s,0);
    CHECK(near(pose.last().tail,ik.target,1.e-5));
    CHECK(near(pose[4].matrix.map(QPointF{251.,12.}),pose.last().head));
}
void variableChains() {
    Skeleton folded;
    folded.bones={{1,0,"A",{0,0},{30,-20}},{2,1,"B",{30,-20},{70,16}},{3,2,"C",{70,16},{110,0}}};
    folded.chains={{3,3,{110,0}}};
    auto rest=solve(folded,0);
    for (int i=0;i<3;++i) CHECK(near(rest[i].tail,folded.bones[i].tail));
    folded.chains[0].flip=true;
    auto mirrored=solve(folded,0);
    for (int i=0;i<3;++i) CHECK(near(mirrored[i].tail,{rest[i].tail.x(),-rest[i].tail.y()}));
    // Check every link and the goal with arbitrary parents, bone lengths,
    // bends, reach and flip settings. Replays use a fixed seed.
    QRandomGenerator random(743);
    for (int trial=0;trial<1000;++trial) {
        Skeleton s;
        const int n=2+random.bounded(9);
        QPointF origin{40,-30},previous=origin;
        double longest=0,total=0;
        for (int i=0;i<n;++i) {
            const double angle=random.generateDouble()*6.28,span=5+random.generateDouble()*135;
            const auto point=previous+QPointF(std::cos(angle),std::sin(angle))*span;
            s.bones.append({i+1,i,"Link",previous,point});
            previous=point;
            longest=std::max(longest,span);
            total+=span;
        }
        const double minReach=std::max(0.,2*longest-total);
        const double radius=minReach+(total-minReach)*random.generateDouble();
        const double angle=random.generateDouble()*6.28;
        const auto goal=origin+QPointF(std::cos(angle),std::sin(angle))*radius;
        s.chains={{n,n,goal,{},trial%2!=0,1}};
        const auto pose=solve(s,0);
        CHECK(near(pose.last().tail,goal,1.e-5));
        for (int j=0;j<n;++j) {
            if (j) CHECK(near(pose[j].head,pose[j-1].tail));
            const auto &bone=s.bones[j];
            CHECK(std::abs(distance(bone.head,bone.tail)-distance(pose[j].head,pose[j].tail))<1.e-6);
        }
    }
}
void weights() {
    Skeleton s;
    s.bones={{5,0,"Face",{0,0},{50,0}},{6,0,"Arm",{0,40},{50,40}}};
    s.bones[1].translation={{0,{{30,60}}}};
    const auto pose=solve(s,0);
    CHECK(near(skinPoint(s,pose,{20,20}),{35,50}));
    CHECK(near(skinPoint(s,pose,{20,30},{5}),{20,30}));
    CHECK(near(skinPoint(s,pose,{20,30},{6}),{50,90}));
    CHECK(near(skinPoint(s,pose,{20,30},{123}),{20,30}));
    CHECK(skinPoint(s,pose,{20,39}).x()>skinPoint(s,pose,{20,12}).x());
    CHECK(rigidTransform(s,pose,{25,39})==pose[1].matrix);
    s.bones[1].radius=160;
    CHECK(skinPoint(s,pose,{20,20}).x()>35);
    s.bones[1].strength=0;
    CHECK(near(skinPoint(s,pose,{20,40}),{20,40}) && rigidTransform(s,pose,{20,40}).isIdentity());
    CHECK(skinTransform(s,pose,{20,40},{6}).isIdentity());
    CHECK(skinTransform(s,{},{}).isIdentity());
}
void drivenGoal() {
    auto s=arm();
    s.bones.append({12,0,"Goal",{130,45},{140,45}});
    s.chains={{2,2,{}}};
    s.chains[0].targetBone=12;
    s.bones[1].maxStretch=1.2;
    s.bones.last().translation={{0,{{0,0},Ease::Custom,{.1,.8,.3,1.}}},{10,{{15,20}}}};
    CHECK(validSkeleton(s));
    auto pose=solve(s,5);
    CHECK(near(pose.at(2).tail,pose.last().tail,.01) && pose.last().tail.y()>55);
    auto copy=decodeSkeleton(encodeSkeleton(s));
    CHECK(copy && *copy==s);
    s.chains[0].targetBone=9;
    CHECK(!validSkeleton(s));
    s.chains[0].targetBone=12;
    s.bones[1].ignoreIK=true;
    CHECK(validSkeleton(s) && chainIds(s,s.chains[0])==QVector<int>{2});
    s.bones[2].ignoreIK=true;
    CHECK(!validSkeleton(s));
}

void multiChain() {
    Skeleton s;
    s.bones={{1,0,"Root",{0,0},{50,0}},{2,1,"Left",{50,0},{100,0}},
             {3,1,"Right",{50,0},{50,50}},{4,0,"Follower",{70,0},{110,0}},
             {5,0,"Follower 2",{70,0},{110,0}}};
    s.chains={{2,2,{50,50}},{3,2,{50,-50}},{4,1,{}},{5,1,{}}};
    s.chains[2].targetBone=3;
    s.chains[3].targetBone=4;
    CHECK(validSkeleton(s) && usesSharedIK(s));
    // Both branches meet at the same pivot. Reversing priorities protects
    // the new first target even if the other goal is out of reach.
    auto posed=solve(s,0);
    CHECK(near(posed[1].tail,{50,50}) && near(posed[2].tail,{50,-50}));
    CHECK(near(posed[0].tail,posed[1].head) && near(posed[0].tail,posed[2].head));
    CHECK(near(posed[4].tail,posed[3].tail));
    CHECK(availableIKDrivers(s,3).contains(3));
    CHECK(!availableIKDrivers(s,1).contains(5));
    CHECK(!availableIKDrivers(s,0).contains(3));
    CHECK(decodeSkeleton(encodeSkeleton(s))==s);
    s.chains[1].targetBone=5;
    CHECK(!validSkeleton(s) && solve(s,0).isEmpty());
    s.chains[1].targetBone=0;
    s.chains[1].target={0,-100};
    s.chains.move(1,0);
    posed=solve(s,0);
    CHECK(near(posed[2].tail,{0,-100}) && near(posed[0].tail,posed[1].head));
    CHECK(near(posed[0].tail,{0,-50}) && near(posed[4].tail,posed[3].tail));
    // Explicitly pinned ancestors always take precedence over child chains.
    s.chains.append({1,1,{50,0}});
    CHECK(validSkeleton(s));
    CHECK(near(solve(s,0)[0].tail,{50,0}));
    s.chains.last().targetBone=4;
    CHECK(!validSkeleton(s));

    Skeleton chain;
    chain.bones={{10,0,"Tip",{0,0},{50,0}},{11,0,"Goal",{0,0},{50,0}}};
    chain.chains={{10,1,{}},{11,1,{}}};
    chain.chains[0].targetBone=11;
    chain.chains[1].keys={{0,{{0,50},Ease::Linear}},{20,{{50,0}}}};
    CHECK(validSkeleton(chain) && usesSharedIK(chain));
    for (int f:{14,4,18,0,20,14}) {
        const auto pose=solve(chain,f);
        CHECK(near(pose.first().tail,pose.last().tail));
    }
}
void storage() {
    auto s=arm();
    Key k{11,Ease::Custom};
    k.curve={.12,-.2,.8,1.2,true};
    k.loop=1;
    s.bones[0].rotation.base=4;
    s.bones[0].rotation.keys={{0,Key{0}},{9,k},{18,Key{20}}};
    s.bones[1].translation={{0,{{0,0}}},{MaxFrames-1,{{50,-15},Ease::Sine}}};
    s.chains={{2,2,{154,9},{{0,{{100,3}}},{30,{{132,78},Ease::Hold}}},true,1.1}};
    CHECK(validSkeleton(s));
    const auto json=QJsonDocument(encodeSkeleton(s)).toJson(QJsonDocument::Compact);
    const auto copy=decodeSkeleton(QJsonDocument::fromJson(json).object());
    CHECK(copy && *copy==s && solve(*copy,7)==solve(s,7));
    auto invalid=[&](auto modify) {
        auto bad=s;
        modify(bad);
        CHECK(!validSkeleton(bad) && solve(bad,0).isEmpty() && !decodeSkeleton(encodeSkeleton(bad)));
    };
    invalid([](Skeleton &b){b.bones[1].parent=9;});
    invalid([](Skeleton &b){b.bones[0].parent=42;});
    invalid([](Skeleton &b){b.bones[0].id=2;});
    invalid([](Skeleton &b){b.bones[0].radius=0;});
    invalid([](Skeleton &b){b.bones[0].minAngle=360;});
    invalid([](Skeleton &b){b.bones[0].head=b.bones[0].tail;});
    invalid([](Skeleton &b){b.bones[0].strength=-1;});
    invalid([](Skeleton &b){b.bones[0].translation.insert(MaxFrames,{});});
    invalid([](Skeleton &b){b.bones[0].rotation.keys.insert(-1,{});});
    invalid([](Skeleton &b){b.chains.append({2,1,{0,0}});});
    invalid([](Skeleton &b){b.chains.first().count=3;});
    invalid([](Skeleton &b){b.chains.first().stretch=MaxIKStretch+.1;});
    invalid([](Skeleton &b){b.chains.first().keys[0].ease=Ease::Count;});
    invalid([](Skeleton &b){b.chains.first().keys[0].curve.x1=2.;});
    for (const auto &name : {"head","tail","rotation","translation","independent","strength"}) {
        auto malformed=encodeSkeleton(s);
        auto bones=malformed["bones"].toArray();
        auto b=bones[0].toObject();
        b[name]=QJsonValue::Null;bones[0]=b;
        malformed.insert("bones",bones);
        CHECK(!decodeSkeleton(malformed));
    }
}
}
int main(int argc,char **argv) {
    QCoreApplication app(argc,argv);
    try {
        drivenGoal(); multiChain();
        fk();plantedHand();limitsAndReach();longChains();variableChains();weights();storage();
        std::cout<<"Hierarchy, planted IK, limits, long chains, binding, random seeks and storage passed\n";
    } catch (const std::exception &e) {std::cerr<<e.what()<<'\n';return 1;}
}
