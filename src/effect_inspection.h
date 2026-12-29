#pragma once
#include "effects.h"

namespace cel {
// All inspection state belongs to the workspace, including cycle playback.
struct EffectInspection {
    bool full=false,layerOnly=false,arrow=false;
    int matte=0,cycleFrame=-1;
    bool operator==(const EffectInspection &) const=default;
};
inline int effectPeriod(const Effect &effect,int frame) {
    const auto n=[&](int i){return qRound(effect.value(i,frame));};
    if (effect.type==Fx::LineBoil) return n(2)*n(3);
    if (effect.type!=Fx::Turbulence || !n(9)) return 0;
    if (n(9)==3) return n(7);
    const qint64 period=qint64(n(10))*n(11);
    return int(std::min<qint64>(period,std::numeric_limits<int>::max()));
}
QPointF pathHeading(const Motion &motion,int frame,bool hold=false);
struct Document;
void isolateEffectSource(Document &doc,int row,int frame,int art);
}
