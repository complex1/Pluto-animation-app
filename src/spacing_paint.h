#pragma once
#include "spacing.h"
#include <QSet>
class QPainter;
class QTransform;

namespace cel {
// Screen-space annotation only. The project compositor and export paths
// never call this, and underlying pixels stay available to the eyedropper.
void paintSpacing(QPainter &,const SpacingGuide &,int frame,const QTransform &stage,
                  int selectedPath=-1,int selectedPoint=-1,const QSet<int> &selection={});
}
