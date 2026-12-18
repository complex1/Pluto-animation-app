#include "color_picker.h"
#include <QApplication>
#include <QPainter>
#include <iostream>
#include <stdexcept>

using namespace cel;

namespace {
void check(bool passed,const char *reason) {
    if (!passed) throw std::runtime_error(reason);
}

void sampling() {
    QImage source(7,7,QImage::Format_ARGB32_Premultiplied);
    source.fill(Qt::transparent);
    source.setPixelColor(3,3,Qt::red);
    source.setPixelColor(4,3,QColor(0,0,255,128));
    source.setPixelColor(1,3,Qt::green);
    ColorPicker picker;
    check(!picker.active() && !picker.value().isValid(),"picker should start idle");
    check(!picker.begin({}, {},{0,0},Qt::blue,false,1),"null source");
    check(!picker.begin(source,QTransform::fromScale(1,0),{2,0},Qt::blue,false,1),"singular mapping");
    check(!picker.begin(source,{}, {-.001,2},Qt::blue,false,0),"left edge outside");
    check(!picker.begin(source,{}, {1,7},Qt::blue,false,1),"bottom edge outside");
    check(picker.begin(source,{}, {.2,.3},Qt::red,true,0),"transparent drag start");
    check(picker.secondary() && !picker.value().isValid(),"transparent sample should leave ink untouched");
    picker.move({4.2,3.8});
    check(picker.value()==source.pixelColor(4,3),"one translucent pixel");
    picker.move({7,3.8});
    check(picker.active() && !picker.value().isValid(),"off-canvas drag");
    picker.move({3.99,3.99});
    check(picker.value()==QColor(Qt::red),"re-entry");
    picker.cancel();
    picker.move({3.1,3.4});
    check(!picker.active() && !picker.value().isValid(),"cancel should discard sample");

    check(picker.begin(source,{}, {3.5,3.5},Qt::yellow,false,1),"3x3 begin");
    check(picker.value()==QColor(170,0,85,43),"3x3 alpha-weighted average");
    check(picker.begin(source,{}, {3,3},Qt::yellow,false,2),"5x5 begin");
    check(picker.value()==QColor(102,102,51,26),"5x5 alpha-weighted average");
    source.fill(Qt::red);
    source.setPixelColor(1,1,Qt::blue);
    check(picker.begin(source,{}, {.05,.05},Qt::black,false,1),"corner begin");
    check(picker.value()==QColor(191,0,64),"corner average uses only available pixels");
}

void mapping() {
    const auto transform=QTransform().translate(370.12,87.3).rotate(31).scale(-3.5,1.75);
    QImage source(23,17,QImage::Format_RGB32);
    source.fill(Qt::green);
    source.setPixelColor(11,5,Qt::cyan);
    ColorPicker picker;
    check(picker.begin(source,transform,transform.map(QPointF(11.8,5.4)),Qt::white,false,0),
          "transformed start");
    check(picker.value()==QColor(Qt::cyan),"rotation, zoom and horizontal flip");
    source.fill(Qt::magenta);
    picker.move(transform.map(QPointF(0.4,10.9)));
    check(picker.value()==QColor(Qt::green),"sampled source changed during drag");
    check(!picker.begin(source,{}, {0,-3},Qt::white,false,0) && !picker.active(),"invalid restart");
}

void loupe() {
    QImage source(17,17,QImage::Format_ARGB32_Premultiplied);
    source.fill(QColor("#17b196"));
    const auto old=QColor("#f87460");
    const QSize size(620,380);
    for (const auto point:{QPointF(8,8),QPointF(609,8),QPointF(8,369),QPointF(609,369)}) {
        auto map=QTransform().translate(point.x(),point.y()).rotate(23).scale(3,-3).translate(-8.5,-8.5);
        ColorPicker picker;
        check(picker.begin(source,map,point,old,true,1),"start loupe");
        QImage overlay(size,source.format());
        overlay.fill(Qt::transparent);
        QPainter painter(&overlay);
        painter.setRenderHint(QPainter::SmoothPixmapTransform);
        painter.setPen(Qt::blue);
        picker.paint(painter,size);
        check(painter.pen().color()==QColor(Qt::blue) && painter.transform().isIdentity() &&
              painter.testRenderHint(QPainter::SmoothPixmapTransform) && !painter.hasClipping(),
              "loupe leaked drawing state");
        painter.end();
        check(overlay.pixel(point.toPoint())==0,"loupe overlaps pointer");
        int before=0,after=0;
        for (int y=0;y<overlay.height();++y) {
            const auto *line=reinterpret_cast<const QRgb *>(overlay.constScanLine(y));
            for (int x=0;x<overlay.width();++x) {
                if (!line[x]) continue;
                check(x && y && x+1<overlay.width() && y+1<overlay.height(),"loupe clipped by widget edge");
                if (line[x]==old.rgba()) ++before;
                if (line[x]==picker.value().rgba()) ++after;
            }
        }
        check(before>1200 && after>1200,"previous and sampled chips missing");
    }
}
}

int main(int argc,char **argv) {
    QApplication app(argc,argv);
    try {
        sampling();
        mapping();
        loupe();
        std::cout<<"Picker sampling, opacity, edge clipping, transforms, cancellation and loupe passed\n";
    } catch (const std::exception &error) {
        std::cerr<<error.what()<<'\n';
        return 1;
    }
    return 0;
}
