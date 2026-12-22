#pragma once
#include <QString>
class QWidget;
namespace cel {
class Canvas;
struct Session;
bool figureStudy(QWidget &window,Canvas &canvas,Session &session,const QString &screenshot,const QString &project);
}
