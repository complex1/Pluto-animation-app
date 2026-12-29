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
QVector<SpacingPoint> spaceEvenly(int first,int last,int step,SpacingEase ease,const EaseCurve &curve={});
int spacingHoldEnd(const SpacingPath &,int index);
// A point also owns held frames up to the next mark or the inclusive end.
int spacingIndexAt(const SpacingPath &,int frame);

} // namespace cel
