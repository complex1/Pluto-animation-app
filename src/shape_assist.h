#pragma once
#include <QPainterPath>
#include <QPolygonF>
#include <QString>
#include <optional>

namespace cel {
enum class AssistKind { Line, Curve, Polyline, Polygon, Rectangle, Ellipse };
struct AssistedShape {
    AssistKind kind;
    QPainterPath path;
};

// Input and fitted path share the same coordinate system. Closed paths
// follow the gesture's winding and begin near its first pressure sample.
std::optional<AssistedShape> recognizeShape(const QPolygonF &input,double minExtent=12.);
std::optional<AssistedShape> fitShape(const QPolygonF &input,AssistKind kind);
QString assistName(AssistKind kind);
}
