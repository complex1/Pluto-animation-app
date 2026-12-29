#include "puppet_render.h"
#include "mesh_raster.h"
#include <QCache>
#include <QColorSpace>
#include <QThreadPool>
#include <QSemaphore>
#include <bit>

namespace cel {
namespace {
// PixelLift subtracts a feathered cut from the original premultiplied pixel.
// Reuse that coverage first. Source-over alone would fade even a fixed pin.
QRgb replaceCut(QRgb kept,QRgb cut,QRgb warped) {
    const int capacity=255-qAlpha(cut);
    const int remaining=255-qAlpha(warped);
    if (!remaining || !kept) return warped;
    if (remaining>=capacity) return warped+kept;
    auto scale=[&](int c){return (c*remaining+capacity/2)/capacity;};
    return warped+qRgba(scale(qRed(kept)),scale(qGreen(kept)),scale(qBlue(kept)),scale(qAlpha(kept)));
}

// Mesh expansion can put empty faces outside the canvas. Only warn when
// actual ink crosses the edge, and stop at the first such source pixel.
bool clipsInk(const PixelClip &clip,const Mesh &mesh,const QVector<QPointF> &posed) {
    const QRectF page({},clip.canvas);
    if (std::all_of(posed.cbegin(),posed.cend(),[&](QPointF v){return page.contains(v);})) return false;
    const auto origin=clip.bounds.topLeft()-QPoint(1,1);
    const auto inside=[&](int y,int left,int end,QPointF at,QPointF dx) {
        if (y<clip.bounds.top() || y>clip.bounds.bottom() ||
            (page.contains(at) && page.contains(at+dx*(end-left-1)))) return true;
        const auto *row=reinterpret_cast<const QRgb *>(clip.pixels.constScanLine(y-origin.y()));
        const int start=std::max(left,clip.bounds.left());
        end=std::min(end,clip.bounds.right()+1);
        at+=dx*(start-left);
        for (int x=start;x<end;++x,at+=dx)
            if (row[x-origin.x()] && !page.contains(at)) return false;
        return true;
    };
    return !mesh_raster::spans(mesh.triangles,posed,mesh.vertices,clip.canvas,inside);
}
}

std::optional<PuppetResult> renderPuppet(const PixelLift &lift,const Mesh &mesh,
                                        const QVector<QPointF> &posed,bool mapSelection,bool playback) {
    const auto &clip=lift.clip;
    const auto &kept=lift.remainder;
    const auto &mask=clip.selection.mask;
    const auto padded=clip.bounds.adjusted(-1,-1,1,1);
    if (!Document::supportsCanvas(clip.canvas) || clip.canvas!=kept.size || kept.edge!=TileEdge ||
        clip.bounds.isEmpty() || !QRect({},clip.canvas).contains(clip.bounds) ||
        clip.pixels.size()!=padded.size() || clip.pixels.format()!=QImage::Format_ARGB32_Premultiplied ||
        (!mask.isNull() && (mask.size()!=clip.canvas || mask.format()!=QImage::Format_Alpha8)) ||
        posed.size()!=mesh.vertices.size() || !validMesh(mesh)) return {};
    for (const auto p:posed)
        if (!(std::abs(p.x())<=HandleLimit && std::abs(p.y())<=HandleLimit)) return {};

    PuppetResult result{kept,{},false};
    QImage coverage;
    if (mapSelection && !mask.isNull()) {
        if (posed==mesh.vertices) result.selection=clip.selection;
        else {
            // The padded crop has exactly the same sampling origin as the ink.
            coverage=mask.copy(padded);
            result.selection.mask=QImage(clip.canvas,QImage::Format_Alpha8);
            if (coverage.isNull() || result.selection.mask.isNull()) return {};
            result.selection.mask.fill(0);
        }
    }

    // Split spans at tile boundaries. Allocate only on the first nonzero
    // sample and always read the original remainder, including on fold-over.
    const int columns=(kept.size.width()+TileEdge-1)/TileEdge;
    QVector<QImage> changed(kept.tileCount());
    const mesh_raster::Texture<QRgb> ink(clip.pixels);
    const mesh_raster::Texture<uchar> maskSample(coverage);
    auto *output=changed.data();
    const auto draw=[&](int y,int x,int end,QPointF uv,QPointF dx) {
        uv-=padded.topLeft();
        const auto *cut=y>=padded.top() && y<=padded.bottom() ?
            reinterpret_cast<const QRgb *>(clip.pixels.constScanLine(y-padded.top())) : nullptr;
        auto *alpha=coverage.isNull() ? nullptr : result.selection.mask.scanLine(y);
        while (x<end) {
            const int first=x/TileEdge*TileEdge,limit=std::min(end,first+TileEdge);
            const int key=(y/TileEdge)*columns+x/TileEdge;
            const auto original=kept.tiles.constFind(key);
            const bool present=original!=kept.tiles.cend();
            if (present && (original->size()!=kept.tileRect(key).size() ||
                original->format()!=QImage::Format_ARGB32_Premultiplied)) return false;
            const auto *base=present ?
                reinterpret_cast<const QRgb *>(original->constScanLine(y%TileEdge)) : nullptr;
            auto &tile=output[key];
            auto *out=tile.isNull() ? nullptr : reinterpret_cast<QRgb *>(tile.scanLine(y%TileEdge));
            for (;x<limit;++x,uv+=dx) {
                if (alpha) alpha[x]=std::max(alpha[x],maskSample(uv));
                const auto color=ink(uv);
                if (!color) continue;
                if (!out) {
                    if (present) tile=original->copy();
                    else {
                        tile=QImage(kept.tileRect(key).size(),QImage::Format_ARGB32_Premultiplied);
                        tile.setColorSpace(QColorSpace::SRgb);
                        tile.fill(0);
                    }
                    if (tile.isNull()) return false;
                    out=reinterpret_cast<QRgb *>(tile.scanLine(y%TileEdge));
                }
                const auto removed=cut && x>=padded.left() && x<=padded.right() ? cut[x-padded.left()] : 0;
                out[x-first]=base ? replaceCut(base[x-first],removed,color) : color;
            }
        }
        return true;
    };
    // Destructive edits reject an empty result. During animation a pin may
    // legitimately carry the cutout offscreen and back through the frame.
    // Split large previews by tile row. Each thread owns disjoint output
    // images and visits triangles in identical order, even through folds.
    // Never queue work behind a waiting export or preview worker.
    const bool parallel=playback && !mapSelection && qint64(padded.width())*padded.height()>=1000000;
    if (parallel) {
        constexpr int workers=4;
        QSemaphore done;
        bool ok[workers]={};
        auto stripe=[&](int i) {
            ok[i]=mesh_raster::spans(mesh.triangles,mesh.vertices,posed,kept.size,
                [&](int y,int x,int end,QPointF at,QPointF dx) {
                    return (y/TileEdge)%workers!=i || draw(y,x,end,at,dx);
                });
        };
        auto *pool=QThreadPool::globalInstance();
        int started=0;
        for (int i=1;i<workers;++i) {
            if (!pool->tryStart([&,i]{stripe(i);done.release();})) break;
            ++started;
        }
        stripe(0);
        for (int i=started+1;i<workers;++i) stripe(i);
        done.acquire(started);
        if (!std::all_of(std::begin(ok),std::end(ok),[](bool v){return v;})) return {};
    } else if (!mesh_raster::spans(mesh.triangles,mesh.vertices,posed,kept.size,draw)) return {};
    bool visible=false;
    for (int i=0;i<changed.size();++i) {
        auto &tile=changed[i];
        if (tile.isNull()) continue;
        visible=true;
        if (tile!=kept.tiles.value(i)) result.pixels.tiles.insert(i,std::move(tile));
    }
    if (!visible && !playback) return {};
    result.clipped=!playback && clipsInk(clip,mesh,posed);
    return result;
}

namespace {
struct PuppetSource {
    PixelLift lift;
    PuppetMesh mesh;

    qsizetype bytes() const {
        qsizetype size=lift.clip.pixels.sizeInBytes()+lift.clip.selection.mask.sizeInBytes();
        for (const auto &tile:lift.remainder.tiles) size+=tile.sizeInBytes();
        // Include mesh vectors, graph edges, weights and container overhead.
        return size+4096+mesh.mesh.vertices.size()*(256+mesh.anchors.size()*qsizetype(sizeof(double)));
    }
};

// Topology and the cutout depend on source pixels and the pin rest points,
// never on the current pose. Image keys change on paint and Undo. This key
// remains valid across temporary document copies and independent projects.
QVector<qint64> sourceKey(const Surface &pixels,const PuppetAnimation &animation) {
    QVector<qint64> key{pixels.size.width(),pixels.size.height(),pixels.edge,
        int(animation.grid),animation.density,animation.expansion,animation.mask.cacheKey(),
        animation.pins.size()};
    for (const auto &pin:animation.pins) {
        key.append(std::bit_cast<qint64>(double(pin.rest.x())));
        key.append(std::bit_cast<qint64>(double(pin.rest.y())));
    }
    for (auto it=pixels.tiles.cbegin();it!=pixels.tiles.cend();++it) {
        key.append(it.key());
        key.append(it->cacheKey());
    }
    return key;
}
}

Surface puppetPixels(const Artwork &art,int frame) {
    if (!art.puppet || art.pixels.tiles.isEmpty()) return art.pixels;
    const auto &animation=*art.puppet;
    const auto pins=puppetPose(animation,frame);
    if (std::all_of(pins.cbegin(),pins.cend(),[](const PuppetPin &p){
        return p.position==p.rest && p.angle==0.;
    })) return art.pixels;

    // Playback and export can run concurrently. Each thread keeps a bounded
    // set of immutable bindings, and evaluates fresh vertex positions per pose.
    thread_local QCache<QVector<qint64>,PuppetSource> sources(48*1024*1024);
    const auto key=sourceKey(art.pixels,animation);
    PuppetSource source;
    if (const auto *entry=sources.object(key)) {
        source=*entry;
        if (!posePuppet(source.mesh,pins)) return art.pixels;
    } else {
        auto lift=PixelLift::fromSurface(art.pixels,{{},animation.mask});
        if (!lift) return art.pixels;
        source.lift=std::move(*lift);
        const auto &clip=source.lift.clip;
        const auto bounds=clip.bounds.adjusted(-1,-1,1,1);
        const auto alpha=animation.mask.isNull()?clip.pixels:animation.mask.copy(bounds);
        source.mesh=solveAnimatedPuppet(alpha,bounds.topLeft(),animation.grid,animation.density,
                                        animation.expansion,pins);
        if (source.mesh.mesh.triangles.isEmpty()) return art.pixels;
        const auto cost=source.bytes();
        if (cost<=sources.maxCost()) sources.insert(key,new PuppetSource(source),cost);
    }
    auto result=renderPuppet(source.lift,source.mesh.mesh,source.mesh.posed,false,true);
    return result?std::move(result->pixels):art.pixels;
}
}
