#include "skeleton.h"
#include "model.h"
#include <algorithm>
#include <cmath>
#include <numbers>
#include <limits>

namespace cel {
namespace {
constexpr double eps=1.e-8, deg=180./std::numbers::pi;
double length(QPointF v) {return std::hypot(v.x(),v.y());}
double angle(QPointF v) {return std::atan2(v.y(),v.x())*deg;}
QPointF dir(double degrees) {return {std::cos(degrees/deg),std::sin(degrees/deg)};}
double angleDiff(double a,double b) {return std::remainder(a-b,360.);}
bool validPoint(QPointF p) {return std::abs(p.x())<=HandleLimit && std::abs(p.y())<=HandleLimit;}
bool validPoints(const PointTrack &track) {
    if (track.isEmpty()) return true;
    if (track.firstKey()<0 || track.lastKey()>=MaxFrames) return false;
    for (const auto &key : track)
        if (!validPoint(key.value) || key.ease<Ease::Linear || key.ease>=Ease::Count || !key.curve.valid()) return false;
    return true;
}

// Use the equivalent turn nearest the allowed interval before clamping.
// For example, -179 degrees lies inside a 0..200 degree turn as +181.
double limited(double delta,const Bone &b) {
    const double mid=(b.minAngle+b.maxAngle)*.5;
    if (delta<b.minAngle || delta>b.maxAngle) delta=mid+angleDiff(delta,mid);
    return std::clamp(delta,b.minAngle,b.maxAngle);
}

struct Link {
    const Bone *bone;
    double rest,span;
};
struct Solution {
    QVector<double> angles; // clockwise absolute directions of the posed links
    double residual=std::numeric_limits<double>::infinity();
};

double basis(const Link &link,double inherited) {
    return link.rest+(link.bone->independent ? 0. : inherited);
}
double project(const Link &link,double inherited,double degrees) {
    const double base=basis(link,inherited);
    return base+limited(degrees-base,*link.bone);
}

// Use a closed-form two-link solve so that a planted hand does not drift
// near a straight elbow or after jumping to the frame from a different pose.
Solution elbow(const Link &a,const Link &b,QPointF goal,double parent,double side) {
    const double distance=length(goal);
    const double aim=distance>eps ? angle(goal) : basis(a,parent);
    const double ratio=(distance*distance-a.span*a.span-b.span*b.span)/(2*a.span*b.span);
    const double bend=std::acos(std::clamp(ratio,-1.,1.))*deg;
    Solution best;
    auto test=[&](double first,double second) {
        const double error=length(dir(first)*a.span+dir(second)*b.span-goal);
        if (error+eps<best.residual) best={{first,second},error};
    };
    for (double sign : {side,-side}) {
        const double turn=sign*bend;
        const QPointF local=QPointF(a.span,0)+dir(turn)*b.span;
        const double desired=aim-(length(local)>eps ? angle(local) : sign*90.);
        const double first=project(a,parent,desired);
        test(first,project(b,first-a.rest,first+turn));
        if (best.residual<eps) return best;
    }
    // An angle limit removes the ideal solution. On each boundary optimize
    // the remaining joint analytically and keep the closest valid endpoint.
    for (double stop : {a.bone->minAngle,a.bone->maxAngle}) {
        const double first=basis(a,parent)+stop;
        test(first,project(b,first-a.rest,angle(goal-dir(first)*a.span)));
    }
    for (double stop : {b.bone->minAngle,b.bone->maxAngle}) {
        const double second=b.rest+stop;
        if (b.bone->independent) {
            test(project(a,parent,angle(goal-dir(second)*b.span)),second);
        } else {
            const double turn=second-a.rest;
            const double first=project(a,parent,aim-angle(QPointF(a.span,0)+dir(turn)*b.span));
            test(first,first+turn);
        }
    }
    return best;
}

// For longer chains, each suffix can span an interval from the excess
// length of its longest link to the sum of its lengths. Choose a feasible
// next joint on that annulus. This seed works even on a perfectly straight
// rest chain with a goal on the same axis, where iterative IK can stall.
Solution longChain(const QVector<Link> &links,QPointF goal,double parent,bool flip,int frame) {
    const int n=links.size();
    QVector<double> hi(n+1),lo(n+1);
    double longest=0;
    for (int i=n-1;i>=0;--i) {
        longest=std::max(longest,links[i].span);
        hi[i]=hi[i+1]+links[i].span;
        lo[i]=std::max(0.,2*longest-hi[i]);
    }
    // Preserve pre-bends by keeping each suffix's extension fraction
    // within the feasible interval. A goal on the unmodified FK tip then
    // preserves all intermediate joints, including S-shaped chains.
    QVector<QPointF> rest(n+1);
    double inherited=parent;
    for (int i=0;i<n;++i) {
        const auto &link=links[i];
        const auto &b=*link.bone;
        const double turn=basis(link,inherited)+std::clamp(b.rotation.value(frame),b.minAngle,b.maxAngle);
        rest[i+1]=rest[i]+dir(turn)*link.span;
        inherited=turn-link.rest;
    }
    Solution best;
    // If limits rule out the preferred bend, try the opposite side.
    for (int attempt=0;attempt<2;++attempt) {
        QVector<QPointF> points(n+1);
        QVector<double> directions(n);
        inherited=parent;
        for (int i=0;i<n;++i) {
            const auto &link=links[i];
            const auto delta=goal-points[i];
            const double d=length(delta),r=link.span;
            const auto restAxis=rest[i+1]-rest[i];
            const auto restGoal=rest[n]-rest[i];
            double desired=angle(restAxis);
            if (d>eps && r>eps) {
                const double low=std::max(lo[i+1],std::abs(d-r));
                const double high=std::min(hi[i+1],d+r);
                const double original=length(restGoal);
                const double lowRest=std::max(lo[i+1],std::abs(original-r));
                const double highRest=std::min(hi[i+1],original+r);
                double next=d*hi[i+1]/hi[i];
                if (highRest-lowRest>eps) {
                    const double fraction=(length(rest[n]-rest[i+1])-lowRest)/(highRest-lowRest);
                    next=low+(high-low)*fraction;
                }
                next=low<=high ? std::clamp(next,low,high) : high;
                const double cosine=(d*d+r*r-next*next)/(2*d*r);
                double side=restAxis.x()*restGoal.y()-restAxis.y()*restGoal.x() < -eps ? -1. : 1.;
                if (flip!=bool(attempt)) side=-side;
                desired=angle(delta)-side*std::acos(std::clamp(cosine,-1.,1.))*deg;
            }
            directions[i]=project(link,inherited,desired);
            inherited=directions[i]-link.rest;
            points[i+1]=points[i]+dir(directions[i])*link.span;
        }
        for (int pass=0;pass<48;++pass) {
            const double error=length(points.last()-goal);
            if (error+eps<best.residual) best={directions,error};
            if (best.residual<eps) return best;
            // Project from the target backwards, then from the root
            // forwards, applying each joint's permitted local angle.
            points[n]=goal;
            for (int i=n-1;i>0;--i) {
                const auto v=points[i+1]-points[i];
                const auto axis=length(v)>eps ? v/length(v) : dir(directions[i]);
                points[i]=points[i+1]-axis*links[i].span;
            }
            inherited=parent;
            for (int i=0;i<n;++i) {
                const auto v=points[i+1]-points[i];
                directions[i]=project(links[i],inherited,length(v)>eps ? angle(v) : directions[i]);
                inherited=directions[i]-links[i].rest;
                points[i+1]=points[i]+dir(directions[i])*links[i].span;
            }
        }
    }
    return best;
}

// Collapse each set of coupled IK joints into one node. An explicit pin
// always owns its tip. Branches then claim the remaining shared joints in
// priority order. Later branches solve from the resulting moving pivot.
struct IKPlan {
    QVector<int> counts;
    QHash<int,int> owner;
    QHash<int,QVector<int>> dependencies;
    bool valid=true;
    explicit IKPlan(const Skeleton &s) {
        QSet<int> tips;
        for (const auto &ik:s.chains) {
            if (tips.contains(ik.tip)) {valid=false;return;}
            tips.insert(ik.tip);
        }
        for (const auto &ik:s.chains) {
            const auto path=chainIds(s,ik);
            if (path.isEmpty()) {valid=false;return;}
            int n=0;
            for (auto i=path.crbegin();i!=path.crend();++i) {
                if ((*i!=ik.tip && tips.contains(*i)) || owner.contains(*i)) break;
                owner.insert(*i,ik.tip);
                ++n;
            }
            counts.append(n);
        }
        for (const auto &bone:s.bones) {
            const int node=joint(bone.id),parent=joint(bone.parent);
            if (parent && parent!=node) dependencies[node].append(parent);
        }
        for (const auto &ik:s.chains) if (ik.targetBone) {
            if (boneIndex(s,ik.targetBone)<0) {valid=false;return;}
            dependencies[ik.tip].append(joint(ik.targetBone));
        }
        QSet<int> pending,done;
        auto visit=[&](const auto &self,int node)->bool {
            if (done.contains(node)) return true;
            if (pending.contains(node)) return false;
            pending.insert(node);
            for (int d:dependencies.value(node)) if (!self(self,d)) return false;
            pending.remove(node);
            done.insert(node);
            return true;
        };
        for (const auto &ik:s.chains) if (!visit(visit,ik.tip)) {valid=false;return;}
    }
    int joint(int id) const {return owner.value(id,id);}
};

class Solver {
    const Skeleton &s;
    const int frame;
    Pose pose;
    QHash<int,int> indices;
    QVector<int> owner,counts;
    QVector<double> rotation;
    QVector<QPointF> offset;
    int parent(int i) const {return indices.value(s.bones[i].parent,-1);}
    QPointF pivot(int i) const {
        const QPointF p=s.bones[i].head+offset[i];
        const int up=parent(i);
        return up<0 ? p : pose[up].matrix.map(p);
    }
    void place(int i,QPointF head,double turn,double scale=1,double axis=0) {
        const auto &bone=s.bones[i];
        rotation[i]=turn;
        QTransform matrix;
        matrix.translate(head.x(),head.y());
        matrix.rotate(turn);
        if (scale!=1) {
            matrix.rotate(axis);
            matrix.scale(scale,1.);
            matrix.rotate(-axis);
        }
        matrix.translate(-bone.head.x(),-bone.head.y());
        pose[i]={bone.id,head,matrix.map(bone.tail),matrix};
    }
    void inverse(int chain) {
        const auto &ik=s.chains[chain];
        auto group=chainIds(s,ik).last(counts[chain]);
        for (int &index : group) index=indices.value(index);
        const int root=group.first(), up=parent(root);
        if (up>=0) evaluate(up);
        const double inherited=up<0 ? 0 : rotation[up];
        const auto origin=pivot(root);
        auto target=ik.keys.isEmpty()?ik.target:pointAt(ik.keys,frame);
        if (ik.targetBone) {
            const int driver=indices.value(ik.targetBone);
            evaluate(driver);
            target=pose[driver].tail;
        }
        const auto goal=target-origin;
        const double distance=length(goal);
        QVector<Link> links;
        double total=0,side=0;
        for (int j=0;j<group.size();++j) {
            const auto &bone=s.bones[group[j]];
            // Keep disconnected child pivots at their authored offsets.
            const int next=j+1<group.size() ? group[j+1] : -1;
            const auto axis=(next<0 ? bone.tail : s.bones[next].head+offset[next])-bone.head;
            const double span=length(axis);
            const double rest=angle(span>eps ? axis : bone.tail-bone.head);
            if (j && !side) {
                const auto bend=std::sin(angleDiff(rest,links.last().rest)/deg);
                if (std::abs(bend)>eps) side=bend>0 ? 1 : -1;
            }
            total+=span;
            links.append({&bone,rest,span});
        }
        const double stretch=std::clamp(distance/total,1.,ik.stretch);
        for (auto &link : links) link.span*=std::min(stretch,link.bone->maxStretch);
        if (!side) side=1.;
        if (ik.flip) side=-side;
        QVector<double> directions;
        if (links.size()==1) {
            const auto &link=links.first();
            directions.append(project(link,inherited,distance>eps ? angle(goal) : basis(link,inherited)));
        } else if (links.size()==2 && links.first().span>eps) {
            directions=elbow(links[0],links[1],goal,inherited,side).angles;
        } else {
            directions=longChain(links,goal,inherited,ik.flip,frame).angles;
        }
        for (int j=0;j<group.size();++j) {
            const double turn=angleDiff(directions[j],links[j].rest);
            place(group[j],pivot(group[j]),std::abs(turn)<eps ? 0 : turn,std::min(stretch,links[j].bone->maxStretch),links[j].rest);
        }
    }
    void evaluate(int i) {
        if (pose[i].id) return;
        if (owner[i]>=0) return inverse(owner[i]);
        const auto &b=s.bones[i];
        const int up=parent(i);
        if (up>=0) evaluate(up);
        const double inherited=up<0 || b.independent ? 0 : rotation[up];
        const double turn=std::clamp(b.rotation.value(frame),b.minAngle,b.maxAngle);
        place(i,pivot(i),inherited+turn);
    }
public:
    Solver(const Skeleton &rig,int f) : s(rig),frame(f),pose(s.bones.size()),
        owner(s.bones.size(),-1),rotation(s.bones.size()) {
        for (int i=0;i<s.bones.size();++i) {
            indices.insert(s.bones[i].id,i);
            offset.append(pointAt(s.bones[i].translation,frame));
        }
        if (!s.chains.isEmpty()) {
            const IKPlan plan(s);
            counts=plan.counts;
            for (int i=0;i<s.chains.size();++i)
                for (int id:chainIds(s,s.chains[i]).last(counts[i])) owner[indices.value(id)]=i;
        }
    }
    Pose run() {
        for (int i=0;i<pose.size();++i) evaluate(i);
        return pose;
    }
};
} // namespace

int boneIndex(const Skeleton &s,int id) {
    for (int i=0;i<s.bones.size();++i) if (s.bones[i].id==id) return i;
    return -1;
}
QVector<int> chainIds(const Skeleton &s,const IK &ik) {
    if (ik.count<1 || ik.count>s.bones.size() || ik.count>MaxBones) return {};
    QVector<int> ids(ik.count);
    int current=ik.tip;
    for (int i=ik.count-1;i>=0;--i) {
        const int index=boneIndex(s,current);
        if (index<0 || current<=0 || ids.contains(current)) return {};
        // Excluding a joint ends the chain. Its own FK pose is evaluated
        // normally and provides the parent frame for the rest of the limb.
        if (s.bones[index].ignoreIK) return ids.mid(i+1);
        ids[i]=current;
        current=s.bones[index].parent;
    }
    return ids;
}
Pose solve(const Skeleton &s,int frame) {
    if (!validSkeleton(s)) return {};
    return Solver(s,frame).run();
}

namespace {
double weight(const Bone &bone,QPointF position) {
    const auto axis=bone.tail-bone.head;
    const auto t=std::clamp(QPointF::dotProduct(position-bone.head,axis)/QPointF::dotProduct(axis,axis),0.,1.);
    const auto nearest=bone.head+axis*t;
    const auto delta=position-nearest;
    const double d=.045+QPointF::dotProduct(delta,delta)/(bone.radius*bone.radius);
    return bone.strength/(d*d);
}
}
QTransform skinTransform(const Skeleton &s,const Pose &pose,QPointF p,const QVector<int> &allowed) {
    if (pose.size()!=s.bones.size()) return {};
    // Blend offsets from identity. An unposed skeleton then acts exactly
    // as the identity, even with several influences at the same point.
    double sum=0,m11=0,m12=0,m21=0,m22=0,dx=0,dy=0;
    for (int i=0;i<s.bones.size();++i) {
        const auto &b=s.bones[i];
        if (!b.strength || (!allowed.isEmpty() && !allowed.contains(b.id))) continue;
        const double w=weight(b,p);
        const auto &m=pose[i].matrix;
        m11+=w*(m.m11()-1);m12+=w*m.m12();m21+=w*m.m21();m22+=w*(m.m22()-1);
        dx+=w*m.dx();dy+=w*m.dy();
        sum+=w;
    }
    if (sum<=0) return {};
    return {1+m11/sum,m12/sum,m21/sum,1+m22/sum,dx/sum,dy/sum};
}
QPointF skinPoint(const Skeleton &s,const Pose &pose,QPointF p,const QVector<int> &allowed) {
    return skinTransform(s,pose,p,allowed).map(p);
}
QTransform rigidTransform(const Skeleton &s,const Pose &pose,QPointF p,const QVector<int> &allowed) {
    if (pose.size()!=s.bones.size()) return {};
    int strongest=-1;
    double best=0;
    for (int i=0;i<s.bones.size();++i) {
        const auto &b=s.bones[i];
        if (!b.strength || (!allowed.isEmpty() && !allowed.contains(b.id))) continue;
        const double w=weight(b,p);
        if (w>best || (w==best && strongest>=0 && b.id<s.bones[strongest].id)) {
            best=w;
            strongest=i;
        }
    }
    if (strongest<0) return {};
    const auto &m=pose[strongest].matrix;
    if (std::abs(m.determinant()-1.)<1.e-12) return m;
    // Extract the rotation of a stretched link, keeping the attachment
    // point at its mapped location but the rigid artwork at its own size.
    const auto pivot=m.map(p);
    QTransform rigid;
    rigid.translate(pivot.x(),pivot.y());
    rigid.rotate(std::atan2(m.m12()-m.m21(),m.m11()+m.m22())*deg);
    rigid.translate(-p.x(),-p.y());
    return rigid;
}

bool validSkeleton(const Skeleton &s) {
    if (s.bones.isEmpty() || s.bones.size()>MaxBones || s.chains.size()>s.bones.size()) return false;
    qsizetype count=0;
    QHash<int,int> parents;
    for (const auto &b : s.bones) {
        if (!(b.maxStretch>=1 && b.maxStretch<=MaxIKStretch) || b.id<=0 || parents.contains(b.id) || b.parent<0 || b.name.trimmed().isEmpty() ||
            b.name.size()>256 || !validPoint(b.head) || !validPoint(b.tail) || length(b.tail-b.head)<.001 ||
            !(b.radius>=.001 && b.radius<=HandleLimit && b.strength>=0 && b.strength<=1 &&
              b.minAngle>=-36000 && b.maxAngle<=36000 && b.minAngle<=b.maxAngle)) return false;
        parents.insert(b.id,b.parent);
        count+=b.rotation.keys.size()+b.translation.size();
        if (count>MaxPointKeys || !validPoints(b.translation)) return false;
        Motion angles;
        angles.tracks[Rotation]=b.rotation;
        if (!angles.valid()) return false;
    }
    // Enumerate ancestry rather than assuming parents precede children in
    // storage. Editing a hierarchy must not have to reorder the drawings.
    for (const auto &b : s.bones) {
        int depth=0;
        for (int id=b.parent;id;id=parents.value(id,-1))
            if (id<0 || ++depth>=s.bones.size()) return false;
    }
    for (const auto &ik : s.chains) {
        count+=ik.keys.size();
        if (count>MaxPointKeys || !validPoint(ik.target) || !validPoints(ik.keys) ||
            !(ik.stretch>=1 && ik.stretch<=MaxIKStretch)) return false;
    }
    return s.chains.isEmpty() || IKPlan(s).valid;
}

bool usesSharedIK(const Skeleton &s) {
    QSet<int> joints;
    for (const auto &ik:s.chains) for (int id:chainIds(s,ik)) {
        if (joints.contains(id)) return true;
        joints.insert(id);
    }
    for (const auto &ik:s.chains) {
        int id=ik.targetBone;
        for (int n=0;id && n<s.bones.size();++n) {
            if (joints.contains(id)) return true;
            const int index=boneIndex(s,id);
            if (index<0) break;
            id=s.bones[index].parent;
        }
    }
    return false;
}

QSet<int> availableIKDrivers(const Skeleton &s,int chain) {
    QSet<int> result;
    if (chain<0 || chain>=s.chains.size()) return result;
    const IKPlan plan(s);
    if (!plan.valid) return result;
    QSet<int> blocked{s.chains[chain].tip};
    // A goal driven by this chain, even via other goals, would feed back.
    bool changed;
    do {
        changed=false;
        for (auto it=plan.dependencies.cbegin();it!=plan.dependencies.cend();++it) {
            if (blocked.contains(it.key())) continue;
            for (int dependency:*it) if (blocked.contains(dependency)) {
                blocked.insert(it.key());
                changed=true;
                break;
            }
        }
    } while (changed);
    for (const auto &bone:s.bones) if (!blocked.contains(plan.joint(bone.id))) result.insert(bone.id);
    return result;
}
QVector<int> skeletonFrames(const Skeleton &s) {
    QSet<int> frames;
    auto include=[&](const auto &track){
        for (auto it=track.cbegin();it!=track.cend();++it) frames.insert(it.key());
    };
    for (const auto &b : s.bones) {include(b.rotation.keys);include(b.translation);}
    for (const auto &ik : s.chains) include(ik.keys);
    auto sorted=frames.values();
    std::sort(sorted.begin(),sorted.end());
    return sorted;
}

namespace {
QJsonArray point(QPointF p) {return {p.x(),p.y()};}
bool readPoint(const QJsonValue &value,QPointF &p) {
    const auto array=value.toArray();
    if (array.size()!=2 || !array[0].isDouble() || !array[1].isDouble()) return false;
    p={array[0].toDouble(),array[1].toDouble()};
    return validPoint(p);
}
QJsonArray positions(const PointTrack &track) {
    QJsonArray keys;
    for (auto it=track.cbegin();it!=track.cend();++it)
        keys.append(pointTuple(it.key(),*it));
    return keys;
}
bool readPositions(const QJsonValue &value,PointTrack &track) {
    if (!value.isArray() || value.toArray().size()>MaxPointKeys) return false;
    for (const auto entry : value.toArray()) {
        const auto key=entry.toArray();
        const auto sample=readPointTuple(key);
        if (!sample) return false;
        const int frame=key[0].toInt(-1);
        if (!track.isEmpty() && track.lastKey()>=frame) return false;
        track.insert(frame,*sample);
    }
    return true;
}
QJsonArray angles(const Track &track) {
    QJsonArray keys;
    for (auto it=track.keys.cbegin();it!=track.keys.cend();++it) {
        QJsonArray key{it.key(),it->value,int(it->ease),it->step};
        if (it->ease==Ease::Custom || it->loop || it->curve!=EaseCurve{}) {
            const auto &c=it->curve;
            key.append(c.encode());
            key.append(it->loop);
        }
        keys.append(key);
    }
    return keys;
}
bool readAngles(const QJsonValue &value,Track &track) {
    if (!value.isArray() || value.toArray().size()>MaxPointKeys) return false;
    for (const auto entry : value.toArray()) {
        const auto tuple=entry.toArray();
        if ((tuple.size()!=4 && tuple.size()!=6) || !tuple[1].isDouble()) return false;
        const int frame=tuple[0].toInt(-1);
        if (!track.keys.isEmpty() && track.keys.lastKey()>=frame) return false;
        Key key{tuple[1].toDouble(),Ease(tuple[2].toInt(-1)),tuple[3].toInt(-1)};
        if (tuple.size()==6) {
            const auto c=EaseCurve::decode(tuple[4].toArray());
            if (!c) return false;
            key.curve=*c;
            key.loop=tuple[5].toInt(-1);
        } else if (key.ease==Ease::Custom) return false;
        track.keys.insert(frame,key);
    }
    return true;
}
} // namespace
QJsonObject encodeSkeleton(const Skeleton &s) {
    QJsonArray bones,chains;
    for (const auto &b : s.bones) bones.append(QJsonObject{
        {"id",b.id},{"parent",b.parent},{"name",b.name},{"head",point(b.head)},{"tail",point(b.tail)},
        {"strength",b.strength},{"radius",b.radius},{"minAngle",b.minAngle},{"maxAngle",b.maxAngle},
        {"independent",b.independent},{"ignoreIK",b.ignoreIK},{"maxStretch",b.maxStretch},{"base",b.rotation.base},{"rotation",angles(b.rotation)},
        {"translation",positions(b.translation)}});
    for (const auto &ik : s.chains) chains.append(QJsonObject{
        {"tip",ik.tip},{"count",ik.count},{"target",point(ik.target)},{"flip",ik.flip},
        {"stretch",ik.stretch},{"targetBone",ik.targetBone},{"keys",positions(ik.keys)}});
    return {{"bones",bones},{"chains",chains}};
}
std::optional<Skeleton> decodeSkeleton(const QJsonObject &data) {
    if (!data["bones"].isArray() || !data["chains"].isArray() ||
        data["bones"].toArray().size()>MaxBones || data["chains"].toArray().size()>MaxBones) return {};
    Skeleton result;
    for (const auto entry : data["bones"].toArray()) {
        const auto obj=entry.toObject();
        Bone b;
        if (!obj["independent"].isBool() || !obj["base"].isDouble() ||
            !obj["minAngle"].isDouble() || !obj["maxAngle"].isDouble() ||
            !readPoint(obj["head"],b.head) || !readPoint(obj["tail"],b.tail) ||
            !readAngles(obj["rotation"],b.rotation) || !readPositions(obj["translation"],b.translation)) return {};
        b.id=obj["id"].toInt(-1);
        b.parent=obj["parent"].toInt(-1);
        b.name=obj["name"].toString();
        b.strength=obj["strength"].toDouble(-1);
        b.radius=obj["radius"].toDouble(-1);
        b.minAngle=obj["minAngle"].toDouble();
        b.maxAngle=obj["maxAngle"].toDouble();
        b.independent=obj["independent"].toBool();
        if (obj.contains("ignoreIK") && !obj["ignoreIK"].isBool()) return {};
        b.ignoreIK=obj["ignoreIK"].toBool();
        if (obj.contains("maxStretch")) b.maxStretch=obj["maxStretch"].toDouble(-1);
        b.rotation.base=obj["base"].toDouble();
        result.bones.append(std::move(b));
    }
    for (const auto entry : data["chains"].toArray()) {
        const auto obj=entry.toObject();
        IK ik;
        if (!obj["flip"].isBool() || !readPoint(obj["target"],ik.target) ||
            !readPositions(obj["keys"],ik.keys)) return {};
        ik.tip=obj["tip"].toInt(-1);
        ik.count=obj["count"].toInt(-1);
        ik.flip=obj["flip"].toBool();
        if (obj.contains("targetBone")) ik.targetBone=obj["targetBone"].toInt(-1);
        ik.stretch=obj["stretch"].toDouble(-1);
        result.chains.append(std::move(ik));
    }
    if (!validSkeleton(result)) return {};
    return result;
}
} // namespace cel
