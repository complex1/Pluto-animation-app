#pragma once
#include "guides.h"

class QWidget;
namespace cel {
bool editGuide(QWidget *parent,DrawingGuide &guide,QSize page,const QImage &backdrop,bool fisheye=false);
}
