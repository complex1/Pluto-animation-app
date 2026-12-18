#pragma once
#include "model.h"
#include <optional>

namespace cel {

enum class SheetAction { Duration, Add, Split, Duplicate, Delete, MatchSpacing };
struct SheetRequest {
    SheetAction action=SheetAction::Duration;
    int row=0,frame=0,anchor=0,value=1;
    bool ripple=true;
    int path=0;
};
struct SheetResult {
    std::optional<Document> next;
    int frame=0,anchor=0;
    QString error;
};

// Frame and anchor are inclusive, zero-based scene times. Add, Split and
// Duplicate act on frame alone. The other operations include every complete
// drawing intersecting the range. An unchanged edit has no next document.
SheetResult editSheet(const Document &,SheetRequest);

} // namespace cel
