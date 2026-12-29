#pragma once
#include "brush.h"

class QWidget;
namespace cel {
bool editBrush(QWidget *parent,Brush &,double &width,double &strength,QColor primary,QColor secondary,QString &error,
               bool linear=false,double pressureExponent=1.,int initialTab=0,bool createNew=false,const QString &packPath={},bool smudging=false);
}
