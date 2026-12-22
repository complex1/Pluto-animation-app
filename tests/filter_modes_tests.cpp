#include "effects.h"
#include <QPainter>
#include <iostream>
#include <stdexcept>

using namespace cel;
namespace {
#define CHECK(expr) do {if (!(expr)) throw std::runtime_error("Line "+std::to_string(__LINE__)+" " #expr);} while (false)
QImage canvas(int width=96,int height=80) {
    QImage image(width,height,QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    return image;
}
Effect settings(Fx type,std::initializer_list<double> values) {
    auto effect=makeEffect(type);
    CHECK(values.size()<=size_t(effect.params.size()));
    int index=0;
    for (double n:values) effect.params[index++].base=n;
    return effect;
}
void chromaticity() {
    auto src=canvas(8,1);
    src.setPixelColor(0,0,Qt::black);
    src.setPixelColor(1,0,Qt::white);
    src.setPixelColor(2,0,QColor(122,122,122,80));
    src.setPixelColor(3,0,QColor(0,36,0));
    src.setPixelColor(4,0,Qt::green);
    src.setPixelColor(5,0,QColor(24,255,0));
    src.setPixelColor(6,0,Qt::blue);
    auto key=settings(Fx::Chroma,{0,0,0});
    const auto greens=filterImage(src,key,0);
    CHECK(!greens.pixel(3,0) && !greens.pixel(4,0));
    CHECK(greens.pixel(5,0)==src.pixel(5,0));
    key.params[1].base=15;
    const auto feather=filterImage(src,key,0);
    CHECK(qAlpha(feather.pixel(5,0))>0 && qAlpha(feather.pixel(5,0))<255);
    CHECK(feather.pixel(6,0)==src.pixel(6,0));
    key.params[1].base=0;
    key.params[2].base=1;
    const auto classic=filterImage(src,key,0);
    CHECK(classic.pixel(3,0)==src.pixel(3,0) && !classic.pixel(4,0));
    key.params[2].base=0;
    key.color=Qt::black;
    const auto grey=filterImage(src,key,0);
    CHECK(!grey.pixel(0,0) && !grey.pixel(1,0) && !grey.pixel(2,0));
    CHECK(grey.pixel(3,0)==src.pixel(3,0) && grey.pixel(6,0)==src.pixel(6,0));
    key.color=Qt::white;
    CHECK(grey==filterImage(src,key,0));
    key.color=QColor(44,44,44);
    CHECK(grey==filterImage(src,key,0));
}
void patterns() {
    auto src=canvas();
    QPainter p(&src);
    p.fillRect(28,23,20,16,Qt::red);
    p.fillRect(48,23,20,16,Qt::blue);
    p.end();
    auto grid=settings(Fx::Pixelate,{8,50,50,1});
    const auto centered=filterImage(src,grid,0);
    CHECK(centered.pixelColor(44,31)==QColor(128,0,128));
    CHECK(centered.pixel(44,31)==centered.pixel(51,31));
    CHECK(centered==filterImage(src,settings(Fx::Pixelate,{8,44,27,0}),0));
    grid.params[1].base=70;
    CHECK(centered==filterImage(src,grid,0));
    grid.params[1].base=0;
    CHECK(centered!=filterImage(src,grid,0));
    grid.params[1].base=50;
    grid.params[0].keys={{0,Key{8}},{12,Key{12}}};
    const auto bigger=filterImage(src,grid,12);
    CHECK(bigger.pixelColor(48,31)==QColor(128,0,128) && bigger!=centered);
    auto dots=settings(Fx::Halftone,{12,30,0,0});
    const auto monochrome=filterImage(src,dots,0);
    dots.params[3].base=1;
    const auto color=filterImage(src,dots,0);
    CHECK(monochrome!=color);
    for (int y=0;y<src.height();++y) for (int x=0;x<src.width();++x) {
        const auto value=monochrome.pixel(x,y);
        CHECK(qRed(value)==qGreen(value) && qRed(value)==qBlue(value));
        CHECK(qAlpha(value)==qAlpha(src.pixel(x,y)));
    }
}
void strokes() {
    auto src=canvas();
    QPainter(&src).fillRect(28,23,40,16,Qt::blue);
    auto stroke=settings(Fx::Stroke,{4,0,100,1});
    const auto soft=filterImage(src,stroke,0);
    CHECK(qAlpha(soft.pixel(25,19))>0 && qAlpha(soft.pixel(25,19))<255);
    stroke.params[3].base=2;
    const auto classic=filterImage(src,stroke,0);
    CHECK(!classic.pixel(25,19) && classic.pixelColor(24,32)==Qt::black);
    stroke.params[3].base=0;
    const auto hard=filterImage(src,stroke,0);
    CHECK(!hard.pixel(25,20) && qAlpha(soft.pixel(25,20))>0);
    for (int y=0;y<hard.height();++y) for (int x=0;x<hard.width();++x)
        CHECK(qAlpha(hard.pixel(x,y))==0 || qAlpha(hard.pixel(x,y))==255);
    stroke.params[2].base=50;
    CHECK(qAlpha(filterImage(src,stroke,0).pixel(24,32))==128);
}
void shadows() {
    auto src=canvas(144,120);
    QPainter(&src).fillRect(24,44,24,24,Qt::blue);
    const auto doubled=QTransform::fromScale(2,2);
    auto fx=settings(Fx::Shadow,{24,0,6,100,1,1});
    const auto scaled=filterImage(src,fx,0,1,doubled);
    auto world=settings(Fx::Shadow,{48,0,12,100,0,1});
    CHECK(scaled==filterImage(src,world,0,1,doubled));
    CHECK(scaled==filterImage(src,world,0));
    fx.params[5].base=0;
    const auto fixed=filterImage(src,fx,0,1,doubled);
    world.params[2].base=6;
    CHECK(fixed==filterImage(src,world,0) && fixed!=scaled);
    fx.params[5].base=1;
    const auto stretched=filterImage(src,fx,0,1,QTransform::fromScale(2,1));
    CHECK(stretched!=fixed && stretched!=scaled);
    CHECK(qAlpha(stretched.pixel(66,56))>qAlpha(fixed.pixel(66,56)));
    CHECK(qAlpha(stretched.pixel(84,38))<qAlpha(scaled.pixel(84,38)));
    CHECK(scaled==filterImage(src,fx,0,2,doubled));
}
void animatedColors() {
    auto src=canvas();
    QPainter(&src).fillRect(28,23,24,24,Qt::red);
    for (auto type:{Fx::Stroke,Fx::Shadow,Fx::Chroma}) {
        auto fx=makeEffect(type);
        fx.colorKeys={{0,{Qt::red}},{10,{QColor(0,0,255,153)}}};
        const auto first=filterImage(src,fx,0),middle=filterImage(src,fx,5),last=filterImage(src,fx,10);
        CHECK(first!=last);
        fx.colorKeys.clear();
        fx.color=QColor(128,0,128,204);
        CHECK(middle==filterImage(src,fx,5));
    }
}
void lineBoil() {
    auto src=canvas();
    QPainter pen(&src);
    pen.setRenderHint(QPainter::Antialiasing);
    pen.setPen(QPen(QColor(35,60,100,180),3));
    pen.drawEllipse(QRect(18,12,60,54));
    pen.end();
    auto boil=makeEffect(Fx::LineBoil);
    const auto at=[&](int f,double scale=1.){return filterImage(src,boil,f,scale);};
    const auto a=at(0),b=at(2),c=at(4);
    CHECK(a!=src && a!=b && b!=c && c!=a);
    CHECK(a==at(1) && b==at(3) && c==at(5) && a==at(6) && c==at(605));
    CHECK(!a.pixel(0,0) && !a.pixel(48,39));
    // Pixel distances scale with the output resolution. Timing does not.
    auto scaled=at(2,.5);
    boil.params[0].base=1;
    boil.params[1].base=12;
    CHECK(scaled==at(2) && scaled!=b);
    boil.params[2].base=3;
    boil.params[3].base=4;
    CHECK(at(0)==at(2) && at(3)==scaled && at(0)!=at(6) && at(0)==at(12));
    boil.params[4].base+=1;
    CHECK(at(3)!=scaled && at(3)==at(15));
    boil.params[0].keys={{0,Key{0}},{12,Key{3}}};
    CHECK(at(0)==src && at(12)!=src);
    CHECK(decodeEffects(encodeEffects({boil}))==Effects{boil});
    boil.params[2].base=0;
    CHECK(!decodeEffects(encodeEffects({boil})));
}
void evolution() {
    auto src=canvas();
    for (int y=0;y<src.height();++y)
        for (int x=0;x<src.width();++x) src.setPixelColor(x,y,QColor(x*2,y*3,255));
    auto wave=settings(Fx::Turbulence,{12,7,0,0,3,41,0,0,1,1,4,3});
    auto at=[&](int f){return filterImage(src,wave,f);};
    const auto a=at(0),b=at(4),c=at(8);
    CHECK(a!=b && b!=c && a!=c && a==at(3) && c==at(11) && a==at(12));
    CHECK(b==at(124) && c==at(800));
    wave.params[9].base=2;
    CHECK(at(2)!=a && at(2)!=b && at(4)==b);
    CHECK(at(10)==at(22) && at(11)==at(23) && at(12)==a && at(13)==at(1));
    const auto midway=at(10);
    wave.params[9].base=0;
    CHECK(at(0)==at(2) && at(2)==at(900));
    wave.params[6].base=-.5;
    CHECK(at(0)==midway);
    wave.params[6].base=0;
    wave.params[10].base=0;
    wave.params[9].base=2;
    CHECK(at(900)==a);
    wave.params[10].base=4;
    wave.params[11].base=0;
    CHECK(at(12)!=at(0) && at(4000)!=at(0));
    wave.params[1].base=-7;
    const auto reverse=at(0);
    CHECK(reverse!=a && reverse!=src);
    for (int y=16;y<64;++y) for (int x=16;x<80;++x) {
        CHECK(std::abs(qRed(a.pixel(x,y))+qRed(reverse.pixel(x,y))-2*qRed(src.pixel(x,y)))<=1);
        CHECK(std::abs(qGreen(a.pixel(x,y))+qGreen(reverse.pixel(x,y))-2*qGreen(src.pixel(x,y)))<=1);
    }
    wave.params[9].base=3;
    wave.params[7].base=20;
    wave.params[8].base=2;
    CHECK(at(0)==at(21) && at(4)==at(25) && at(0)!=at(4));
}
}
int main() {
    try {
        chromaticity();
        patterns();
        strokes();
        shadows();
        animatedColors();
        lineBoil();
        evolution();
        std::cout<<"Chromaticity, relative pixel grid, black dots, stroke smoothing, local blur, color keys and line boil passed\n";
    } catch (const std::exception &e) {
        std::cerr<<e.what()<<'\n';
        return 1;
    }
}
