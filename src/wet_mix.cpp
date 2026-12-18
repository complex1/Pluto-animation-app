#include "wet_mix.h"
#include "brush.h"
#include <algorithm>
#include <cmath>

namespace cel {
namespace {
double unit(double x) {return std::clamp(x,0.,1.);}

double pressureFactor(double amount,double pressure) {
    return 1.-.01*std::abs(amount)*(amount<0 ? pressure : 1.-pressure);
}
double decode(int value,bool linear) {
    const double x=value/255.;
    if (!linear) return x;
    return x<=.04045 ? x/12.92 : std::pow((x+.055)/1.055,2.4);
}
int encode(double value,bool linear) {
    double x=unit(value);
    if (linear) x=x<=.0031308 ? 12.92*x : 1.055*std::pow(x,1./2.4)-.055;
    return qRound(255.*x);
}
}

QColor wetPigment(WetState &state,const WetMix &settings,QColor ink,QColor picked,
                  double pressure,double tilt,double rotation,double distance,
                  double variationWet,double variationAttack,bool linear) {
    if (settings.wetness<=0) return ink;
    const double wet=unit(.01*(settings.wetness+variationWet*settings.wetnessJitter))*
        pressureFactor(settings.wetnessPressure,pressure);
    const double attack=unit(.01*(settings.attack+tilt*settings.attackTilt+
        rotation*settings.attackRotation+variationAttack*settings.attackJitter))*
        pressureFactor(settings.attackPressure,pressure);

    // Exchanging a fixed fraction per unit of travel keeps depletion
    // independent of the number of tablet events. The bristles pick up
    // pigment faster on painted areas than they lose it on bare paper.
    const double coverage=picked.isValid() ? picked.alpha()/255. : 0.;
    const double travel=std::max(0.,distance);
    const double span=.15+wet*wet*(3.-1.6*coverage);
    const double keep=state.started ? std::exp(-travel/span) : 0.;
    const double uptake=(1.-keep)*coverage;
    state.red=keep*state.red+uptake*decode(picked.red(),linear);
    state.green=keep*state.green+uptake*decode(picked.green(),linear);
    state.blue=keep*state.blue+uptake*decode(picked.blue(),linear);
    state.alpha=keep*state.alpha+uptake;

    // Load is finite, while attack supplies fresh ink throughout the
    // stroke. A loaded brush shares the overlapping part of its coverage
    // equally between the initial ink and the paint it has picked up.
    const double load=settings.load*.01;
    if (!state.started) state.load=load;
    state.load*=std::exp(-travel/(1.+5.*load));
    state.started=true;
    const double fresh=attack+(1.-attack)*state.load*(1.-.5*wet*state.alpha);
    const double dragged=(1.-attack)*wet*(1.-.5*state.load);
    const double amount=fresh+dragged*state.alpha;
    const int alpha=qRound(ink.alpha()*unit(amount));
    if (!alpha) return Qt::transparent;
    auto channel=[&](int color,double carried){
        return encode((fresh*decode(color,linear)+dragged*carried)/amount,linear);
    };
    return {channel(ink.red(),state.red),channel(ink.green(),state.green),
            channel(ink.blue(),state.blue),alpha};
}
}
