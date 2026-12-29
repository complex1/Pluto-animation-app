#include "artwork_space.h"
#include "session.h"
#include "puppet_timing.h"
#include <algorithm>

namespace cel {
const Artwork *Session::artwork() const {
    const auto *d = drawing();
    return d && target.art>=0 && target.art<d->artwork.size() ? &d->artwork.at(target.art) : nullptr;
}

const Layer &Session::graphicRow() const {
    if (!graphicChild()) return row();
    const int id=-1-target.art;
    if (!graphicAdapter || graphicAdapter->id!=id || graphicSource!=artwork() || graphicRevision!=version) {
        graphicSource=artwork();
        graphicRevision=version;
        graphicAdapter=artworkLayer(*graphicSource,id);
    }
    return *graphicAdapter;
}

bool Session::graphicVisible() const {
    return (!row().clip || row().clip->contains(sourceFrame())) && stackVisible(project.doc.layers,target.row) &&
        (!graphicChild() || stackVisible(drawing()->artwork,target.art));
}

Document Session::graphicDraft() const {
    auto draft=project.doc;
    if (graphicChild()) draft.layers[target.row]=graphicRow();
    return draft;
}

Document Session::restoreGraphic(Document draft) const {
    if (!graphicChild()) return draft;
    auto result=project.doc;
    const auto &edited=draft.layers.at(target.row);
    if (edited.id==graphicRow().id) setGraphic(propertyArt(result),edited);
    return result;
}

QTransform Session::graphicSpace() const {
    const auto &doc=project.doc;
    const auto layer=worldTransform(doc,doc.size,target.row,target.frame);
    return graphicChild()?artworkSpace(doc,target.row,*drawing(),target.art,target.frame,target.frame)*layer:layer;
}

bool Session::addArtworkContent(const Layer &source) {
    if (!artworkScope || !atSource() || row().special() || row().stack.group ||
        stackLocked(project.doc.layers,target.row) ||
        (!source.graphic() && source.instance.source.isEmpty())) return false;
    auto next=project.doc;
    auto &owner=next.layers[target.row];
    if (!drawing()) {
        auto blank=next.blankDrawing(target.frame,target.frame+1);
        if (!owner.insert(std::move(blank))) return false;
    }
    auto &d=owner.drawings[owner.indexAt(target.frame)];
    auto &items=d.artwork;
    if (items.size()>=MaxLayers) return false;
    const auto &base=items.at(target.art);
    const bool inside=base.stack.group && !base.stack.collapsed;
    if (stackLocked(items,inside?target.art:stackParent(items,target.art))) return false;
    const int index=inside?target.art+1:stackInsertionPoint(items,target.art);
    Artwork art;
    art.pixels.size=next.size;
    art.stack.depth=base.stack.depth+int(inside);
    setGraphic(art,source);
    art.instance=source.instance;
    if (!art.instance.source.isEmpty()) art.instance.start=d.begin;
    items.insert(index,std::move(art));
    QString error;
    if (!fitsStorage(next,error)) return false;
    return commit(std::move(next),{target.row,target.frame,index});
}

QString Session::blocked() const {
    if (!atSource()) return frameEditWarning(project.doc,target.row,target.frame);
    const auto *art = artwork();
    if (row().transformOnly) return "Press K to animate this transform or choose a drawing layer to paint.";
    if (row().title) return "Edit text to change this title or press K to animate.";
    if (row().vectorArt) return "Choose Edit paths for nodes and style, or draw with the brush.";
    if (row().video) return "Add a drawing layer above this movie to trace its frames.";
    if (row().camera) return "Select a drawing to paint or press K to frame the camera.";
    if (!row().instance.source.isEmpty()) return "Choose Symbols → Edit source to paint this symbol.";
    if (row().stack.group) return "Select a drawing row inside the group to paint.";
    if (stackLocked(project.doc.layers, target.row)) return "Unlock the timeline layer or group to draw.";
    if (!stackVisible(project.doc.layers, target.row)) return "Show the timeline layer or group to draw.";
    if (art && art->special()) return "Edit the artwork source or rasterize it before painting.";
    if (art && art->stack.group) return "Select an artwork layer inside the group to paint.";
    if (art && stackLocked(drawing()->artwork, target.art)) return "Unlock the artwork layer or group to draw.";
    if (art && !stackVisible(drawing()->artwork, target.art)) return "Show the artwork layer or group to draw.";
    return {};
}

void Session::select(Selection next) {
    target = next;
    target.row = std::clamp(target.row, 0, int(project.doc.layers.size()) - 1);
    while (stackHidden(project.doc.layers, target.row))
        target.row = stackParent(project.doc.layers, target.row);
    target.frame = std::clamp(target.frame, 0, project.doc.extent() - 1);
    const auto *d = drawing();
    if (!d || target.art < 0 || target.art >= d->artwork.size()) target.art = 0;
    while (d && stackHidden(d->artwork, target.art))
        target.art = stackParent(d->artwork, target.art);
}

static constexpr int HistoryLimit=64;

// Live tools render and save the actual document on every edit. Park both
// project stacks so even a long run of local edits cannot evict project Undo.
void Session::beginToolHistory(std::optional<PixelSelection> region) {
    endToolHistory();
    toolHistory=ToolHistory{{project.doc,target,version,std::move(region)},{},{}};
    before.swap(toolHistory->before);
    after.swap(toolHistory->after);
}

void Session::endToolHistory() {
    if (!toolHistory) return;
    before.swap(toolHistory->before);
    after.swap(toolHistory->after);
    // Undoing back to the entry point preserves the project's redo branch.
    if (version!=toolHistory->entry.version) {
        if (before.size()>=HistoryLimit) before.removeFirst();
        before.append(std::move(toolHistory->entry));
        after.clear();
    }
    toolHistory.reset();
}

void Session::checkpoint() {
    if (before.size() >= HistoryLimit) before.removeFirst();
    before.append({project.doc, target, version});
    after.clear();
    version = ++sequence;
}

bool Session::commit(Document next, Selection where, std::optional<PixelSelection> region,
                     quint64 continueTypingFrom) {
    if (!next.valid()) return false;
    // Adjacent keystrokes can share the first undo snapshot. Never merge
    // across a save, history navigation, another edit or a new selection.
    if (continueTypingFrom && continueTypingFrom==version && version!=saved &&
        after.isEmpty() && !before.isEmpty() && !region &&
        where.row==target.row && where.frame==target.frame && where.art==target.art) {
        version=++sequence;
    } else {
        checkpoint();
        before.last().region = std::move(region);
    }
    project.doc = std::move(next);
    select(where);
    return true;
}

bool Session::history(bool back, PixelSelection *region) {
    auto &from = back ? before : after;
    if (from.isEmpty()) return false;
    auto restore = from.takeLast();
    // Only transforms and paste move the selection. Preserve ordinary brush
    // history without recording a full mask for every stroke.
    Snapshot inverse{project.doc, target, version};
    if (region && restore.region) {
        inverse.region = *region;
        *region = std::move(*restore.region);
    }
    (back ? after : before).append(std::move(inverse));
    project.doc = std::move(restore.doc);
    version = restore.version;
    select(restore.target);
    return true;
}

int Session::adjacent(int direction) const {
    const auto &poses = row().drawings;
    if (poses.isEmpty()) return target.frame;
    if (direction > 0) {
        for (const auto &pose : poses)
            if (pose.begin > target.frame) return pose.begin;
        return poses.first().begin;
    }
    const int boundary = drawing() ? drawing()->begin : target.frame;
    for (auto it = poses.crbegin(); it != poses.crend(); ++it)
        if (it->begin < boundary) return it->begin;
    return poses.last().begin;
}

bool Session::setLength(int frames, bool continueHolds, int playhead) {
    const int previous = project.doc.length;
    if (frames<1 || frames>MaxFrames || frames==previous) return false;
    auto next = project.doc;
    next.length = frames;
    // Only lengthen a trailing exposure. Earlier trims can leave other
    // drawings beyond playback, and those must keep their timing.
    if (frames>previous && continueHolds) {
        for (auto &layer : next.layers) {
            if (layer.drawings.isEmpty()) continue;
            const auto &last = layer.drawings.constLast();
            if (last.begin<previous && last.end>=previous && last.end<frames)
                layer.drawings.last().end = frames;
        }
    }
    auto selection=target;
    selection.frame=std::clamp(playhead<0 ? target.frame : playhead,0,frames-1);
    return commit(std::move(next),selection);
}

bool Session::edit(ExposureEdit action) {
    if (!atSource() || row().special() || row().stack.group || stackLocked(project.doc.layers, target.row)) return false;
    auto next = project.doc;
    auto &layer = next.layers[target.row];
    auto &poses = layer.drawings;
    Selection dest = target;
    const int frame = target.frame;
    const int i = layer.indexAt(frame);
    if (action == ExposureEdit::Delete) {
        if (i < 0) return false;
        const auto &items = poses.at(i).artwork;
        if (std::any_of(items.cbegin(),items.cend(),[](const Artwork &a){ return a.locked; })) return false;
        poses.removeAt(i);
    } else if (action == ExposureEdit::Clear) {
        if (!artwork() || stackLocked(drawing()->artwork, target.art) ||
            !clearArtworkContent(poses[i].artwork[target.art])) return false;
    } else if (action == ExposureEdit::Split) {
        if (!layer.split(frame, next.nextId)) return false;
        ++next.nextId;
    } else {
        int prior = i;
        if (prior < 0) {
            for (int j = 0; j < poses.size() && poses[j].end <= frame; ++j) prior = j;
        }
        if (action == ExposureEdit::Extend) {
            if (prior < 0) return false;
            const int end = i < 0 ? frame + 1 : poses[i].end + 1;
            if (!layer.resize(prior, poses[prior].begin, end)) return false;
            dest.frame = end - 1;
        } else {
            const bool duplicate = action == ExposureEdit::Duplicate;
            if (duplicate && prior < 0) return false;
            int start = frame;
            int end = frame + 1;
            if (i >= 0) {
                // At the start of a pose, keep its first frame and edit the tail.
                start = std::max(frame, poses[i].begin + 1);
                end = std::max(start + 1, poses[i].end);
                poses[i].end = start;
            } else if (!duplicate && prior >= 0) {
                poses[prior].end = frame;
            }
            if (end > MaxFrames) return false;
            Drawing added = next.blankDrawing(start, end);
            if (duplicate) {
                added.artwork = poses[prior].artwork;
                // Duplicating inside a hold keeps its current animation phase.
                // In a gap the previous drawing's last pose is the source.
                if (i<0 && !relocatePuppetKeys(added,poses[prior].end-1,poses[prior].end)) return false;
            }
            if (!layer.insert(std::move(added))) return false;
            dest.frame = start;
            dest.art = 0;
        }
    }
    // Appending a pose to the last frame grows playback in the same undo
    // step. Edits inside a previously trimmed range keep the chosen end.
    if (action==ExposureEdit::Extend || action==ExposureEdit::Add || action==ExposureEdit::Duplicate) {
        const int end=poses.constLast().end;
        if (end>project.doc.extent() ||
            (frame==project.doc.length-1 && dest.frame==project.doc.length))
            next.length=dest.frame+1;
    }
    return commit(std::move(next), dest);
}

bool Session::startStroke() {
    if (!blocked().isEmpty()) return false;
    if (!drawing()) {
        auto next = project.doc;
        auto added = next.blankDrawing(target.frame, target.frame + 1);
        if (!next.layers[target.row].insert(std::move(added))) return false;
        return commit(std::move(next), target);
    }
    checkpoint();
    return true;
}

Surface &Session::pixels() {
    auto &layer = project.doc.layers[target.row];
    return layer.drawings[layer.indexAt(target.frame)].artwork[target.art].pixels;
}

bool Session::addRow(const QString &name, const QImage &image, QString *error) {
    auto next = project.doc;
    if (next.layers.size() >= MaxLayers || name.trimmed().isEmpty()) return false;
    Layer layer{next.nextId++, name.trimmed(), true, false, {}};
    auto drawing = next.blankDrawing(0, std::max(next.length, target.frame+1));
    int index = target.row;
    if (!image.isNull()) {
        layer.locked = true;
        index = int(next.layers.size());
        auto &art = drawing.artwork.first();
        art.name = "Background";
        art.pixels.importImage(image);
    } else {
        const auto &rows = project.doc.layers;
        const bool inside = row().stack.group && !row().stack.collapsed;
        if (stackLocked(rows, inside ? index : stackParent(rows, index))) return false;
        layer.stack.depth = row().stack.depth + int(inside);
        if (inside) ++index;
        else index = stackInsertionPoint(rows, index);
    }
    layer.drawings.append(std::move(drawing));
    next.layers.insert(index, std::move(layer));
    QString why;
    if (!image.isNull() && !fitsStorage(next, why)) {
        if (error) *error = why;
        return false;
    }
    return commit(std::move(next), image.isNull() ? Selection{index, target.frame, 0} : target);
}
}
