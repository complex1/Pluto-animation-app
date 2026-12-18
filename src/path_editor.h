#pragma once
#include "graphics.h"

class QWidget;
namespace cel {
// Changes remain local until Apply. The backdrop is a stationary editing aid.
bool editPaths(QWidget *parent,VectorArt &art,QSize page,const QImage &backdrop,bool styleOnly=false);
}
