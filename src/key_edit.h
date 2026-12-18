#pragma once
#include "model.h"
#include <QSet>

namespace cel {
// Keys live on a layer's scene clock. A timing edit never changes a
// property's identity, even when moving keys from different layers at once.
struct KeyRef {
    int row, channel, frame;
    // A negative effect denotes a motion channel. Otherwise the channel
    // indexes that stack entry's parameters, with -1 for its RGBA track.
    int effect = -1;
    bool isColor() const { return effect>=0 && channel==-1; }
    bool operator==(const KeyRef &) const = default;
};
inline size_t qHash(const KeyRef &ref, size_t seed = 0) {
    return qHashMulti(seed,ref.row,ref.channel,ref.frame,ref.effect);
}
using KeySet = QSet<KeyRef>;

struct KeyClip {
    struct Item {
        int rowOffset, channel, frameOffset;
        Key key;
        int effect = -1;
        Fx type = Fx::Count;
        QColor color{};
    };
    QVector<Item> items;
    static KeyClip capture(const Scene &scene, const KeySet &selection);
};

struct KeyEdit {
    enum Kind { Move, Reverse, Stretch, Delete, Paste };
    Kind kind;
    // Move uses a signed delta. Stretch uses the new inclusive span. Paste
    // takes an absolute frame and destination for the first copied layer.
    int frames = 0, row = 0;
};

struct KeyResult {
    std::optional<Document> next;
    KeySet selected;
    QString error;
};
KeyResult editKeys(const Document &doc, const KeySet &selection, KeyEdit edit,
                   const KeyClip &clipboard = {});
}
