#pragma once
#include <QColor>
#include <QJsonObject>
#include <QPainter>
#include <QPainterPath>
#include <QVector>
#include <optional>

namespace cel {
inline constexpr int MaxVectorShapes=1024, MaxVectorElements=32768;
inline constexpr int MaxGradientStops=32;
struct Gradient {
    bool radial=false;
    QPointF start,end;
    QColor first,last;
    // The two endpoints stay at 0 and 1. Interior offsets strictly increase.
    QGradientStops stops{};
    QGradient::Spread spread=QGradient::PadSpread;
    bool conical=false;
    QGradientStops colors() const {
        auto all=stops;
        all.prepend({0.,first});
        all.append({1.,last});
        return all;
    }
    bool operator==(const Gradient &) const = default;
};
struct VectorShape {
    QPainterPath path;
    QColor fill=Qt::transparent,stroke=Qt::black;
    double width=4;
    Qt::PenCapStyle cap=Qt::RoundCap;
    Qt::PenJoinStyle join=Qt::RoundJoin;
    std::optional<Gradient> gradient{};
    bool operator==(const VectorShape &) const = default;
};
struct VectorArt {
    QVector<VectorShape> shapes;
    bool operator==(const VectorArt &) const = default;
};
bool validVector(const VectorArt &);
void drawVector(QPainter &,const VectorArt &,double progress=1.);
QRectF vectorBounds(const VectorArt &);
QJsonObject encodeVector(const VectorArt &);
std::optional<VectorArt> decodeVector(const QJsonObject &);

// A duration of zero means an instant cut at the start frame.
// A longer interval includes both the empty and completed endpoints.
struct Reveal {
    int start=0, duration=0;
    bool reverse=false, smooth=true;
    bool operator==(const Reveal &) const = default;
    double at(int frame) const;
};
}
