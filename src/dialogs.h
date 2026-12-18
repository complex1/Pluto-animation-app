#pragma once
#include "canvas.h"

namespace cel {
std::optional<Document> newDocument(QWidget *parent);
QImage placeImage(QWidget *parent, const QString &file, QSize size);
}
