#pragma once
#include <QPainterPath>
#include <QPolygonF>
#include <QString>
#include <optional>

namespace cel {
enum class FigureKind { Line, Arc, Rectangle, Square, Ellipse, Circle, Triangle, Polygon };
QString figureName(FigureKind kind);
bool closedFigure(FigureKind kind);
// The bend is a point on the arc. Omit it to preview the chord.
QPainterPath figurePath(FigureKind kind,QPointF start,QPointF end,std::optional<QPointF> bend={},
                        bool shift=false,int sides=6);
// One contour in artwork coordinates, including its corners and final point.
QPolygonF figureSamples(const QPainterPath &path,double step=2.);
}
