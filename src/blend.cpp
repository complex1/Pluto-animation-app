#include "blend.h"
#include <algorithm>
#include <array>
#include <cmath>

namespace cel {
QString blendName(Blend mode) {
    static constexpr const char *names[]={
        "Normal","Multiply","Screen","Pass through",
        "Darken","Color Burn","Linear Burn","Darker Color","Lighten","Color Dodge","Add","Lighter Color",
        "Overlay","Soft Light","Hard Light","Vivid Light","Linear Light","Pin Light","Hard Mix",
        "Difference","Exclusion","Subtract","Divide","Hue","Saturation","Color","Luminosity"
    };
    static_assert(std::size(names)==int(Blend::Count));
    return mode>=Blend::Normal && mode<Blend::Count ? QString::fromLatin1(names[int(mode)]) : QString{};
}

namespace {
using RGB=std::array<double,3>;
RGB straight(QRgb p) {
    const double a=std::max(1,qAlpha(p));
    return {qRed(p)/a,qGreen(p)/a,qBlue(p)/a};
}
double lum(const RGB &c) {return .30*c[0]+.59*c[1]+.11*c[2];}
double sat(const RGB &c) {
    auto [lo,hi]=std::minmax_element(c.begin(),c.end());
    return *hi-*lo;
}
// Recenter the channels at the requested luminance. When the result falls
// outside RGB, compress chroma toward that grey instead of clipping components
// independently, which would change both hue and luminance.
RGB setLum(RGB c,double target) {
    const double delta=target-lum(c);
    for (auto &v : c) v+=delta;
    const auto [lo,hi]=std::minmax_element(c.begin(),c.end());
    double gain=1.;
    if (*lo<0.) gain=target/(target-*lo);
    if (*hi>1.) gain=std::min(gain,(1.-target)/(*hi-target));
    for (auto &v : c) v=target+(v-target)*gain;
    return c;
}
RGB setSat(RGB c,double target) {
    const double low=*std::min_element(c.begin(),c.end());
    const double range=sat(c);
    if (!range) return {};
    for (auto &v : c) v=(v-low)*target/range;
    return c;
}
double burn(double b,double s) {
    return b>=1 ? 1 : s<=0 ? 0 : std::max(0.,1.-(1.-b)/s);
}
double dodge(double b,double s) {
    return b<=0 ? 0 : s>=1 ? 1 : std::min(1.,b/(1.-s));
}
double hardLight(double b,double s) {
    return s<=.5 ? 2*b*s : 1.-2*(1.-s)*(1.-b);
}
double separable(Blend mode,double b,double s) {
    switch (mode) {
    case Blend::Multiply: return b*s;
    case Blend::Screen: return b+s-b*s;
    case Blend::Darken: return std::min(b,s);
    case Blend::ColorBurn: return burn(b,s);
    case Blend::LinearBurn: return std::max(0.,b+s-1.);
    case Blend::Lighten: return std::max(b,s);
    case Blend::ColorDodge: return dodge(b,s);
    case Blend::Add: return std::min(1.,b+s);
    case Blend::Overlay: return hardLight(s,b);
    case Blend::SoftLight: {
        if (s<=.5) return b-(1.-2*s)*b*(1.-b);
        const double d=b<=.25 ? ((16*b-12)*b+4)*b : std::sqrt(b);
        return b+(2*s-1.)*(d-b);
    }
    case Blend::HardLight: return hardLight(b,s);
    case Blend::VividLight: return s<=.5 ? burn(b,2*s) : dodge(b,2*s-1.);
    case Blend::LinearLight: return std::clamp(b+2*s-1.,0.,1.);
    case Blend::PinLight: return s<=.5 ? std::min(b,2*s) : std::max(b,2*s-1.);
    case Blend::HardMix: return b+s>=1. ? 1. : 0.;
    case Blend::Difference: return std::abs(b-s);
    case Blend::Exclusion: return b+s-2*b*s;
    case Blend::Subtract: return std::max(0.,b-s);
    case Blend::Divide: return s==0 ? 1. : std::min(1.,b/s);
    default: return s; // Normal, including an already isolated pass-through group.
    }
}
RGB overlap(Blend mode,const RGB &b,const RGB &s) {
    switch (mode) {
    case Blend::DarkerColor: return lum(s)<lum(b) ? s : b;
    case Blend::LighterColor: return lum(s)>lum(b) ? s : b;
    case Blend::Hue: return setLum(setSat(s,sat(b)),lum(b));
    case Blend::Saturation: return setLum(setSat(b,sat(s)),lum(b));
    case Blend::Color: return setLum(s,lum(b));
    case Blend::Luminosity: return setLum(b,lum(s));
    default: return {separable(mode,b[0],s[0]),separable(mode,b[1],s[1]),separable(mode,b[2],s[2])};
    }
}
} // namespace

QRgb brushBlendColor(QRgb backdrop,QRgb source,Blend mode,bool locked) {
    if (mode==Blend::Normal || !qAlpha(backdrop)) return source;
    auto mixed=overlap(mode,straight(backdrop),straight(source|0xff000000u));
    double covered=locked ? 1. : qAlpha(backdrop)/255.;
    auto channel=[&](int v,double m){return std::clamp(qRound(v*(1.-covered)+255*m*covered),0,255);};
    return qRgb(channel(qRed(source),mixed[0]),channel(qGreen(source),mixed[1]),channel(qBlue(source),mixed[2]));
}

void blendImage(QImage &dest,const QImage &source,double opacity,Blend mode) {
    if (source.isNull() || !(opacity>0) || mode<Blend::Normal || mode>=Blend::Count) return;
    if (dest.isNull()) {
        dest=QImage(source.size(),QImage::Format_ARGB32_Premultiplied);
        dest.fill(0);
    }
    if (dest.size()!=source.size() || dest.format()!=QImage::Format_ARGB32_Premultiplied ||
        source.format()!=QImage::Format_ARGB32_Premultiplied) return;
    opacity=std::min(1.,opacity);
    for (int y=0;y<source.height();++y) {
        auto *out=reinterpret_cast<QRgb *>(dest.scanLine(y));
        const auto *in=reinterpret_cast<const QRgb *>(source.constScanLine(y));
        for (int x=0;x<source.width();++x) {
            const QRgb b=out[x],s=in[x];
            if (!qAlpha(s)) continue;
            if (!qAlpha(b) && opacity==1.) {out[x]=s;continue;}
            // Only the intersection uses the blend function. Preserve the
            // source-only and backdrop-only areas on antialiased edges.
            const double weight=qAlpha(s)*opacity/255.;
            const double both=qAlpha(b)*weight;
            const double onlySource=opacity*(1.-qAlpha(b)/255.);
            const double onlyBackdrop=1.-weight;
            const int alpha=qRound(qAlpha(b)*onlyBackdrop+qAlpha(s)*opacity);
            const RGB mixed=overlap(mode,straight(b),straight(s));
            auto channel=[&](int back,int paint,double blend) {
                return std::clamp(qRound(back*onlyBackdrop+paint*onlySource+blend*both),0,alpha);
            };
            out[x]=qRgba(channel(qRed(b),qRed(s),mixed[0]),channel(qGreen(b),qGreen(s),mixed[1]),
                         channel(qBlue(b),qBlue(s),mixed[2]),alpha);
        }
    }
}
} // namespace cel
