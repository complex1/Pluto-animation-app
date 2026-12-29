#include "preview_cache.h"
#include "composite.h"
#include <algorithm>

namespace cel {
namespace {
bool referencesIn(const Scene &scene) {
    return std::any_of(scene.layers.cbegin(),scene.layers.cend(),
                       [](const Layer &l){return l.referenceOnly;});
}
}

void PreviewCache::clear() {
    frames.clear();
    admission.clear();
    patches.clear();
    layers={};
    symbols={};
    state.reset();
    used=0;
}

void PreviewCache::advanceStroke(quint64 previous,quint64 revision,int row) {
    // A stroke context never stores completed pages or the active row.
    // Its isolated filters below the ink are independent of this edit.
    if (!state) return;
    if (row<0 || state->playing || state->through || state->strokeRow!=row ||
        state->revision!=previous || !frames.isEmpty()) {
        clear();
        return;
    }
    state->revision=revision;
}

void PreviewCache::seekBackdrop(const Document &doc,int frame,quint64 revision,int row) {
    if (!state || state->playing || state->through || state->scene!=doc.activeScene ||
        state->revision!=revision || state->strokeRow!=row || !frames.isEmpty()) {
        clear();
        return;
    }
    // Keep only isolated, static filters whose source is still the same
    // held drawing. Some effects (e.g. Line Boil) vary even without keys.
    for (auto it=patches.begin();it!=patches.end();) {
        const int index=it.key().first;
        if (index<=row || index>=doc.layers.size()) {
            clear();
            return;
        }
        const auto &layer=doc.layers.at(index);
        const auto *current=layer.at(frame);
        const bool held=current==layer.at(state->editFrame) && !needsArtworkSampling(current);
        const bool fixed=std::all_of(layer.effects.cbegin(),layer.effects.cend(),[](const Effect &effect) {
            if (!effect.enabled) return true;
            return (effect.type==Fx::Blur || effect.type==Fx::Shadow) && effect.colorKeys.isEmpty() &&
                   std::none_of(effect.params.cbegin(),effect.params.cend(),[](const Track &p){return !p.keys.isEmpty();});
        });
        if (held && fixed) ++it;
        else {
            used-=it.value().image.sizeInBytes();
            it=patches.erase(it);
        }
    }
    state->editFrame=frame;
}

qint64 PreviewCache::remaining() const {
    return state ? std::min(budget,state->playing ? LoopLimit : EditLimit)-used : 0;
}

void PreviewCache::render(QPainter &p,const Document &doc,int frame,quint64 revision,
                          bool through,bool references,bool playing,int strokeRow) {
    const bool camera=through && (doc.expanded() || doc.cameraRow()>=0);
    if (!camera && !needsTimeline(doc.layers,frame)) {
        // Flat artwork draws directly from sparse tiles. It needs neither a
        // second copy of the final pixels nor a shared layer snapshot.
        if (state) clear();
        doc.renderStage(p,frame,references);
        return;
    }
    const Context next{revision,doc.activeScene,playing ? -1 : frame,strokeRow,doc.fps,
                       doc.size,doc.frameRect,doc.background,camera,playing,doc.infiniteBackground};
    // Only playback owns a read-only snapshot. Retaining a shared layer
    // during editing would detach it under an active tool's references.
    if (state!=next || (playing && (!layers.isSharedWith(doc.layers) ||
                                    !symbols.isSharedWith(doc.symbols)))) {
        clear();
        state=next;
        if (playing) {
            layers=doc.layers;
            symbols=doc.symbols;
        }
    }
    // A reference-free Navigator must never borrow the editor's guide video,
    // including video inside a symbol. Leave the main view's cache intact.
    const bool separate=!references && (referencesIn(doc) ||
        std::any_of(doc.symbols.cbegin(),doc.symbols.cend(),[](const Symbol &s){return referencesIn(s.scene);}));
    const auto view=camera ? doc.cameraFrame(frame).inverted() : QTransform{};
    compositeTimeline(p,doc,frame,view,references,{},camera,separate ? nullptr : this);
}

bool PreviewCache::replay(QPainter &p,int frame,QSize size,QRect clip) const {
    const auto it=frames.constFind({frame,size});
    if (it==frames.cend()) return false;
    for (const auto &tile:it->tiles)
        if (clip.intersects(QRect(tile.origin,tile.image.size())))
            p.drawImage(tile.origin,tile.image);
    return true;
}

PreviewCache::Page *PreviewCache::record(int frame,QSize size,QRect clip) {
    if (!state || state->strokeRow>=0 || size.isEmpty() || !clip.contains(QRect({},size)))
        return nullptr;
    const auto charge=[](QSize s){return 4LL*s.width()*s.height();};
    const auto cost=charge(size);
    if (cost>remaining()+used) return nullptr;
    // Preserve the start of long loops. Recycle the tail for the current
    // frame, so Navigator can still share it even after the cache fills.
    while (!admission.isEmpty() && (cost>remaining() || frames.size()>=256)) {
        const auto old=admission.takeLast();
        used-=charge(old.second);
        frames.remove(old);
    }
    if (cost>remaining()) return nullptr;
    used+=cost;
    admission.append({frame,size});
    return &frames[{frame,size}];
}

bool PreviewCache::filter(int row,QSize size,MeshPatch &patch) const {
    const auto it=patches.constFind({row,size});
    if (it==patches.cend()) return false;
    patch=*it;
    return true;
}

void PreviewCache::rememberFilter(int row,QSize size,const MeshPatch &patch) {
    // While painting, the current row and enclosing groups can change at
    // every sample without another revision. Only lower rows are independent.
    if (!state || state->playing || row<=state->strokeRow || patches.size()>=64) return;
    const auto cost=patch.image.sizeInBytes();
    if (cost>remaining()) return;
    used+=cost;
    patches.insert({row,size},patch);
}
} // namespace cel
