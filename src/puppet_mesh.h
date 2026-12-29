#pragma once
#include "mesh.h"
#include <optional>

namespace cel {
enum class PuppetGrid { Triangles, Rectangles };
inline constexpr int MaxPuppetPins=64;
struct PuppetPin {
    QPointF rest,position;
    double angle=0; // Additional clockwise rotation, degrees.
    bool operator==(const PuppetPin &) const = default;
};

struct PuppetBasis {
    QVector<QPointF> posed;
    QVector<PuppetPin> pins;
};

struct PuppetMesh {
    Mesh mesh; // Rest geometry, in absolute artwork pixels.
    QVector<QPointF> posed;
    QVector<std::array<int,2>> edges; // Visible edges omit rectangular diagonals.
    QVector<int> anchors; // Pin index -> exact vertex in mesh.
    QVector<QVector<double>> weights; // Inverse fourth powers of mesh distances for each vertex.
    PuppetBasis basis;
};

// Capture a pose before inserting a pin. Keep this with undo history, clearing
// it when topology or the list of pins changes again.
PuppetBasis puppetBasis(const PuppetMesh &previous,const QVector<PuppetPin> &pinsIncludingNew);
// origin is the artwork coordinate of the upper-left corner of pixels, including
// any transparent border. The input may also be an Alpha8 selection mask.
PuppetMesh solvePuppet(const QImage &pixels,QPoint origin,PuppetGrid grid,int density,
                       int expansion,const QVector<PuppetPin> &pins,const PuppetBasis &basis={});
// A repainted source can shrink around pins that already carry animation.
// Preserve their rest coordinates without adding ink to the texture.
PuppetMesh solveAnimatedPuppet(const QImage &pixels,QPoint origin,PuppetGrid grid,int density,
                              int expansion,const QVector<PuppetPin> &pins);
// Cheap update during drag. Requires the same rest points, in the same order.
bool posePuppet(PuppetMesh &mesh,const QVector<PuppetPin> &pins);
std::optional<QPointF> puppetRestAt(const PuppetMesh &mesh,QPointF point);
}
