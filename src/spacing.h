#pragma once
#include <QColor>
#include <QPointF>
#include <QVector>

namespace cel {
// One planning layer per scene. Frame indices are inclusive and zero-based.
// Distance runs from 0 to 1 along the polyline, with an optional free offset.
enum class SpacingKind { Key, Breakdown, Inbetween };
struct SpacingPoint {
    int frame=0;
    double distance=0;
    SpacingKind kind=SpacingKind::Inbetween;
    QPointF offset{};
    bool operator==(const SpacingPoint &) const = default;
};
struct SpacingPath {
    int first=0,last=0;
    QVector<QPointF> line;
    QVector<SpacingPoint> points; // sorted, unique frames. Hold each until the next.
    bool operator==(const SpacingPath &) const = default;
};
struct SpacingGuide {
    QVector<SpacingPath> paths;
    bool visible=true,locked=false,labels=true;
    int opacity=85;
    QColor color=QColor("#55e3d0");
    bool operator==(const SpacingGuide &) const = default;
};
inline constexpr int MaxSpacingPaths=32, MaxSpacingVertices=2048, MaxSpacingPoints=4096;
} // namespace cel
