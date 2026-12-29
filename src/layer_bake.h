#pragma once
#include "session.h"
#include <functional>

namespace cel::layerops {
// Work on the active timeline row or the artwork of the current exposure.
// An empty string means the operation is available / succeeded.
QString bakeWarning(const Session &,bool artwork,bool mergeDown);
using BakeProgress=std::function<bool(int done,int total)>; // Return false to cancel.
QString bake(Session &,bool artwork,bool mergeDown,BakeProgress progress={});
QString rasterizeCopy(Session &,QVector<int> roots,BakeProgress progress={});
// Flatten each drawing and its enabled, static pixel effects in layer space.
// The row, exposure boundaries, parenting and animated transforms stay live.
// Artwork scope affects one child in the current drawing. Animated pixel
// filters split that hold only. Explicit scope is used by timeline menus.
QString rasterizeEffectsWarning(const Session &,std::optional<bool> artwork={});
QString rasterizeEffects(Session &,BakeProgress progress={},std::optional<bool> artwork={});
}
