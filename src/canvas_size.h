#pragma once
#include "model.h"
class QWidget;

namespace cel {
std::optional<QMargins> chooseCanvasExtension(QWidget *parent,const Document &doc,int frame,bool crop=false,QMargins initial={});
}
