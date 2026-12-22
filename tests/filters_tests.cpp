#include "effects.h"
#include <QPainter>
#include <iostream>

using namespace cel;
namespace {
#define CHECK(expr) do { if (!(expr)) throw std::runtime_error("Line "+std::to_string(__LINE__)+" " #expr); } while (false)
QImage raster(int width,int height,QColor color=Qt::transparent) {
    QImage img(width,height,QImage::Format_ARGB32_Premultiplied);
    img.fill(color);
    return img;
}
void valid(const QImage &img) {
    CHECK(!img.isNull() && img.format()==QImage::Format_ARGB32_Premultiplied);
    for (int y=0;y<img.height();++y) {
        auto *row=reinterpret_cast<const QRgb *>(img.constScanLine(y));
        for (int x=0;x<img.width();++x) {
            const auto p=row[x];
            CHECK(qRed(p)<=qAlpha(p) && qBlue(p)<=qAlpha(p) && qGreen(p)<=qAlpha(p));
        }
    }
}
Effect fx(Fx type,std::initializer_list<double> params) {
    auto result=makeEffect(type);
    int i=0;
    for (double n : params) result.params[i++].base=n;
    return result;
}
QImage ramp() {
    auto img=raster(81,47);
    for (int y=0;y<img.height();++y) for (int x=0;x<img.width();++x)
        img.setPixelColor(x,y,QColor(3*x,5*y,90,255-x-y));
    return img;
}
void blurAndSharpen() {
    auto src=raster(512,49);
    const auto center=QPoint(256,24);
    QPainter(&src).fillRect(QRect(251,19,11,11),Qt::red);
    auto blur=fx(Fx::Blur,{0,0});
    CHECK(filterImage(src,blur,0)==src);
    blur.params[0].keys={{0,Key{0}},{8,Key{12}}};
    CHECK(filterImage(src,blur,0)==src);
    const auto softened=filterImage(src,blur,4);
    CHECK(softened!=src && softened!=filterImage(src,blur,8));
    CHECK(softened.pixelColor(250,24).alpha()>0);
    for (int i=0;i<22;++i) {
        CHECK(softened.pixel(center+QPoint(i,0))==softened.pixel(center-QPoint(i,0)));
        CHECK(qRed(softened.pixel(center+QPoint(i,0)))==qAlpha(softened.pixel(center+QPoint(i,0))));
    }
    blur.params[1].base=1;
    const auto clipped=filterImage(src,blur,4);
    CHECK(!clipped.pixel(250,24) && clipped.pixel(center)==softened.pixel(center));
    CHECK(filterImage(src,fx(Fx::Sharpness,{0,2}),0)==src);
    CHECK(filterImage(src,fx(Fx::Sharpness,{150,2}),0)==src);
    auto edge=raster(32,16,QColor(64,64,64,190));
    QPainter(&edge).fillRect(16,0,16,16,QColor(170,170,170,255));
    const auto sharp=filterImage(edge,fx(Fx::Sharpness,{90,3}),0);
    CHECK(qRed(sharp.pixel(15,8))<qRed(edge.pixel(15,8)));
    CHECK(qRed(sharp.pixel(16,8))>qRed(edge.pixel(16,8)));
    for (int x=0;x<32;++x) CHECK(qAlpha(sharp.pixel(x,8))==qAlpha(edge.pixel(x,8)));
}
void color() {
    auto src=ramp();
    CHECK(filterImage(src,makeEffect(Fx::Adjustments),0)==src);
    const auto gray=filterImage(src,fx(Fx::Adjustments,{0,-100,0,0}),0);
    for (int y=0;y<src.height();++y) for (int x=0;x<src.width();++x) {
        const auto p=gray.pixel(x,y);
        CHECK(qRed(p)==qGreen(p) && qBlue(p)==qGreen(p));
        CHECK(qAlpha(p)==qAlpha(src.pixel(x,y)));
    }
    const auto hue=fx(Fx::Adjustments,{120});
    CHECK(filterImage(raster(1,1,Qt::red),hue,0).pixelColor(0,0)==Qt::green);
    auto rampA=fx(Fx::Adjustments,{0,0,20}),rampB=fx(Fx::Adjustments,{0,0,0,40});
    CHECK(filterImage(filterImage(src,rampA,0),rampB,0)!=filterImage(filterImage(src,rampB,0),rampA,0));
    auto screen=raster(3,1,Qt::green);
    screen.setPixelColor(1,0,QColor(60,255,0,128));
    screen.setPixelColor(2,0,QColor(233,0,76,140));
    auto key=fx(Fx::Chroma,{5,18});
    const auto matte=filterImage(screen,key,0);
    CHECK(!matte.pixel(0,0));
    CHECK(qAlpha(matte.pixel(1,0))>0 && qAlpha(matte.pixel(1,0))<128);
    CHECK(matte.pixel(2,0)==screen.pixel(2,0));
    key.params[1].base=0;
    CHECK(filterImage(screen,key,0).pixel(1,0)==screen.pixel(1,0));
}
void patterns() {
    const auto src=ramp();
    CHECK(filterImage(src,fx(Fx::Pixelate,{1}),0)==src);
    const auto coarse=filterImage(src,fx(Fx::Pixelate,{8,-2,5}),0);
    CHECK(coarse==filterImage(src,fx(Fx::Pixelate,{8,6,-3}),0));
    CHECK(coarse.pixel(6,5)==coarse.pixel(13,12) && coarse.pixel(6,5)!=coarse.pixel(14,5));
    const auto dots=filterImage(src,fx(Fx::Halftone,{9,15,0}),0);
    CHECK(dots!=src && dots!=filterImage(src,fx(Fx::Halftone,{9,0,0}),0));
    CHECK(dots!=filterImage(src,fx(Fx::Halftone,{9,15,20}),0));
    for (int y=0;y<src.height();++y) for (int x=0;x<src.width();++x)
        CHECK(qAlpha(dots.pixel(x,y))==qAlpha(src.pixel(x,y)));
    auto wave=fx(Fx::Turbulence,{8,6,-14,9,4,61,0,20,2,3});
    const auto first=filterImage(src,wave,0),second=filterImage(src,wave,4);
    CHECK(first!=src && first!=second);
    for (int f : {25,4,65,24,85}) CHECK(second==filterImage(src,wave,f));
    CHECK(first==filterImage(src,wave,21));
    wave.params[7].base=7;
    CHECK(first==filterImage(src,wave,7));
    wave.params[5].base=79;
    CHECK(first!=filterImage(src,wave,0));
    const auto staticNoise=filterImage(src,wave,0);
    wave.params[6].base=360;
    CHECK(staticNoise==filterImage(src,wave,0));
    wave.params[1].base=0;
    CHECK(src==filterImage(src,wave,0));
}
void edges() {
    auto src=raster(41,41);
    QPainter(&src).fillRect(15,15,11,11,Qt::red);
    auto stroke=fx(Fx::Stroke,{4,0,100});
    stroke.color=Qt::blue;
    const auto outer=filterImage(src,stroke,0);
    CHECK(outer.pixelColor(11,20)==Qt::blue && outer.pixelColor(15,20)==Qt::red);
    CHECK(!outer.pixel(10,20) && !outer.pixel(11,11));
    auto antialiased=src;
    antialiased.setPixelColor(14,20,QColor(255,0,0,96));
    auto rim=filterImage(antialiased,stroke,0);
    CHECK(rim.pixel(10,20)==qRgba(0,0,96,96));
    CHECK(rim.pixel(14,20)==qRgb(96,0,159));
    stroke.params[1].base=1;
    const auto middle=filterImage(src,stroke,0);
    CHECK(!middle.pixel(12,20) && middle.pixelColor(13,20)==Qt::blue);
    CHECK(middle.pixelColor(16,20)==Qt::blue && middle.pixelColor(17,20)==Qt::red);
    stroke.params[1].base=2;
    const auto inner=filterImage(src,stroke,0);
    CHECK(!inner.pixel(14,20) && inner.pixelColor(18,20)==Qt::blue && inner.pixelColor(19,20)==Qt::red);
    auto cast=fx(Fx::Shadow,{10,0,0,100,0});
    QTransform rotate;
    rotate.translate(2,5);
    rotate.rotate(90);
    const auto world=filterImage(src,cast,0,1,rotate);
    CHECK(world.pixelColor(30,20)==Qt::black && !world.pixel(20,30));
    CHECK(world.pixelColor(25,20)==Qt::red);
    cast.params[4].base=1;
    const auto local=filterImage(src,cast,0,1,rotate);
    CHECK(local.pixelColor(20,30)==Qt::black && !local.pixel(30,20));
    cast.params[2].base=6;
    cast.color=QColor(0,0,255,190);
    const auto soft=filterImage(src,cast,0,1,rotate);
    CHECK(qAlpha(soft.pixel(20,36))>0 && qAlpha(soft.pixel(20,36))<190);
    CHECK(qAlpha(soft.pixel(20,36))==qBlue(soft.pixel(20,36)));
}
void limits() {
    const auto src=ramp(),baseline=src.copy(),empty=raster(16,16);
    for (int i=0;i<int(Fx::Count);++i) {
        if (!spatialEffect(Fx(i)) || Fx(i)==Fx::Perspective || Fx(i)==Fx::Warp) continue;
        auto effect=makeEffect(Fx(i));
        CHECK(filterImage(empty,effect,3)==empty);
        effect.enabled=false;
        CHECK(filterImage(src,effect,3)==src);
        effect.enabled=true;
        for (double scale : {.5,1.,2.}) {
            valid(filterImage(src,effect,27,scale));
            const auto &ranges=fxParams(effect.type);
            for (int j=0;j<ranges.size();++j) effect.params[j].base=ranges[j].max;
            const auto peak=filterImage(src,effect,27,scale);
            CHECK(peak.size()==src.size());
            valid(peak);
        }
        CHECK(src==baseline);
    }
}
}
int main() {
    try {
        blurAndSharpen();
        color();
        patterns();
        edges();
        limits();
        std::cout<<"Image filters passed neutral, animated, boundary, alpha and repeatability checks\n";
    } catch (const std::exception &e) {
        std::cerr<<e.what()<<"\n";
        return 1;
    }
}
