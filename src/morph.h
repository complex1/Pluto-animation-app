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
    EaseCurve curve{};
    bool operator==(const PointKey &) const = default;
};
inline QJsonArray pointTuple(int frame,const PointKey &key) {
    QJsonArray out{frame,key.value.x(),key.value.y(),int(key.ease)};
    const auto &c=key.curve;
    if (key.ease==Ease::Custom || c!=EaseCurve{}) out.append(c.encode());
    return out;
}
inline std::optional<PointKey> readPointTuple(const QJsonArray &tuple) {
    if (tuple.size()<4 || tuple.size()>5 || !tuple[1].isDouble() || !tuple[2].isDouble()) return {};
    PointKey result{{tuple[1].toDouble(),tuple[2].toDouble()},Ease(tuple[3].toInt(-1))};
    if (tuple.size()==5) {
        const auto c=EaseCurve::decode(tuple[4].toArray());
        if (!c) return {};
        result.curve=*c;
    } else if (result.ease==Ease::Custom) return {};
    return result;
}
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
