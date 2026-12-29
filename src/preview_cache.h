#pragma once
#include "rig.h"
#include <QHash>

namespace cel {

// Owned by one canvas. Only editor rendering supplies this cache to the
// compositor. Recursive symbols, thumbnails on disk and exports stay isolated.
class PreviewCache {
public:
    struct Page {
        QVector<MeshPatch> tiles;
    };
    static constexpr qint64 MiB=1024*1024;
    static constexpr qint64 LoopLimit=192*MiB, EditLimit=64*MiB;
    explicit PreviewCache(qint64 budget=LoopLimit) : budget(budget) {}
    void clear();
    // Only an existing raster cel changed, at the start of a new stroke.
    void advanceStroke(quint64 previous,quint64 revision,int row);
    // Manual frame step in an otherwise unchanged, flat raster stack.
    void seekBackdrop(const Document &doc,int frame,quint64 revision,int row);
    void render(QPainter &p,const Document &doc,int frame,quint64 revision,bool through,
                bool references,bool playing,int strokeRow=-1);

    // Called only by the outermost compositor after choosing its raster size.
    bool replay(QPainter &p,int frame,QSize size,QRect clip) const;
    Page *record(int frame,QSize size,QRect clip);
    bool filter(int row,QSize size,MeshPatch &patch) const;
    void rememberFilter(int row,QSize size,const MeshPatch &patch);
    qint64 bytes() const {return used;}
    int pages() const {return frames.size();}
    int filters() const {return patches.size();}

private:
    struct Context {
        quint64 revision;
        int scene,editFrame,strokeRow,fps;
        QSize stage;
        QRect camera;
        QColor background;
        bool through,playing,infiniteBackground;
        bool operator==(const Context &) const=default;
    };
    std::optional<Context> state;
    QVector<Layer> layers;
    QVector<Symbol> symbols;
    qint64 budget,used=0;
    // Charge a full raster even for sparse pages. This bounds bookkeeping
    // and keeps old loop frames usable when a shot exceeds the budget.
    using Key=QPair<int,QSize>;
    QHash<Key,Page> frames;
    QVector<Key> admission;
    QHash<QPair<int,QSize>,MeshPatch> patches;
    qint64 remaining() const;
};
} // namespace cel
