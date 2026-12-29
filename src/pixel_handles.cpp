#include "pixel_handles.h"
#include "transform_actions.h"
#include "sampling.h"
#include "ui_theme.h"
#include <QPainter>
#include <algorithm>
#include <cmath>

namespace cel {
namespace {
QPolygonF corners(const QRectF &rect, const QTransform &map = {}) {
    return {map.map(rect.topLeft()), map.map(rect.topRight()),
            map.map(rect.bottomRight()), map.map(rect.bottomLeft())};
}

Qt::CursorShape resizeCursor(QPointF direction) {
    constexpr Qt::CursorShape cursors[] = {Qt::SizeHorCursor, Qt::SizeBDiagCursor,
                                           Qt::SizeVerCursor, Qt::SizeFDiagCursor};
    return cursors[std::lround(QLineF({}, direction).angle() / 45.) % 4];
}
} // namespace

void PixelHandles::reset(QRectF bounds) {
    drag = {};
    source = bounds;
    pose = {};
    pose.pivot = source.center();
}

PixelHandles::Geometry PixelHandles::geometry(const QTransform &view) const {
    Geometry g{corners(source, pose.matrix() * view), view.map(pose.pivot + pose.offset), {}};
    // Expand very small handles in screen space. Expanding the source instead
    // could cross the projective horizon, even for a valid four-corner warp.
    for (int i = 0; i < 2; ++i) {
        const auto span = g.midpoint(i) - g.midpoint(i + 2);
        const double length = std::hypot(span.x(), span.y());
        if (length >= 36. || length < 1.e-8) continue;
        const auto pad = span * ((36. / length - 1.) / 2.);
        g.box[i] += pad;
        g.box[i + 1] += pad;
        g.box[i + 2] -= pad;
        g.box[(i + 3) % 4] -= pad;
    }
    // The rotation knob stays outside even on a sheared or mirrored box.
    const auto top = g.midpoint(0);
    const auto edge = g.box[1] - g.box[0];
    QPointF normal(edge.y(), -edge.x());
    if (QPointF::dotProduct(normal, top - g.midpoint(2)) < 0) normal = -normal;
    QLineF stem(top, top + normal);
    stem.setLength(16); // Fits the canvas's 22-point top margin at Fit.
    g.knob = stem.p2();
    return g;
}

PixelHandles::Grip PixelHandles::Geometry::hit(QPointF point, TransformMode mode) const {
    // A pivot dragged onto a corner must still be retrievable.
    // Pick the nearest grip, including where the larger pen targets overlap.
    Grip best{Part::Move};
    double nearest=13.;
    auto test=[&](QPointF at,Part part,int i=0) {
        const auto distance=QLineF(point,at).length();
        if (distance<nearest) {nearest=distance;best={part,i};}
    };
    if (QLineF(point,pivot).length()<=8.) test(pivot,Part::Pivot);
    test(knob,Part::Rotate);
    for (int i = 0; i < 4; ++i) {
        if (mode != TransformMode::Skew)
            test(box[i],mode == TransformMode::Perspective ? Part::Perspective : Part::Scale,i);
        if (mode == TransformMode::Free || mode == TransformMode::Skew)
            test(midpoint(i),mode == TransformMode::Skew ? Part::Skew : Part::Edge,i);
    }
    return best;
}

TransformActions PixelHandles::actions(const QTransform &view, QRect viewport, bool clipped) const {
    const auto g = geometry(view);
    static const QString names[]{"Normal","Free","Skew","Perspective"};
    return {g.box, g.knob, g.pivot, viewport,names[static_cast<int>(mode)],clipped};
}

void PixelHandles::paint(QPainter &p, const QTransform &view) const {
    if (source.isEmpty() || !view.isInvertible()) return;
    const auto g = geometry(view);
    const QColor ink(ui::well), accent(ui::accent);
    p.save();
    p.resetTransform();
    p.setClipping(false);
    p.setRenderHint(QPainter::Antialiasing);
    p.setBrush(Qt::NoBrush);
    for (const auto &pen : {QPen(ui::alpha(ink, 190), 3.), QPen(accent, 1.3)}) {
        p.setPen(pen);
        p.drawPolygon(g.box);
        p.drawLine(g.midpoint(0), g.knob);
    }
    p.setPen(QPen(ink, 1.35));
    p.setBrush(Qt::white);
    auto square = [&](QPointF point) {
        p.drawRoundedRect(QRectF(point - QPointF(4, 4), QSizeF(8, 8)), 1.2, 1.2);
    };
    for (int i = 0; i < 4; ++i) {
        if (mode == TransformMode::Skew) {
            const auto m = g.midpoint(i);
            p.drawPolygon(QPolygonF{m - QPointF(0, 6), m + QPointF(6, 0),
                                    m + QPointF(0, 6), m - QPointF(6, 0)});
        } else if (mode == TransformMode::Perspective) {
            p.drawEllipse(g.box[i], 5., 5.);
        } else {
            square(g.box[i]);
            if (mode == TransformMode::Free) square(g.midpoint(i));
        }
    }
    p.setBrush(accent);
    p.drawEllipse(g.knob, 5., 5.);
    p.setBrush(Qt::white);
    p.drawEllipse(g.pivot, 5.5, 5.5);
    p.drawLine(g.pivot - QPointF(8, 0), g.pivot + QPointF(8, 0));
    p.drawLine(g.pivot - QPointF(0, 8), g.pivot + QPointF(0, 8));
    p.restore();
}

Qt::CursorShape PixelHandles::cursorAt(QPointF point, const QTransform &view) const {
    if (source.isEmpty() || !view.isInvertible()) return Qt::ForbiddenCursor;
    const auto g = geometry(view);
    const auto [part, i] = dragging() ? drag : g.hit(point, mode);
    switch (part) {
    case Part::Scale: return resizeCursor(g.box[i] - g.box[(i + 2) % 4]);
    case Part::Edge: return resizeCursor(g.midpoint(i) - g.midpoint((i + 2) % 4));
    case Part::Skew: return resizeCursor(g.box[(i + 1) % 4] - g.box[i]);
    case Part::Perspective:
    case Part::Pivot: return Qt::CrossCursor;
    case Part::Rotate: return dragging() ? Qt::ClosedHandCursor : Qt::OpenHandCursor;
    default: return Qt::SizeAllCursor;
    }
}

bool PixelHandles::press(QPointF point, const QTransform &view, Qt::KeyboardModifiers) {
    if (dragging() || source.isEmpty() || !view.isInvertible()) return false;
    initial = pose;
    anchor = view.inverted().map(point);
    drag = geometry(view).hit(point, mode);
    return true;
}

void PixelHandles::resize(QPointF position) {
    QTransform local;
    local.rotate(-initial.rotation);
    const auto center = initial.pivot + initial.offset;
    const auto a = local.map(anchor - center), b = local.map(position - center);
    auto factor = [&](double v, double low, double high) {
        if (snap) v = std::round(v * 20.) / 20.;
        return std::copysign(std::clamp(std::abs(v), low, high), v);
    };
    auto &x = pose.scaleX;
    auto &y = pose.scaleY;
    if (mode == TransformMode::Normal) {
        // Clamp the common multiplier, so a prior Free resize keeps its
        // proportions even when one dimension reaches the scale limit.
        const auto ratio = QPointF::dotProduct(a, b) / std::max(.001, QPointF::dotProduct(a, a));
        const auto k = factor(ratio, .01 / std::min(std::abs(x), std::abs(y)),
                              10. / std::max(std::abs(x), std::abs(y)));
        x *= k;
        y *= k;
    } else {
        const bool corner = drag.part == Part::Scale;
        if ((corner || drag.index % 2 == 1) && std::abs(a.x()) > .001)
            x *= factor(b.x() / a.x(), .01 / std::abs(x), 10. / std::abs(x));
        if ((corner || drag.index % 2 == 0) && std::abs(a.y()) > .001)
            y *= factor(b.y() / a.y(), .01 / std::abs(y), 10. / std::abs(y));
    }
}

void PixelHandles::warp(QPointF delta) {
    // Fit from the original pixels to the edited quadrilateral before the
    // inspector's independent rotation, scale and flip are applied.
    auto target = corners(source, initial.warp);
    const auto affine = initial.affine();
    const int i = drag.index, j = (i + 1) % 4;
    const auto point = affine.map(target[i]);
    if (drag.part == Part::Skew) {
        const auto edge = QLineF(point, affine.map(target[j])).unitVector();
        const auto direction = edge.p2() - edge.p1();
        const double distance = QPointF::dotProduct(direction, delta);
        delta = direction * (snap ? std::round(distance) : distance);
    } else if (snap) {
        delta = QPointF((point + delta).toPoint()) - point;
    }
    if (delta.isNull()) {
        pose = initial;
        return;
    }
    const auto shift = affine.inverted().map(point + delta) - target[i];
    target[i] += shift;
    if (drag.part == Part::Skew) target[j] += shift;

    // Reject folded or collapsed quads, leaving the last valid draft visible.
    // Flips are in the affine part, so the warp must preserve winding.
    for (int k = 0; k < 4; ++k) {
        const auto a = target[(k + 1) % 4] - target[k];
        const auto b = target[(k + 2) % 4] - target[(k + 1) % 4];
        if (a.x() * b.y() - a.y() * b.x() < 1.e-6 * source.width() * source.height()) return;
    }
    PixelPose next = initial;
    if (!QTransform::quadToQuad(corners(source), target, next.warp) ||
        !mapsRegion(next.matrix(), source.adjusted(-1, -1, 1, 1))) return;

    // Track the same point on the artwork. An external pivot stays fixed.
    const auto pin = initial.warp.inverted().map(initial.pivot);
    if (source.contains(pin)) next.repivot(affine.map(next.warp.map(pin)));
    pose = next;
}

void PixelHandles::move(QPointF point, const QTransform &view, Qt::KeyboardModifiers mods, bool final) {
    if (!dragging()) return;
    if (!view.isInvertible()) {
        cancel();
        return;
    }
    const auto position = view.inverted().map(point);
    const auto center = initial.pivot + initial.offset;
    const bool shift = mods.testFlag(Qt::ShiftModifier);
    // Re-evaluate from the press, so toggling a modifier mid-drag is reversible.
    if (position != anchor && (drag.part == Part::Skew || drag.part == Part::Perspective)) {
        warp(position - anchor);
    } else {
        pose = initial;
        if (position != anchor) {
            if (drag.part == Part::Pivot) {
                const auto destination = center + (position - anchor);
                pose.repivot(snap ? QPointF(destination.toPoint()) : destination);
            } else if (drag.part == Part::Move) {
                auto delta = position - anchor;
                if (shift && !lockX && !lockY) {
                    if (std::abs(delta.x()) > std::abs(delta.y())) delta.setY(0);
                    else delta.setX(0);
                }
                if (lockX) delta.setX(0);
                if (lockY) delta.setY(0);
                pose.offset += delta;
                if (snap && delta.x()!=0) pose.offset.setX(qRound(pose.offset.x()));
                if (snap && delta.y()!=0) pose.offset.setY(qRound(pose.offset.y()));
            } else if (drag.part == Part::Rotate) {
                if (position != center && anchor != center)
                    pose.rotation += QLineF(center, anchor).angle() - QLineF(center, position).angle();
                if (snap || shift) pose.rotation = std::round(pose.rotation / 15.) * 15;
                pose.rotation = std::remainder(pose.rotation, 360.);
            } else {
                resize(position);
            }
        }
    }
    if (final) drag = {};
}

bool PixelHandles::cancel() {
    if (!dragging()) return false;
    pose = initial;
    drag = {};
    return true;
}
} // namespace cel
