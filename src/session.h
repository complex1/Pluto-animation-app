#pragma once
#include "store.h"
#include "pixel_selection.h"

namespace cel {
enum class ExposureEdit { Add, Duplicate, Extend, Split, Clear, Delete };

struct Selection {
    int row = 0;
    int frame = 0;
    int art = 0;
};

struct Snapshot {
    Document doc;
    Selection target;
    quint64 version;
    std::optional<PixelSelection> region{};
};

struct Session {
    Project project{Document::create(true), {}, 0, false};
    Selection target{0, 14, 0};
    QString path;
    Stroke trace;
    QVector<Snapshot> before, after;
    quint64 version = 0, saved = 0, sequence = 0;

    bool dirty() const { return version != saved; }
    const Layer &row() const { return project.doc.layers.at(target.row); }
    int sourceFrame() const { return layerFrame(project.doc,target.row,target.frame); }
    bool atSource() const { return target.frame==sourceFrame(); }
    const Drawing *drawing() const { return atSource() ? row().at(target.frame) : nullptr; }
    const Artwork *artwork() const;
    QString blocked() const;
    void select(Selection next);
    void checkpoint();
    bool commit(Document next, Selection where, std::optional<PixelSelection> region = {},
                quint64 continueTypingFrom = 0);
    bool history(bool back, PixelSelection *region = nullptr);
    bool edit(ExposureEdit action);
    bool setLength(int frames, bool continueHolds, int playhead = -1);
    bool startStroke();
    Surface &pixels();
    bool addRow(const QString &name, const QImage &image = {}, QString *error = nullptr);
    int adjacent(int direction) const;
};
}
