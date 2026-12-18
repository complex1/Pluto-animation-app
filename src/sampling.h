#pragma once
#include <QImage>
#include <QTransform>

namespace cel {
// The entire sampled region (including any filter border) must lie on
// the visible side of a perspective transform's horizon.
bool mapsRegion(const QTransform &matrix, const QRectF &source);

// Source pixels are premultiplied ARGB or an 8-bit coverage mask.
// Both rasters have canvas-space origins, even when sampling tile-sized patches.
QImage mappedImage(const QImage &image, QPoint origin, const QRect &target,
                   const QTransform &matrix, bool bilinear);
}
