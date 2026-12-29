#pragma once
#include "model.h"

namespace cel {
// Include drawing-local placements when traversing the symbol dependency
// graph, even when the current frame does not expose that drawing.
template<class Row,class Fn> void visitInstances(Row &row,Fn visit) {
    if (!row.instance.source.isEmpty()) visit(row.instance);
    for (auto &drawing:row.drawings)
        for (auto &art:drawing.artwork)
            if (!art.instance.source.isEmpty()) visit(art.instance);
}
}
