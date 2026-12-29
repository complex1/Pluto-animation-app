#include "artwork_space.h"
#include "composite.h"
#include "effect_inspection.h"
#include "preview_cache.h"
#include "puppet_render.h"
#include "rig.h"
#include "sampling.h"
#include <type_traits>
#include <memory>
#include <cmath>
#include <QCache>
#include <QHash>
#include <QPaintEngine>
#include <QSet>
#include <QScopedValueRollback>

namespace cel {
QRect compositorBounds(const QPainter &p,QSize size) {
    QRectF bounds({},size);
    if (p.hasClipping()) bounds&=p.clipBoundingRect();

    // The painter's own clip can be the entire paper even for a tiny pen
    // update. Raster engines also have a physical clip in backing-store
    // coordinates. deviceTransform includes the widget offset and pixel ratio.
    // For a direct image target without a system clip, use its physical size.
    auto *engine=p.paintEngine();
    if (engine && engine->type()==QPaintEngine::Raster && p.deviceTransform().isAffine()) {
        auto pixels=engine->systemClip().boundingRect();
        if (pixels.isEmpty() && engine->paintDevice()==p.device())
            pixels=QRect(0,0,p.device()->width(),p.device()->height());
        bool ok=false;
        const auto inverse=p.deviceTransform().inverted(&ok);
        // Allow a device pixel on each edge for coverage and rounding.
        if (ok && !pixels.isEmpty())
            bounds&=inverse.mapRect(QRectF(pixels).adjusted(-1,-1,1,1));
    }
    return bounds.toAlignedRect();
}

namespace {
// Accumulate the complete parent chain before sampling. Rasterize a small
// source patch, including one pixel of overlap for bilinear filtering. This
// prevents seams on rotated tile boundaries without flattening the project.
struct PassStack;
struct Projection {
    std::shared_ptr<PassStack> children;
    int local=-1;
    bool resample=false,filtered=false;
    QTransform matrix;
    QRect occupied;
    QImage symbol;
    MeshPatch mesh;
    QImage sampleSymbol(QRect target) const {
        if (symbol.isNull() || !matrix.isInvertible() ||
            !matrix.mapRect(QRectF(occupied).adjusted(-1,-1,1,1)).intersects(QRectF(target))) return {};
        return mappedImage(symbol,occupied.topLeft(),target,matrix,!nearestRasterExport);
    }
    QImage sample(const Drawing &pose, QRect target) const {
        if (occupied.isEmpty() || !matrix.isInvertible()) return {};
        const auto region = matrix.inverted().mapRect(QRectF(target)).adjusted(-1,-1,1,1);
        const auto patch = region.intersected(QRectF(occupied)).toAlignedRect();
        if (patch.isEmpty()) return {};
        QImage source(patch.size(),QImage::Format_ARGB32_Premultiplied);
        source.fill(Qt::transparent);
        QPainter painter(&source);
        painter.translate(-patch.topLeft());
        painter.setClipRect(patch);
        pose.composite(painter);
        painter.end();
        return mappedImage(source,patch.topLeft(),target,matrix,!nearestRasterExport);
    }
};

// Keep the child stack projected into the parent's output grid. Pass-through
// symbols may then blend against the actual painted pixels under the instance.
struct PassStack {
    QVector<Layer> rows;
    QVector<Projection> poses;
    QPolygonF clip;
    int frame=0;
};

// A null tile is transparent. Group blending works a tile at a time.
// A transformed drawing also needs its inverse-mapped source patch.
struct Tile {
    int key;
    QSize size;
    int frame;
    QPoint origin;
    const Projection *projections;

    QImage clear(QColor color = Qt::transparent) const {
        QImage tile(size, QImage::Format_ARGB32_Premultiplied);
        tile.fill(color);
        return tile;
    }

    void over(QImage &dest, const QImage &src, double opacity, Blend blend) const {
        if (src.isNull() || opacity <= 0) return;
        if (dest.isNull() && opacity == 1) {
            dest = src;
            return;
        }
        if (dest.isNull()) dest = clear();
        if (blend>=Blend::Darken) {
            blendImage(dest,src,opacity,blend);
            return;
        }
        QPainter p(&dest);
        p.setOpacity(opacity);
        if (blend == Blend::Multiply) p.setCompositionMode(QPainter::CompositionMode_Multiply);
        if (blend == Blend::Screen) p.setCompositionMode(QPainter::CompositionMode_Screen);
        p.drawImage(0, 0, src);
    }

    // Interpolate premultiplied results once for the entire chain. Repeatedly
    // applying the same feather per layer would thicken soft edges. A pass-
    // through group's children see the actual backdrop at any opacity.
    void mix(QImage &dest, const QImage &result, const QImage *mask, double opacity, bool inverse) const {
        if (result.isNull() || result.cacheKey() == dest.cacheKey()) return;
        const int level = qRound(255 * opacity);
        if (!mask) {
            if (level == 0) return;
            if (level == 255) { dest = result; return; }
        }
        if (dest.isNull()) dest = clear();
        for (int y = 0; y < size.height(); ++y) {
            auto *out = dest.scanLine(y);
            const auto *src = result.constScanLine(y);
            const auto *alpha = mask
                ? reinterpret_cast<const QRgb *>(mask->constScanLine(y)) : nullptr;
            for (int x = 0; x < size.width(); ++x) {
                int a = alpha ? (qAlpha(alpha[x]) * level + 127) / 255 : level;
                if (inverse) a = 255 - a;
                for (int c = 4*x; c < 4*x+4; ++c)
                    out[c] = uchar((src[c]*a + out[c]*(255-a) + 127) / 255);
            }
        }
    }

    void symbolStack(QImage &dest,const PassStack &child,double opacity) const {
        const QRect region(origin,size);
        if (!child.clip.boundingRect().intersects(region)) return;
        Tile nested{key,size,child.frame,origin,child.poses.constData()};
        auto result=dest;
        nested.render(result,child.rows,0,int(child.rows.size()));
        if (result.isNull()) return;
        const QRectF rect(region);
        const bool inside=child.clip.containsPoint(rect.topLeft(),Qt::OddEvenFill) &&
            child.clip.containsPoint(rect.topRight(),Qt::OddEvenFill) &&
            child.clip.containsPoint(rect.bottomLeft(),Qt::OddEvenFill) &&
            child.clip.containsPoint(rect.bottomRight(),Qt::OddEvenFill);
        if (inside && opacity==1) {dest=std::move(result);return;}
        QImage mask;
        if (!inside) {
            mask=clear();
            QPainter p(&mask);
            p.translate(-origin);
            p.setPen(Qt::NoPen);
            p.setBrush(Qt::white);
            p.drawPolygon(child.clip);
        }
        mix(dest,result,inside?nullptr:&mask,opacity,false);
    }

    template<class Items> QImage source(const Items &items, int i) const {
        const auto &item = items[i];
        QImage result;
        if constexpr (std::is_same_v<typename Items::value_type,Layer>) {
            if (projections && projections[i].filtered) {
                const auto &patch=projections[i].mesh;
                if (patch.image.isNull() || !QRect(patch.origin,patch.image.size()).intersects(QRect(origin,size))) return {};
                auto tile=clear();
                QPainter painter(&tile);
                painter.drawImage(patch.origin-origin,patch.image);
                return tile;
            }
        }
        if (item.stack.group) {
            render(result, items, i+1, stackEnd(items,i));
        } else if constexpr (std::is_same_v<typename Items::value_type, Artwork>) {
            result = item.pixels.tiles.value(key);
        } else if (item.mesh && projections) {
            const auto &patch=projections[i].mesh;
            if (patch.image.isNull() || !QRect(patch.origin,patch.image.size()).intersects(QRect(origin,size))) return {};
            result=clear();
            QPainter painter(&result);
            painter.drawImage(patch.origin-origin,patch.image);
        } else if (item.graphic() && projections) {
            const auto &pose=projections[i];
            if (!pose.occupied.intersects(QRect(origin,size))) return {};
            const double progress=item.reveal.at(pose.local);
            if (progress<=0) return {};
            // Paint directly in output pixels after the full transform. This
            // keeps curves and glyphs sharp even when a project is enlarged.
            result=clear();
            QPainter painter(&result);
            painter.setTransform(pose.matrix*QTransform::fromTranslate(-origin.x(),-origin.y()));
            if (item.vectorArt) drawVector(painter,*item.vectorArt,progress,pose.local);
            else drawTitle(painter,*item.title,progress,pose.local);
        } else if (item.video || !item.instance.source.isEmpty()) {
            if (projections && projections[i].children) symbolStack(result,*projections[i].children,1.);
            else if (projections) result = projections[i].sampleSymbol(QRect(origin,size));
        } else if (const auto *pose = item.at(projections ? projections[i].local : frame)) {
            if (projections && projections[i].resample)
                result = projections[i].sample(*pose,QRect(origin,size));
            else render(result, pose->artwork, 0, int(pose->artwork.size()));
        }
        return result;
    }

    template<class Items> void paint(QImage &dest, const Items &items, int i) const {
        const auto &item = items[i];
        if (!item.visible || item.opacity <= 0 || item.stack.mask != Mask::Show) return;
        if constexpr (std::is_same_v<typename Items::value_type,Layer>) {
            if (projections && projections[i].children && !projections[i].filtered) {
                symbolStack(dest,*projections[i].children,item.opacity);
                return;
            }
        }
        if (item.stack.blend == Blend::PassThrough && item.stack.group) {
            QImage before;
            if (item.opacity < 1) before = dest;
            render(dest, items, i+1, stackEnd(items,i));
            if (item.opacity < 1) {
                mix(before, dest, nullptr, item.opacity, false);
                dest = std::move(before);
            }
        } else {
            over(dest, source(items,i), item.opacity, item.stack.blend);
        }
    }

    template<class Items> void render(QImage &dest, const Items &items, int begin, int end) const {
        // Walk siblings bottom to top. Only consecutive clipped siblings
        // immediately ABOVE a base share that base, never a group's children.
        int siblings[MaxLayers];
        int n = 0;
        for (int i = begin; i < end && n < MaxLayers; i = stackEnd(items,i)) {
            if (stackGuide(items[i])) continue;
            siblings[n++] = i;
        }
        while (n) {
            const int i = siblings[--n];
            const auto &base = items[i];
            if (base.stack.clipped) continue; // No mask below this chain.
            const int first = n;
            while (n && items[siblings[n-1]].stack.clipped) --n;
            if (!base.visible) continue;
            if (first == n) {
                paint(dest, items, i);
                continue;
            }
            const auto mask = source(items,i);
            const bool inverse = base.stack.mask == Mask::Invert;
            if (!inverse && (mask.isNull() || base.opacity == 0)) continue;
            auto result = dest;
            if (base.stack.mask == Mask::Show) {
                // The base and its clips share a silhouette. Paint straight
                // color here, then apply coverage once below. Drawing the
                // base at its original alpha first would inflate a 50% edge
                // to 75% under solid paint. Mask groups isolate their alpha.
                auto color = mask.convertToFormat(QImage::Format_ARGB32);
                for (int y = 0; y < color.height(); ++y) {
                    auto *line = reinterpret_cast<QRgb *>(color.scanLine(y));
                    for (int x = 0; x < color.width(); ++x) line[x] |= 0xff000000u;
                }
                color.reinterpretAsFormat(QImage::Format_ARGB32_Premultiplied);
                over(result, color, 1, base.stack.blend);
            }
            for (int j = first-1; j >= n; --j) paint(result, items, siblings[j]);
            // With an inverted mask, an empty tile reveals everything.
            if (mask.isNull()) dest = std::move(result);
            else mix(dest, result, &mask, base.opacity, inverse);
        }
    }
};

template<class Items>
void composite(QPainter &p, const Items &items, const Surface &grid, int frame, QColor background,
               const Projection *projections = nullptr,PreviewCache *cache=nullptr,const QPolygonF &paper={}) {
    const auto clip=compositorBounds(p,grid.size);
    auto *page=cache ? cache->record(frame,grid.size,clip) : nullptr;
    for (int key = 0; key < grid.tileCount(); ++key) {
        const auto rect = grid.tileRect(key);
        if (!clip.intersects(rect)) continue;
        Tile tile{key,rect.size(),frame,rect.topLeft(),projections};
        QImage dest;
        if (background.isValid()) {
            if (paper.isEmpty()) dest=tile.clear(background);
            else {
                dest=tile.clear();
                QPainter fill(&dest);
                fill.setPen(Qt::NoPen);
                fill.setBrush(background);
                fill.translate(-rect.topLeft());
                fill.drawPolygon(paper);
            }
        }
        tile.render(dest, items, 0, int(items.size()));
        if (!dest.isNull()) {
            p.drawImage(rect.topLeft(), dest);
            if (page) page->tiles.append({rect.topLeft(),std::move(dest)});
        }
    }
}
}

namespace {
QRect inkRect(const QImage &image) {
    int left=image.width(), top=image.height(), right=-1, bottom=-1;
    for (int y=0; y<image.height(); ++y) {
        const auto line = reinterpret_cast<const QRgb *>(image.constScanLine(y));
        int x = 0;
        while (x<image.width() && !qAlpha(line[x])) ++x;
        if (x==image.width()) continue;
        left = std::min(left,x);
        top = std::min(top,y);
        bottom = y;
        x = image.width()-1;
        while (x>right && !qAlpha(line[x])) --x;
        right = std::max(right,x);
    }
    return QRect(QPoint(left,top),QPoint(right,bottom));
}
QPointF centered(QSize host,QSize source) {
    return {(host.width()-source.width())*.5,(host.height()-source.height())*.5};
}
}

// A shared descendant can be reached from several independent branches.
// Cache only within one top-level render so edits and undo cannot reuse a
// stale image. The memory limit also covers high-resolution sources.
namespace {
struct SymbolRender {
    QRect occupied;
    QImage ink;
};
struct RenderPass {
    QCache<QPair<QString,QPair<int,QSize>>,SymbolRender> cache{96*1024};
    QSet<QString> active;
    int projectedLayers=0;
    QHash<QString,bool> scalable;
    bool hasGraphics(const Document &doc,const Scene &scene) {
        for (const auto &layer : scene.layers) {
            if (layer.graphic() || layer.mesh) return true;
            const auto &id=layer.instance.source;
            if (id.isEmpty()) continue;
            if (!scalable.contains(id)) {
                scalable.insert(id,false);
                if (const auto *source=doc.symbol(id)) scalable[id]=hasGraphics(doc,source->scene);
            }
            if (scalable.value(id)) return true;
        }
        return false;
    }
};
thread_local RenderPass *currentPass=nullptr;

SymbolRender renderSymbol(const Document &parent,const Symbol &symbol,int frame,RenderPass &pass,bool includeReferences,QSize size) {
    const auto key=qMakePair(symbol.id,qMakePair(frame,size));
    if (auto *hit=pass.cache.object(key)) return *hit;
    if (pass.active.contains(symbol.id) || pass.active.size()>=MaxSymbols) return {};
    pass.active.insert(symbol.id);
    auto source=symbolDocument(symbol,parent.symbols);
    if (!source.includeBackgroundInSymbols) source.background=QColor{};
    auto image=source.imageAtSize(frame,size,includeReferences);
    pass.active.remove(symbol.id);
    SymbolRender result;
    result.occupied=inkRect(image);
    if (!result.occupied.isEmpty())
        result.ink=result.occupied==image.rect() ? image : image.copy(result.occupied);
    pass.cache.insert(key,new SymbolRender(result),1+result.ink.sizeInBytes()/1024);
    return result;
}
}

static void projectTimeline(QPainter &,const Document &,int,const QTransform &,bool,QSize,bool,PreviewCache *,PassStack *,const QVector<bool> *stageRoots=nullptr);

// A drawing can use the timeline renderer without giving its children
// independent exposure intervals. Strip sampled pixels of animation to
// terminate recursion when projecting a temporary layer.
static Layer projectArtwork(const Artwork &art,int id,int frame) {
    auto row=artworkLayer(art,id);
    if (!art.special() && !art.stack.group) {
        row.drawings={Drawing{id+MaxLayers,frame,frame+1}};
        row.drawings.first().artwork.first().pixels=puppetPixels(art,frame);
    }
    return row;
}

static Surface renderArtworkRows(const Document &local,int frame) {
    Surface pixels;
    pixels.size=local.size;
    // Ask for the projected rows only. Materializing the full stage for a
    // small moving part would clear and rescan millions of empty pixels per
    // part, per frame. Filters that cross tiles still run once in projectTimeline.
    PassStack projected;
    QPainter unused;
    projectTimeline(unused,local,frame,{},false,pixels.size,false,nullptr,&projected);
    if (projected.rows.isEmpty()) return pixels;
    for (int i=0;i<pixels.tileCount();++i) {
        const auto box=pixels.tileRect(i);
        Tile tile{i,box.size(),frame,box.topLeft(),projected.poses.constData()};
        QImage patch;
        tile.render(patch,projected.rows,0,int(projected.rows.size()));
        if (!patch.isNull() && !inkRect(patch).isEmpty()) pixels.tiles.insert(i,std::move(patch));
    }
    return pixels;
}

Surface artworkPixels(const Artwork &art,int frame,int fps,const Document *host) {
    if (!art.special() && !art.animated()) return puppetPixels(art,frame);
    Document local;
    local.size=art.pixels.size;
    local.fps=fps;
    local.length=frame+1;
    local.background=QColor{};
    if (host && !art.instance.source.isEmpty()) local.symbols=host->symbols;
    auto row=projectArtwork(art,1,frame);
    if (host) row.parentOffset=localCameraShift(cameraParallax(*host,art.effects,frame,frame),{});
    row.stack={};
    row.visible=true;
    row.opacity=1;
    local.layers={std::move(row)};
    return renderArtworkRows(local,frame);
}

Drawing sampledDrawing(const Document &doc,const Drawing &source,int frame,int row,int playhead) {
    if (!needsArtworkSampling(&source)) return source;
    if (playhead<0) playhead=frame;
    if (std::any_of(source.artwork.cbegin(),source.artwork.cend(),[](const Artwork &art) {
            return (art.stack.group && art.animated()) ||
                std::any_of(art.effects.cbegin(),art.effects.cend(),
                    [](const Effect &fx){return fx.enabled && fx.type==Fx::Parallax;});
        })) {
        Document local;
        local.size=doc.size;
        local.fps=doc.fps;
        local.length=frame+1;
        local.background=QColor{};
        local.symbols=doc.symbols;
        for (int i=0;i<source.artwork.size();++i) {
            const auto &art=source.artwork.at(i);
            auto layer=projectArtwork(art,i+1,frame);
            const auto delta=cameraParallax(doc,art.effects,frame,playhead);
            if (!delta.isNull()) {
                // Apply only this part's displacement. The projected parent
                // already carries any active group parallax of its own.
                const auto outer=artworkSpace(source,i,doc.size,frame,doc.fps,false)*
                                 worldTransform(doc,doc.size,row,playhead);
                layer.parentOffset=localCameraShift(delta,outer);
            }
            local.layers.append(std::move(layer));
        }
        Drawing sample{source.id,source.begin,source.end};
        sample.artwork.first().pixels=renderArtworkRows(local,frame);
        return sample;
    }
    auto sample=source;
    for (auto &art:sample.artwork) {
        if (!art.puppet && !art.animated() && !art.special()) continue;
        art.pixels=artworkPixels(art,frame,doc.fps,&doc);
        art.motion={};
        art.effects.clear();
        art.puppet.reset();
        art.vectorArt.reset();
        art.title.reset();
        art.instance={};
        art.morph.clear();
        art.reveal={};
    }
    return sample;
}

// Use the source's local coordinates for motion handles. Cached tile bounds
// avoid rendering the entire clip on each pointer move.
QRectF symbolBounds(const Document &doc, int row, int frame) {
    const auto &instance = doc.layers[row].instance;
    const auto *source = doc.symbol(instance.source);
    if (!source) return {};
    const int local = symbolFrame(*source,instance,layerFrame(doc,row,frame),doc.fps);
    const auto origin = centered(doc.size,source->size);
    const QRectF page({},source->size);
    if (local<0 || (source->scene.background.isValid() && source->scene.includeBackgroundInSymbols)) return page.translated(origin);
    auto childDoc=symbolDocument(*source);
    childDoc.symbols=doc.symbols;
    const auto view=childDoc.cameraFrame(local).inverted();
    thread_local QCache<qint64,QRect> cache(2048);
    QRectF bounds;
    for (int r=0;r<source->scene.layers.size();++r) {
        const int t=layerFrame(source->scene,r,local);
        if (t<0 || !stackVisible(source->scene.layers,r)) continue;
        const auto &child=source->scene.layers[r];
        if (child.clip && !child.clip->contains(t)) continue;
        if (child.graphic())
            bounds |= (worldTransform(childDoc,source->size,r,local)*view).mapRect(child.graphicBounds(t));
        if (child.video && child.pictureFrame(t)<child.video->frames.size())
            bounds |= (worldTransform(childDoc,source->size,r,local)*view).mapRect(page);
        if (const auto *nested=doc.symbol(child.instance.source)) {
            const auto f=symbolFrame(*nested,child.instance,t,source->fps);
            if (f<0) continue;
            const auto matrix=worldTransform(childDoc,source->size,r,local)*view;
            const auto offset=centered(source->size,nested->size);
            bounds |= matrix.mapRect(QRectF(offset,nested->size));
        }
        const auto *pose = child.at(t);
        if (!pose || !stackVisible(source->scene.layers,r)) continue;
        const auto sample=sampledDrawing(childDoc,*pose,t,r,local);
        pose=&sample;
        QRect ink;
        for (int a=0;a<pose->artwork.size();++a) {
            if (!stackVisible(pose->artwork,a)) continue;
            const auto &surface=pose->artwork[a].pixels;
            for (auto it=surface.tiles.cbegin();it!=surface.tiles.cend();++it) {
                const auto key = it->cacheKey();
                if (!cache.contains(key)) cache.insert(key,new QRect(inkRect(*it)));
                const auto rect = *cache.object(key);
                if (!rect.isEmpty()) ink |= rect.translated(surface.tileRect(it.key()).topLeft());
            }
        }
        if (!ink.isEmpty())
            bounds |= (worldTransform(childDoc,source->size,r,local)*view).mapRect(QRectF(ink));
    }
    bounds &= page;
    return (bounds.isEmpty()?page:bounds).translated(origin);
}

static void projectTimeline(QPainter &p, const Document &doc, int frame, const QTransform &view,bool includeReferences,QSize output,bool cameraView,PreviewCache *cache,PassStack *pass,const QVector<bool> *stageRoots) {
    const auto base=cameraView?doc.outputSize():doc.size;
    Surface grid;
    grid.size = output.isEmpty() ? base : output;
    RenderPass root;
    QScopedValueRollback<RenderPass *> scope(currentPass,currentPass ? currentPass : &root);
    // Enlarge the compositing grid at high zoom, keeping all masks and
    // the painter's stage coordinates intact. A recursive call carries the
    // explicit grid size, so magnification happens only once.
    if (output.isEmpty()) {
        const auto screen=p.deviceTransform();
        const double scale=std::min(double(MaxDimension)/std::max(base.width(),base.height()),
                                     std::hypot(screen.m11(),screen.m12()));
        if (scale>1.01 && currentPass->hasGraphics(doc,doc)) {
            const auto pixels=base*scale;
            const auto high=QTransform::fromScale(double(pixels.width())/base.width(),
                                                   double(pixels.height())/base.height());
            p.save();
            p.setTransform(high.inverted(),true);
            compositeTimeline(p,doc,frame,view*high,includeReferences,pixels,cameraView,cache);
            p.restore();
            return;
        }
    }
    if (cache && cache->replay(p,frame,grid.size,compositorBounds(p,grid.size))) return;
    if (!pass && grid.size==doc.size && view.isIdentity() && std::none_of(doc.layers.cbegin(),doc.layers.cend(),
        [frame](const Layer &l){return l.special() || !l.effects.isEmpty() || l.skeleton || l.mesh || l.playback ||
            !l.parentOffset.isIdentity() || !l.motion.empty() || needsArtworkSampling(l.at(frame));})) {
        composite(p,doc.layers,grid,frame,doc.background,nullptr,cache);
        return;
    }
    auto rows = doc.layers;
    QVector<Projection> poses(rows.size());
    RigPass rigs(doc,frame);
    // A projective transform made on the stage can move ink into the shot
    // from outside the camera. Defer the entire isolated stack in this case.
    // Cropping its source first would lose that ink and change the corners.
    const bool reframed=cameraView && (view!=QTransform{} || grid.size!=doc.size);
    QVector<bool> stageRows;
    int stageEnd=0;
    for (int i=0; i<rows.size(); ++i) {
        // In the extra stage pass, only requested subtrees need pixels.
        // Their outer masks and parents are still composed in camera space.
        if (stageRoots && i>=stageEnd) {
            if (!stageRoots->at(i)) continue;
            stageEnd=stackEnd(rows,i);
        }
        auto &row = rows[i];
        if (!includeReferences && row.referenceOnly) row.visible=false;
        if (row.camera || row.transformOnly || !stackVisible(rows,i)) continue;
        auto &pose = poses[i];
        pose.local=layerFrame(doc,i,frame);
        if (pose.local<0 || (row.clip && !row.clip->contains(pose.local))) {
            row.visible=false;
            continue;
        }
        row.opacity *= row.effects.isEmpty() ? row.motion.value(Opacity,pose.local)/100. :
            modifiedMotion(row.motion,row.effects,pose.local,doc.fps).value(Opacity,pose.local)/100.;
        pose.matrix = worldTransform(doc,doc.size,i,frame)*view;
        if (reframed && std::any_of(row.effects.cbegin(),row.effects.cend(),
                [](const Effect &e){return e.enabled && e.stageSpace;})) {
            if (stageRows.isEmpty()) stageRows.resize(rows.size());
            stageRows[i]=true;
            i=stackEnd(rows,i)-1;
            continue;
        }
        if (row.stack.group) continue;
        // Morph before skinning. A mesh samples the original artwork at
        // this same local time and deforms the texture only at the vertices.
        if (!row.mesh && !row.morph.isEmpty()) {
            row.vectorArt=row.vectorAt(pose.local);
            row.morph.clear();
        }
        pose.mesh=rigs.apply(i,row,pose.local,pose.matrix,grid.size,includeReferences);
        // A rig mesh asks layerTexture() for its isolated source. That call
        // evaluates the puppet, so a second pass here would warp it twice.
        if (row.mesh) continue;
        if (row.graphic()) {
            const auto box=pose.matrix.mapRect(row.graphicBounds(pose.local)).adjusted(-2,-2,2,2);
            pose.occupied=box.intersected(QRectF({},grid.size)).toAlignedRect();
            continue;
        }
        if (row.video) {
            const auto at=row.video->offset;
            pose.matrix=QTransform::fromTranslate(at.x(),at.y())*pose.matrix;
            pose.symbol=row.video->image(row.pictureFrame(pose.local));
            pose.occupied=pose.symbol.rect();
            continue;
        }
        if (!row.instance.source.isEmpty()) {
            const auto *source = doc.symbol(row.instance.source);
            if (!source) continue;
            const int local = symbolFrame(*source,row.instance,pose.local,doc.fps);
            if (local<0) continue;
            const auto origin = centered(doc.size,source->size);
            pose.matrix = QTransform::fromTranslate(origin.x(),origin.y())*pose.matrix;
            // Isolate spatial filters and an explicitly painted background.
            // Bound recursive fan-out even for large nested libraries.
            if (row.stack.blend==Blend::PassThrough && currentPass->projectedLayers+source->scene.layers.size()<=512 &&
                !currentPass->active.contains(source->id) &&
                !(source->scene.includeBackgroundInSymbols && source->scene.background.alpha() && source->scene.background.isValid()) &&
                std::none_of(row.effects.cbegin(),row.effects.cend(),[](const auto &fx){return fx.enabled && spatialEffect(fx.type);})) {
                const auto child=symbolDocument(*source,doc.symbols);
                auto stack=std::make_shared<PassStack>();
                stack->frame=local;
                stack->clip=pose.matrix.map(QPolygonF(QRectF({},source->size)));
                currentPass->active.insert(source->id);
                currentPass->projectedLayers+=child.layers.size();
                projectTimeline(p,child,local,child.cameraFrame(local).inverted()*pose.matrix,includeReferences,
                                grid.size,true,nullptr,stack.get());
                currentPass->active.remove(source->id);
                pose.children=std::move(stack);
                continue;
            }
            auto raster=source->size;
            // Re-render a vector source at the on-screen resolution of the
            // instance before composing it with the surrounding layers.
            if (currentPass->hasGraphics(doc,source->scene)) {
                const double scale=std::min(double(MaxDimension)/std::max(raster.width(),raster.height()),
                    std::max(std::hypot(pose.matrix.m11(),pose.matrix.m12()),std::hypot(pose.matrix.m21(),pose.matrix.m22())));
                if (scale>1.001) {
                    raster*=scale;
                    pose.matrix=QTransform::fromScale(double(source->size.width())/raster.width(),
                                                       double(source->size.height())/raster.height())*pose.matrix;
                }
            }
            const auto rendered=renderSymbol(doc,*source,local,*currentPass,includeReferences,raster);
            pose.occupied=rendered.occupied;
            pose.symbol=rendered.ink;
            continue;
        }
        const auto *drawing = row.at(pose.local);
        if (needsArtworkSampling(drawing)) {
            // Replace only this render pass's drawing. Sampling once before
            // tile traversal also gives filters, resampling and clipping the
            // deformed bounds, including newly occupied tiles.
            auto sample=sampledDrawing(doc,*drawing,pose.local,i,frame);
            row.drawings={std::move(sample)};
            drawing=&row.drawings.constFirst();
        }
        pose.resample=grid.size!=doc.size || !pose.matrix.isIdentity();
        if (!drawing || !pose.resample) continue;
        for (const auto &art : drawing->artwork)
            for (auto it=art.pixels.tiles.cbegin(); it!=art.pixels.tiles.cend(); ++it)
                pose.occupied |= art.pixels.tileRect(it.key());
    }
    // Resolve spatial filters from leaves up. Gather each isolated source once
    // across tile boundaries so blur kernels, grids and mesh edges never restart
    // at a tile seam. Outer opacity, masks and blend are applied by the caller.
    std::optional<PassStack> stage;
    const double scale=double(grid.size.width())/base.width();
    for (int i=rows.size()-1;i>=0;--i) {
        auto &row=rows[i];
        auto &pose=poses[i];
        if (pose.local<0 || !std::any_of(row.effects.cbegin(),row.effects.cend(),
            [](const Effect &e){return e.enabled && spatialEffect(e.type);})) continue;
        const auto isolateGroup=[&] {
            if (!row.stack.group) return;
            if (row.stack.blend==Blend::PassThrough) row.stack.blend=Blend::Normal;
            for (int j=i+1;j<stackEnd(rows,i);++j) poses[j]={};
        };
        if (cache && cache->filter(i,grid.size,pose.mesh)) {
            isolateGroup();
            pose.filtered=true;
            continue;
        }
        if (!stageRows.isEmpty() && stageRows.at(i)) {
            if (!stage) projectTimeline(p,doc,frame,{},includeReferences,doc.size,false,nullptr,&stage.emplace(),&stageRows);
            const auto &patch=stage->poses.at(i).mesh;
            if (!patch.image.isNull()) {
                const auto region=QRectF(patch.origin,patch.image.size()).adjusted(-1,-1,1,1);
                const auto box=view.mapRect(region).intersected(QRectF({},grid.size)).toAlignedRect();
                if (!box.isEmpty()) {
                    const auto image=mappedImage(patch.image,patch.origin,box,view,!nearestRasterExport);
                    const auto ink=inkRect(image);
                    if (!ink.isEmpty()) pose.mesh={box.topLeft()+ink.topLeft(),image.copy(ink)};
                }
            }
            isolateGroup();
            pose.filtered=true;
            if (cache) cache->rememberFilter(i,grid.size,pose.mesh);
            continue;
        }
        QImage image(grid.size,QImage::Format_ARGB32_Premultiplied);
        image.fill(Qt::transparent);
        {
            QPainter painter(&image);
            for (int key=0;key<grid.tileCount();++key) {
                const auto rect=grid.tileRect(key);
                Tile tile{key,rect.size(),frame,rect.topLeft(),poses.constData()};
                const auto patch=tile.source(rows,i);
                if (!patch.isNull()) painter.drawImage(rect.topLeft(),patch);
            }
        }
        isolateGroup();
        for (const auto &fx : std::as_const(row.effects)) {
            if (!fx.enabled || !spatialEffect(fx.type)) continue;
            if (fx.type==Fx::Perspective || fx.type==Fx::Warp) image=distortImage(image,fx,pose.local);
            else image=filterImage(image,fx,pose.local,scale,pose.matrix,doc.fps);
        }
        const auto ink=inkRect(image);
        pose.filtered=true;
        pose.mesh={ink.topLeft(),ink.isEmpty() ? QImage{} : ink==image.rect() ? image : image.copy(ink)};
        if (cache) cache->rememberFilter(i,grid.size,pose.mesh);
    }
    if (pass) {
        pass->poses=std::move(poses);
        pass->rows=std::move(rows);
        return;
    }
    const auto paper=cameraView && !doc.infiniteBackground ?
        view.map(QPolygonF(QRectF({},doc.size))) : QPolygonF{};
    composite(p, rows, grid, frame, doc.background, poses.constData(),cache,paper);
}
void compositeTimeline(QPainter &p,const Document &doc,int frame,const QTransform &view,bool includeReferences,QSize output,bool cameraView,PreviewCache *cache) {
    projectTimeline(p,doc,frame,view,includeReferences,output,cameraView,cache,nullptr);
}
namespace {
// Preserve the hierarchy for transforms, rigs, playback and clipping.
// A visible clip base contributes its alpha, never its own painted area.
template<class T> void isolateForBounds(QVector<T> &items,int target) {
    QVector<bool> keep(items.size());
    const auto include=[&](int i) {
        for (int j=i,end=stackEnd(items,i);j<end;++j) keep[j]=true;
    };
    include(target);
    for (int i=target;i>=0;i=stackParent(items,i)) {
        keep[i]=true;
        int base=i;
        while (base>=0 && items.at(base).stack.clipped) base=nextPaint(items,base);
        if (base==i || base<0) continue;
        include(base);
        if (items.at(base).stack.mask==Mask::Show) items[base].stack.mask=Mask::Hide;
    }
    for (int i=0;i<items.size();++i) if (!keep.at(i)) items[i].visible=false;
}
}

void isolateEffectSource(Document &doc,int row,int frame,int art) {
    doc.background=QColor{};
    if (row<0 || row>=doc.layers.size()) return;
    isolateForBounds(doc.layers,row);
    if (art<0) return;
    auto &layer=doc.layers[row];
    const int index=layer.indexAt(layerFrame(doc,row,frame));
    if (index>=0 && art<layer.drawings.at(index).artwork.size())
        isolateForBounds(layer.drawings[index].artwork,art);
}

QRect renderedLayerBounds(const Document &doc,int row,int frame,int art) {
    if (row<0 || row>=doc.layers.size()) return {};
    auto isolated=doc;
    isolateForBounds(isolated.layers,row);
    if (art>=0) {
        auto &layer=isolated.layers[row];
        const int index=layer.indexAt(layerFrame(doc,row,frame));
        if (index<0 || art>=layer.drawings.at(index).artwork.size()) return {};
        isolateForBounds(layer.drawings[index].artwork,art);
    }
    PassStack projected;
    QPainter unused;
    projectTimeline(unused,isolated,frame,{},true,doc.size,false,nullptr,&projected);
    Surface grid;
    grid.size=doc.size;
    QRect bounds;
    for (int key=0;key<grid.tileCount();++key) {
        const auto rect=grid.tileRect(key);
        Tile tile{key,rect.size(),frame,rect.topLeft(),projected.poses.constData()};
        QImage image;
        tile.render(image,projected.rows,0,int(projected.rows.size()));
        if (image.isNull()) continue;
        const auto ink=inkRect(image);
        if (!ink.isEmpty()) bounds|=ink.translated(rect.topLeft());
    }
    return bounds;
}

void compositeArtwork(QPainter &p, const QVector<Artwork> &items) {
    composite(p, items, items.first().pixels, 0, {});
}
}
