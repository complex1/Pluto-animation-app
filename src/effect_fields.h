#pragma once
#include "effects.h"

namespace cel {
// Legacy modes keep their keys even while their controls are hidden.
// Both the inspector and timeline must use the layer's local clock.
inline bool visibleEffectParam(const Effect &fx,int i,int frame) {
    if (fx.type==Fx::Spin && (i==0 || i==3)) return (i==0)==(fx.value(2,frame)==2);
    if (fx.type==Fx::Shadow && i==5) return fx.value(4,frame)>0;
    if (fx.type==Fx::Turbulence) {
        const int mode=qRound(fx.value(9,frame));
        if (i==7 || i==8) return mode==3;
        if (i==10) return mode==1 || mode==2;
        if (i==11) return mode!=3;
    }
    return true;
}

inline QString effectParamUnit(const Effect &fx,int i,int frame) {
    if (fx.type==Fx::Pixelate && (i==1 || i==2) && fx.value(3,frame)>0) return "%";
    if (fx.type==Fx::Turbulence && i==6 && fx.value(9,frame)==3) return "°";
    return fxParams(fx.type).at(i).suffix;
}
}
