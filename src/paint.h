#pragma once
#include "session.h"
#include "paint_blend.h"

namespace cel {
struct FillOptions {
    enum class Reference { Selected, Visible, Row, Artwork };
    using Mode = PaintMode;
    Reference reference = Reference::Selected;
    int rowId = 0, artIndex = 0;
    QString artName;
    int threshold = 12, closeGap = 0, expand = 0, feather = 0;
    Mode mode = Mode::Front;
    bool smartRecolor=false,antialias=false;
};

QImage fillReference(const Session &s, const FillOptions &options);
QImage wandMask(const QImage &premul, QPoint seed, int tolerance, bool contiguous, int feather);
std::optional<Document> previewFill(const Session &s, const QImage &reference, QPoint seed,
                                    const FillOptions &options, QColor color, const QImage &selection,
                                    bool linearBlend);
QRect paintSegment(Surface &surface, const Stroke &stroke, const QImage &selection, bool alphaLocked,DabState *state=nullptr);
}
