#include "artwork_space.h"
#include "paint.h"
#include "composite.h"
#include "sampling.h"
#include <QColorSpace>
#include <QColorTransform>
#include <algorithm>
#include <array>
#include <cmath>

namespace cel {
namespace {
using Mode = FillOptions::Mode;
using Reference = FillOptions::Reference;

// Two running sums keep expansion and soft edges linear in the number of pixels.
void filter(QImage &mask, int radius, bool expand) {
    if (radius <= 0 || mask.isNull()) return;
    QImage scratch(mask.size(), QImage::Format_Alpha8);
    for (int pass = 0; pass < 2; ++pass) {
        const int width = pass ? mask.height() : mask.width();
        const int lines = pass ? mask.width() : mask.height();
        const auto step = pass ? mask.bytesPerLine() : 1;
        const auto stride = pass ? 1 : mask.bytesPerLine();
        for (int i = 0; i < lines; ++i) {
            const auto *src = mask.constBits() + i * stride;
            auto *out = scratch.bits() + i * stride;
            int sum = 0, count = 0;
            for (int j = -radius; j < width; ++j) {
                if (j + radius < width) { sum += src[(j + radius) * step]; ++count; }
                if (j > radius) { sum -= src[(j - radius - 1) * step]; --count; }
                if (j >= 0) out[j * step] = expand ? (sum > 0 ? 255 : 0) : (sum + count / 2) / count;
            }
        }
        mask.swap(scratch);
    }
}

// Bridge short runs bounded by ink. A bridge is marked separately so it cannot
// seed another bridge in a different direction or grow across a wide opening.
void closeGaps(QImage &mask, int gap) {
    const int w = mask.width(), h = mask.height();
    auto *data = mask.bits();
    const auto stride = mask.bytesPerLine();
    auto bridge = [&](int x, int y, int dx, int dy) {
        int run = gap + 1;
        const auto step = dx + dy * stride;
        for (; x >= 0 && x < w && y < h; x += dx, y += dy) {
            auto *pixel = data + y * stride + x;
            if (*pixel) { ++run; continue; }
            if (run <= gap)
                for (int i = 1; i <= run; ++i) pixel[-i * step] = 2;
            run = 0;
        }
    };
    for (int x = 0; x < w; ++x) {
        bridge(x, 0, 0, 1);
        bridge(x, 0, 1, 1);
        bridge(x, 0, -1, 1);
    }
    for (int y = 0; y < h; ++y) {
        bridge(0, y, 1, 0);
        if (y) {
            bridge(0, y, 1, 1);
            bridge(w - 1, y, -1, 1);
        }
    }
}

// For a contiguous region, 1 is a candidate and 255 is already visited.
// With global matching, write the final coverage directly.
QImage matching(const QImage &ref, QPoint seed, int tolerance, bool contiguous) {
    const QRgb sample = ref.pixel(seed);
    const int threshold = std::clamp(tolerance, 0, 255);
    const uchar match = contiguous ? 1 : 255;
    QImage mask(ref.size(), QImage::Format_Alpha8);
    if (mask.isNull()) return {};
    // Compare premultiplied RGBA values. Nearly transparent color differences
    // matter less than the opaque line that forms the edge of a region.
    for (int y = 0; y < ref.height(); ++y) {
        const auto *pixels = reinterpret_cast<const QRgb *>(ref.constScanLine(y));
        auto *line = mask.scanLine(y);
        for (int x = 0; x < ref.width(); ++x) {
            const QRgb c = pixels[x];
            line[x] = std::abs(qAlpha(c) - qAlpha(sample)) <= threshold &&
                      std::abs(qRed(c) - qRed(sample)) <= threshold &&
                      std::abs(qGreen(c) - qGreen(sample)) <= threshold &&
                      std::abs(qBlue(c) - qBlue(sample)) <= threshold ? match : 0;
        }
    }
    return mask;
}

bool connected(QImage &mask, QPoint seed) {
    // Four-connected scanline flood. Pending work is a point per adjacent
    // run, not a recursive call per pixel on large uniform backgrounds.
    if (mask.constScanLine(seed.y())[seed.x()] != 1) return false;
    QVector<QPoint> pending{seed};
    while (!pending.isEmpty()) {
        const auto pos = pending.takeLast();
        auto *line = mask.scanLine(pos.y());
        if (line[pos.x()] != 1) continue;
        int l = pos.x(), r = pos.x();
        while (l && line[l - 1] == 1) --l;
        while (r + 1 < mask.width() && line[r + 1] == 1) ++r;
        std::fill(line + l, line + r + 1, 255);
        for (int y : {pos.y() - 1, pos.y() + 1}) {
            if (y < 0 || y >= mask.height()) continue;
            const auto *adjacent = mask.constScanLine(y);
            for (int x = l; x <= r; ++x)
                if (adjacent[x] == 1 && (x == l || adjacent[x - 1] != 1)) pending.append({x, y});
        }
    }
    for (int y = 0; y < mask.height(); ++y) {
        auto *line = mask.scanLine(y);
        for (int x = 0; x < mask.width(); ++x) if (line[x] != 255) line[x] = 0;
    }
    return true;
}

QImage flood(const QImage &ref, QPoint seed, const FillOptions &options, const QImage &selection) {
    auto mask = matching(ref, seed, options.threshold, true);
    if (mask.isNull()) return {};
    if (options.closeGap > 0) closeGaps(mask, options.closeGap);
    if (!selection.isNull()) {
        for (int y = 0; y < mask.height(); ++y) {
            const auto *limit = selection.constScanLine(y);
            auto *line = mask.scanLine(y);
            for (int x = 0; x < mask.width(); ++x) if (!limit[x]) line[x] = 0;
        }
    }
    if (!connected(mask, seed)) return {};
    return mask;
}

// Judge the original destination region before edge expansion. A visible
// reference can contain ink even if the selected color layer is still empty.
bool hasPaint(const Surface &surface,const QImage &mask) {
    for (auto it=surface.tiles.cbegin();it!=surface.tiles.cend();++it) {
        const auto bounds=surface.tileRect(it.key());
        for (int y=0;y<it->height();++y) {
            auto pixels=reinterpret_cast<const QRgb *>(it->constScanLine(y));
            auto selected=mask.constScanLine(y+bounds.y())+bounds.x();
            for (int x=0;x<it->width();++x)
                if (selected[x] && qAlpha(pixels[x])) return true;
        }
    }
    return false;
}

// Only soften stair steps. A horizontal or vertical boundary already lies
// along a pixel edge, and must stay sharp when anti-aliasing is enabled.
void smoothFill(QImage &mask) {
    if (mask.width()<3 || mask.height()<3) return;
    const QImage original=mask;
    for (int y=1;y+1<mask.height();++y) {
        const auto *a=original.constScanLine(y-1),*b=original.constScanLine(y),*c=original.constScanLine(y+1);
        auto *out=mask.scanLine(y);
        for (int x=1;x+1<mask.width();++x) {
            if (a[x]==c[x] || b[x-1]==b[x+1]) continue;
            out[x]=b[x] ? 191 : 64;
        }
    }
}

// A brush supplies one ARGB coverage tile. A flood supplies a scene-sized
// alpha mask. Only detach a shared project tile when a byte actually changes.
bool applyTile(Surface &surface, int key, QRect dirty, const QImage &coverage, const QImage &selection,
               QColor color, Mode mode, bool locked, bool linear) {
    const auto bounds = surface.tileRect(key);
    const auto clip = dirty.intersected(bounds).translated(-bounds.topLeft());
    const auto existing = surface.tiles.constFind(key);
    const QImage *original = existing == surface.tiles.cend() ? nullptr : &existing.value();
    if (!original && (locked || mode == Mode::Erase)) return false;
    QImage *tile = nullptr;
    const bool fill = coverage.format() == QImage::Format_Alpha8;
    const QRgb rgb = color.rgb();
    for (int y = clip.top(); y <= clip.bottom(); ++y) {
        const int sy = bounds.y() + y;
        const auto *limit = selection.isNull() ? nullptr : selection.constScanLine(sy) + bounds.x();
        const auto *floodMask = fill ? coverage.constScanLine(sy) + bounds.x() : nullptr;
        const auto *brush = fill ? nullptr : reinterpret_cast<const QRgb *>(coverage.constScanLine(y));
        const auto *src = original ? reinterpret_cast<const QRgb *>(original->constScanLine(y)) : nullptr;
        auto *out = tile ? reinterpret_cast<QRgb *>(tile->scanLine(y)) : nullptr;
        for (int x = clip.left(); x <= clip.right(); ++x) {
            int alpha = fill ? (floodMask[x] * color.alpha() + 127) / 255 : qAlpha(brush[x]);
            if (limit) alpha = (alpha * limit[x] + 127) / 255;
            if (!alpha) continue;
            const QRgb prev = src ? src[x] : 0;
            const QRgb result = blended(prev, rgb, alpha, mode, locked, linear);
            if (prev == result) continue;
            if (!tile) {
                tile = &surface.tiles[key];
                if (tile->isNull()) {
                    *tile = QImage(bounds.size(), QImage::Format_ARGB32_Premultiplied);
                    tile->setColorSpace(QColorSpace::SRgb);
                    tile->fill(Qt::transparent);
                }
                original = tile;
                out = reinterpret_cast<QRgb *>(tile->scanLine(y));
                src = out;
            }
            out[x] = result;
        }
    }
    return tile != nullptr;
}
}

QImage wandMask(const QImage &premul, QPoint seed, int tolerance, bool contiguous, int feather) {
    if (premul.format() != QImage::Format_ARGB32_Premultiplied || !premul.rect().contains(seed)) return {};
    auto mask = matching(premul, seed, tolerance, contiguous);
    if (mask.isNull()) return {};
    if (contiguous && !connected(mask, seed)) return {};
    filter(mask, std::clamp(feather, 0, 32), false);
    return mask;
}

void PixelSelection::combine(const QImage &coverage, SelectionOptions::Operation op) {
    using Op = SelectionOptions::Operation;
    if (coverage.isNull() || coverage.format() != QImage::Format_Alpha8) return;
    if (mask.isNull() && op == Op::Subtract) return;
    if (op == Op::Replace || mask.isNull()) {
        outline = {};
        mask = coverage;
        return;
    }
    if (mask.size() != coverage.size() || mask.format() != QImage::Format_Alpha8) return;
    // Combine already-feathered regions in mask space. Painting one more
    // selection must not resoften any of the existing edges.
    outline = {};
    for (int y = 0; y < mask.height(); ++y) {
        auto *out = mask.scanLine(y);
        const auto *in = coverage.constScanLine(y);
        for (int x = 0; x < mask.width(); ++x) {
            if (op == Op::Add) out[x] = std::max(out[x], in[x]);
            else if (op == Op::Subtract) out[x] = std::max(0, out[x] - in[x]);
            else out[x] = std::min(out[x], in[x]);
        }
    }
    // A fully empty selection must still protect the artwork. Only an
    // explicit deselect should drop the mask and allow unrestricted edits.
}

void PixelSelection::apply(QSize size, const QPainterPath &shape, SelectionOptions::Operation op, int feather) {
    using Op = SelectionOptions::Operation;
    if (mask.isNull() && op == Op::Subtract) return;
    const bool simple = mask.isNull() || op == Op::Replace;
    QImage coverage(size, QImage::Format_Alpha8);
    if (coverage.isNull()) return;
    coverage.fill(0);
    QPainter painter(&coverage);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.fillPath(shape, Qt::white);
    painter.end();
    filter(coverage, std::clamp(feather, 0, 32), false);
    combine(coverage, op);
    // Long freehand strokes and off-page shapes are already clipped by
    // rasterization. Avoid costly path boolean operations in those cases.
    if (simple && shape.elementCount() <= 4096 && QRectF({}, size).contains(shape.boundingRect()))
        outline = shape;
}

void PixelSelection::invert(QSize size) {
    if (mask.size() != size) {
        mask = QImage(size, QImage::Format_Alpha8);
        mask.fill(255);
        outline = {};
        outline.addRect(QRectF({}, size));
        return;
    }
    outline = {};
    for (int y = 0; y < size.height(); ++y) {
        auto *line = mask.scanLine(y);
        for (int x = 0; x < size.width(); ++x) line[x] = 255 - line[x];
    }
}

void PixelSelection::paintOverlay(QPainter &p, QColor edge, bool dimOutside) const {
    if (mask.isNull()) return;
    const QRectF paper({}, mask.size());
    const auto matrix = p.worldTransform();
    if (!outline.isEmpty() && (matrix.isAffine() || mapsRegion(matrix, outline.boundingRect()))) {
        p.save();
        if (dimOutside) {
            QPainterPath outside;
            outside.addRect(paper);
            outside.addPath(outline);
            p.fillPath(outside, QColor(28, 30, 65, 35));
        }
        p.setPen(QPen(Qt::white, 0));
        p.drawPath(outline);
        p.setPen(QPen(edge, 0, Qt::DashLine));
        p.drawPath(outline);
        p.restore();
        return;
    }

    // A noisy global color match can contain millions of islands. Sample
    // only the visible area plus a one-pixel border for neighbor tests.
    // The dash width stays constant in screen space through zoom and pan.
    // A perspective warp is valid on the lifted selection. Its horizon
    // can still cross empty paper, so only sample the visible viewport.
    const auto target = matrix.isAffine() ?
        matrix.mapRect(paper).intersected(QRectF(p.viewport())).toAlignedRect() : p.viewport();
    if (target.isEmpty() || !matrix.isInvertible()) return;
    const auto alpha = mappedImage(mask, {}, target.adjusted(-1, -1, 1, 1), matrix, false);
    QImage overlay(target.size(), QImage::Format_ARGB32_Premultiplied);
    if (alpha.isNull() || overlay.isNull()) return;
    const auto dark = qPremultiply(edge.rgba());
    const auto stride = alpha.bytesPerLine();
    for (int y = 0; y < target.height(); ++y) {
        auto *dest = reinterpret_cast<QRgb *>(overlay.scanLine(y));
        auto *src = alpha.constScanLine(y + 1) + 1;
        for (int x = 0; x < target.width(); ++x, ++src) {
            if (*src >= 128 && (src[-1] < 128 || src[1] < 128 ||
                               src[-stride] < 128 || src[stride] < 128)) {
                dest[x] = ((x / 4 + y / 5) & 1) ? dark : qRgb(255, 255, 255);
            } else {
                const int shade = dimOutside ? ((255 - *src) * 35 + 127) / 255 : 0;
                dest[x] = qPremultiply(qRgba(28, 30, 65, shade));
            }
        }
    }
    p.save();
    if (matrix.isAffine() || dimOutside) p.setClipRect(paper, Qt::IntersectClip);
    p.resetTransform();
    p.drawImage(target.topLeft(), overlay);
    p.restore();
}

QImage fillReference(const Session &s, const FillOptions &opt) {
    const auto &doc = s.project.doc;
    // Flood in the target layer's source space even when the reference
    // moves independently, or either row belongs to a transformed group.
    auto localToScene = worldTransform(doc, doc.size, s.target.row, s.target.frame);
    if (s.drawing())
        localToScene=artworkSpace(doc,s.target.row,*s.drawing(),s.target.art,s.target.frame,s.target.frame)*localToScene;
    if (!localToScene.isInvertible()) return {};
    auto projection = localToScene.inverted();
    const auto sample = [&](const QImage &image) {
        return projection.isIdentity() ? image : mappedImage(image, {}, QRect({}, doc.size), projection, true);
    };
    if (opt.reference == Reference::Visible) return sample(doc.stageImage(s.target.frame,true));
    QImage ref(doc.size, QImage::Format_ARGB32_Premultiplied);
    ref.fill(Qt::transparent);
    QPainter painter(&ref);
    if (opt.reference == Reference::Selected) {
        if (const auto *art = s.artwork()) {
            if (art->special()) {
                // Wand and picker receive local pointer coordinates. Render
                // the editable vector/text/symbol source without posing twice.
                auto source=*art;
                source.motion={};
                source.effects.clear();
                artworkPixels(source,s.target.frame,doc.fps,&doc).composite(painter);
            } else art->pixels.composite(painter);
        }
        projection.reset();
    } else {
        const auto row = std::find_if(doc.layers.cbegin(), doc.layers.cend(),
                                      [&](const Layer &layer) { return layer.id == opt.rowId; });
        if (row == doc.layers.cend()) return {};
        const int referenceRow = int(row - doc.layers.cbegin());
        projection=worldTransform(doc,doc.size,referenceRow,s.target.frame)*projection;
        const auto local=layerFrame(doc,referenceRow,s.target.frame);
        const auto *drawing=row->at(local);
        if (!drawing) return {};
        if (opt.reference == Reference::Row) sampledDrawing(doc,*drawing,local,referenceRow,s.target.frame).composite(painter);
        else {
            const auto &stack = drawing->artwork;
            int index = opt.artIndex;
            if (index < 0 || index >= stack.size() || stack[index].name != opt.artName) {
                // Survive a reorder or a new pose. A duplicate name is ambiguous.
                index = -1;
                for (int i = 0; i < stack.size(); ++i) if (stack[i].name == opt.artName) {
                    if (index >= 0) return {};
                    index = i;
                }
            }
            if (index < 0) return {};
            projection=artworkSpace(doc,referenceRow,*drawing,index,local,s.target.frame,false)*projection;
            auto part=stack.at(index);
            // Project the selected part in its own coordinates. Apply its
            // camera delta after the parent chain, avoiding a second shift.
            const auto delta=cameraParallax(doc,part.effects,local,s.target.frame);
            if (!delta.isNull()) {
                const auto outer=artworkSpace(*drawing,index,doc.size,local,doc.fps,false)*
                                 worldTransform(doc,doc.size,referenceRow,s.target.frame);
                projection=localCameraShift(delta,outer)*projection;
            }
            part.effects.removeIf([](const Effect &fx){return fx.type==Fx::Parallax;});
            artworkPixels(part,local,doc.fps,&doc).composite(painter);
        }
    }
    painter.end();
    return sample(ref);
}

std::optional<Document> previewFill(const Session &s, const QImage &reference, QPoint seed,
                                    const FillOptions &options, QColor color, const QImage &selection,
                                    bool linearBlend) {
    if (!s.blocked().isEmpty() || reference.format() != QImage::Format_ARGB32_Premultiplied ||
        reference.size() != s.project.doc.size || !reference.rect().contains(seed) ||
        (!selection.isNull() && (selection.size() != reference.size() ||
                                 !selection.constScanLine(seed.y())[seed.x()]))) return {};
    const bool locked = s.row().alphaLocked || (s.artwork() && s.artwork()->alphaLocked);
    if ((locked || options.mode == Mode::Erase) && (!s.artwork() || s.artwork()->pixels.tiles.isEmpty())) return {};
    auto mode=options.mode;
    auto mask = flood(reference, seed, options, selection);
    if (mask.isNull()) return {};
    const bool smart=options.smartRecolor && (mode==Mode::Front || mode==Mode::Automatic);
    const bool painted=(smart || mode==Mode::Automatic) && s.artwork() && hasPaint(s.artwork()->pixels,mask);
    if (mode==Mode::Automatic) mode=painted || locked ? Mode::Front : Mode::Behind;
    const bool preserveAlpha=smart && painted;
    filter(mask,options.expand,true);
    if (options.antialias) smoothFill(mask);
    filter(mask,options.feather,false);
    auto next = s.project.doc;
    auto &layer = next.layers[s.target.row];
    const int frame = s.target.frame;
    if (!s.drawing() && !layer.insert(next.blankDrawing(frame, frame + 1))) return {};
    auto &surface = layer.drawings[layer.indexAt(frame)].artwork[s.target.art].pixels;
    bool edited = false;
    for (int k = 0; k < surface.tileCount(); ++k)
        edited |= applyTile(surface, k, mask.rect(), mask, selection, color, mode, locked || preserveAlpha, linearBlend);
    if (!edited) return {};
    return next;
}

QRect paintSegment(Surface &surface, const Stroke &stroke, const QImage &selection, bool alphaLocked,DabState *state) {
    if (stroke.points.isEmpty() || (!selection.isNull() && selection.size() != surface.size)) return {};
    if (stroke.brush.active()) return paintDabs(surface,stroke,stroke.points.size()-1,selection,alphaLocked,-1,{},state);
    if (selection.isNull() && (!alphaLocked || stroke.erase))
        return surface.paintSegment(stroke, stroke.points.size() - 1);
    // Reuse the normal brush's pressure curve and antialiasing for coverage.
    Stroke coverage;
    coverage.width = stroke.width;
    coverage.device = stroke.device;
    coverage.pressureExponent = stroke.pressureExponent;
    coverage.color = stroke.erase ? QColor(Qt::white) : stroke.color;
    if (stroke.points.size() > 1) coverage.points.append(stroke.points[stroke.points.size() - 2]);
    coverage.points.append(stroke.points.constLast());
    Surface stamp{surface.edge, {}, surface.size};
    const auto dirty = stamp.paintSegment(coverage, coverage.points.size() - 1);
    bool edited = false;
    for (auto it = stamp.tiles.cbegin(); it != stamp.tiles.cend(); ++it)
        edited |= applyTile(surface, it.key(), dirty, it.value(), selection, stroke.color,
                            stroke.erase ? Mode::Erase : Mode::Front, alphaLocked, stroke.linearBlend);
    return edited ? dirty : QRect{};
}
}
