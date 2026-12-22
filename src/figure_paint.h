#pragma once
#include "model.h"

namespace cel {
// Shared by freehand input, Shape Assist and textured figure outlines.
QRect stampCopies(Surface &surface,const Stroke &stroke,const QVector<QTransform> &copies,
                  const QImage &mask,bool locked,double prior,QVector<DabState> &states);

// The path and symmetry transforms are in artwork space. Only publish an
// actual pixel change so a canceled or wholly masked figure needs no Undo.
bool paintFigure(Surface &dst,const VectorShape &figure,const Stroke &ink,
                 const QVector<QTransform> &copies,const QImage &mask,bool locked);
}
