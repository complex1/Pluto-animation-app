#pragma once
#include "session.h"
#include <functional>

namespace cel::layerops {
// Work on the active timeline row or the artwork of the current exposure.
// An empty string means the operation is available / succeeded.
QString bakeWarning(const Session &,bool artwork,bool mergeDown);
using BakeProgress=std::function<bool(int done,int total)>; // Return false to cancel.
QString bake(Session &,bool artwork,bool mergeDown,BakeProgress progress={});
}
