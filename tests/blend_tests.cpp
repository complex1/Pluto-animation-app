#include "blend.h"
#include <QSet>
#include <iostream>

using namespace cel;
namespace {
#define CHECK(expr) do { if (!(expr)) throw std::runtime_error("Line "+std::to_string(__LINE__)+" " #expr); } while (false)
QImage solid(QColor color) {
    QImage image(1,1,QImage::Format_ARGB32_Premultiplied);
    image.fill(color);
    return image;
}
QRgb mix(QColor base,QColor source,Blend mode,double opacity=1.) {
    auto image=solid(base);
    blendImage(image,solid(source),opacity,mode);
    return image.pixel(0,0);
}
void swatches() {
    // Neutral swatches exercise the dark and light branches in each mode.
    constexpr int dark[]={51,31,173,51,51,0,0,51,153,191,204,153,92,116,61,0,0,102,0,102,143,102,255,153,153,153,51};
    constexpr int light[]={204,82,224,204,102,64,51,102,204,255,255,204,163,138,194,255,255,153,255,102,143,0,128,102,102,102,204};
    static_assert(std::size(dark)==int(Blend::Count) && std::size(light)==int(Blend::Count));
    QSet<QString> names;
    for (int i=0;i<int(Blend::Count);++i) {
        const auto mode=Blend(i);
        names.insert(blendName(mode));
        CHECK(mix({153,153,153},{51,51,51},mode)==qRgb(dark[i],dark[i],dark[i]));
        CHECK(mix({102,102,102},{204,204,204},mode)==qRgb(light[i],light[i],light[i]));
    }
    CHECK(names.size()==27 && !names.contains("") && blendName(Blend::Count).isEmpty());
    CHECK(mix(Qt::red,Qt::blue,Blend::DarkerColor)==qRgb(0,0,255));
    CHECK(mix(Qt::red,Qt::blue,Blend::LighterColor)==qRgb(255,0,0));
    CHECK(mix(Qt::red,Qt::blue,Blend::Darken)==qRgb(0,0,0));
    CHECK(mix(Qt::red,Qt::blue,Blend::Lighten)==qRgb(255,0,255));
    CHECK(mix(Qt::white,Qt::black,Blend::ColorBurn)==qRgb(255,255,255));
    CHECK(mix(Qt::black,Qt::white,Blend::ColorDodge)==qRgb(0,0,0));
    CHECK(mix(Qt::white,Qt::black,Blend::Divide)==qRgb(255,255,255));
}
int lum(QRgb p) {return qRound(.30*qRed(p)+.59*qGreen(p)+.11*qBlue(p));}
void hueAndLuminance() {
    const QColor base(126,70,146),paint(85,197,113);
    for (const auto mode : {Blend::Hue,Blend::Saturation,Blend::Color,Blend::Luminosity}) {
        const auto p=mix(base,paint,mode);
        CHECK(std::abs(lum(p)-lum(mode==Blend::Luminosity ? paint.rgb() : base.rgb()))<=1);
        CHECK(mode==Blend::Hue || mode==Blend::Color ? qGreen(p)>qRed(p) : qGreen(p)<qRed(p));
    }
    const auto gray=mix(base,{42,42,42},Blend::Saturation);
    CHECK(qRed(gray)==qBlue(gray) && qRed(gray)==qGreen(gray));
    const auto saturated=mix(Qt::red,Qt::green,Blend::Color);
    CHECK(qGreen(saturated)>qRed(saturated));
    CHECK(std::abs(lum(saturated)-lum(qRgb(255,0,0)))<=1);
}
void alphaEdges() {
    const QColor base(66,120,211,136),paint(223,82,71,194);
    const auto b=solid(base).pixel(0,0),s=solid(paint).pixel(0,0);
    for (int i=0;i<int(Blend::Count);++i) {
        const auto mode=Blend(i);
        CHECK(mix(base,paint,mode,0)==b);
        CHECK(mix(base,Qt::transparent,mode)==b);
        CHECK(mix(Qt::transparent,paint,mode)==s);
        CHECK(mix(Qt::transparent,Qt::transparent,mode)==0);
        const auto partial=mix(base,paint,mode,.5);
        CHECK(qAlpha(partial)==181);
        // Reconstruct the result from three disjoint coverage regions:
        // paint alone, base alone and the overlap of the opaque swatches.
        const auto opaque=mix(QColor(qUnpremultiply(b)),QColor(qUnpremultiply(s)),mode);
        for (auto shift : {0,8,16}) {
            auto lane=[shift](QRgb p){return int((p>>shift)&255);};
            const double expected=lane(b)*(158./255.)+lane(s)*(.5*119./255.)+lane(opaque)*(136.*97./(255.*255.));
            CHECK(std::abs(lane(partial)-expected)<=1 && lane(partial)<=qAlpha(partial));
        }
    }
}
}
int main() {
    try {
        swatches();
        hueAndLuminance();
        alphaEdges();
        std::cout<<"27 blend modes passed swatches, luminance, clipping and partial alpha checks\n";
    } catch (const std::exception &e) {
        std::cerr<<e.what()<<"\n";
        return 1;
    }
}
