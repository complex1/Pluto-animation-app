#include "color_picker.h"
#include "ui_theme.h"
#include <QPainter>
#include <QPainterPath>
#include <algorithm>
#include <cmath>
#include <utility>

namespace cel {
namespace {
QColor average(const QImage &image,QPoint center,int radius) {
    if (!radius) {
        auto color=image.pixelColor(center);
        return color.alpha() ? color : QColor{};
    }
    const QRect region=QRect(center, QSize(1,1)).adjusted(-radius,-radius,radius,radius)
                        .intersected(image.rect());
    // Premultiplied samples already carry the appropriate alpha weight.
    // Unpremultiply once after the sum to keep translucent edges bright.
    int r=0,g=0,b=0,a=0;
    for (int y=region.top();y<=region.bottom();++y) {
        const auto *row=reinterpret_cast<const QRgb *>(image.constScanLine(y));
        for (int x=region.left();x<=region.right();++x) {
            r+=qRed(row[x]);g+=qGreen(row[x]);b+=qBlue(row[x]);a+=qAlpha(row[x]);
        }
    }
    const int count=region.width()*region.height();
    const int opacity=(a+count/2)/count;
    if (!opacity) return {};
    return {(255*r+a/2)/a,(255*g+a/2)/a,(255*b+a/2)/a,opacity};
}

void checker(QPainter &p,QRect rect) {
    p.fillRect(rect,QColor("#c8cad2"));
    for (int y=0;y<rect.height();y+=5)
        for (int x=y%10 ? 0 : 5;x<rect.width();x+=10)
            p.fillRect(QRect(rect.topLeft()+QPoint(x,y),QSize(5,5)).intersected(rect),QColor("#9397a5"));
}

void chip(QPainter &p,QRect rect,QColor color) {
    QPainterPath shape;
    shape.addRoundedRect(rect,5,5);
    p.save();
    p.setClipPath(shape,Qt::IntersectClip);
    if (!color.isValid() || color.alpha()!=255) checker(p,rect);
    if (color.isValid()) p.fillRect(rect,color);
    p.restore();
    p.strokePath(shape,QPen(QColor(255,255,255,55),1));
}
}

bool ColorPicker::begin(QImage image,const QTransform &imageToWidget,QPointF widgetPoint,
                        QColor oldColor,bool secondary,int sampleRadius) {
    cancel();
    bool ok=false;
    toImage=imageToWidget.inverted(&ok);
    if (!ok || image.isNull()) return false;
    source=std::move(image).convertToFormat(QImage::Format_ARGB32_Premultiplied);
    if (source.isNull()) return false;
    rotation=qRadiansToDegrees(std::atan2(imageToWidget.m12(),imageToWidget.m11()));
    flipped=imageToWidget.determinant()<0;
    original=oldColor;
    second=secondary;
    radius=std::clamp(sampleRadius,0,2);
    move(widgetPoint);
    if (!source.rect().contains(pixel)) cancel();
    return active();
}

void ColorPicker::move(QPointF widgetPoint) {
    if (!active()) return;
    cursor=widgetPoint;
    const auto point=toImage.map(cursor);
    pixel={-1,-1};
    sampled=QColor{};
    if (!(point.x()>=0 && point.y()>=0 && point.x()<source.width() && point.y()<source.height())) return;
    pixel={int(point.x()),int(point.y())};
    sampled=average(source,pixel,radius);
}

void ColorPicker::cancel() {
    source={};
    sampled=QColor{};
    second=false;
}

void ColorPicker::paint(QPainter &p,QSize widgetSize,bool allVisible) const {
    if (!active() || widgetSize.isEmpty()) return;
    constexpr int width=252,height=150,margin=8,gap=24;
    const int w=widgetSize.width(),h=widgetSize.height();
    const double roomX=std::max(cursor.x(),w-cursor.x())-gap-margin;
    const double roomY=std::max(cursor.y(),h-cursor.y())-gap-margin;
    // Place the card in a free quadrant, sliding along an edge if necessary.
    const double scale=std::min({1.,double(w-2*margin)/width,double(h-2*margin)/height,
                                 std::max(roomX/width,roomY/height)});
    if (scale<.25) return;
    const double x=cursor.x()+gap+width*scale<=w-margin ? cursor.x()+gap : cursor.x()-gap-width*scale;
    const double y=cursor.y()-gap-height*scale>=margin ? cursor.y()-gap-height*scale : cursor.y()+gap;
    p.save();
    p.translate(std::clamp(x,double(margin),w-margin-width*scale),
                std::clamp(y,double(margin),h-margin-height*scale));
    p.scale(scale,scale);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(6,8,16,65));
    p.drawRoundedRect(QRectF(-2,1,width+4,height+4),14,14);
    p.setPen(QPen(QColor(ui::line),1));
    p.setBrush(QColor(ui::bg));
    p.drawRoundedRect(QRectF(0,0,width,height),12,12);

    const QRect field(12,12,110,110);
    QPainterPath clip;
    clip.addRoundedRect(field,6,6);
    p.save();
    p.setClipPath(clip,Qt::IntersectClip);
    p.fillRect(field,QColor(ui::bar));
    const bool inside=source.rect().contains(pixel);
    if (inside) {
        // Retain the canvas orientation but give each source pixel an even,
        // readable size at any zoom. Limit reads to the visible neighborhood.
        p.translate(QRectF(field).center());
        p.rotate(rotation);
        if (flipped) p.scale(1,-1);
        p.setRenderHint(QPainter::SmoothPixmapTransform,false);
        p.setRenderHint(QPainter::Antialiasing,false);
        const QRect around(pixel.x()-8,pixel.y()-8,17,17);
        const auto part=around.intersected(source.rect());
        const QRect cells((part.x()-pixel.x())*10-5,(part.y()-pixel.y())*10-5,
                          part.width()*10,part.height()*10);
        checker(p,cells);
        p.drawImage(cells,source,part);
        p.setPen(QPen(QColor(15,16,26,70),1));
        for (int x=cells.left();x<=cells.right();x+=10) p.drawLine(x,cells.top(),x,cells.bottom());
        for (int y=cells.top();y<=cells.bottom();y+=10) p.drawLine(cells.left(),y,cells.right(),y);
        const QRect aperture=QRect(pixel,QSize(1,1)).adjusted(-radius,-radius,radius,radius)
                              .intersected(part).translated(-pixel);
        const QRectF box(aperture.x()*10-5,aperture.y()*10-5,aperture.width()*10,aperture.height()*10);
        p.setRenderHint(QPainter::Antialiasing);
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(QColor(ui::well),3.5));
        p.drawRect(box);
        p.setPen(QPen(Qt::white,1.5));
        p.drawRect(box);
    }
    p.restore();
    p.strokePath(clip,QPen(QColor(255,255,255,65),1));
    auto label=[&](QRect rect,QString text,QColor color,int px,Qt::Alignment flags,bool strong=false) {
        auto font=p.font();
        font.setPixelSize(px);
        font.setWeight(strong ? QFont::DemiBold : QFont::Normal);
        p.setFont(font);
        p.setPen(color);
        p.drawText(rect,Qt::AlignVCenter|flags,text);
    };
    const QColor muted(ui::muted),bright(ui::text),accent(ui::accent);
    label({10,124,114,22},allVisible?"All visible":"Active artwork",bright,11,Qt::AlignHCenter,true);
    label({135,10,72,20},second ? "Secondary" : "Primary",accent,12,Qt::AlignLeft,true);
    label({200,10,40,20},QString("%1×%1").arg(radius*2+1),muted,12,Qt::AlignRight);
    chip(p,{135,36,50,38},original);
    chip(p,{190,36,50,38},sampled);
    label({135,76,50,18},"Before",muted,11,Qt::AlignHCenter);
    label({190,76,50,18},"Sample",muted,11,Qt::AlignHCenter);
    if (sampled.isValid()) {
        label({135,99,72,24},sampled.name().toUpper(),bright,14,Qt::AlignLeft,true);
        label({201,99,39,24},QString::number(qRound(sampled.alphaF()*100))+"%",muted,12,Qt::AlignRight);
    } else label({135,99,105,24},inside ? "Transparent" : "Off canvas",muted,13,Qt::AlignLeft);
    p.restore();
}
}
