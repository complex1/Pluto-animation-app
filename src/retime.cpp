#include "retime.h"
#include "puppet_timing.h"
#include <algorithm>
#include <utility>

namespace cel {
std::optional<TimelineClip> timelineClip(const Document &doc,int row) {
    if (row<0 || row>=doc.layers.size()) return {};
    const auto &layer=doc.layers[row];
    if (layer.title) {
        const int begin=layer.reveal.reverse ? 0 : layer.reveal.start;
        return TimelineClip{layer.clip.value_or(ClipSpan{begin,std::max(begin+1,doc.length)}),0,MaxFrames};
    }
    if (layer.video) {
        const int length=int(layer.video->frames.size());
        const auto cut=layer.clip.value_or(ClipSpan{0,length});
        const int origin=cut.begin-cut.offset;
        return TimelineClip{cut,std::max(0,origin),std::min(MaxFrames,origin+length)};
    }
    const auto &ref=layer.instance;
    if (ref.source.isEmpty() || !ref.time.isEmpty()) return {};
    const auto *source=doc.symbol(ref.source);
    if (!source || !source->video) return {};
    const int begin=ref.first(),origin=ref.origin();
    int limit=MaxFrames;
    if (ref.mode==Playback::Once) {
        const int count=source->scene.length-ref.offset;
        if (count<=0 || source->fps<1 || doc.fps<1) return {};
        const int frames=ref.matchFrames ? count : (count*doc.fps+source->fps-1)/source->fps;
        limit=std::min(MaxFrames,origin+frames);
    }
    const int end=std::min({limit,ref.outFrame,ref.mode==Playback::Once || ref.outFrame<MaxFrames
        ? MaxFrames : std::max(doc.length,begin+1)});
    if (end<=begin) return {};
    return TimelineClip{{begin,end,begin-origin},ref.start,limit};
}

QString clipSplitWarning(const Document &doc,int row,int frame) {
    const auto timing=timelineClip(doc,row);
    if (!timing) return "Select a text or video clip without custom Time cues.";
    if (stackLocked(doc.layers,row)) return "Unlock this layer and its parent groups first.";
    if (frame<=timing->span.begin || frame>=timing->span.end) return "Place the playhead inside the clip after its first frame.";
    if (doc.layers.size()>=MaxLayers) return "Remove a layer to make room for the second half.";
    const auto &source=doc.layers.at(row);
    if (source.stack.mask!=Mask::Show || source.stack.clipped || stackInsertionPoint(doc.layers,row)!=row)
        return "Remove this layer from its clipping or mask chain before splitting.";
    return frameEditWarning(doc,row,frame);
}

TimingResult retimeClip(const Document &doc,int row,ClipEdit edit,int frame) {
    auto reject=[](QString error){return TimingResult{{},{},0,0,std::move(error)};};
    const auto timing=timelineClip(doc,row);
    if (!timing) return reject("Select a text or video clip without custom Time cues.");
    const auto &source=doc.layers.at(row);
    if (stackLocked(doc.layers,row)) return reject("Unlock this layer and its parent groups first.");
    const auto span=timing->span;
    if (frame<0 || frame>MaxFrames) return reject("Keep the clip inside the timeline.");
    auto next=doc;
    auto &layer=next.layers[row];
    // The visible interval is independent of the source clock. Trimming
    // preserves every surviving picture and sample, including after a split.
    const auto assign=[&](Layer &target,int first,int end,int delta) {
        if (target.title) {
            target.clip=ClipSpan{first,end};
            if (target.reveal.duration<2 && source.reveal.start==span.begin)
                target.reveal.start=first;
        } else if (target.video) {
            target.clip=ClipSpan{first,end,span.offset+first-span.begin-delta};
        } else {
            auto &ref=target.instance;
            const int origin=ref.origin()+delta;
            ref.start=std::max(0,origin);
            ref.preroll=std::max(0,-origin);
            ref.inFrame=first;
            ref.outFrame=end;
        }
    };
    if (edit==ClipEdit::Split) {
        if (auto warning=clipSplitWarning(doc,row,frame);!warning.isEmpty()) return reject(warning);
        auto right=source;
        right.id=next.nextId++;
        right.name+=" · "+QString::number(frame+1);
        assign(layer,span.begin,frame,0);
        assign(right,frame,span.end,0);
        next.layers.insert(row+1,std::move(right));
        return {std::move(next),{},row+1,frame,{}};
    }
    const int delta=edit==ClipEdit::Move ? frame-span.begin : 0;
    const int begin=edit==ClipEdit::LeftEdge ? frame : span.begin+delta;
    const int end=edit==ClipEdit::RightEdge ? frame : span.end+delta;
    if (begin==span.begin && end==span.end) return {};
    if (end<=begin || end>MaxFrames || (edit!=ClipEdit::Move && (begin<timing->earliest || end>timing->latest)))
        return reject("Keep at least one frame and stay within the source footage.");
    if (delta) {
        // The clip owns these tracks. Carry even interpolation keys outside
        // the visible cut, preserving the pose at each translated frame.
        Drawing shifted{1,begin,end};
        auto &part=shifted.artwork.first();
        part.motion=source.motion;
        part.effects=source.effects;
        part.title=source.title;
        part.reveal=source.reveal;
        if (!relocatePuppetKeys(shifted,span.begin,span.end))
            return reject("A key or reveal would leave the timeline. Move the clip a shorter distance.");
        layer.motion=std::move(part.motion);
        layer.effects=std::move(part.effects);
        layer.title=std::move(part.title);
        layer.reveal=part.reveal;
    }
    assign(layer,begin,end,delta);
    next.length=std::max(next.length,end);
    return {std::move(next),{},row,edit==ClipEdit::RightEdge ? end-1 : begin,{}};
}

QVector<int> drawingTracks(const Scene &scene) {
    QVector<int> tracks;
    for (int i = 0; i < scene.layers.size(); ++i)
        if (!scene.layers[i].special() && !scene.layers[i].stack.group && !stackHidden(scene.layers, i)) tracks.append(i);
    return tracks;
}

DrawingBlock DrawingBlock::capture(const Document &doc, const QSet<int> &ids) {
    DrawingBlock block;
    block.size = doc.size;
    const auto tracks = drawingTracks(doc);
    for (int t = 0; t < tracks.size(); ++t) {
        const auto &layer=doc.layers[tracks[t]];
        for (const auto &pose : layer.drawings) {
            if (!ids.contains(pose.id)) continue;
            if (!block.motions.contains(t) && layer.motion.keyed()) block.motions.insert(t,layer.motion);
            block.first = std::min(block.first, pose.begin);
            block.end = std::max(block.end, pose.end);
            block.parts.append({t, pose});
        }
    }
    if (block.parts.size() != ids.size()) return {};
    return block;
}

namespace {
TimingResult fail(const QString &reason) {
    return {{}, {}, 0, 0, reason};
}

const auto noRoom = QStringLiteral("Keep the edit within the timeline or extend the scene end.");
const auto locked = QStringLiteral("Unlock the destination and all selected tracks first.");

// A drawing carries property keys authored in [begin,end). Follow its ID
// through the final layout so a lift, ripple and placement are applied once.
// Gap keys and keys on other layers (including a parent) stay on scene time.
class DrawingKeys {
    struct Origin {
        const Motion *motion;
        int row, first, end; // row -1 is a clipboard copy, not a move.
    };
    QHash<int,Origin> origins;
    QSet<int> rows;
    bool moveMotion;
    static bool hasArtworkTracks(const Drawing &pose) {
        return std::any_of(pose.artwork.cbegin(),pose.artwork.cend(),
                           [](const Artwork &art){return art.puppet.has_value() || art.animated() || art.special();});
    }
public:
    explicit DrawingKeys(bool move):moveMotion(move) {}
    void include(const Document &doc,int row) {
        if (row<0 || rows.contains(row)) return;
        rows.insert(row);
        const auto &layer=doc.layers[row];
        const auto *motion=moveMotion && layer.motion.keyed() ? &layer.motion : nullptr;
        for (const auto &pose : layer.drawings)
            if (motion || hasArtworkTracks(pose)) origins.insert(pose.id,{motion,row,pose.begin,pose.end});
    }
    void copied(const DrawingBlock &block,int track,const Drawing &copy) {
        const auto motion=block.motions.constFind(track);
        const auto *source=moveMotion && motion!=block.motions.cend() ? &motion.value() : nullptr;
        if (source || hasArtworkTracks(copy)) origins.insert(copy.id,{source,-1,copy.begin,copy.end});
    }
    void split(int id,int tailId,int offset) {
        // Magnetic insertion may cut a previously displaced hold several
        // times. Advance along the original interval, not the shifted one.
        const auto it=origins.find(id);
        if (it==origins.end()) return;
        auto tail=*it;
        tail.first+=offset;
        it->end=tail.first;
        origins.insert(tailId,tail);
    }
    QString apply(Document &next,bool stretch) const {
        if (origins.isEmpty()) return {};
        struct Transfer {
            int from, to, channel, oldFrame, newFrame;
            Key key;
        };
        QVector<Transfer> changes;
        for (int row : rows) {
            for (auto &pose : next.layers[row].drawings) {
                const auto source=origins.constFind(pose.id);
                if (source==origins.cend()) continue;
                const int delta=pose.begin-source->first;
                if (source->row==row && !delta && pose.end==source->end) continue;
                if (!relocatePuppetKeys(pose,source->first,source->end,stretch))
                    return "Artwork keys would overlap or leave the timeline. Allow more frames.";
                if (!source->motion) continue;
                const int before=source->end-source->first, after=pose.end-pose.begin;
                for (int c=0;c<ChannelCount;++c) {
                    const auto &keys=source->motion->tracks[c].keys;
                    for (auto it=keys.lowerBound(source->first); it!=keys.cend() && it.key()<source->end; ++it) {
                        // Explicit stretching maps the first and last visible
                        // frames to the new endpoints. Edge drags keep offsets.
                        const int frame=stretch && before>1
                            ? pose.begin+qRound(double(it.key()-source->first)*(after-1)/(before-1))
                            : it.key()+delta;
                        if (frame>=pose.end)
                            return "A key would fall outside its drawing. Extend the drawing or turn off Move keys with drawings.";
                        changes.append({source->row,row,c,it.key(),frame,*it});
                    }
                }
            }
        }
        // Vacate all origins first. Adjacent drawings may trade places, but
        // a single conflict with an untouched key cancels the whole edit.
        for (const auto &k : std::as_const(changes))
            if (k.from>=0) next.layers[k.from].motion.tracks[k.channel].keys.remove(k.oldFrame);
        for (const auto &k : std::as_const(changes)) {
            auto &keys=next.layers[k.to].motion.tracks[k.channel].keys;
            if (keys.contains(k.newFrame))
                return QString("%1 already has a %2 key at frame %3.")
                    .arg(next.layers[k.to].name,channelName(k.channel)).arg(k.newFrame+1);
            keys.insert(k.newFrame,k.key);
        }
        for (int row : rows)
            if (!std::as_const(next.layers)[row].motion.valid())
                return "Move the entire property loop together or turn off Move keys with drawings.";
        return {};
    }
};

// Merge the whole block with the destination in one pass. In magnetic mode
// a displaced drawing keeps its duration until a gap absorbs the ripple.
// Splitting at an insertion preserves the original drawing on both sides.
bool placeBlock(Layer &layer, QVector<Drawing> &incoming, bool magnetic, int &nextId, int extent,
                DrawingKeys &keys) {
    std::sort(incoming.begin(),incoming.end(),[](const Drawing &a,const Drawing &b){ return a.begin < b.begin; });
    QVector<Drawing> merged;
    merged.reserve(layer.drawings.size() + incoming.size());
    auto source = layer.drawings.begin(), added = incoming.begin();
    int end = 0;
    while (source != layer.drawings.end() || added != incoming.end()) {
        if (source != layer.drawings.end() && source->begin < end) {
            if (!magnetic) return false;
            source->end += end - source->begin;
            source->begin = end;
        }
        if (added != incoming.end() && (source == layer.drawings.end() || added->begin <= source->begin)) {
            if (added->begin < end) return false;
            merged.append(std::move(*added++));
        } else if (added != incoming.end() && source->end > added->begin) {
            if (!magnetic) return false;
            merged.append(*source);
            merged.last().end = added->begin;
            keys.split(source->id,nextId,added->begin-source->begin);
            source->begin = added->begin;
            source->id = nextId++;
        } else {
            merged.append(std::move(*source++));
        }
        end = merged.last().end;
        if (end > extent) return false;
    }
    layer.drawings = std::move(merged);
    return true;
}

void lift(Layer &layer, const QSet<int> &ids, bool closeGaps) {
    QVector<Drawing> kept;
    int shift = 0, previous = 0;
    for (auto pose : std::as_const(layer.drawings)) {
        if (pose.begin != previous) shift = 0;
        previous = pose.end;
        if (ids.contains(pose.id)) {
            if (closeGaps) shift += pose.end - pose.begin;
            continue;
        }
        pose.begin -= shift;
        pose.end -= shift;
        kept.append(std::move(pose));
    }
    layer.drawings = std::move(kept);
}

// Keep the connected run on the dragged side attached. Once a gap
// absorbs the change, later exposures keep their absolute positions.
bool rippleEdge(Layer &layer, int edge, int delta, bool right, int extent) {
    auto &poses = layer.drawings;
    for (int n = 0; n < poses.size(); ++n) {
        auto &pose = poses[right ? n : poses.size() - 1 - n];
        if (right ? pose.begin < edge : pose.end > edge) continue;
        const int gap = right ? pose.begin - edge : edge - pose.end;
        if (gap) {
            delta = right ? std::max(0, delta - gap) : std::min(0, delta + gap);
            if (!delta) break;
        }
        edge = right ? pose.end : pose.begin;
        pose.begin += delta;
        pose.end += delta;
        if (pose.begin < 0 || pose.end > extent) return false;
    }
    return true;
}

// Isolate the new tracks inside the original row's compositing boundary.
// A separate child keeps every other pose at its original timing.
TimingResult separate(Document next, int row, const Drawing &pose) {
    const auto &art = pose.artwork;
    if (art.size() < 2) return fail("Choose a drawing with multiple artwork layers.");
    auto &parent = next.layers[row];
    if (next.layers.size() + art.size() + (parent.drawings.size() > 1) > MaxLayers)
        return fail("Separating this drawing would exceed the 128-layer limit.");
    parent.drawings.removeAt(parent.indexAt(pose.begin));
    const int depth = parent.stack.depth + 1;
    parent.stack.group = true;
    const bool protect = std::exchange(parent.alphaLocked, false);
    QVector<Layer> children;
    for (const Artwork &piece : art) {
        Layer child{next.nextId++, piece.name, piece.visible, piece.locked, {},
                    piece.opacity, piece.alphaLocked || (protect && !piece.stack.group), piece.stack};
        child.stack.depth += depth;
        if (child.stack.group) {
            child.motion=piece.motion;
            child.effects=piece.effects;
        } else {
            Drawing exposed = next.blankDrawing(pose.begin, pose.end);
            auto &pixels = exposed.artwork.first();
            // The drawing keeps its exact visible interval, including for
            // a symbol or graphic whose source may play beyond this hold.
            pixels=piece;
            pixels.stack={};
            pixels.visible=true;
            pixels.locked=false;
            pixels.opacity=1;
            pixels.alphaLocked=false;
            if (!piece.special()) {
                child.motion=std::exchange(pixels.motion,Motion{});
                child.effects=std::exchange(pixels.effects,Effects{});
            }
            child.drawings.append(std::move(exposed));
        }
        children.append(std::move(child));
    }
    if (!parent.drawings.isEmpty()) {
        Layer rest{next.nextId++, parent.name + " · Other drawings", true, false, {}, 1, protect};
        rest.stack.depth = depth;
        rest.drawings.swap(parent.drawings);
        children.append(std::move(rest));
    }
    TimingResult result;
    result.row = row;
    result.frame = pose.begin;
    int destination = row;
    for (const auto &child : std::as_const(children)) {
        next.layers.insert(++destination, child);
        if (result.row == row && child.at(pose.begin) && !stackHidden(next.layers, destination))
            result.row = destination;
    }
    if (!next.valid()) return fail("This drawing cannot be separated in the current group.");
    result.next = std::move(next);
    return result;
}
} // namespace

TimingResult retime(const Document &doc, const QSet<int> &ids, TimingEdit edit,
                    const DrawingBlock &clipboard) {
    using E = TimingEdit;
    const auto kind = edit.kind;
    const int extent = doc.extent();
    const auto tracks = drawingTracks(doc);
    Document next = doc;
    DrawingBlock block;
    int shift = 0, step = 0;
    const bool rightEdge = kind == E::RightEdge || kind == E::Stretch;
    const bool rescale = kind == E::LeftEdge || rightEdge;
    const bool insert = kind == E::Paste || kind == E::Insert;
    const bool copies = insert || kind == E::Duplicate;

    if (insert) {
        const int track = int(tracks.indexOf(edit.rows));
        if (track < 0) return fail("Choose an expanded drawing track.");
        if (edit.frames < 0 || edit.frames >= extent) return fail(noRoom);
        if (kind == E::Paste) {
            if (clipboard.parts.isEmpty() || clipboard.size != doc.size)
                return fail("Copy drawings from a canvas of the same size first.");
            block = clipboard;
            shift = edit.frames - block.first;
            step = track - block.parts.first().track;
        } else {
            block.first = edit.frames;
            block.end = edit.frames + 1;
            block.parts.append({track, next.blankDrawing(block.first, block.end)});
        }
    } else {
        block = DrawingBlock::capture(doc, ids);
        if (block.parts.isEmpty()) return fail("Select drawings on expanded tracks.");
        for (const auto &[track, pose] : std::as_const(block.parts)) {
            if (stackLocked(doc.layers, tracks[track])) return fail(locked);
            if (kind == E::Clear || kind == E::Delete) {
                for (const auto &art : pose.artwork)
                    if (art.locked) return fail("Unlock the artwork layers first.");
            }
        }
        if (kind == E::Separate) {
            if (block.parts.size() != 1) return fail("Select a single drawing.");
            const auto &part = block.parts.first();
            return separate(std::move(next), tracks[part.track], part.pose);
        }
        if (kind == E::Duplicate) shift = block.span();
        if (kind == E::Move) {
            shift = edit.frames;
            step = edit.rows;
            if (!shift && !step) return {};
        }
        if (rescale && !edit.frames) return {};
    }

    if (shift < -extent || shift > extent || step < -MaxLayers || step > MaxLayers)
        return fail(noRoom);
    if (rescale && (edit.frames < -extent || edit.frames > extent)) return fail(noRoom);
    const int first = block.first + (kind == E::LeftEdge ? edit.frames : 0);
    const int end = block.end + (rightEdge ? edit.frames : 0);
    if (rescale && (first < 0 || end > extent || first >= end)) return fail(noRoom);
    auto scale = [&](int f) {
        return first + qRound(double(f - block.first) * (end - first) / block.span());
    };

    DrawingKeys keys(edit.moveKeys);
    if (kind!=E::Clear) {
        for (const auto &part : std::as_const(block.parts)) {
            if (!copies) keys.include(doc,tracks[part.track]);
            keys.include(doc,tracks.value(part.track+step,-1));
        }
    }
    if (!copies) {
        // Move all sources out together. One selected row can then land
        // where another used to be without producing an order-dependent hit.
        QMap<int, QPair<int, int>> ranges;
        for (const auto &[track, pose] : std::as_const(block.parts)) {
            if (!ranges.contains(track)) ranges.insert(track, {pose.begin, pose.end});
            else ranges[track].second = pose.end;
        }
        for (auto it = ranges.cbegin(); it != ranges.cend(); ++it) {
            auto &layer = next.layers[tracks[it.key()]];
            lift(layer, ids, edit.magnetic && (kind == E::Delete || kind == E::Move));
            if (rescale && edit.magnetic) {
                const int edge = rightEdge ? it->second : it->first;
                if (!rippleEdge(layer, edge, scale(edge) - edge, rightEdge, extent)) return fail(noRoom);
            }
        }
    }

    TimingResult result;
    if (kind == E::Delete) {
        result.row = tracks[block.parts.first().track];
        result.frame = block.parts.first().pose.begin;
    } else {
        bool changed = false;
        QMap<int,QVector<Drawing>> destinations;
        const bool ripple = edit.magnetic && (copies || kind == E::Move);
        for (auto &[track, pose] : block.parts) {
            const int dest = track + step;
            if (dest < 0 || dest >= tracks.size()) return fail("Choose enough expanded tracks for this block.");
            const int row = tracks[dest];
            if (stackLocked(doc.layers, row)) return fail(locked);
            if (copies && kind != E::Insert) {
                pose.id = next.nextId++;
                keys.copied(block,track,pose);
            }
            const int oldBegin = pose.begin, oldEnd = pose.end;
            if (kind == E::Reverse) {
                pose.begin = first + end - oldEnd;
                pose.end = first + end - oldBegin;
            } else if (rescale) {
                pose.begin = scale(oldBegin);
                pose.end = scale(oldEnd);
            } else if (kind == E::Clear) {
                for (auto &art : pose.artwork) {
                    changed |= clearArtworkContent(art);
                }
            } else {
                pose.begin += shift;
                pose.end += shift;
            }
            changed |= copies || step || oldBegin != pose.begin || oldEnd != pose.end;
            if (pose.begin < 0 || pose.end > extent) return fail(noRoom);
            if (pose.begin >= pose.end) return fail("Each drawing needs at least one frame.");
            if (insert) {
                const auto warning=frameEditWarning(doc,row,pose.begin);
                if (!warning.isEmpty()) return fail(warning);
            }
            if (result.ids.isEmpty() || pose.begin < result.frame) {
                result.frame = pose.begin;
                result.row = row;
            }
            result.ids.insert(pose.id);
            destinations[row].append(std::move(pose));
        }
        for (auto it = destinations.begin(); it != destinations.end(); ++it) {
            if (!placeBlock(next.layers[it.key()],it.value(),ripple,next.nextId,extent,keys))
                return fail(ripple ? noRoom : QString("Drawings would overlap. Choose another position or try magnetic timing."));
        }
        if (!changed) return fail("No drawing would change.");
    }
    if (const auto error=keys.apply(next,kind==E::Stretch); !error.isEmpty()) return fail(error);
    if (!next.valid()) return fail("Check the selected tracks and timing.");
    result.next = std::move(next);
    return result;
}
} // namespace cel
