#pragma once

#include <QPointF>
#include <QSize>
#include <QVector>

class QPainter;

namespace cel {
enum class RulerKind { Straight, Curve, Ellipse, Parallel, Measure, Rectangle };
struct Ruler {
    RulerKind kind=RulerKind::Straight;
    // Absolute stage pixels. Curve control = C. Ellipse center = A, with
    // radius handles B and C. The B axis controls the ellipse rotation.
    QPointF a,b,c;
    bool visible=true, assist=true;
    bool operator==(const Ruler &) const = default;
};
using Rulers=QVector<Ruler>;

Ruler makeRuler(RulerKind kind,QSize page,int index=0);
bool validRuler(const Ruler &r);
void drawRulers(QPainter &,const Rulers &,QSize page,int selected=-1,bool handles=false);

// Choose once on press, then project every sample, including the first.
// Tolerances are in stage pixels. A negative index means no match.
int snapRuler(const Rulers &,QPointF start,double tolerance);
QPointF rulerPoint(const Ruler &,QPointF start,QPointF raw);

// Handles 0/1/2 are A/B/C. A body hit returns handle -1; the caller
// translates the whole ruler by the pointer delta in that case.
int hitRuler(const Rulers &,QPointF stagePoint,double tolerance,int selected,int &handle);
void moveRuler(Ruler &,int handle,QPointF stagePoint,bool constrain);
} // namespace cel
