#pragma once
#include "model.h"

namespace cel {
inline bool clearArtworkContent(Artwork &art) {
    if (art.pixels.tiles.isEmpty() && !art.puppet && !art.special()) return false;
    art.pixels.tiles.clear();
    art.puppet.reset();
    art.vectorArt.reset();
    art.title.reset();
    art.reveal={};
    art.morph.clear();
    art.instance={};
    return true;
}

// Child tracks belong exclusively to this artwork. Carry their scene times
// along with the drawing, including guards outside a split hold that still
// affect its first or last visible pose. Work only on the transaction's copy.
inline bool relocatePuppetKeys(Drawing &drawing,int first,int end,bool stretch=false) {
    const int before=end-first,after=drawing.end-drawing.begin;
    const int delta=drawing.begin-first;
    stretch=stretch && before>1 && before!=after;
    if (delta==0 && !stretch) return true;
    const auto time=[&](int old) {
        if (!stretch || old<first) return old+delta;
        if (old>=end) return old+delta+after-before;
        return drawing.begin+qRound(double(old-first)*(after-1)/(before-1));
    };
    const auto relocate=[&](auto &keys) {
        if (keys.isEmpty()) return true;
        auto moved=keys;
        moved.clear();
        for (auto it=keys.cbegin();it!=keys.cend();++it) {
            const int frame=time(it.key());
            if (frame<0 || frame>=MaxFrames || (!moved.isEmpty() && frame<=moved.lastKey())) return false;
            moved.insert(moved.cend(),frame,*it);
        }
        keys.swap(moved);
        return true;
    };
    for (auto &art:drawing.artwork) {
        for (auto &track:art.motion.tracks) if (!relocate(track.keys)) return false;
        for (auto &fx:art.effects) {
            if (!relocate(fx.colorKeys)) return false;
            for (auto &track:fx.params) if (!relocate(track.keys)) return false;
        }
        if (art.puppet) for (auto &pin:art.puppet->pins)
            for (auto *track:{&pin.x,&pin.y,&pin.rotation})
                if (!relocate(track->keys)) return false;
        for (auto &track:art.morph) if (!relocate(track)) return false;
        if (art.title && (!relocate(art.title->trimStart.keys) || !relocate(art.title->trimEnd.keys))) return false;
        if (art.vectorArt) for (auto &shape:art.vectorArt->shapes)
            for (auto *track:{&shape.trimStart,&shape.trimEnd,&shape.corners})
                if (!relocate(track->keys)) return false;
        auto &reveal=art.reveal;
        if (art.graphic() && reveal!=Reveal{}) {
            const int start=time(reveal.start);
            if (reveal.duration>1) {
                reveal.duration=time(reveal.start+reveal.duration-1)-start+1;
                if (reveal.duration<2 || start<0) return false;
            }
            reveal.start=std::max(0,start);
            if (reveal.start>=MaxFrames || reveal.duration>MaxFrames-reveal.start) return false;
        }
        auto &instance=art.instance;
        if (instance.source.isEmpty()) continue;
        instance.start=time(instance.start);
        if (instance.inFrame) instance.inFrame=std::max(0,time(instance.inFrame));
        if (instance.outFrame<MaxFrames) instance.outFrame=time(instance.outFrame);
        if (instance.start<0 || instance.first()>=instance.outFrame || instance.outFrame>MaxFrames) return false;
        // Retime action spans in host frames, leaving source frame ranges
        // untouched. Rebuild paired diamonds unless another cue interrupts.
        auto &keys=instance.time;
        QMap<int,TimeKey> actions;
        for (auto it=keys.cend();it!=keys.cbegin();) {
            --it;
            if (it->endpoint) continue;
            auto key=it.value();
            const int start=time(it.key());
            const int following=actions.isEmpty()?MaxFrames:actions.firstKey();
            if (start<instance.start || start>=following) return false;
            if (key.duration>1) {
                const int last=time(it.key()+key.duration-1);
                if (last<=start || last>=MaxFrames) return false;
                key.duration=last-start+1;
                if (last<following) {
                    auto endpoint=key;
                    endpoint.endpoint=true;
                    actions.insert(actions.cbegin(),last,endpoint);
                }
            }
            actions.insert(actions.cbegin(),start,key);
        }
        keys.swap(actions);
    }
    return true;
}
}
