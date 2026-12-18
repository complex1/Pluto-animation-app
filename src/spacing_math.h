#pragma once
#include "spacing.h"

namespace cel {

// Fractions follow distance travelled, independently of pen sampling rate.
class SpacingCurve {
public:
    explicit SpacingCurve(const QVector<QPointF> &line);
    double length() const;
    QPointF at(double fraction) const;
    double nearest(QPointF pos) const;
    QPointF position(const SpacingPoint &) const;

private:
    QVector<QPointF> vertices;
    QVector<double> distances;
};

QVector<QPointF> simplifySpacingLine(const QVector<QPointF> &raw,double tolerance);
enum class SpacingEase { Linear, SlowIn, SlowOut, Smooth };
QVector<SpacingPoint> spaceEvenly(int first,int last,int step,SpacingEase ease);
// A point also owns held frames up to the next mark or the inclusive end.
int spacingIndexAt(const SpacingPath &,int frame);

} // namespace cel
