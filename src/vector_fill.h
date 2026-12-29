#pragma once
#include "session.h"
#include <QLineF>

namespace cel {
// Collect visible, posed vector boundaries in the active path's local space.
// The captured source paths are read-only, even when the fill spans layers.
bool fillVectorNetwork(const Session &,VectorArt &target,QPointF seed,QColor color,
                       bool merge,bool allVisible,int closeGap,QVector<QLineF> &openings);
}
