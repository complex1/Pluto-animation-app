#pragma once
#include "model.h"
#include <QMargins>

namespace cel {
// Extend all project scenes in stage pixels. The camera's base rectangle
// follows the original artwork. Invalid or unsavable edits leave doc intact.
bool expandCanvas(Document &doc,QMargins extra,QString &error);
}
