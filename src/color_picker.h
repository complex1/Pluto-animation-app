#pragma once
#include <QColor>
#include <QImage>
#include <QTransform>

class QPainter;

namespace cel {
// Freeze the sampled pixels and mapping for one gesture. The loupe is an
// editor overlay and never feeds back into a sample or the exported artwork.
class ColorPicker {
public:
    bool begin(QImage image,const QTransform &imageToWidget,QPointF widgetPoint,
               QColor oldColor,bool secondary,int radius);
    void move(QPointF widgetPoint);
    void cancel();
    bool active() const {return !source.isNull();}
    bool secondary() const {return second;}
    QColor value() const {return sampled;}
    void paint(QPainter &p,QSize widgetSize) const;
private:
    QImage source;
    QTransform toImage;
    QPointF cursor;
    QPoint pixel;
    double rotation=0;
    bool flipped=false,second=false;
    int radius=0;
    QColor original,sampled;
};
}
