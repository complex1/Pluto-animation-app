#include "figure_paint.h"
#include "figure.h"
#include <QDebug>
#include <stdexcept>

using namespace cel;

namespace {
void check(bool ok,const char *why) {
    if (!ok) throw std::runtime_error(why);
}
const QVector<QTransform> identity{QTransform{}};
const QSize page(141,93);

QImage flattened(const Surface &surface) {
    QImage image(surface.size,QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    QPainter p(&image);
    surface.composite(p);
    p.end();
    return image;
}

void solids() {
    Surface dst{32,{},page};
    VectorShape shape;
    shape.path=figurePath(FigureKind::Rectangle,{18,12},{138,84});
    shape.width=4;
    shape.stroke=Qt::blue;
    shape.fill=Qt::yellow;
    check(paintFigure(dst,shape,{},identity,{},false),"filled outline");
    auto image=flattened(dst);
    check(image.pixel(17,48)==qRgb(0,0,255) && image.pixel(18,48)==qRgb(0,0,255) &&
          image.pixel(33,32)==qRgb(255,255,0) && image.pixel(140,43)==0,"fill, stroke and clipping");
    check(dst.tiles.last().size()==QSize(13,29),"partial corner tile");

    Surface sparse{32,{},page};
    shape.fill=Qt::transparent;
    shape.path=figurePath(FigureKind::Ellipse,{1.5,1.5},{138.5,91.5});
    shape.width=2.5;
    check(paintFigure(sparse,shape,{},identity,{},false),"ellipse");
    check(!sparse.tiles.contains(7),"hollow tile was allocated");
    image=flattened(sparse);
    bool fractional=false;
    for (int y=0;y<12;++y) {
        const int alpha=qAlpha(image.pixel(70,y));
        fractional|=alpha>0 && alpha<255;
    }
    check(fractional,"antialiased edge");
    shape.path=figurePath(FigureKind::Line,{-200,32},{-40,32});
    check(!paintFigure(sparse,shape,{},identity,{},false),"off-page stroke");
}

void selectionAndLock() {
    Surface dst{32,{},page};
    VectorShape shape;
    shape.path=figurePath(FigureKind::Rectangle,{10,10},{90,80});
    shape.fill=Qt::red;
    shape.stroke=Qt::white;
    shape.width=6;
    QImage mask(page,QImage::Format_Alpha8);
    mask.fill(0);
    check(!paintFigure(dst,shape,{},identity,mask,false) && dst.tiles.isEmpty(),"empty selection");
    check(!paintFigure(dst,shape,{},identity,{},true) && dst.tiles.isEmpty(),"empty alpha lock");
    mask.scanLine(30)[11]=128;
    mask.scanLine(30)[22]=64;
    check(paintFigure(dst,shape,{},identity,mask,false) && dst.tiles.size()==1,"sparse feather");
    const auto first=flattened(dst);
    check(qAlpha(first.pixel(11,30))==128 && qAlpha(first.pixel(22,30))==64 &&
          first.pixel(23,30)==0,"apply selection once across stroke and fill");
    shape.fill=shape.stroke=Qt::black;
    check(paintFigure(dst,shape,{},identity,{},true) && dst.tiles.size()==1,"locked recolor");
    const auto changed=flattened(dst);
    check(changed.pixel(11,30)==qRgba(0,0,0,128) && changed.pixel(22,30)==qRgba(0,0,0,64) &&
          changed.pixel(23,30)==0,"alpha lock preserves partial opacity");
    check(!paintFigure(dst,shape,{},identity,{},true),"locked no-op recorded");
    shape.stroke=Qt::transparent;
    shape.fill=QColor(255,255,255,128);
    auto linear=dst;
    Stroke ink;
    ink.linearBlend=true;
    check(paintFigure(dst,shape,{},identity,{},true) && paintFigure(linear,shape,ink,identity,{},true),
          "linear recolor");
    check(qRed(flattened(linear).pixel(11,30))>qRed(flattened(dst).pixel(11,30)),"linear light blend");
}

void brushes() {
    VectorShape shape;
    shape.path=figurePath(FigureKind::Arc,{14,65},{126,65},QPointF(70,20));
    shape.stroke=QColor(39,65,82,235);
    shape.width=12;
    for (const int preset:{2,7,9}) {
        Stroke ink;
        ink.width=shape.width;
        ink.color=shape.stroke;
        ink.secondary=Qt::cyan;
        ink.brush=defaultBrush(preset);
        ink.variant=333;
        Surface dst{32,{},page};
        QImage underlay(page,QImage::Format_ARGB32_Premultiplied);
        underlay.fill(QColor(238,128,54));
        dst.importImage(underlay);
        auto expected=dst;
        check(paintFigure(dst,shape,ink,identity,{},false),"custom outline");
        for (const auto &p:figureSamples(shape.path)) ink.points.append({0,p,1,0,0,{}});
        expected.replay(ink);
        check(flattened(dst)==flattened(expected),"brush result differs from normal dab replay");
    }
}

void symmetry() {
    const QVector<QTransform> mirror{QTransform{},QTransform(-1,0,0,1,page.width(),0)};
    VectorShape shape;
    shape.path=figurePath(FigureKind::Line,{15,40},{44,40});
    shape.stroke=Qt::red;
    shape.width=5;
    for (const int preset:{0,2,7,9}) {
        Surface dst{32,{},page};
        Stroke ink;
        ink.brush=defaultBrush(preset);
        check(paintFigure(dst,shape,ink,mirror,{},false),"mirrored line");
        const auto image=flattened(dst);
        bool left=false,right=false;
        for (int y=0;y<image.height();++y)
            for (int x=0;x<image.width()/2;++x) {
                left|=image.pixel(x,y)!=0;
                right|=image.pixel(image.width()-1-x,y)!=0;
            }
        check(left && right,"missing symmetry arm");
    }
}
}

int main() {
    try {
        solids();
        selectionAndLock();
        brushes();
        symmetry();
    } catch (const std::exception &e) {
        qCritical("%s",e.what());
        return 1;
    }
    return 0;
}
