#pragma once
#include "export.h"

namespace cel {
// Rendered, standalone active scene for readers that predate newer editing
// primitives. Never rewrite the open project or drop data from its history.
SequenceResult compatibilityCopy(const Document &source,const QString &target,
                                 const std::function<bool(int)> &progress={});
}
