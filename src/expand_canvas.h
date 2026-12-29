#pragma once
#include "model.h"
#include <QMargins>

namespace cel {
// Extend all project scenes in stage pixels. The camera's base rectangle
// follows the original artwork. Invalid or unsavable edits leave doc intact.
bool expandCanvas(Document &doc,QMargins extra,QString &error);
// Positive insets remove raw pixels from each edge, across all scenes.
// The intersection with the old aperture becomes the new output.
bool cropCanvas(Document &doc,QMargins insets,QString &error);
}
