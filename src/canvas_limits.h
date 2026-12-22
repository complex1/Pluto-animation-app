#pragma once
#include <QtGlobal>

namespace cel {
// Drawing space may span several camera widths. Bound the total area for
// editing operations that require a contiguous image (such as flood fill).
inline constexpr int MaxCanvasDimension=16384;
inline constexpr qint64 MaxCanvasPixels=32ll*1024*1024;
}
