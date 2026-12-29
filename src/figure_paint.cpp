#include "figure_paint.h"
#include "figure.h"
#include "paint_blend.h"

namespace cel {
namespace {
bool emptyTile(const QImage &image) {
    for (int y=0;y<image.height();++y) {
        const auto *row=reinterpret_cast<const QRgb *>(image.constScanLine(y));
        for (int x=0;x<image.width();++x) if (row[x]) return false;
    }
    return true;
}

QImage blankTile(QSize size) {
    QImage image(size,QImage::Format_ARGB32_Premultiplied);
    image.setColorSpace(QColorSpace::SRgb);
    image.fill(Qt::transparent);
    return image;
}

// Draw fill and solid outline together before applying the selection. A
// feathered selection must not be applied twice where the two overlap.
bool paintSolids(Surface &surface,const VectorShape &shape,const QVector<QTransform> &copies,
                 const QImage &mask,bool locked,bool linear,const Brush &brush) {
    VectorArt art;
    QVector<QRect> bounds;
    for (const auto &copy:copies) {
        auto item=shape;
        item.path=copy.map(shape.path);
        if (art.shapes.contains(item)) continue;
        const auto box=vectorBounds({{item}}).intersected(QRectF({},surface.size));
        if (box.isEmpty()) continue;
        bounds.append(box.toAlignedRect());
        art.shapes.append(std::move(item));
    }
    if (art.shapes.isEmpty()) return true;
    for (int key=0;key<surface.tileCount();++key) {
        const auto tile=surface.tileRect(key);
        QRect clip;
        for (const auto &box:bounds) clip|=tile.intersected(box);
        if (clip.isEmpty()) continue;
        const auto original=surface.tiles.value(key);
        if (locked && original.isNull()) continue;
        // Most drag previews can use Qt's source-over renderer directly.
        // Do not spend a second pass blending a full 4K shape by hand.
        if (mask.isNull() && !locked && !linear && !brush.behind && brush.blend==Blend::Normal) {
            auto result=original.isNull() ? blankTile(tile.size()) : original.copy();
            if (result.isNull()) return false;
            QPainter painter(&result);
            painter.translate(-tile.topLeft());
            drawVector(painter,art);
            painter.end();
            if (original.isNull() ? !emptyTile(result) : result!=original)
                surface.tiles.insert(key,std::move(result));
            continue;
        }
        QImage stamp(clip.size(),QImage::Format_ARGB32_Premultiplied);
        if (stamp.isNull()) return false;
        stamp.fill(Qt::transparent);
        {
            QPainter painter(&stamp);
            painter.translate(-clip.topLeft());
            drawVector(painter,art);
        }
        QImage result;
        for (int y=clip.top();y<=clip.bottom();++y) {
            const int j=y-tile.y();
            const auto *row=reinterpret_cast<const QRgb *>(stamp.constScanLine(y-clip.y()));
            const auto *limit=mask.isNull() ? nullptr : mask.constScanLine(y);
            const auto *base=original.isNull() ? nullptr : reinterpret_cast<const QRgb *>(original.constScanLine(j));
            QRgb *out=nullptr;
            for (int x=clip.left();x<=clip.right();++x) {
                const auto pixel=row[x-clip.x()];
                const int alpha=limit ? (qAlpha(pixel)*limit[x]+127)/255 : qAlpha(pixel);
                if (!alpha) continue;
                const int i=x-tile.x();
                const QRgb before=base ? base[i] : 0;
                const auto color=qUnpremultiply(pixel)|0xff000000u;
                const auto paint=brush.behind ? color : brushBlendColor(before,color,brush.blend,locked);
                const auto after=blended(before,paint,alpha,brush.behind ? PaintMode::Behind :
                                         PaintMode::Front,locked,linear);
                if (before==after) continue;
                if (result.isNull()) {
                    result=original.isNull() ? blankTile(tile.size()) : original.copy();
                    if (result.isNull()) return false;
                }
                if (!out) out=reinterpret_cast<QRgb *>(result.scanLine(j));
                out[i]=after;
            }
        }
        if (!result.isNull()) surface.tiles.insert(key,std::move(result));
    }
    return true;
}
}

bool paintFigure(Surface &dst,const VectorShape &figure,const Stroke &ink,
                 const QVector<QTransform> &copies,const QImage &mask,bool locked) {
    if (!dst.tileCount() || copies.isEmpty() || (locked && dst.tiles.isEmpty()) ||
        (!mask.isNull() && (mask.size()!=dst.size || mask.format()!=QImage::Format_Alpha8)) ||
        !validVector({{figure}})) return false;
    const bool outline=figure.stroke.alpha() && figure.width>0;
    const bool textured=outline && ink.brush.active();
    Surface next=dst;
    if (figure.fill.alpha() || (outline && !textured)) {
        auto solid=figure;
        if (!outline || textured) solid.width=0;
        if (!paintSolids(next,solid,copies,mask,locked,ink.linearBlend,ink.brush)) return false;
    }
    if (textured) {
        const auto points=figureSamples(figure.path,2.);
        if (points.isEmpty() || !validBrush(ink.brush)) return false;
        auto stroke=ink;
        stroke.width=figure.width;
        stroke.color=figure.stroke;
        stroke.erase=false;
        stroke.points.clear();
        stroke.points.reserve(points.size());
        // Wet copies keep separate reservoirs sampled from the same artwork.
        // Dry and dual copies share one stroke's accumulated coverage.
        QVector<DabState> states(stroke.brush.wetActive() ? copies.size() : 1);
        if (stroke.brush.wetActive()) for (auto &state:states) state.pickup=next.tiles;
        double prior=0;
        for (const auto &point:points) {
            stroke.points.append({0,point,1.,0.,0.,{}});
            stampCopies(next,stroke,copies,mask,locked,prior,states);
            const auto count=stroke.points.size();
            if (count>1) prior+=QLineF(stroke.points.at(count-2).position,point).length();
        }
        // Dual operations such as Difference can remove a whole impression
        // when the second tip catches up, leaving no final ink in a new tile.
        if (stroke.brush.dual.enabled)
            next.tiles.removeIf([&](auto it){return !dst.tiles.contains(it.key()) && emptyTile(it.value());});
    }
    if (next.tiles==dst.tiles) return false;
    dst=std::move(next);
    return true;
}
}
