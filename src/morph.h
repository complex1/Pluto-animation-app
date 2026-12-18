#pragma once
#include "graphics.h"
#include "motion.h"
#include <QJsonArray>
#include <QSet>

namespace cel {
// A path element is an anchor or one of the two control points of a cubic.
// Only elements that move need tracks. Styles remain attached to the path.
using PointId = QPair<int,int>; // shape index, QPainterPath element index
struct PointKey {
    QPointF value;
    Ease ease=Ease::EaseInOut;
    bool operator==(const PointKey &) const = default;
};
using PointTrack = QMap<int,PointKey>;
using Morph = QMap<PointId,PointTrack>;
inline constexpr int MaxPointKeys=65536;
QPointF pointAt(const PointTrack &,int frame);
VectorArt morphArt(VectorArt art,const Morph &,int frame);
QVector<int> morphFrames(const Morph &);
bool validMorph(const VectorArt &,const Morph &);
QJsonArray encodeMorph(const Morph &);
std::optional<Morph> decodeMorph(const VectorArt &,const QJsonArray &);
}
