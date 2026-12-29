#include "exposure_edit.h"
#include "puppet_timing.h"
#include <algorithm>
#include <utility>

namespace cel {
namespace {
const auto overflow=QStringLiteral("Keep all drawings within the 100,000-frame limit.");
const auto collision=QStringLiteral("Drawings would overlap. Use Ripple or choose a shorter hold.");

// The editable source pass of every enclosing group is a contiguous
// interval. Checking both ends covers nested groups and ping-pong loops.
QString sourceCheck(const Document &doc,int row,int begin,int end) {
    auto warning=frameEditWarning(doc,row,begin);
    if (warning.isEmpty() && end-1!=begin) warning=frameEditWarning(doc,row,end-1);
    return warning;
}
}

SheetResult editSheet(const Document &doc,SheetRequest req) {
    using A=SheetAction;
    const auto fail=[&](QString reason) {
        return SheetResult{{},req.frame,req.anchor,std::move(reason)};
    };
    if (req.row<0 || req.row>=doc.layers.size()) return fail("Choose a drawing layer.");
    const auto &layer=doc.layers.at(req.row);
    if (layer.special() || layer.stack.group || stackHidden(doc.layers,req.row))
        return fail("Choose a drawing layer in an expanded group.");
    if (stackLocked(doc.layers,req.row)) return fail("Unlock the drawing layer and its groups first.");
    const int extent=doc.extent();
    if (req.frame<0 || req.frame>=extent || req.anchor<0 || req.anchor>=extent)
        return fail("Select frames within the sheet.");
    if (req.action==A::Duration && (req.value<1 || req.value>MaxFrames))
        return fail("Use a duration between 1 and 100,000 frames.");

    const bool single=req.action==A::Add || req.action==A::Split || req.action==A::Duplicate;
    const int lo=single ? req.frame : std::min(req.frame,req.anchor);
    const int hi=single ? req.frame : std::max(req.frame,req.anchor);
    if (auto message=sourceCheck(doc,req.row,lo,hi+1);!message.isEmpty()) return fail(message);

    const auto &old=layer.drawings;
    const auto start=std::upper_bound(old.cbegin(),old.cend(),lo,
        [](int frame,const Drawing &d){return frame<d.end;});
    const auto stop=std::upper_bound(start,old.cend(),hi,
        [](int frame,const Drawing &d){return frame<d.begin;});
    const int first=int(start-old.cbegin()),after=int(stop-old.cbegin());
    if (first==after && req.action!=A::Add) return fail("Select a drawing or hold.");
    if (single && doc.nextId>=1000000000) return fail("This scene has reached its drawing ID limit.");

    auto next=doc;
    auto &track=next.layers[req.row];
    auto &poses=track.drawings;
    int frame=req.frame,anchor=req.frame;
    int shift=0;
    // Preserve any chosen trim. A shifted drawing that was partly outside
    // playback only needs its previously visible portion kept in range.
    const auto include=[&](const Drawing &source,int end) {
        if (lo<doc.length && source.begin<doc.length)
            next.length=std::max(next.length,end-std::max(0,source.end-doc.length));
    };

    switch (req.action) {
    case A::Add:
    case A::Split: {
        if (first==after) {
            if (!track.insert(next.blankDrawing(frame,frame+1))) return fail(collision);
        } else {
            if (frame==start->begin) return fail("Choose a frame inside the hold after its first frame.");
            if (auto message=sourceCheck(doc,req.row,start->begin,start->end);!message.isEmpty())
                return fail(message);
            if (req.action==A::Split) {
                if (!track.split(frame,next.nextId++)) return fail("Cannot split this hold.");
            } else {
                poses[first].end=frame;
                poses.insert(first+1,next.blankDrawing(frame,start->end));
            }
        }
        break;
    }
    case A::Duplicate:
        shift=start->end-start->begin;
        if (start->end+shift>MaxFrames) return fail(overflow);
        frame=anchor=start->end;
        break;
    case A::Delete:
        for (auto it=start;it!=stop;++it) {
            for (const auto &art:it->artwork)
                if (art.locked) return fail("Unlock the artwork in the selected drawings before deleting.");
            shift-=it->end-it->begin;
        }
        frame=anchor=start->begin;
        break;
    case A::Duration:
    case A::MatchSpacing: {
        const SpacingPath *path=nullptr;
        int point=0;
        if (req.action==A::MatchSpacing) {
            if (req.path<0 || req.path>=doc.spacing.paths.size()) return fail("Choose a timing path.");
            path=&doc.spacing.paths.at(req.path);
            const auto it=std::lower_bound(path->points.cbegin(),path->points.cend(),start->begin,
                [](const SpacingPoint &mark,int f){return mark.frame<f;});
            if (it==path->points.cend() || it->frame!=start->begin)
                return fail("Start the first selected drawing on a timing point.");
            point=int(it-path->points.cbegin());
            if (path->points.size()-point<after-first)
                return fail("The path needs one timing point per selected drawing.");
        }
        bool changed=false;
        for (int i=first;i<after;++i) {
            auto &pose=poses[i];
            if (path) {
                if (point>=path->points.size()) return fail("The path needs one distinct frame per drawing.");
                pose.begin=path->points.at(point++).frame;
                while (point<path->points.size() && path->points[point].frame==pose.begin) ++point;
                pose.end=point<path->points.size()?path->points.at(point).frame:path->last+1;
            } else {
                if (req.ripple) pose.begin+=shift;
                pose.end=pose.begin+req.value;
            }
            if (pose.end>MaxFrames) return fail(overflow);
            shift=pose.end-old.at(i).end;
            changed|=shift!=0 || pose.begin!=old.at(i).begin;
            if (!relocatePuppetKeys(pose,old.at(i).begin,old.at(i).end)) return fail(overflow);
            include(old.at(i),pose.end);
        }
        if (!changed) return fail({});
        anchor=poses.at(first).begin;
        frame=poses.at(after-1).end-1;
        if (req.frame<req.anchor) std::swap(frame,anchor);
        break;
    }
    default: return fail("Unknown sheet operation.");
    }

    // Offsets apply to the old array before insertion or removal so the
    // follower indices and their gap lengths are stable across the edit.
    if (!req.ripple) shift=0;
    if (shift) {
        for (int i=after;i<poses.size();++i) {
            auto &pose=poses[i];
            pose.begin+=shift;
            pose.end+=shift;
            if (pose.end>MaxFrames) return fail(overflow);
            if (!relocatePuppetKeys(pose,old.at(i).begin,old.at(i).end)) return fail(overflow);
            include(old.at(i),pose.end);
        }
    }
    if (req.action==A::Duplicate) {
        auto copy=*start;
        copy.id=next.nextId++;
        copy.begin=frame;
        copy.end=frame+(start->end-start->begin);
        if (!relocatePuppetKeys(copy,start->begin,start->end)) return fail(overflow);
        include(*start,copy.end);
        poses.insert(after,std::move(copy));
    } else if (req.action==A::Delete) {
        poses.remove(first,after-first);
        frame=anchor=std::min(frame,next.extent()-1);
    }

    // Validate both the source block and its destination, including any
    // followers moved by ripple. A failed edit never publishes the copy.
    if (first<after) {
        const int oldEnd=shift ? old.size() : after;
        if (auto message=sourceCheck(doc,req.row,start->begin,old.at(oldEnd-1).end);!message.isEmpty())
            return fail(message);
    }
    const int newEnd=shift ? poses.size() : after+int(poses.size()-old.size());
    if (newEnd>first) {
        if (auto message=sourceCheck(next,req.row,poses.at(first).begin,poses.at(newEnd-1).end);
            !message.isEmpty()) return fail(message);
    }
    int end=0;
    for (const auto &pose:std::as_const(poses)) {
        if (pose.begin<end) return fail(collision);
        end=pose.end;
    }
    if (!next.valid()) return fail("The sheet edit would leave an invalid drawing or timing range.");
    return {std::move(next),frame,anchor,{}};
}
} // namespace cel
