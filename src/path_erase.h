#pragma once
#include "graphics.h"

namespace cel {
struct Stroke;
struct Layer;
enum class EraseResult { Unchanged, Changed, TooComplex };

// Coordinates and diameter are measured in the layer's local space. A failed
// or empty cut leaves art intact, including its original point topology.
EraseResult trimPaths(VectorArt &art,const Stroke &trace);
EraseResult trimAnimatedPaths(Layer &layer,const Stroke &trace,int frame);
EraseResult cutAnimatedStroke(VectorShape &shape,const QPainterPath &pose,const Stroke &trace);
bool moveAnimatedPoints(Layer &layer,const QPainterPath &area,QPointF delta,int frame,int firstFrame);
bool pushAnimatedPoints(Layer &layer,const Stroke &trace,int frame,int firstFrame,const QImage &mask={});
bool pushPoints(VectorArt &art,const Stroke &trace,int first=1,const QImage &mask={});
QPainterPath vectorFace(const QPainterPath &lines,QPointF seed);
bool insertVectorFace(VectorArt &art,const QPainterPath &face,QColor color,bool merge);
bool encloseRegion(VectorArt &art,QPointF seed,QColor color,bool merge=false);
bool recolorConnected(VectorArt &art,QPointF seed,QColor color);
bool shiftRegion(VectorArt &art,const QPainterPath &area,QPointF delta,bool pointsOnly,bool remove);
EraseResult erasePaths(VectorArt &art,const Stroke &trace,bool whole);
// Whole-path hover, active drag and final removal use the same hit test.
QPainterPath wholePathSweep(const Stroke &stroke);
bool wholePathHit(const QPainterPath &mask,const VectorShape &shape);
}
