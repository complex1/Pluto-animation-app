#pragma once
#include "morph.h"

namespace cel {
inline constexpr int MaxBones=128;
inline constexpr double MaxIKStretch=4.;

// Geometry and IK goals use the rig's local pixel coordinates. Animation
// adds clockwise degrees and parent-space offsets to this rest pose.
struct Bone {
    int id=0,parent=0; // zero parent is the rig origin
    QString name;
    QPointF head,tail;
    double strength=1,radius=80,minAngle=-180,maxAngle=180;
    bool independent=false; // inherit the pivot but keep the rest direction
    Track rotation{};
    PointTrack translation{};
    bool ignoreIK=false;
    double maxStretch=MaxIKStretch;
    bool operator==(const Bone &) const = default;
};
struct IK {
    int tip=0,count=2;
    QPointF target;
    PointTrack keys{}; // absolute positions in rig space
    bool flip=false;   // invert the bend chosen from the rest pose
    double stretch=1;  // maximum ratio of posed to rest length
    int targetBone=0; // any non-cyclic bone tip in the rig, zero uses target keys
    bool operator==(const IK &) const = default;
};
struct Skeleton {
    QVector<Bone> bones;
    QVector<IK> chains;
    bool operator==(const Skeleton &) const = default;
};
struct PosedBone {
    int id=0;
    QPointF head,tail;
    QTransform matrix; // rest to posed, both in rig coordinates
    bool operator==(const PosedBone &) const = default;
};
using Pose=QVector<PosedBone>;

int boneIndex(const Skeleton &,int id); // -1 if missing
QVector<int> chainIds(const Skeleton &,const IK &); // root to tip, empty on invalid input
Pose solve(const Skeleton &,int frame); // same order as Skeleton::bones
// Empty list means automatic binding. Rigid uses the strongest single
// influence. For smooth curves evaluate skinTransform at the anchor and
// apply that same transform to both of its Bezier handles.
QTransform skinTransform(const Skeleton &,const Pose &,QPointF,const QVector<int> &allowed={});
QPointF skinPoint(const Skeleton &,const Pose &,QPointF,const QVector<int> &allowed={});
QTransform rigidTransform(const Skeleton &,const Pose &,QPointF,const QVector<int> &allowed={});
bool validSkeleton(const Skeleton &);
// Chain order is constraint priority at a fork. A pinned ancestor always
// owns its joint. A dependent tip can drive another acyclic chain.
bool usesSharedIK(const Skeleton &);
QSet<int> availableIKDrivers(const Skeleton &,int chain);
QJsonObject encodeSkeleton(const Skeleton &);
std::optional<Skeleton> decodeSkeleton(const QJsonObject &);
QVector<int> skeletonFrames(const Skeleton &);
}
