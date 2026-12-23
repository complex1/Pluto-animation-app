#pragma once
#include "canvas.h"
#include <functional>

namespace cel {
std::optional<Document> newDocument(QWidget *parent,const QString &folder={},
                                    const std::function<QString(const QString &)> &nameError={});
QImage placeImage(QWidget *parent, const QString &file, QSize size);
}
