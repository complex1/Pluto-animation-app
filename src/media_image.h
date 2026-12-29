#pragma once
#include "model.h"
namespace cel {
struct ImportedImage { QImage image; int delayMs=0; };
QVector<ImportedImage> mediaImage(const QString &path,QString &error,bool animation=false);
}
