#include "model.h"
#include "effect_inspection.h"
#include <algorithm>
#include <array>
#include <cmath>

namespace cel {
namespace {
// Cache the integral in turns × frames. Conversion to degrees and scene
// seconds happens at evaluation, so seeks and frame-rate edits are independent.
struct SpinHistory {
    Track direction,speed,classic;
    QVector<double> integral{0.};
};

SpinHistory &historyFor(const Effect &fx) {
    // Key maps are implicitly shared. Retaining a snapshot also lets a
    // changed key invalidate this cache without tracking document revisions.
    static thread_local std::array<SpinHistory,MaxEffects> slotsByTrack;
    static thread_local size_t next=0;
    const auto &direction=fx.params[2], &speed=fx.params[3], &classic=fx.params[0];
    for (auto &entry:slotsByTrack)
        if (entry.direction==direction && entry.speed==speed && entry.classic==classic) return entry;
    auto &slot=slotsByTrack[next];
    next=(next+1)%slotsByTrack.size();
    slot={direction,speed,classic};
    return slot;
}

double spinDegrees(const Effect &fx,int frame,int fps) {
    constexpr int classic=2;
    const int mode=int(fx.value(2,frame));
    if (mode==classic) return fx.value(0,frame)*double(frame)/fps;
    if (frame<=0) return 0.;
    const auto &speed=fx.params[3].keys;
    const auto &direction=fx.params[2].keys;
    const double factor=(mode==0 ? 360. : -360.)/fps;
    if (direction.size()<2) {
        if (speed.size()<2) return factor*fx.value(3,frame)*frame;
        if (speed.size()==2 && speed.first().ease==Ease::Linear && speed.first().step==1) {
            const int a=speed.firstKey(),b=speed.lastKey();
            const double start=speed.first().value,end=speed.last().value;
            const int elapsed=std::clamp(frame-a,0,b-a);
            const double ramp=elapsed*(start+.5*(end-start)*elapsed/(b-a));
            return factor*(start*std::min(frame,a)+ramp+end*std::max(0,frame-b));
        }
    }

    auto &area=historyFor(fx).integral;
    const int last=std::max(speed.isEmpty() ? 0 : speed.lastKey(),direction.isEmpty() ? 0 : direction.lastKey());
    const int stop=std::min(frame,last);
    // Each completed frame carries its own direction. Sample continuous
    // ramps at both ends, but keep stepped and hold spans at their left value.
    while (area.size()<=stop) {
        const int i=int(area.size())-1;
        const int sign=int(fx.value(2,i));
        if (sign==classic) {
            area.append(fx.value(0,i+1)*(i+1)/360.);
            continue;
        }
        double rate=fx.value(3,i);
        auto key=speed.upperBound(i);
        if (key!=speed.cbegin() && key!=speed.cend()) {
            --key;
            if (key->ease!=Ease::Hold && key->step==1) rate=(rate+fx.value(3,i+1))*.5;
        }
        area.append(area.last()+(sign==0 ? rate : -rate));
    }
    return 360.*area[stop]/fps + factor*fx.value(3,frame)*(frame-stop);
}

// Search authored segments rather than scanning every frame in a hold.
// Keep the incoming tangent after motion ends and face the first outgoing
// tangent before it begins. Zero-length segments do not define a heading.
QPointF restingHeading(const Motion &motion,int frame,QPointF position) {
    for (int t=frame;t>0;) {
        const auto path=motion.pathAt(t-1);
        if (!path.valid() || path.first>=t) break;
        if (path.last<=t) {
            if (!path.incoming.isNull()) return -path.incoming;
            if (path.end!=path.start) return path.end-path.start;
        } else if (path.start!=position) return position-path.start;
        t=path.first;
    }
    for (int t=frame;t<MaxFrames;) {
        const auto path=motion.pathAt(t);
        if (!path.valid() || path.last<=t) break;
        if (!path.outgoing.isNull()) return path.outgoing;
        if (path.end!=path.start) return path.end-path.start;
        t=path.last;
    }
    return {};
}
}

QPointF pathHeading(const Motion &motion,int f,bool hold) {
    auto position=[&](int at){return QPointF(motion.value(PositionX,at),motion.value(PositionY,at));};
    const auto p=position(f);
    auto delta=position(f+1)-p;
    if (delta.isNull() && f>0) delta=p-position(f-1);
    if (delta.isNull() && hold) delta=restingHeading(motion,f,p);
    return delta;
}

Motion modifiedMotion(const Motion &motion,const Effects &effects,int f,int fps) {
    Motion pose=motion;
    auto put=[&](int c,double v){pose.tracks[c]={std::clamp(v,channelMin(c),channelMax(c)),{}};};
    for (const auto &fx : effects) {
        if (!fx.enabled) continue;
        auto n=[&](int i){return fx.value(i,f);};
        if (fx.type==Fx::Noise) {
            const int channel=int(n(0)),mode=int(n(1));
            quint32 hash=quint32(f/int(n(5))) ^ ((quint32(n(4))+1)*0x9e3779b9u);
            hash=(hash^(hash>>16))*0x7feb352du;
            hash=(hash^(hash>>15))*0x846ca68bu;
            hash^=hash>>16;
            const double sample=std::lerp(n(2),n(3),hash/4294967295.);
            const double current=pose.value(channel,f);
            put(channel,mode==1 ? sample : mode==2 ? current*sample/100. : current+sample);
        } else if (fx.type==Fx::Spin) {
            const double angle=spinDegrees(fx,f,std::max(1,fps))+n(1);
            put(Rotation,std::remainder(pose.value(Rotation,f)+angle,360.));
        } else if (fx.type==Fx::Orient) {
            const auto delta=pathHeading(motion,f,n(1)!=0);
            if (!delta.isNull()) put(Rotation,pose.value(Rotation,f)+qRadiansToDegrees(std::atan2(delta.y(),delta.x()))+n(0));
        }
    }
    return pose;
}

}
