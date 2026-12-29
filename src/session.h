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
    struct ToolHistory {
        Snapshot entry;
        QVector<Snapshot> before, after;
    };
    std::optional<ToolHistory> toolHistory{};

    // UI scope, never part of a saved file or an undo snapshot.
    bool artworkScope=false;
    bool childTarget() const {
        return artworkScope && drawing() && target.art>=0 && target.art<drawing()->artwork.size();
    }
    bool graphicChild() const {return childTarget() && artwork()->graphic();}
    // A projected row keeps the existing path and title tools independent
    // of storage. Never persist it over the owning drawing.
    mutable std::optional<Layer> graphicAdapter{};
    mutable const Artwork *graphicSource=nullptr;
    mutable quint64 graphicRevision=0;
    const Layer &graphicRow() const;
    bool graphicVisible() const;
    Document graphicDraft() const;
    Document restoreGraphic(Document draft) const;
    bool addArtworkContent(const Layer &source);
    QTransform graphicSpace() const;
    bool targetLocked() const {
        return (artworkScope && !childTarget()) || stackLocked(project.doc.layers,target.row) ||
               (childTarget() && stackLocked(drawing()->artwork,target.art));
    }
    // A child has no exposure before the first frame of its drawing.
    void setMotionValue(Motion &motion,int channel,int frame,double value,bool autoKey,bool anchor) const {
        const int first=childTarget()?drawing()->begin:0;
        if (first && autoKey && anchor && frame>first && motion.tracks[channel].keys.isEmpty()
            && value!=motion.value(channel,frame)) motion.setKey(channel,first);
        motion.setValue(channel,frame,value,autoKey,anchor && !first);
    }
    const Motion &propertyMotion() const {return childTarget()?artwork()->motion:row().motion;}
    const Effects &propertyEffects() const {return childTarget()?artwork()->effects:row().effects;}
    const Effects &propertyEffects(const Document &doc) const {
        const auto &layer=doc.layers.at(target.row);
        return childTarget()?layer.at(target.frame)->artwork.at(target.art).effects:layer.effects;
    }
    Artwork &propertyArt(Document &doc) const {
        auto &layer=doc.layers[target.row];
        return layer.drawings[layer.indexAt(target.frame)].artwork[target.art];
    }
    Motion &propertyMotion(Document &doc) const {
        return childTarget()?propertyArt(doc).motion:doc.layers[target.row].motion;
    }
    Effects &propertyEffects(Document &doc) const {
        return childTarget()?propertyArt(doc).effects:doc.layers[target.row].effects;
    }
    bool dirty() const { return version != saved; }
    const Layer &row() const { return project.doc.layers.at(target.row); }
    int sourceFrame() const { return layerFrame(project.doc,target.row,target.frame); }
    bool atSource() const { return target.frame==sourceFrame(); }
    const Drawing *drawing() const { return atSource() ? row().at(target.frame) : nullptr; }
    const Artwork *artwork() const;
    QString blocked() const;
    void select(Selection next);
    void checkpoint();
    void beginToolHistory(std::optional<PixelSelection> region = {});
    void endToolHistory();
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
