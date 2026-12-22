#include "sampling.h"
#include "transform.h"
#include <QColorSpace>
#include <algorithm>
#include <cmath>

namespace cel {
namespace {
// Do not add transparent tiles or replace unchanged ones. Split holds and
// previous history states can continue to share their raster storage.
void replaceTile(Surface &surface, int key, QImage tile) {
    if (tile == surface.tiles.value(key)) return;
    for (int y = 0; y < tile.height(); ++y) {
        const auto *line = reinterpret_cast<const QRgb *>(tile.constScanLine(y));
        if (std::any_of(line, line + tile.width(), [](QRgb pixel) { return qAlpha(pixel) != 0; })) {
            tile.setColorSpace(QColorSpace::SRgb);
            surface.tiles.insert(key, std::move(tile));
            return;
        }
    }
    surface.tiles.remove(key);
}

QRect coverage(const QImage &image) {
    QRect result;
    for (int y = 0; y < image.height(); ++y) {
        const auto *row = image.constScanLine(y);
        auto empty = [&](int x) { return image.format() == QImage::Format_Alpha8 ?
            !row[x] : !qAlpha(reinterpret_cast<const QRgb *>(row)[x]); };
        int l = 0, r = image.width() - 1;
        while (l <= r && empty(l)) ++l;
        if (l > r) continue;
        while (r > l && empty(r)) --r;
        result |= QRect(l, y, r - l + 1, 1);
    }
    return result;
}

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
    if (coverage(image).isEmpty()) return false;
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
        replaceTile(surface, key, std::move(tile));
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

PixelSelection PixelClip::mappedSelection(QSize size, const QTransform &matrix, bool bilinear) const {
    if (selection.mask.isNull()) return {};
    if (size == canvas && matrix.isIdentity()) return selection;
    if (!mapsRegion(matrix, bounds.adjusted(-1, -1, 1, 1))) return {};
    auto mask = mappedImage(selection.mask, {}, QRect({}, size), matrix, bilinear);
    if (coverage(mask).isEmpty()) return {};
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

std::optional<PixelLift> PixelLift::fromSurface(const Surface &source, const PixelSelection &selection) {
    const auto &mask = selection.mask;
    if (!mask.isNull() && (mask.format() != QImage::Format_Alpha8 || mask.size() != source.size)) return {};
    QRect bounds;
    if (!mask.isNull()) bounds = coverage(mask);
    else for (auto it = source.tiles.cbegin(); it != source.tiles.cend(); ++it)
        bounds |= coverage(it.value()).translated(source.tileRect(it.key()).topLeft());
    if (bounds.isEmpty()) return {};
    const auto area = bounds.adjusted(-1, -1, 1, 1);
    QImage pixels(area.size(), QImage::Format_ARGB32_Premultiplied);
    if (pixels.isNull()) return {};
    pixels.fill(0);
    Surface remainder = source;
    QPainter composite(&pixels);
    for (auto it = source.tiles.cbegin(); it != source.tiles.cend(); ++it) {
        const auto tileRect = source.tileRect(it.key());
        if (!bounds.intersects(tileRect)) continue;
        if (mask.isNull()) {
            composite.drawImage(tileRect.topLeft() - area.topLeft(), it.value());
            continue;
        }
        auto cut = it.value(), kept = it.value();
        for (int y = 0; y < cut.height(); ++y) {
            const auto *weight = mask.constScanLine(tileRect.y() + y) + tileRect.x();
            auto *out = reinterpret_cast<QRgb *>(cut.scanLine(y));
            auto *back = reinterpret_cast<QRgb *>(kept.scanLine(y));
            for (int x = 0; x < cut.width(); ++x) {
                const auto pixel = out[x];
                auto fraction = [&](int c) { return (c * weight[x] + 127) / 255; };
                out[x] = qRgba(fraction(qRed(pixel)), fraction(qGreen(pixel)),
                               fraction(qBlue(pixel)), fraction(qAlpha(pixel)));
                // Packed subtraction is exact. Each premultiplied component
                // of the lifted part is at most its source component.
                back[x] = pixel - out[x];
            }
        }
        composite.drawImage(tileRect.topLeft() - area.topLeft(), cut);
        replaceTile(remainder, it.key(), std::move(kept));
    }
    composite.end();
    if (mask.isNull()) remainder.tiles.clear();
    if (coverage(pixels).isEmpty()) return {};
    return PixelLift{{bounds, source.size, std::move(pixels), selection}, std::move(remainder)};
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

bool pasteClip(Session &s, PixelSelection &selection, const PixelClip &clip, bool merge) {
    if (!s.blocked().isEmpty() || clip.pixels.isNull()) return false;
    auto next = s.project.doc;
    auto target = s.target;
    auto &row = next.layers[target.row];
    if (!s.drawing()) {
        if (!row.insert(next.blankDrawing(target.frame, target.frame + 1))) return false;
        active(next, target).name = "Pasted pixels";
    } else if (!merge) {
        auto &items = row.drawings[row.indexAt(target.frame)].artwork;
        if (items.size() >= MaxLayers) return false;
        Artwork pasted;
        pasted.name = "Pasted pixels";
        pasted.pixels.size = next.size;
        pasted.stack.depth = items.at(target.art).stack.depth;
        target.art = stackInsertionPoint(items, target.art);
        items.insert(target.art, std::move(pasted));
    }
    QTransform matrix;
    if (clip.canvas != next.size) {
        const auto delta = QRect({}, next.size).center() - clip.bounds.center();
        matrix.translate(delta.x(), delta.y());
    }
    if (!place(active(next, target).pixels, clip, matrix, false)) return false;
    QString error;
    if (!fitsStorage(next, error) || !s.commit(std::move(next), target, selection)) return false;
    selection = clip.mappedSelection(s.project.doc.size, matrix, false);
    return true;
}
} // namespace cel
