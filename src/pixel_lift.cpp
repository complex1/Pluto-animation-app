#include "pixel_lift.h"
#include "transform.h"
#include <QColorSpace>
#include <algorithm>

namespace cel {
namespace pixel_lift {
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

}

std::optional<PixelLift> PixelLift::fromSurface(const Surface &source, const PixelSelection &selection) {
    using namespace pixel_lift;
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

}
