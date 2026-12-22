#include "layer_bake.h"
#include "rig.h"
#include <QColorSpace>
#include <QCryptographicHash>
#include <QSet>
#include <type_traits>
#include <utility>

namespace cel::layerops {
namespace {
template<class T>
bool through(const T &item) {
    if (item.stack.blend!=Blend::PassThrough) return false;
    if constexpr (std::is_same_v<T,Layer>)
        return std::none_of(item.effects.cbegin(),item.effects.cend(),
                            [](const Effect &fx){return fx.enabled && spatialEffect(fx.type);});
    return true;
}

// Only a pass-through group exposes its children's blends to paint outside
// the group. An isolated group's internal blend modes can be baked normally.
template<class T>
bool usesBackdrop(const QVector<T> &items,int index) {
    const auto blend=items[index].stack.blend;
    if (blend!=Blend::PassThrough) return blend!=Blend::Normal;
    if (!through(items[index])) return false;
    const int end=stackEnd(items,index);
    for (int i=index+1;i<end;i=stackEnd(items,i))
        if (usesBackdrop(items,i)) return true;
    return false;
}

template<class T>
QString checkRange(const QVector<T> &items,int first,bool merge,bool background) {
    if (first<0 || first>=items.size() || stackGuide(items[first]))
        return "Choose a drawing, group or visual layer.";
    const int second=stackEnd(items,first);
    if (merge && (second>=items.size() || items[second].stack.depth!=items[first].stack.depth ||
                  stackGuide(items[second])))
        return "Merge down needs a drawable sibling directly below.";
    const int last=merge ? second : first;
    const int end=stackEnd(items,last);
    if (stackLocked(items,first)) return "Unlock this layer and its parent groups first.";
    if (!stackVisible(items,first)) return "Show this layer and its parent groups first.";
    for (int i=first;i<end;++i) {
        if (items[i].locked || !items[i].visible)
            return "Show and unlock all layers being combined first.";
    }
    if (merge) {
        const int prev=previousPaint(items,first);
        if ((prev>=0 && items[prev].stack.clipped) || items[second].stack.clipped ||
            items[first].stack.mask!=Mask::Show ||
            (!items[first].stack.clipped && items[second].stack.mask!=Mask::Show))
            return "Keep the complete clipping chain together. Rasterize its group instead.";
    }
    // A normal merge onto a transparent base cannot reproduce interaction
    // with an external backdrop. Single-layer rasterization retains its blend.
    bool backdrop=nextPaint(items,last)>=0;
    int parent=stackParent(items,first);
    while (!backdrop && parent>=0 && through(items[parent])) {
        backdrop=nextPaint(items,parent)>=0;
        parent=stackParent(items,parent);
    }
    backdrop|=parent<0 && background;
    if (backdrop && (merge ? usesBackdrop(items,first) || usesBackdrop(items,second)
                           : items[first].stack.blend==Blend::PassThrough && usesBackdrop(items,first)))
        return "These blend modes use the backdrop. Include the backdrop in an isolated group first.";
    return {};
}

QString checkTimeline(const Document &doc,int first,bool merge) {
    const auto &rows=doc.layers;
    if (auto why=checkRange(rows,first,merge,doc.background.isValid());!why.isEmpty()) return why;
    const auto &root=rows[first];
    const int last=merge ? stackEnd(rows,first) : first;
    const int end=stackEnd(rows,last);
    if (!merge && !root.special() && !root.stack.group && root.effects.isEmpty() &&
        !root.mesh && !root.skeleton && root.motion.empty() && root.parentOffset.isIdentity() &&
        std::all_of(root.drawings.cbegin(),root.drawings.cend(),[](const Drawing &d){
            return d.artwork.size()==1 && d.artwork.first().stack==Stack{} && d.artwork.first().opacity==1;
        })) return "This layer already contains raster drawings.";
    if (transformParent(doc,first)!=transformParent(doc,last))
        return "Both layers need the same transform parent.";
    const auto inside=[&](int i){return i>=first && i<end;};
    bool symbols=false;
    for (int i=0;i<rows.size();++i) {
        const auto &row=rows[i];
        const int parent=transformParent(doc,i);
        if (!inside(i)) {
            if (inside(parent)) return "Detach the other layers parented to this selection first.";
            continue;
        }
        if (i!=first && i!=last && !inside(parent) && transformParent(doc,first)!=parent)
            return "A child follows an outside transform. Reparent it to its group first.";
        if (row.referenceOnly) return "Turn off Reference only before rasterizing.";
        if (doc.cameraRow()>=0 && std::any_of(row.effects.cbegin(),row.effects.cend(),
              [](const Effect &fx){return fx.enabled && fx.type==Fx::Parallax;}))
            return "Disable the camera-linked parallax effect before rasterizing.";
        symbols|=!row.instance.source.isEmpty();
        if (const int owner=rigOwner(doc,i);owner>=0 && !inside(owner))
            return "Rasterize the complete rig group to include its bone deformation.";
        for (const auto &drawing:row.drawings)
            for (const auto &art:drawing.artwork)
                if (art.locked || !art.visible) return "Show and unlock the artwork in these drawings first.";
    }
    if (symbols) {
        Scene selection;
        selection.layers=rows.mid(first,end-first);
        if (sceneHasSound(selection,doc.symbols,true))
            return "Mute the symbol or move its sound to the main timeline before rasterizing.";
    }
    return {};
}

Stack resultStack(Stack stack,bool merge) {
    if (merge) return Stack{stack.depth};
    stack.group=stack.collapsed=false;
    if (stack.blend==Blend::PassThrough) stack.blend=Blend::Normal;
    return stack;
}

template<class T>
QVector<T> isolate(const QVector<T> &items,int first,int last,double &opacity) {
    opacity=1;
    auto slice=items.mid(first,stackEnd(items,last)-first);
    for (auto &item:slice) item.stack.depth-=items[first].stack.depth;
    if (first==last) {
        auto &item=slice.first();
        // Pass-through opacity mixes the entire composite in the compositor,
        // rounding differently than an ordinary layer's paint opacity.
        // Bake this mix unless the group serves as an outer mask or a filter
        // already forces isolation. Otherwise preserve editable opacity.
        const int prev=previousPaint(items,first);
        const bool mix=through(item) && item.stack.mask==Mask::Show &&
                       !(prev>=0 && items[prev].stack.clipped);
        item.stack.clipped=false;
        item.stack.mask=Mask::Show;
        if (!mix) {
            item.stack.blend=Blend::Normal;
            opacity=item.opacity;
            item.opacity=1;
        }
    }
    return slice;
}

// Keep the same sparse tile representation as paint, and share identical
// tiles between poses. Abort before allocating more than a project can save.
struct Tiles {
    QHash<QPair<QSize,QByteArray>,QImage> saved;
    QString capture(const QImage &image,Surface &surface) {
        if (image.isNull()) return "Insufficient memory to render this layer.";
        surface.size=image.size();
        for (int i=0;i<surface.tileCount();++i) {
            const auto rect=surface.tileRect(i);
            bool ink=false;
            for (int y=rect.top();y<=rect.bottom() && !ink;++y) {
                const auto *line=reinterpret_cast<const QRgb *>(image.constScanLine(y));
                ink=std::any_of(line+rect.left(),line+rect.right()+1,[](QRgb p){return qAlpha(p)>0;});
            }
            if (!ink) continue;
            auto tile=image.copy(rect);
            if (tile.isNull()) return "Insufficient memory for the rasterized artwork.";
            const QByteArrayView bytes(reinterpret_cast<const char *>(tile.constBits()),tile.sizeInBytes());
            const auto key=qMakePair(rect.size(),QCryptographicHash::hash(bytes,QCryptographicHash::Sha256));
            auto it=saved.constFind(key);
            if (it==saved.cend()) {
                if (saved.size()>=MaxObjects)
                    return "These frames exceed the project's image tile limit. Reduce the animation or canvas size.";
                it=saved.insert(key,std::move(tile));
            }
            surface.tiles.insert(i,it.value());
        }
        return {};
    }
};

QString bakeArtwork(Document &next,Selection where,bool merge) {
    auto &row=next.layers[where.row];
    auto &items=row.drawings[row.indexAt(where.frame)].artwork;
    const int first=where.art,last=merge ? stackEnd(items,first) : first;
    Artwork result;
    Drawing slice{0,0,1,isolate(items,first,last,result.opacity)};
    QImage image(next.size,QImage::Format_ARGB32_Premultiplied);
    if (image.isNull()) return "Insufficient memory for the rasterized artwork.";
    image.setColorSpace(QColorSpace::SRgb);
    image.fill(Qt::transparent);
    QPainter painter(&image);
    slice.composite(painter);
    painter.end();
    result.name=items[last].name;
    result.alphaLocked=items[last].alphaLocked;
    result.stack=resultStack(items[first].stack,merge);
    if (auto why=Tiles{}.capture(image,result.pixels);!why.isEmpty()) return why;
    items.remove(first,stackEnd(items,last)-first);
    items.insert(first,std::move(result));
    return {};
}

// A hold can last 100,000 frames. Skip unchanged intervals entirely. When
// motion or effects vary, compare the rendered tiles before creating a cel.
struct Samples {
    QSet<int> cuts{0};
    int end=0;
    bool animate=false;
    explicit Samples(const Document &source):end(source.length) {
        for (const auto &row:source.layers) {
            for (const auto &drawing:row.drawings) {
                cuts.insert(drawing.begin);
                cuts.insert(drawing.end);
                end=std::max(end,drawing.end);
            }
            if (row.video) end=std::max(end,int(row.video->frames.size()));
            if (row.playback) end=std::max({end,row.playback->end,row.playback->until});
            if (row.graphic()) end=std::max(end,row.reveal.start+std::max(1,row.reveal.duration));
            const auto include=[&](const auto &keys){
                if (!keys.isEmpty()) {
                    end=std::max(end,keys.lastKey()+1);
                    animate=true;
                }
            };
            for (const auto &track:row.motion.tracks) include(track.keys);
            for (const auto &effect:row.effects) {
                include(effect.colorKeys);
                for (const auto &track:effect.params) include(track.keys);
                animate|=effect.enabled && (effect.type==Fx::Noise || effect.type==Fx::Spin ||
                                            effect.type==Fx::Turbulence || effect.type==Fx::LineBoil);
            }
            for (const auto &track:row.morph) include(track);
            if (row.mesh) for (const auto &track:row.mesh->offsets) include(track);
            if (row.skeleton) {
                for (const auto &bone:row.skeleton->bones) {
                    include(bone.rotation.keys);
                    include(bone.translation);
                }
                for (const auto &ik:row.skeleton->chains) include(ik.keys);
            }
            if (!row.instance.source.isEmpty()) {
                const auto &inst=row.instance;
                include(inst.time);
                end=std::max(end,inst.first()+1);
                cuts.insert(inst.first());
                if (inst.outFrame<MaxFrames) {
                    cuts.insert(inst.outFrame);
                    end=std::max(end,inst.outFrame);
                }
                const auto *symbol=source.symbol(inst.source);
                animate|=inst.mode!=Playback::Freeze && (inst.mode==Playback::Once || symbol->scene.length>1);
            }
            animate|=row.playback.has_value() || row.video.has_value() || row.reveal!=Reveal{};
        }
        cuts.insert(end);
    }
};

QString bakeTimeline(Document &next,int first,bool merge,const BakeProgress &progress) {
    const auto &rows=std::as_const(next.layers);
    const int last=merge ? stackEnd(rows,first) : first;
    Layer result{rows[last].id,rows[last].name,true,false,{}};
    result.stack=resultStack(rows[first].stack,merge);
    result.alphaLocked=rows[last].alphaLocked;
    result.parentId=rows[last].parentId;
    // Render to the full drawing surface, independent of camera crop,
    // background, parent transforms, parent opacity and parent timing.
    Document source;
    source.size=next.size;
    source.frameRect=next.frameRect;
    source.fps=next.fps;
    source.length=next.length;
    source.symbols=next.symbols;
    source.layers=isolate(rows,first,last,result.opacity);
    for (int i=0;i<source.layers.size();++i)
        if (transformParent(next,first+i)==transformParent(next,first)) source.layers[i].parentId=-1;
    const Samples plan(source);
    Tiles tiles;
    int start=0;
    qint64 estimatedMinimum=0;
    while (start<plan.end) {
        if (progress && !progress(start,plan.end)) return "Rasterization canceled.";
        int stop=start+1;
        if (!plan.animate) while (!plan.cuts.contains(stop)) ++stop;
        Surface pixels;
        const auto why=tiles.capture(source.stageImage(start),pixels);
        if (!why.isEmpty()) return why;
        auto &poses=result.drawings;
        if (!poses.isEmpty() && poses.last().end==start && !plan.cuts.contains(start) &&
            poses.last().artwork.first().pixels.tiles==pixels.tiles) {
            poses.last().end=stop;
        } else if (!pixels.tiles.isEmpty() || std::any_of(source.layers.cbegin(),source.layers.cend(),
                   [start](const Layer &row){return row.at(start)!=nullptr;})) {
            // Each new drawing and each tile's SHA-256 string cost at least
            // 64 bytes in the 4 MiB manifest, even with shared pixels.
            estimatedMinimum+=64*(1+pixels.tiles.size());
            if (estimatedMinimum>4*1024*1024)
                return "Too many distinct exposures to fit the project. Reduce the animation first.";
            auto drawing=next.blankDrawing(start,stop);
            drawing.artwork.first().pixels=std::move(pixels);
            poses.append(std::move(drawing));
        }
        start=stop;
    }
    if (progress && !progress(plan.end,plan.end)) return "Rasterization canceled.";
    next.layers.remove(first,stackEnd(rows,last)-first);
    next.layers.insert(first,std::move(result));
    return {};
}
}

QString bakeWarning(const Session &s,bool artwork,bool mergeDown) {
    const auto &doc=s.project.doc;
    if (!artwork) return checkTimeline(doc,s.target.row,mergeDown);
    if (stackLocked(doc.layers,s.target.row) || !stackVisible(doc.layers,s.target.row))
        return "Choose a visible, unlocked timeline layer.";
    const auto *drawing=s.drawing();
    if (!drawing) return "Choose an original drawing to edit its artwork.";
    const auto &items=drawing->artwork;
    if (auto why=checkRange(items,s.target.art,mergeDown,false);!why.isEmpty()) return why;
    if (!mergeDown && !items[s.target.art].stack.group) return "This artwork is already raster.";
    return {};
}

QString bake(Session &s,bool artwork,bool mergeDown,BakeProgress progress) {
    if (auto why=bakeWarning(s,artwork,mergeDown);!why.isEmpty()) return why;
    const auto version=s.version;
    auto next=s.project.doc;
    const auto project=s.project.id;
    auto dest=s.target;
    if (!artwork) dest.art=0;
    if (auto why=artwork ? bakeArtwork(next,dest,mergeDown) : bakeTimeline(next,dest.row,mergeDown,progress);
        !why.isEmpty()) return why;
    if (s.version!=version || s.project.id!=project || s.project.doc.activeScene!=next.activeScene)
        return "The scene changed. Review the layers before trying again.";
    QString why;
    if (!fitsStorage(next,why)) return why;
    if (!s.commit(std::move(next),dest)) return "This change would leave an invalid project.";
    return {};
}
}
