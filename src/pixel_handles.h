#pragma once
#include "transform.h"

namespace cel {
struct TransformActions;
enum class TransformMode { Normal, Free, Skew, Perspective };

// The pose lives in artwork pixels. The view includes both layer placement
// and canvas navigation, and maps *untransformed* artwork to widget points.
class PixelHandles {
public:
    PixelPose pose;
    TransformMode mode = TransformMode::Normal;
    bool snap = false;
    bool lockX = false, lockY = false;

    void reset(QRectF bounds);
    void paint(QPainter &, const QTransform &view) const;
    TransformActions actions(const QTransform &view, QRect viewport, bool clipped=false) const;
    Qt::CursorShape cursorAt(QPointF point, const QTransform &view) const;
    bool press(QPointF point, const QTransform &view, Qt::KeyboardModifiers);
    void move(QPointF point, const QTransform &view, Qt::KeyboardModifiers, bool final);
    bool cancel();
    bool dragging() const { return drag.part != Part::None; }
    bool moving() const { return drag.part == Part::Move; }

private:
    enum class Part { None, Move, Pivot, Scale, Edge, Skew, Perspective, Rotate };
    struct Grip {
        Part part = Part::None;
        int index = 0;
    };
    struct Geometry {
        QPolygonF box;
        QPointF pivot, knob;
        QPointF midpoint(int i) const { return (box[i] + box[(i + 1) % 4]) / 2.; }
        Grip hit(QPointF point, TransformMode mode) const;
    };
    Geometry geometry(const QTransform &view) const;
    void resize(QPointF position);
    void warp(QPointF delta);
    QRectF source;
    Grip drag;
    PixelPose initial;
    QPointF anchor;
};
} // namespace cel
