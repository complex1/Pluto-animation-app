#pragma once
#include "graphics.h"

namespace cel {
struct Stroke;
enum class EraseResult { Unchanged, Changed, TooComplex };

// Coordinates and diameter are measured in the layer's local space. A failed
// or empty cut leaves art intact, including its original point topology.
EraseResult erasePaths(VectorArt &art,const Stroke &trace,bool whole);
}
