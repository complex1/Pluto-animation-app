#include "expand_canvas.h"
#include "store.h"
#include <QPainter>
#include <QColorSpace>
#include <QSet>
#include <algorithm>
#include <array>

namespace cel {
namespace {
constexpr int Edge=TileEdge;
int columns(QSize size) { return (size.width()+Edge-1)/Edge; }

// Each destination tile spans at most four old tiles. A drawing split into
// many holds often shares all four. Reuse the new image across those holds.
using TileKey=std::pair<int,std::array<qint64,4>>;
struct Retiler {
    QSize size;
    QPoint shift;
    QMap<TileKey,QImage> cache;

    bool rebuild(Surface &source) {
        Surface result;
        result.size=size;
        QSet<int> patches;
        for (auto it=source.tiles.cbegin();it!=source.tiles.cend();++it) {
            const auto rect=source.tileRect(it.key()).translated(shift);
            if (rect.isEmpty() || rect.size()!=it->size()) return false;
            const int first=rect.y()/Edge*columns(size)+rect.x()/Edge;
            if (result.tileRect(first)==rect) {
                result.tiles.insert(first,*it);
                continue;
            }
            for (int y=rect.top()/Edge;y<=rect.bottom()/Edge;++y)
                for (int x=rect.left()/Edge;x<=rect.right()/Edge;++x)
                    patches.insert(y*columns(size)+x);
        }
        for (int index:patches) {
            const auto target=result.tileRect(index);
            const auto area=target.translated(-shift).intersected(QRect({},source.size));
            TileKey key{index,{}};
            std::array<int,4> inputs{};
            int count=0;
            for (int y=area.top()/Edge;y<=area.bottom()/Edge;++y)
                for (int x=area.left()/Edge;x<=area.right()/Edge;++x) {
                    const int id=y*columns(source.size)+x;
                    const auto it=source.tiles.constFind(id);
                    inputs[count]=id;
                    if (it!=source.tiles.cend()) key.second[count]=it->cacheKey();
                    ++count;
                }
            auto cached=cache.constFind(key);
            if (cached==cache.cend()) {
                QImage tile(target.size(),QImage::Format_ARGB32_Premultiplied);
                if (tile.isNull()) return false;
                tile.fill(Qt::transparent);
                tile.setColorSpace(QColorSpace::SRgb);
                QPainter p(&tile);
                p.setCompositionMode(QPainter::CompositionMode_Source);
                for (int n=0;n<count;++n) {
                    const auto it=source.tiles.constFind(inputs[n]);
                    if (it!=source.tiles.cend())
                        p.drawImage(source.tileRect(it.key()).topLeft()+shift-target.topLeft(),*it);
                }
                p.end();
                // Small repeated extensions must not leave a trail of empty tiles.
                const auto *pixels=reinterpret_cast<const QRgb *>(tile.constBits());
                if (std::none_of(pixels,pixels+tile.width()*tile.height(),[](QRgb c){return qAlpha(c);}))
                    tile={};
                cached=cache.insert(key,tile);
            }
            if (!cached->isNull()) result.tiles.insert(index,*cached);
        }
        source=std::move(result);
        return true;
    }
};

void moveKeys(PointTrack &track,QPointF delta) {
    for (auto &point:track) point.value+=delta;
}

void moveGeometry(Layer &row,QPointF delta) {
    if (row.vectorArt) {
        for (auto &shape:row.vectorArt->shapes) {
            shape.path.translate(delta);
            if (shape.gradient) {
                shape.gradient->start+=delta;
                shape.gradient->end+=delta;
            }
        }
        for (auto &track:row.morph) moveKeys(track,delta);
    }
    if (row.title) row.title->box.translate(delta);
    if (row.video) row.video->offset+=delta.toPoint();
    if (row.mesh)
        for (auto &point:row.mesh->vertices) point+=delta;
    if (row.skeleton) {
        for (auto &bone:row.skeleton->bones) {
            bone.head+=delta;
            bone.tail+=delta;
        }
        for (auto &chain:row.skeleton->chains) {
            chain.target+=delta;
            moveKeys(chain.keys,delta);
        }
    }
    // Bone translations, mesh offsets and spatial path handles are deltas.
}

void movePivot(Layer &row,QPointF delta) {
    // A plain, untransformed new layer still uses the default pivot.
    if (delta.isNull() || (row.motion.empty() && std::none_of(row.effects.cbegin(),row.effects.cend(),
            [](const Effect &fx){return fx.type==Fx::Spin || fx.type==Fx::Orient || fx.type==Fx::Noise;}))) return;
    auto shift=[](Track &track,double distance) {
        track.base+=distance;
        for (auto &key:track.keys) key.value+=distance;
    };
    shift(row.motion.tracks[PivotX],delta.x());
    shift(row.motion.tracks[PivotY],delta.y());
}

bool expandScene(Scene &scene,Retiler &tiles,QPointF centerShift) {
    // Paths use stage coordinates. Point offsets are relative to their paths.
    if (!tiles.shift.isNull())
        for (auto &path:scene.spacing.paths)
            for (auto &vertex:path.line) vertex+=tiles.shift;
    // Symbol definitions have their own page. Their instances are centered in
    // the host before applying any motion, so their local space follows the
    // new page center even when only one edge grows.
    auto origin=[&](int i)->QPointF {
        return i>=0 && !scene.layers.at(i).instance.source.isEmpty() ? centerShift : QPointF(tiles.shift);
    };
    for (int i=0;i<scene.layers.size();++i) {
        auto &row=scene.layers[i];
        if (row.camera) continue;
        for (auto &drawing:row.drawings)
            for (auto &art:drawing.artwork)
                if (!tiles.rebuild(art.pixels)) return false;
        const auto local=origin(i),parent=origin(transformParent(scene,i));
        if (!local.isNull()) moveGeometry(row,local);
        movePivot(row,local-centerShift);
        // The bind maps local to parent coordinates. Change both origins,
        // including for non-adjacent parents and rotated/scaled binds.
        if (local!=parent || !row.parentOffset.isIdentity())
            row.parentOffset=QTransform::fromTranslate(-local.x(),-local.y())*row.parentOffset*
                             QTransform::fromTranslate(parent.x(),parent.y());
    }
    return true;
}
}

bool expandCanvas(Document &doc,QMargins extra,QString &error) {
    error.clear();
    if (extra.left()<0 || extra.right()<0 || extra.top()<0 || extra.bottom()<0 || extra.isNull()) {
        error="Add pixels to at least one edge. Extending the canvas cannot crop existing artwork.";
        return false;
    }
    const qint64 width=qint64(doc.size.width())+extra.left()+extra.right();
    const qint64 height=qint64(doc.size.height())+extra.top()+extra.bottom();
    if (width>MaxCanvasDimension || height>MaxCanvasDimension ||
        !Document::supportsCanvas({int(width),int(height)})) {
        error="The extended canvas is too large. Reduce the width or height.";
        return false;
    }
    if (!doc.valid()) {
        error="The project cannot be resized.";
        return false;
    }
    auto next=doc;
    next.size=QSize(int(width),int(height));
    Retiler tiles{next.size,{extra.left(),extra.top()},{}};
    next.frameRect=doc.aperture().translated(tiles.shift);
    next.extendTools(doc.size,extra);
    const QPointF centerShift((width-doc.size.width())*.5,(height-doc.size.height())*.5);
    bool ok=expandScene(next,tiles,centerShift);
    for (auto &scene:next.otherScenes) {
        if (!ok) break;
        ok=expandScene(scene,tiles,centerShift);
    }
    if (!ok) {
        error="Could not resize the drawing tiles.";
        return false;
    }
    if (!next.valid()) {
        error="An artwork or transform would exceed its coordinate limits. Use smaller margins.";
        return false;
    }
    if (!fitsStorage(next,error)) return false;
    doc=std::move(next);
    return true;
}
}
