#pragma once
#include <QColor>
#include <QImage>
#include <QPainterPath>

namespace cel {
struct SelectionOptions {
    enum class Shape { Rectangle, Ellipse, Freehand, Polygon, Wand };
    enum class Operation { Replace, Add, Subtract, Intersect };
    Shape shape = Shape::Rectangle;
    Operation operation = Operation::Replace;
    int feather = 0;
};

struct WandOptions {
    int tolerance = 24;
    bool contiguous = true;
    bool visible = true;
};

// Selection and preview masks belong to the view, never to an exported frame.
struct PixelSelection {
    // Simple geometry can use a smooth path. Mixed and wand selections use
    // the coverage itself, including holes and disconnected islands.
    QPainterPath outline;
    QImage mask;
    void apply(QSize size, const QPainterPath &path, SelectionOptions::Operation op, int feather);
    void combine(const QImage &coverage, SelectionOptions::Operation op);
    void invert(QSize size);
    void paintOverlay(QPainter &painter, QColor edge = Qt::black, bool dimOutside = true) const;
};
}
