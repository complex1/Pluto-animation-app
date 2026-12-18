#pragma once

#include <QSize>
#include <QTransform>
#include <QVector>

class QPainter;

namespace cel {
enum class SymmetryMode { Vertical, Horizontal, Dual, Mirror, Rotation, Kaleidoscope, Octagon };
struct Symmetry {
    bool enabled=false, visible=true;
    SymmetryMode mode=SymmetryMode::Vertical;
    QPointF center{.5,.5}; // Page fractions. Evaluate rotations in stage pixels.
    double angle=0;       // Clockwise degrees from the upward vertical.
    int sectors=6;
    bool operator==(const Symmetry &) const = default;
    double axisDegrees() const;
    int rotationCount() const;
};

// Always includes the original (identity) first. Hiding axes affects only
// the editor overlay, never the generated strokes.
QVector<QTransform> symmetryTransforms(const Symmetry &,QSize page);
void drawSymmetry(QPainter &,const Symmetry &,QSize page);
} // namespace cel
