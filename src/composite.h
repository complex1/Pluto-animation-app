#pragma once
#include "model.h"

namespace cel {
// Logical bounds that can reach the current paint device or damaged region.
QRect compositorBounds(const QPainter &p, QSize size);

// Preserve the sparse fast path for ordinary drawings and flat projects.
template<class Items> bool needsStackCompositor(const Items &items) {
    for (const auto &item : items) if (item.stack != Stack{}) return true;
    return false;
}
inline bool needsTimeline(const QVector<Layer> &layers) {
    return needsStackCompositor(layers) || std::any_of(layers.cbegin(),layers.cend(),[](const Layer &row){
        return row.special() || !row.effects.isEmpty() || row.skeleton || row.mesh || row.playback ||
               !row.parentOffset.isIdentity() || !row.motion.empty();
    });
}
class PreviewCache;
void compositeTimeline(QPainter &p, const Document &doc, int frame, const QTransform &view = {},bool includeReferences=false,QSize output={},bool cameraView=false,PreviewCache *cache=nullptr);
void compositeArtwork(QPainter &p, const QVector<Artwork> &items);
}
