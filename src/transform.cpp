#include "sampling.h"
#include "transform.h"
#include "pixel_lift.h"
#include <QColorSpace>
#include <algorithm>
#include <cmath>

namespace cel {
namespace {
bool place(Surface &surface, const PixelClip &clip, const QTransform &matrix, bool bilinear) {
    // A transparent one-pixel border supplies the outer bilinear samples.
    const auto source = clip.bounds.adjusted(-1, -1, 1, 1);
    if (clip.pixels.isNull() || !mapsRegion(matrix, source)) return false;
    const auto mapped = matrix.mapRect(QRectF(source));
    if (!std::isfinite(mapped.x()) || !std::isfinite(mapped.y()) ||
        !std::isfinite(mapped.width()) || !std::isfinite(mapped.height())) return false;
    const auto area = mapped.intersected(QRectF({}, surface.size)).toAlignedRect();
    if (area.isEmpty()) return false;
    const auto image = mappedImage(clip.pixels, source.topLeft(), area, matrix, bilinear);
    if (pixel_lift::coverage(image).isEmpty()) return false;
    for (int key = 0; key < surface.tileCount(); ++key) {
        const auto rect = surface.tileRect(key);
        if (!rect.intersects(area)) continue;
        auto tile = surface.tiles.value(key);
        if (tile.isNull()) {
            tile = QImage(rect.size(), QImage::Format_ARGB32_Premultiplied);
            tile.fill(0);
        }
        QPainter painter(&tile);
        painter.drawImage(area.topLeft() - rect.topLeft(), image);
        painter.end();
        pixel_lift::replaceTile(surface, key, std::move(tile));
    }
    return true;
}

Artwork &active(Document &doc, Selection target) {
    auto &row = doc.layers[target.row];
    return row.drawings[row.indexAt(target.frame)].artwork[target.art];
}
} // namespace

QTransform PixelPose::affine() const {
    QTransform t;
    t.translate(pivot.x() + offset.x(), pivot.y() + offset.y());
    t.rotate(rotation);
    t.scale(scaleX, scaleY);
    t.translate(-pivot.x(), -pivot.y());
    return t;
}

void PixelPose::repivot(QPointF destination) {
    pivot = affine().inverted().map(destination);
    offset = destination - pivot;
}

std::optional<PixelClip> PixelClip::fromImage(const QImage &image) {
    if (!Document::supportsCanvas(image.size())) return {};
    QImage source=image;
    if (source.colorSpace().isValid()) source.convertToColorSpace(QColorSpace::SRgb);
    source=source.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    if (source.isNull()) return {};
    source.setDevicePixelRatio(1);
    const auto bounds=pixel_lift::coverage(source);
    if (bounds.isEmpty()) return {};
    // Match PixelLift's transparent sampling border, even when ink touches
    // an edge of the clipboard image. Preserve transparency in the pixels.
    auto pixels=source.copy(bounds.adjusted(-1,-1,1,1));
    if (pixels.isNull()) return {};
    PixelSelection selection;
    QPainterPath outline;
    outline.addRect(bounds);
    selection.apply(image.size(),outline,SelectionOptions::Operation::Replace,0);
    if (selection.mask.isNull()) return {};
    return PixelClip{bounds,image.size(),std::move(pixels),std::move(selection)};
}

PixelSelection PixelClip::mappedSelection(QSize size, const QTransform &matrix, bool bilinear) const {
    if (selection.mask.isNull()) return {};
    if (size == canvas && matrix.isIdentity()) return selection;
    if (!mapsRegion(matrix, bounds.adjusted(-1, -1, 1, 1))) return {};
    auto mask = mappedImage(selection.mask, {}, QRect({}, size), matrix, bilinear);
    if (pixel_lift::coverage(mask).isEmpty()) return {};
    // A smoothed vector outline can extend beyond the nonzero mask.
    // Fall back to its raster edge if the path crosses the horizon.
    QPainterPath outline;
    if (!selection.outline.isEmpty() && mapsRegion(matrix, selection.outline.boundingRect())) {
        QPainterPath page;
        page.addRect(QRectF({}, size));
        outline = matrix.map(selection.outline).intersected(page);
    }
    return {outline, mask};
}

std::optional<PixelLift> PixelLift::from(const Session &s, const PixelSelection &selection) {
    if (!s.artwork() || s.artwork()->stack.group) return {};
    return fromSurface(s.artwork()->pixels,selection);
}

bool PixelLift::placeInto(Surface &surface,const QTransform &matrix,bool bilinear) const {
    surface = remainder;
    return place(surface, clip, matrix, bilinear);
}

std::optional<Document> PixelLift::preview(const Session &s, const QTransform &matrix, bool bilinear) const {
    if (!s.artwork() || !s.blocked().isEmpty()) return {};
    auto next = s.project.doc;
    if (matrix.isIdentity()) return next;
    auto &surface = active(next, s.target).pixels;
    if (!placeInto(surface, matrix, bilinear)) return {};
    return next;
}

bool transformPixels(Session &s, PixelSelection &selection, const QTransform &matrix, bool bilinear) {
    if (matrix.isIdentity() || !s.blocked().isEmpty()) return false;
    const auto lift = PixelLift::from(s, selection);
    if (!lift) return false;
    auto next = lift->preview(s, matrix, bilinear);
    QString error;
    if (!next || !fitsStorage(*next, error) || !s.commit(std::move(*next), s.target, selection)) return false;
    selection = lift->clip.mappedSelection(s.project.doc.size, matrix, bilinear);
    return true;
}

std::optional<PastePlan> PastePlan::prepare(const Session &s,const PixelClip &clip,bool merge,bool duplicate) {
    if (!s.blocked().isEmpty() || clip.pixels.isNull() || clip.bounds.isEmpty() ||
        (s.drawing() && !s.artwork()) || (duplicate && (!s.artwork() || merge))) return {};
    auto next = s.project.doc;
    auto target = s.target;
    auto &row = next.layers[target.row];
    if (!s.drawing()) {
        if (!row.insert(next.blankDrawing(target.frame, target.frame + 1))) return {};
        active(next, target).name = "Pasted pixels";
    } else if (!merge) {
        auto &items = row.drawings[row.indexAt(target.frame)].artwork;
        if (items.size() >= MaxLayers) return {};
        Artwork pasted;
        pasted.name = duplicate ? "Duplicated pixels" : "Pasted pixels";
        // Start beside the original at its current pose without linking or
        // copying any animation, effect stack or opacity keys.
        if (duplicate) {
            const auto &source=items.at(target.art).motion;
            for (int c=PositionX;c<Opacity;++c)
                pasted.motion.tracks[c].base=source.value(c,target.frame);
        }
        pasted.pixels.size = next.size;
        pasted.stack.depth = items.at(target.art).stack.depth;
        target.art = stackInsertionPoint(items, target.art);
        items.insert(target.art, std::move(pasted));
    }
    const auto offset=clip.canvas==next.size ? QPoint() : QRect({},next.size).center()-clip.bounds.center();
    return PastePlan{std::move(next),target,offset};
}

std::optional<Document> PastePlan::preview(const PixelClip &clip,const QTransform &matrix,bool bilinear) const {
    auto next=base;
    if (!place(active(next,destination).pixels,clip,matrix,bilinear)) return {};
    return next;
}

bool pasteClip(Session &s, PixelSelection &selection, const PixelClip &clip, bool merge) {
    const auto plan=PastePlan::prepare(s,clip,merge);
    if (!plan) return false;
    const auto matrix=QTransform::fromTranslate(plan->offset.x(),plan->offset.y());
    auto next=plan->preview(clip,matrix,false);
    QString error;
    if (!next || !fitsStorage(*next,error) || !s.commit(std::move(*next),plan->destination,selection)) return false;
    selection = clip.mappedSelection(s.project.doc.size, matrix, false);
    return true;
}
} // namespace cel
