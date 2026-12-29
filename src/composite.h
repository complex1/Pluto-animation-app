#pragma once
#include "model.h"

namespace cel {
// Set by a single export pass on its rendering thread. Nested symbol
// rendering inherits the same filter while vector paths stay analytic.
inline thread_local bool nearestRasterExport=false;
// Logical bounds that can reach the current paint device or damaged region.
QRect compositorBounds(const QPainter &p, QSize size);
// Visible stage alpha of an isolated row or part, including its mask chain.
QRect renderedLayerBounds(const Document &doc,int row,int frame,int art=-1);

// Preserve the sparse fast path for ordinary drawings and flat projects.
template<class Items> bool needsStackCompositor(const Items &items) {
    for (const auto &item : items) if (item.stack != Stack{}) return true;
    return false;
}
inline bool needsArtworkSampling(const Drawing *drawing) {
    return drawing && std::any_of(drawing->artwork.cbegin(),drawing->artwork.cend(),
        [](const Artwork &art){return art.puppet.has_value() || art.animated() || art.special();});
}
inline bool needsTimeline(const QVector<Layer> &layers,int frame=-1) {
    return needsStackCompositor(layers) || std::any_of(layers.cbegin(),layers.cend(),[frame](const Layer &row){
        return row.special() || !row.effects.isEmpty() || row.skeleton || row.mesh || row.playback ||
               !row.parentOffset.isIdentity() || !row.motion.empty() ||
               (frame>=0 ? needsArtworkSampling(row.at(frame)) :
                std::any_of(row.drawings.cbegin(),row.drawings.cend(),[](const Drawing &d){return needsArtworkSampling(&d);}));
    });
}
Surface artworkPixels(const Artwork &art,int frame,int fps,const Document *host=nullptr);
Drawing sampledDrawing(const Document &doc,const Drawing &source,int frame,int row=-1,int playhead=-1);
class PreviewCache;
void compositeTimeline(QPainter &p, const Document &doc, int frame, const QTransform &view = {},bool includeReferences=false,QSize output={},bool cameraView=false,PreviewCache *cache=nullptr);
void compositeArtwork(QPainter &p, const QVector<Artwork> &items);
}
