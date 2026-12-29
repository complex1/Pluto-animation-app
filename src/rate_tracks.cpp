#include "frame_rate.h"
#include <type_traits>

namespace cel {
namespace {
// Each map is one property. First try adjacent slots when two nearby
// keys round to the same frame. Sampling requires a separate confirmation.
template<class T>
bool remap(QMap<int,T> &keys,const FrameScale &scale,QString &error) {
    if (keys.isEmpty()) return true;
    const auto times=keys.keys();
    QVector<int> positions;
    positions.reserve(keys.size());
    bool crowded=false;
    for (auto it=keys.cbegin();it!=keys.cend();++it) {
        int frame=scale.point(it.key());
        if constexpr (std::is_same_v<T,Key>) {
            if (it->loop) {
                frame=scale.duration(it.key()+1)-1;
                if (it.key()>=scale.length) frame=std::max(frame,scale.duration(scale.length));
            }
        }
        if (frame>=MaxFrames) {
            error=QString("A keyframe would fall outside frames 1–%1. Choose a lower frame rate.").arg(MaxFrames);
            return false;
        }
        crowded|=!positions.isEmpty() && frame<=positions.last();
        positions.append(frame);
    }
    if (crowded && !scale.place(times,positions)) {
        if (!scale.loss) {
            error="Two keys on the same property would overlap. Choose a higher frame rate.";
            return false;
        }
        // Keep inclusive loop ends on the beat, even if they land before
        // another rounded key when reducing to a very slow frame rate.
        for (int i=int(positions.size())-2;i>=0;--i)
            positions[i]=std::min(positions[i],positions[i+1]);
    }
    QMap<int,T> next;
    QVector<int> mapped;
    mapped.reserve(keys.size());
    auto it=keys.cbegin();
    for (int i=0;i<positions.size();) {
        const int frame=positions[i];
        int chosen=i;
        auto key=it.value();
        auto distance=[&](int index){return std::abs(times[index]*scale.to-frame*scale.from);};
        do {
            bool prefer=distance(i)<distance(chosen);
            if constexpr (std::is_same_v<T,Key>) {
                if (it->loop || key.loop) prefer=it->loop!=0;
            }
            if (prefer) {chosen=i;key=it.value();}
            mapped.append(int(next.size()));
            ++i;
            ++it;
        } while (i<positions.size() && positions[i]==frame);
        if constexpr (std::is_same_v<T,Key>) {
            // Loop counts refer to earlier keys, not elapsed frames.
            if (key.loop) key.loop=int(next.size())-mapped.at(chosen-key.loop);
            if (key.step>1) key.step=scale.duration(key.step);
            if (key.step>MaxFrames) {
                error="A keyframe step would exceed the timeline limit.";
                return false;
            }
        }
        next.insert(next.cend(),frame,key);
    }
    if (scale.loss) scale.loss->keys+=int(keys.size()-next.size());
    keys.swap(next);
    return true;
}

void retimeEffectValue(Effect &fx,int index,const FrameScale &scale) {
    const bool origin=fx.type==Fx::Parallax && index==1;
    const bool frames=(fx.type==Fx::Noise && index==5) ||
                      (fx.type==Fx::LineBoil && index==2) ||
                      (fx.type==Fx::Turbulence && (index==7 || index==8 || index==10));
    if (!origin && !frames) return;
    // The parallax origin is one-based. A zero cycle or evolution time
    // disables automatic motion. Speeds and variation counts do not scale.
    const auto &spec=fxParams(fx.type).at(index);
    const auto convert=[&](double value) {
        const int n=qRound(value);
        const int result=origin ? scale.point(n-1)+1 : n ? scale.duration(n) : 0;
        return std::clamp(double(result),spec.min,spec.max);
    };
    auto &track=fx.params[index];
    track.base=convert(track.base);
    for (auto &key:track.keys) key.value=convert(key.value);
}
}

bool retimeLayerTracks(Layer &row,const FrameScale &scale,QString &error) {
    for (auto &track:row.motion.tracks)
        if (!remap(track.keys,scale,error)) return false;
    for (auto &fx:row.effects) {
        if (!remap(fx.colorKeys,scale,error)) return false;
        for (int i=0;i<fx.params.size();++i) {
            if (!remap(fx.params[i].keys,scale,error)) return false;
            retimeEffectValue(fx,i,scale);
        }
    }
    if (row.skeleton) {
        for (auto &bone:row.skeleton->bones)
            if (!remap(bone.rotation.keys,scale,error) || !remap(bone.translation,scale,error)) return false;
        for (auto &ik:row.skeleton->chains)
            if (!remap(ik.keys,scale,error)) return false;
    }
    if (row.mesh) for (auto &track:row.mesh->offsets)
        if (!remap(track,scale,error)) return false;
    for (auto &drawing:row.drawings)
        for (auto &art:drawing.artwork) {
            if (art.animated() || art.graphic()) {
                auto sub=artworkLayer(art);
                if (!retimeLayerTracks(sub,scale,error)) return false;
                if (art.graphic()) setGraphic(art,sub);
                art.motion=std::move(sub.motion);
                art.effects=std::move(sub.effects);
            }
            if (art.puppet) for (auto &pin:art.puppet->pins)
                for (auto *track:{&pin.x,&pin.y,&pin.rotation})
                    if (!remap(track->keys,scale,error)) return false;
        }
    for (auto &track:row.morph)
        if (!remap(track,scale,error)) return false;

    if (row.title && (!remap(row.title->trimStart.keys,scale,error) ||
        !remap(row.title->trimEnd.keys,scale,error))) return false;
    if (row.vectorArt) for (auto &shape:row.vectorArt->shapes)
        for (auto *track:{&shape.trimStart,&shape.trimEnd,&shape.corners})
            if (!remap(track->keys,scale,error)) return false;
    if (row.graphic()) {
        auto &reveal=row.reveal;
        const int end=scale.frame(reveal.start+reveal.duration);
        reveal.start=scale.point(reveal.start);
        // Zero and one are both instant cuts. An animated reveal needs
        // distinct start and finish samples, including when reversed.
        if (reveal.duration>=2) reveal.duration=std::max(2,end-reveal.start);
        if (reveal.start>=MaxFrames || reveal.duration>MaxFrames-reveal.start) {
            error="The reveal would extend past the timeline limit. Choose a lower frame rate.";
            return false;
        }
    }
    return true;
}
} // namespace cel
