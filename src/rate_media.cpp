#include "frame_rate.h"
#include <utility>

namespace cel {
namespace {
bool retimeInstance(Layer &row,const FrameScale &scale,const Symbol *source,QString &error) {
    const auto &old=row.instance;
    Instance next=old;
    // The two halves of a split share their original playback clock. Map
    // both sides of the cut identically, leaving source offsets untouched.
    next.start=scale.point(old.start);
    next.preroll=scale.frame(old.preroll);
    if (next.preroll>=MaxFrames) {
        error="The video preroll would exceed the timeline.";
        return false;
    }
    next.inFrame=scale.point(old.inFrame);
    next.outFrame=old.outFrame==MaxFrames ? MaxFrames : scale.point(old.outFrame);
    if (next.first()>=next.outFrame || next.outFrame>MaxFrames) {
        error="The symbol segment would be empty or exceed the timeline.";
        return false;
    }

    // Only starts are authored. Recreate an endpoint unless the next
    // action interrupts it, just as the pose picker does when placing it.
    next.time.clear();
    QVector<int> times,positions;
    for (auto it=old.time.cbegin();it!=old.time.cend();++it) if (!it->endpoint) {
        times.append(it.key());
        positions.append(scale.point(it.key()));
    }
    if (!scale.place(times,positions)) {
        error="Two symbol poses need the same frame. Choose a higher frame rate.";
        return false;
    }
    for (auto it=old.time.cend();it!=old.time.cbegin();) {
        --it;
        if (it->endpoint) continue;
        const int start=positions.takeLast();
        const int following=next.time.isEmpty() ? MaxFrames : next.time.firstKey();
        if (start>=following) {
            error="Symbol Time keys would overlap or exceed the timeline.";
            return false;
        }
        auto key=it.value();
        // Single poses hold until the next cue and have no second diamond.
        if (key.duration>1) {
            const int end=scale.frame(it.key()+key.duration);
            if (end-start<2 || end>MaxFrames) {
                error="The symbol action needs at least two frames within the timeline.";
                return false;
            }
            key.duration=end-start;
            if (end<=following) {
                auto endpoint=key;
                endpoint.endpoint=true;
                next.time.insert(next.time.cbegin(),end-1,endpoint);
            }
        }
        next.time.insert(next.time.cbegin(),start,key);
    }

    const bool plays=old.mode!=Playback::Freeze &&
                     (old.time.isEmpty() || old.time.firstKey()>old.first());
    if (plays && old.matchFrames) {
        // Frame matching at equal rates is real-time playback. Use the
        // source clock now, or the mixer would mute an audible placement.
        if (source && source->fps==scale.from) next.matchFrames=false;
        else {
            const bool still=source && (source->scene.length==1 ||
                (old.mode==Playback::Hold && old.offset==source->scene.length-1));
            if (!still) {
                error="Choose Source rate in Symbol playback before retiming a frame-matched symbol with a different FPS.";
                return false;
            }
            // A mismatched placement was silent. Matching its rate now
            // must not unexpectedly turn on sound from a still or child.
            if (source->fps==scale.to && (!source->scene.audio.isEmpty() ||
                std::any_of(source->scene.layers.cbegin(),source->scene.layers.cend(),
                            [](const Layer &layer){return !layer.instance.source.isEmpty();})))
                row.audioMuted=true;
        }
    }
    row.instance=std::move(next);
    return true;
}
}

bool retimeLayerMedia(Layer &row,const FrameScale &scale,QString &error,const Symbol *source) {
    if (!row.instance.source.isEmpty()) return retimeInstance(row,scale,source,error);
    if (row.playback) {
        auto next=*row.playback;
        next.begin=scale.point(next.begin);
        // Ping-pong visits each turning point once per cycle. Its period
        // is twice (end - begin - 1), unlike a forward loop's half-open span.
        if (next.mode==Playback::PingPong) next.end=scale.point(next.end-1)+1;
        else next.end=scale.duration(next.end);
        if (next.until) next.until=scale.duration(next.until);
        if (next.end<=next.begin || next.end>MaxFrames || next.until>MaxFrames ||
            (next.until && next.until<=next.begin)) {
            error="The group playback range would be empty or exceed the timeline.";
            return false;
        }
        row.playback=next;
    }
    if (row.clip) {
        auto &cut=*row.clip;
        cut.begin=scale.point(cut.begin);
        cut.end=scale.point(cut.end);
        cut.offset=scale.frame(cut.offset);
        if (cut.end<=cut.begin || cut.end>MaxFrames) {
            error="The text or video clip would be empty or exceed the timeline.";
            return false;
        }
    }
    if (row.video) {
        // A raw video track uses its hosting scene's clock. Sample the
        // last frame presented at each new timestamp without re-encoding.
        const auto &frames=row.video->frames;
        const int count=scale.duration(int(frames.size()));
        if (frames.isEmpty()) {
            error="The video has no frames.";
            return false;
        }
        if (count>MaxVideoFrames) {
            error=QString("The video would exceed %1 frames. Choose a lower FPS.").arg(MaxVideoFrames);
            return false;
        }
        if (row.clip) {
            auto &cut=*row.clip;
            // The source duration and both scene boundaries round separately.
            cut.offset=std::min(cut.offset,count-(cut.end-cut.begin));
            if (cut.offset<0) {
                error="The trimmed video needs more frames than its source at this rate.";
                return false;
            }
        }
        QVector<QByteArray> samples;
        samples.reserve(count);
        for (int f=0;f<count;++f) samples.append(frames.at(f*scale.from/scale.to));
        row.video->frames=std::move(samples);
    }
    return true;
}
}
