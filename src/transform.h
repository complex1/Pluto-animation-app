#pragma once
#include "paint.h"

namespace cel {
// All coordinates in the editor and clipboard refer to the original canvas.
// Moving a pivot changes the reference for future edits, never the current image.
struct PixelPose {
    QPointF pivot, offset;
    double rotation = 0, scaleX = 1, scaleY = 1;
    // Warp the original clip first. The pivot lives in the warped artwork
    // coordinates so moving it never changes the four-corner mapping.
    QTransform warp;
    QTransform affine() const;
    QTransform matrix() const { return warp * affine(); }
    void repivot(QPointF destination);
};

struct PixelClip {
    QRect bounds;
    QSize canvas;
    QImage pixels;
    PixelSelection selection;
    static std::optional<PixelClip> fromImage(const QImage &);
    PixelSelection mappedSelection(QSize size, const QTransform &matrix, bool bilinear) const;
};

// Each preview resamples the lifted pixels once, from their original resolution.
struct PixelLift {
    PixelClip clip;
    Surface remainder;
    static std::optional<PixelLift> from(const Session &session, const PixelSelection &selection);
    static std::optional<PixelLift> fromSurface(const Surface &, const PixelSelection &selection);
    bool placeInto(Surface &, const QTransform &, bool bilinear) const;
    std::optional<Document> preview(const Session &session, const QTransform &matrix, bool bilinear) const;
};

// A paste owns an unmodified destination and an independent target. Preview
// and Apply use the same pixels without inserting a temporary history step.
struct PastePlan {
    Document base;
    Selection destination;
    QPoint offset;
    static std::optional<PastePlan> prepare(const Session &, const PixelClip &, bool merge, bool duplicate=false);
    std::optional<Document> preview(const PixelClip &, const QTransform &, bool bilinear) const;
};

bool transformPixels(Session &s, PixelSelection &selection, const QTransform &matrix, bool bilinear = true);
bool pasteClip(Session &s, PixelSelection &selection, const PixelClip &clip, bool merge);
} // namespace cel
