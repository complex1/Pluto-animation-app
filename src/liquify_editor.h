#pragma once
#include "liquify.h"
class QWidget;
namespace cel {
// Dialog owns only the preview. The caller commits on acceptance.
bool editLiquify(QWidget *parent,LiquifyWarp &warp,const PixelSelection &selection,const QString &target);
}
