#include "layer_bake.h"
#include "composite.h"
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
        const bool pair=items[first].stack.clipped && items[second].stack.clipped &&
            items[first].stack.mask==Mask::Show && items[second].stack.mask==Mask::Show &&
            nextPaint(items,second)>=0;
        if (!pair && ((prev>=0 && items[prev].stack.clipped) || items[second].stack.clipped ||
            items[first].stack.mask!=Mask::Show ||
            (!items[first].stack.clipped && items[second].stack.mask!=Mask::Show)))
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

bool containsAudio(const Document &doc,const Artwork &art) {
    if (art.instance.source.isEmpty() || art.instance.mode==Playback::Freeze) return false;
    const auto *source=doc.symbol(art.instance.source);
    return !source || sceneHasSound(source->scene,doc.symbols,true);
}

// Audio follows placements and their original group clocks. Preserve those
// sources at zero visual opacity instead of downmixing, duplicating sample
// data, or losing a held symbol's timing. Muting the retained row still works.
bool audible(const Document &doc,int first,int end) {
    if (doc.symbols.isEmpty()) return false;
    Scene selection;
    selection.layers=doc.layers.mid(first,end-first);
    return sceneHasSound(selection,doc.symbols,true);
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
            return d.artwork.size()==1 && !d.artwork.first().puppet && !d.artwork.first().animated() &&
                   !d.artwork.first().special() && d.artwork.first().stack==Stack{} && d.artwork.first().opacity==1;
        })) return "This layer already contains raster drawings.";
    if (transformParent(doc,first)!=transformParent(doc,last))
        return "Both layers need the same transform parent.";
    const auto inside=[&](int i){return i>=first && i<end;};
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
        if (const int owner=rigOwner(doc,i);owner>=0 && !inside(owner))
            return "Rasterize the complete rig group to include its bone deformation.";
        for (const auto &drawing:row.drawings)
            for (const auto &art:drawing.artwork) {
                if (art.locked || !art.visible) return "Show and unlock the artwork in these drawings first.";
            }
    }
    if (rows.size()>=MaxLayers && audible(doc,first,end))
        return "Free one timeline row to retain the live symbol sound.";
    return {};
}

Stack resultStack(Stack stack,bool merge,bool clips=false) {
    if (merge) {
        Stack result{stack.depth};
        result.clipped=clips;
        return result;
    }
    stack.group=stack.collapsed=false;
    if (stack.blend==Blend::PassThrough) stack.blend=Blend::Normal;
    return stack;
}

template<class T>
QVector<T> isolate(const QVector<T> &items,int first,int last,double &opacity) {
    opacity=1;
    auto slice=items.mid(first,stackEnd(items,last)-first);
    for (auto &item:slice) item.stack.depth-=items[first].stack.depth;
    if (first!=last && items[first].stack.clipped && items[last].stack.clipped) {
        slice.first().stack.clipped=false;
        slice[last-first].stack.clipped=false;
    }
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
    QString share(QImage &tile) {
        if (tile.isNull()) return "Insufficient memory for the rasterized artwork.";
        const QByteArrayView bytes(reinterpret_cast<const char *>(tile.constBits()),tile.sizeInBytes());
        const auto key=qMakePair(tile.size(),QCryptographicHash::hash(bytes,QCryptographicHash::Sha256));
        auto it=saved.constFind(key);
        if (it!=saved.cend()) tile=it.value();
        else {
            if (saved.size()>=MaxObjects)
                return "These frames exceed the project's image tile limit. Reduce the animation or canvas size.";
            saved.insert(key,tile);
        }
        return {};
    }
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
            if (auto why=share(tile);!why.isEmpty()) return why;
            surface.tiles.insert(i,std::move(tile));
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
    result.stack=resultStack(items[first].stack,merge,items[last].stack.clipped);
    if (auto why=Tiles{}.capture(image,result.pixels);!why.isEmpty()) return why;
    items.remove(first,stackEnd(items,last)-first);
    items.insert(first,std::move(result));
    return {};
}

bool changingContent(const Artwork &art);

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
                for (const auto &art:drawing.artwork) animate|=art.motion.keyed() || !art.effects.isEmpty() || changingContent(art);
                for (const auto &art:drawing.artwork) if (art.puppet)
                    for (const auto &pin:art.puppet->pins)
                        animate|=pin.x.keys.size()>1 || pin.y.keys.size()>1 || pin.rotation.keys.size()>1;
            }
            if (row.clip) {
                cuts.insert(row.clip->begin);
                cuts.insert(row.clip->end);
                end=std::max(end,row.clip->end);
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
            if (row.title) {
                include(row.title->trimStart.keys);
                include(row.title->trimEnd.keys);
            }
            if (row.vectorArt) for (const auto &shape:row.vectorArt->shapes) {
                include(shape.trimStart.keys);
                include(shape.trimEnd.keys);
                include(shape.corners.keys);
            }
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

QString captureFrames(Document &next,const Document &source,Layer &result,const BakeProgress &progress);

QString bakeTimeline(Document &next,int first,bool merge,const BakeProgress &progress) {
    const auto &rows=std::as_const(next.layers);
    const int last=merge ? stackEnd(rows,first) : first;
    Layer result{rows[last].id,rows[last].name,true,false,{}};
    result.stack=resultStack(rows[first].stack,merge,rows[last].stack.clipped);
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
    const int end=stackEnd(rows,last);
    if (const int camera=next.cameraRow();camera>=0) {
        for (const auto &row:std::as_const(source.layers)) {
            bool linked=false;
            for (const auto &d:row.drawings) for (const auto &art:d.artwork)
                for (const auto &fx:art.effects) linked|=fx.enabled && fx.type==Fx::Parallax;
            if (!linked) continue;
            if (transformParent(next,first)>=0)
                return "Use a raster copy of the parent group to include its camera-linked artwork.";
            source.layers.append(rows[camera]);
            break;
        }
    }
    if (auto error=captureFrames(next,source,result,progress);!error.isEmpty()) return error;
    if (audible(next,first,end)) {
        result.id=next.nextId++;
        result.name=rows[last].name+" · Raster";
        for (int index:{first,last}) {
            next.layers[index].opacity=0;
            if (first==last) break;
        }
    } else next.layers.remove(first,end-first);
    next.layers.insert(first,std::move(result));
    return {};
}
QString captureFrames(Document &next,const Document &source,Layer &result,const BakeProgress &progress) {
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
    return {};
}

bool animatedEffect(const Effect &fx) {
    // Auto Key can insert an anchor and a second identical value. Effect
    // tracks have no spatial handles, so equal endpoints stay constant.
    for (const auto &key:fx.colorKeys)
        if (key.color!=fx.colorKeys.first().color) return true;
    for (const auto &track:fx.params)
        for (const auto &key:track.keys)
            if (key.value!=track.keys.first().value) return true;
    // These filters can change on a hold even without explicit keys.
    if (fx.type==Fx::LineBoil) return true;
    if (fx.type!=Fx::Turbulence) return false;
    const auto mode=int(fx.value(9,0));
    return mode==3 ? fx.value(7,0)>0 : mode!=0 && fx.value(10,0)>0;
}

// A drawing's children use absolute scene frames. Cloning a split hold
// therefore keeps sibling animation, puppet pins and the parent's clock live.
bool bakeable(const Effect &fx) {return fx.enabled && spatialEffect(fx.type);}

template<class T> bool animatedGraphic(const T &art) {
    if (art.title && (!art.title->trimStart.keys.isEmpty() || !art.title->trimEnd.keys.isEmpty())) return true;
    if (art.vectorArt) for (const auto &shape:art.vectorArt->shapes)
        if (!shape.trimStart.keys.isEmpty() || !shape.trimEnd.keys.isEmpty() || !shape.corners.keys.isEmpty())
            return true;
    return false;
}

bool changingContent(const Artwork &art) {
    if (!art.instance.source.isEmpty() || !art.morph.isEmpty() || art.reveal!=Reveal{} || animatedGraphic(art))
        return true;
    return std::any_of(art.effects.cbegin(),art.effects.cend(),[](const Effect &fx){
        return bakeable(fx) && animatedEffect(fx);
    });
}

// Group transforms are projected into each child before its pixel filters.
// A local bake cannot reproduce that order once the group starts moving.
bool transformedGroup(const QVector<Artwork> &items,int index) {
    for (int i=stackParent(items,index);i>=0;i=stackParent(items,i)) {
        const auto &group=items.at(i);
        if (!group.motion.empty() || std::any_of(group.effects.cbegin(),group.effects.cend(),
                [](const Effect &fx){return fx.enabled && !spatialEffect(fx.type);})) return true;
    }
    return false;
}

QString childWarning(const Session &s,bool requireEffects) {
    const auto &doc=s.project.doc;
    const auto index=s.target.art;
    if (!s.atSource()) return frameEditWarning(doc,s.target.row,s.target.frame);
    const auto *art=s.artwork();
    if (!art || art->stack.group) return "Choose one artwork layer on an original drawing.";
    const auto &items=s.drawing()->artwork;
    if (stackLocked(doc.layers,s.target.row) || stackLocked(items,index) ||
        !stackVisible(doc.layers,s.target.row) || !stackVisible(items,index))
        return "Show and unlock this artwork and its parent layers first.";
    if (art->puppet) return "Keep Puppet Warp live or rasterize the timeline layer to include all pin poses.";
    if (transformedGroup(items,index))
        return "Rasterize the timeline layer to include the parent artwork group’s transform.";
    if (items.size()>=MaxLayers && containsAudio(doc,*art))
        return "Free one artwork layer to retain the live symbol sound.";
    if ((requireEffects || !art->special()) &&
        std::none_of(art->effects.cbegin(),art->effects.cend(),bakeable))
        return requireEffects ? "Enable a pixel effect on this artwork first. Motion effects stay live." :
                                "This artwork is already raster.";
    return {};
}

QString bakeChild(Document &next,Selection where,const BakeProgress &progress) {
    auto &row=next.layers[where.row];
    const int index=row.indexAt(where.frame);
    const auto original=row.drawings.at(index);
    const auto &input=original.artwork.at(where.art);
    const bool sample=changingContent(input);
    const bool keepSound=containsAudio(next,input);
    // Render only the selected source and its enabled pixel effects. Its
    // outer opacity, mask, blending, transform and motion effects remain live.
    auto isolated=input;
    isolated.motion={};
    isolated.effects.removeIf([](const Effect &fx){return !bakeable(fx);});
    auto result=input;
    result.effects.removeIf(bakeable);
    result.vectorArt.reset();
    result.title.reset();
    result.instance={};
    result.reveal={};
    result.morph.clear();
    const bool motionEffect=std::any_of(result.effects.cbegin(),result.effects.cend(),
        [](const Effect &fx){return fx.enabled;});
    const bool verifyMotion=!result.motion.empty() || motionEffect;
    const int count=sample || result.motion.keyed() || motionEffect ? original.end-original.begin : 1;

    Tiles unique;
    QVector<Drawing> poses;
    qint64 minimum=0;
    for (int i=0;i<count;++i) {
        if (progress && !progress(i,count)) return "Rasterization canceled.";
        const int frame=original.begin+i;
        if (!i || sample) {
            auto pixels=artworkPixels(isolated,frame,next.fps,&next);
            if (pixels.size!=next.size) return "Could not render this artwork.";
            for (auto it=pixels.tiles.begin();it!=pixels.tiles.end();++it)
                if (auto why=unique.share(it.value());!why.isEmpty()) return why;
            result.pixels=std::move(pixels);
        }
        // A page-aligned effect or clipped transform may not commute with
        // movement. Reject that conversion instead of silently moving ink.
        if (verifyMotion && artworkPixels(input,frame,next.fps,&next).tiles!=artworkPixels(result,frame,next.fps,&next).tiles)
            return "This filter depends on the artwork transform or canvas edge. Use Rasterize selection to new layer from Timeline.";
        if (i && !sample) continue;
        const int end=sample?frame+1:original.end;
        if (!poses.isEmpty() && poses.constLast().artwork.at(where.art).pixels.tiles==result.pixels.tiles) {
            poses.last().end=end;
            continue;
        }
        auto pose=original;
        pose.begin=frame;
        pose.end=end;
        pose.artwork[where.art]=result;
        if (keepSound) {
            auto sound=input;
            sound.opacity=0;
            pose.artwork.insert(where.art+1,std::move(sound));
            pose.artwork[where.art].name+=" · Raster";
        }
        minimum+=64*(1+pose.artwork.size());
        for (const auto &part:std::as_const(pose.artwork)) minimum+=64*part.pixels.tiles.size();
        if (minimum>4*1024*1024) return "Too many distinct artwork poses. Split the hold into shorter ranges first.";
        poses.append(std::move(pose));
    }
    if (progress && !progress(count,count)) return "Rasterization canceled.";
    // Preserve the active drawing's identity and all neighboring exposures.
    for (auto &pose:poses) if (where.frame<pose.begin || where.frame>=pose.end) pose.id=next.nextId++;
    auto drawings=row.drawings.mid(0,index);
    drawings+=poses;
    drawings+=row.drawings.mid(index+1);
    row.drawings=std::move(drawings);
    return {};
}

QString bakeDrawingEffects(Document &next,Selection where,const BakeProgress &progress) {
    auto &row=next.layers[where.row];
    // Use the actual compositor at stage resolution. The layer's outer
    // transform, opacity, mask, blend and parent still apply after baking.
    Document source;
    source.size=next.size;
    source.frameRect=next.frameRect;
    source.fps=next.fps;
    source.length=next.length;
    source.layers={Layer{row.id,row.name,true,false,row.drawings}};
    source.layers.first().effects=row.effects;
    if (row.graphic()) {
        // An unmorphed graphic with an instant reveal is a single hold.
        source.layers.first().vectorArt=std::exchange(row.vectorArt,{});
        source.layers.first().title=std::exchange(row.title,{});
        const int first=row.clip ? std::max(row.clip->begin,row.reveal.start) : row.reveal.start;
        if (row.clip && first>=row.clip->end) return "Move the reveal inside the title clip before rasterizing.";
        row.reveal={};
        int end=std::max({first+1,next.length,where.frame+1});
        for (const auto &track:row.motion.tracks)
            if (!track.keys.isEmpty()) end=std::max(end,track.keys.lastKey()+1);
        if (row.clip) {
            end=row.clip->end;
            row.clip.reset();
        }
        row.drawings={next.blankDrawing(first,end)};
        row.drawings.first().artwork.first().name=row.name;
    }
    Tiles tiles;
    const int count=int(row.drawings.size());
    for (int i=0;i<count;++i) {
        if (progress && !progress(i,count)) return "Rasterization canceled.";
        auto &drawing=row.drawings[i];
        Artwork result;
        if (drawing.artwork.size()==1) {
            result.name=drawing.artwork.first().name;
            result.alphaLocked=drawing.artwork.first().alphaLocked;
        } else result.name=row.name;
        if (auto why=tiles.capture(source.stageImage(drawing.begin),result.pixels);!why.isEmpty())
            return why;
        drawing.artwork={std::move(result)};
    }
    if (progress && !progress(count,count)) return "Rasterization canceled.";
    row.effects.removeIf([](const Effect &fx){return fx.enabled;});
    return {};
}

template<class Operation>
QString commitBake(Session &s,bool artwork,Operation operation) {
    const auto version=s.version;
    auto next=s.project.doc;
    const auto project=s.project.id;
    const auto initial=s.target;
    auto dest=initial;
    if (!artwork) dest.art=0;
    if (auto why=operation(next,dest);!why.isEmpty()) return why;
    if (s.version!=version || s.project.id!=project || s.project.doc.activeScene!=next.activeScene ||
        s.target.frame!=initial.frame || s.target.row!=initial.row || s.target.art!=initial.art)
        return "The scene changed. Review the layers before trying again.";
    QString why;
    if (!fitsStorage(next,why)) return why;
    if (!s.commit(std::move(next),dest)) return "This change would leave an invalid project.";
    return {};
}
}

QString rasterizeCopy(Session &s,QVector<int> roots,BakeProgress progress) {
    if (roots.isEmpty()) return "Select at least one visible timeline layer.";
    std::sort(roots.begin(),roots.end());
    return commitBake(s,false,[&](Document &next,Selection &dest)->QString {
        const auto &layers=std::as_const(next.layers);
        QSet<int> selected;
        int end=-1;
        for (int i:roots) {
            if (i<0 || i>=layers.size() || i<end) return "Select independent rows.";
            const auto &row=layers.at(i);
            if (row.stack.depth || stackGuide(row) || row.locked || !row.visible || row.referenceOnly)
                return "Choose visible, unlocked top-level layers or groups.";
            end=stackEnd(layers,i);
            for (int j=i;j<end;++j)
                if (layers.at(j).referenceOnly) return "Exclude reference footage before baking.";
            selected.insert(i);
        }
        // Only flatten consecutive roots. A partially selected clip chain
        // keeps its live mask links by replacing each selected row in place.
        QVector<QVector<int>> runs;
        bool join=false;
        for (int i:roots) {
            bool complete=true;
            int base=stackInsertionPoint(layers,i);
            do {
                complete&=selected.contains(base) && !usesBackdrop(layers,base);
                if (!layers.at(base).stack.clipped) break;
                base=nextPaint(layers,base);
                if (base<0) return "Attach the clipping chain to a base first.";
            } while (true);
            if (!complete && layers.at(i).stack.blend==Blend::PassThrough && usesBackdrop(layers,i))
                return "Isolate pass-through blends that use an outside backdrop first.";
            if (!join || !complete || nextPaint(layers,runs.last().last())!=i)
                runs.append(QVector<int>{});
            runs.last().append(i);
            join=complete;
        }
        if (layers.size()+runs.size()>MaxLayers)
            return QString("Free %1 timeline rows to keep these sources editable.").arg(runs.size());
        QVector<Layer> outputs;
        for (int n=0;n<runs.size();++n) {
            const auto &run=runs.at(n);
            const int first=run.first();
            auto source=next;
            source.background=QColor{};
            for (int i=0;i<source.layers.size();i=stackEnd(layers,i)) {
                if (run.contains(i)) continue;
                // Leave parent motion in place even for an unselected guide.
                auto &other=source.layers[i];
                other.visible=false;
                other.stack.clipped=false;
            }
            Layer result{next.nextId++,run.size()>1 ? QString("Merged artwork") :
                         layers.at(first).name+" · Raster",true,false,{}};
            if (run.size()==1) {
                auto &row=source.layers[first];
                result.stack=resultStack(row.stack,false);
                result.alphaLocked=row.alphaLocked;
                row.stack.clipped=false;
                row.stack.mask=Mask::Show;
                if (!through(row)) {
                    row.stack.blend=Blend::Normal;
                    result.opacity=row.opacity;
                    row.opacity=1;
                }
            }
            auto step=[&](int done,int total){
                if (!progress) return true;
                if (runs.size()==1) return progress(done,total);
                return progress(n*1000+int(qint64(done)*1000/std::max(1,total)),int(runs.size())*1000);
            };
            if (auto error=captureFrames(next,source,result,step);!error.isEmpty()) return error;
            outputs.append(std::move(result));
        }
        for (int i:roots) {
            if (audible(next,i,stackEnd(layers,i))) next.layers[i].opacity=0;
            else next.layers[i].visible=false;
        }
        for (int n=int(runs.size())-1;n>=0;--n)
            next.layers.insert(runs.at(n).first(),std::move(outputs[n]));
        dest.row=roots.first();
        return {};
    });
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
    if (!mergeDown && !items[s.target.art].stack.group) return childWarning(s,false);
    if (transformedGroup(items,s.target.art))
        return "Rasterize the timeline layer to include the parent artwork group’s transform.";
    const int last=mergeDown?stackEnd(items,s.target.art):s.target.art;
    const int end=stackEnd(items,last);
    for (int i=s.target.art;i<end;++i) if (items[i].puppet || items[i].animated() || items[i].special())
        return "Rasterize the timeline layer to include all artwork animation and typed content.";
    return {};
}

QString bake(Session &s,bool artwork,bool mergeDown,BakeProgress progress) {
    if (auto why=bakeWarning(s,artwork,mergeDown);!why.isEmpty()) return why;
    return commitBake(s,artwork,[&](Document &next,Selection dest) {
        if (artwork && !mergeDown && !s.artwork()->stack.group) return bakeChild(next,dest,progress);
        return artwork ? bakeArtwork(next,dest,mergeDown) : bakeTimeline(next,dest.row,mergeDown,progress);
    });
}

QString rasterizeEffectsWarning(const Session &s,std::optional<bool> artwork) {
    const auto &doc=s.project.doc;
    const int index=s.target.row;
    if (index<0 || index>=doc.layers.size()) return "Select a drawing layer.";
    if (artwork.value_or(s.artworkScope)) return childWarning(s,true);
    const auto &row=doc.layers.at(index);
    bool enabled=false;
    for (const auto &fx:row.effects) {
        if (!fx.enabled) continue;
        enabled=true;
        if (!spatialEffect(fx.type) || animatedEffect(fx))
            return "For animated or motion effects, use Rasterize on the timeline layer or Bake frame to pixels.";
    }
    if (!enabled) return "Enable a pixel effect on this layer first.";
    if ((row.special() && !row.graphic()) || row.stack.group || row.mesh || rigOwner(doc,index)>=0 ||
        row.reveal.duration>1 || !row.morph.isEmpty() || animatedGraphic(row))
        return "Use Rasterize on the timeline layer or group to include its animation.";
    if (!row.graphic() && row.drawings.isEmpty()) return "Add a drawing to this layer first.";
    if (!s.atSource()) return frameEditWarning(doc,index,s.target.frame);
    if (stackLocked(doc.layers,index) || !stackVisible(doc.layers,index))
        return "Show and unlock this layer and its parent groups first.";
    for (const auto &drawing:row.drawings)
        for (const auto &art:drawing.artwork) {
            if (art.puppet || art.animated() || art.special()) return "Use Rasterize on the timeline layer to include artwork animation.";
            if (art.locked || !art.visible) return "Show and unlock all artwork in these drawings first.";
        }
    return {};
}

QString rasterizeEffects(Session &s,BakeProgress progress,std::optional<bool> artwork) {
    if (auto why=rasterizeEffectsWarning(s,artwork);!why.isEmpty()) return why;
    const bool child=artwork.value_or(s.artworkScope);
    return commitBake(s,child,[&](Document &next,Selection dest) {
        return child ? bakeChild(next,dest,progress) : bakeDrawingEffects(next,dest,progress);
    });
}
}
