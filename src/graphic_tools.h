#pragma once
#include "session.h"
class QWidget;

namespace cel {
bool putGraphic(Session &,Layer layer,bool replace,QString &error);
bool separatePaths(Session &,QString &error);
bool compactPaths(Session &,QString &error);
bool revealDialog(QWidget *,Session &,QString &error);
QImage graphicBackdrop(const Session &,bool editing);
}
