#pragma once
#include "model.h"
namespace cel {
// Only the open scene is bypassed. Referenced symbol definitions retain
// their own authored look. Preview changes never enter the undo history.
inline Document withoutEffects(Document doc) {
    for (auto &layer : doc.layers) {
        layer.effects.clear();
        for (auto &drawing:layer.drawings)
            for (auto &art:drawing.artwork) art.effects.clear();
    }
    return doc;
}
}
