#pragma once
#include <QImage>

namespace cel {
struct Surface;
namespace pixel_lift {
QRect coverage(const QImage &);
void replaceTile(Surface &,int key,QImage);
}
}
