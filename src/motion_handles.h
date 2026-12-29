#pragma once
#include "session.h"
#include <QCache>

namespace cel {

// Pointer edits are measured in the parent's coordinates. The document stays
// immutable through a drag, including the drawing tiles and the undo history.
class MotionHandles {
public:
    bool dragging() const { return drag.has_value(); }
    void cancel();
    Qt::CursorShape cursor(const Session &s, const QTransform &view, QPointF point) const;
    void paint(QPainter &p, const Session &s, const QTransform &view) const;
    bool begin(const Session &s, const QTransform &view, QPointF point);
    void move(const Session &s, QPointF point, bool snap, bool autoKey, bool anchorFirst,int axis=0);
    const Document *preview(const Session &s) const { return staged && current(s) ? &*staged : nullptr; }
    bool commit(Session &s, QString &error);
    int channel() const { return property; }
    QRectF bounds(const Document &doc, int row, int frame) const;
    QRect ink(const Surface &surface) const;

private:
    enum class Part { Move, Pivot, Rotate, Scale, Width, Height, Outgoing, Incoming };
    struct Geometry {
        QPolygonF corners;
        QPointF pivot, knob;
        QPolygonF curve;
        Part hit(QPointF point) const;
    };
    struct Drag {
        Part part;
        int row, layerId, frame;
        quint64 version;
        QTransform screenToParent;
        QPointF anchor, last;
        double angle = 0;
        int art=-1;
    };
    std::optional<Drag> drag;
    std::optional<Document> staged;
    int property = PositionX;
    // Alpha bounds don't change as keys move. A painted tile receives a new
    // QImage cacheKey, so live edits invalidate only that tile's extents.
    mutable QCache<qint64,QRect> extents{2048};
    Geometry geometry(const Document &doc, int row, int frame, const QTransform &view) const;
    bool current(const Session &s) const;
};
}
