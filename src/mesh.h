#pragma once
#include "morph.h"
#include <QImage>
#include <array>

namespace cel {
inline constexpr int MaxMeshVertices=4096, MaxMeshTriangles=8192;
using Triangle=std::array<int,3>;
struct Mesh {
    // Positions in the source layer's pixel coordinates. Offset tracks are
    // displacements, so adjusting a rest point preserves the pose deltas.
    QVector<QPointF> vertices;
    QVector<Triangle> triangles;
    QMap<int,PointTrack> offsets;
    bool operator==(const Mesh &) const = default;
};

// Columns and rows count cells. Vertex indices run left to right, top to bottom.
Mesh gridMesh(QRectF bounds,int columns,int rows);
// Keep authored tracks at their rest positions and sample the earlier field
// at new grid vertices. Returns no value if this cannot be done losslessly
// for existing keys within the vertex, triangle and key budgets.
std::optional<Mesh> regenerateMesh(const Mesh &,QRectF bounds,int columns,int rows);
QVector<QPointF> meshPose(const Mesh &,int frame);
QImage warpMesh(const QImage &source,const Mesh &,const QVector<QPointF> &dest,QSize output);
bool validMesh(const Mesh &);
QJsonObject encodeMesh(const Mesh &);
std::optional<Mesh> decodeMesh(const QJsonObject &);
QVector<int> meshFrames(const Mesh &);
}
