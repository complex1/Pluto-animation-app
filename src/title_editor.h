#pragma once
#include "titles.h"

class QWidget;
class QImage;
namespace cel {
bool editTitle(QWidget *parent,Title &title,QSize page,const QImage &backdrop);
}
