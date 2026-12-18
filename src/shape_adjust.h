#pragma once
#include "model.h"
#include "shape_assist.h"

namespace cel {
// Handle positions are hit tested in widget pixels. All edits and samples
// stay in the drawing's own space, including on a flipped or rotated canvas.
class ShapeAdjust {
public:
    ShapeAdjust(QPolygonF input,AssistedShape fit,QPointF pointer);
    AssistKind kind() const {return shape.kind;}
    const QPainterPath &path() const {return shape.path;}
    bool choose(AssistKind kind);
    bool makeEqual();
    bool holding() const {return drag==Hold;}
    bool dragging() const {return drag!=Idle;}
    bool press(QPointF screen,const QTransform &view);
    bool move(QPointF screen,const QTransform &view,bool shift);
    void release() {drag=Idle;}
    void paint(QPainter &,const QTransform &view) const;
    Stroke trace(const Stroke &source) const;
private:
    enum Drag { Idle,Hold,Move,Turn,Corner,Node };
    struct Handle {QPointF point;Drag type;int index=0;};
    QPolygonF raw;
    AssistedShape shape;
    double orientation=0;
    Drag drag=Idle;
    int node=0;
    QPointF start,pivot;
    QPainterPath base;
    double startAngle=0;
    bool boxShape() const;
    bool closed() const;
    void findOrientation();
    QVector<Handle> handles(const QTransform &view) const;
};
}
