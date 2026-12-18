#pragma once
#include "model.h"
#include <QSet>

namespace cel {
// Drawing IDs are stable within a scene. Offsets use expanded drawing tracks
// so a move never lands in a group header or an invisible collapsed child.
QVector<int> drawingTracks(const Scene &scene);

struct DrawingBlock {
    struct Part {
        int track;
        Drawing pose;
    };
    QSize size;
    QVector<Part> parts;
    int first = MaxFrames, end = 0;
    // Implicitly shared, indexed by the original drawing track. A pasted
    // block must use the keys at copy time even after switching scenes.
    QMap<int,Motion> motions{};
    int span() const { return end - first; }
    static DrawingBlock capture(const Document &doc, const QSet<int> &ids);
};

struct TimingEdit {
    enum Kind { Move, LeftEdge, RightEdge, Reverse, Duplicate, Paste, Insert, Clear, Delete, Separate, Stretch };
    Kind kind;
    // Deltas for movement/edges. Stretch changes the right edge and scales
    // local keys. Insert and Paste take absolute frame and row.
    int frames = 0, rows = 0;
    bool magnetic = false;
    bool moveKeys = false;
};

struct TimingResult {
    std::optional<Document> next;
    QSet<int> ids;
    int row = 0, frame = 0;
    QString error;
};

// Drag feedback and the final edit both use this transaction. Nothing is
// published on failure, even when earlier rows in the batch were legal.
TimingResult retime(const Document &doc, const QSet<int> &ids, TimingEdit edit,
                    const DrawingBlock &clipboard = {});
} // namespace cel
