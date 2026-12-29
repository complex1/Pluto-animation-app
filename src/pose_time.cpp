#include "model.h"
#include <QSet>
#include <algorithm>

namespace cel {
namespace {
bool validRange(const QString &name, int begin, int end, bool loop) {
    return !name.isEmpty() && name.size()<=64 && name==name.trimmed() &&
           begin>=0 && end>begin && end<=MaxFrames && (!loop || end-begin>1);
}

// Only starts are authored. The second diamond of a range belongs to its
// start. An interruption suppresses that endpoint, never the next choice.
// Removing the interruption restores the full original action.
void pairEnds(Instance &instance) {
    auto &keys=instance.time;
    for (auto it=keys.begin(); it!=keys.end();)
        if (it->endpoint) it=keys.erase(it);
        else ++it;
    for (auto it=keys.begin(); it!=keys.end();) {
        auto next=std::next(it);
        const int last=it.key()+it->duration-1;
        if (it->duration>1 && (next==keys.end() || last<next.key())) {
            auto end=it.value();
            end.endpoint=true;
            keys.insert(next,last,std::move(end));
        }
        it=next;
    }
}

int startOf(const Instance &instance, int frame) {
    auto key=instance.time.constFind(frame);
    if (key==instance.time.cend()) return -1;
    return key->endpoint ? frame-key->duration+1 : frame;
}
}

bool validMarkers(const QVector<FrameMarker> &markers) {
    if (markers.size()>MaxMarkers) return false;
    QSet<QString> names;
    for (const auto &marker : markers) {
        const auto name=marker.name.toCaseFolded();
        if (marker.comment.size()>1024 || (marker.color.isValid() && marker.color.alpha()!=255)) return false;
        if (!validRange(marker.name,marker.begin,marker.end,marker.loop) || names.contains(name)) return false;
        names.insert(name);
    }
    return true;
}

bool validTime(const Instance &instance) {
    const auto &keys=instance.time;
    if (keys.size()>MaxFrames) return false;
    for (auto it=keys.cbegin(); it!=keys.cend();) {
        if (it.key()<instance.start || it.key()>=MaxFrames || it->endpoint ||
            !validRange(it->name,it->begin,it->end,it->loop) ||
            it->duration<1 || it->duration>MaxFrames-it.key() ||
            ((it->duration==1)!=(it->end-it->begin==1))) return false;
        const auto start=it++;
        if (start->duration==1) continue;
        const int last=start.key()+start->duration-1;
        if (it==keys.cend() || it.key()>last) return false;
        if (it->endpoint) {
            auto expected=start.value();
            expected.endpoint=true;
            if (it.key()!=last || it.value()!=expected) return false;
            ++it;
        }
    }
    return true;
}

bool placeTime(Instance &instance,const FrameMarker &marker,int frame,int sourceFps,int hostFps) {
    if (instance.source.isEmpty() || frame<instance.first() || frame<0 || frame>=instance.outFrame ||
        !validRange(marker.name,marker.begin,marker.end,marker.loop) ||
        sourceFps<1 || sourceFps>MaxFps || hostFps<1 || hostFps>MaxFps) return false;
    const int count=marker.end-marker.begin;
    // Bake the host timing once. Later changes to playback settings affect
    // the underlying clip, but never slide a cue away from its dialogue.
    const int duration=instance.matchFrames || count==1 ? count :
                       std::max(2,(count*hostFps+sourceFps-1)/sourceFps);
    if (duration>MaxFrames-frame) return false;
    instance.time.insert(frame,TimeKey{marker.begin,marker.end,duration,marker.loop,false,marker.name});
    pairEnds(instance);
    return true;
}

bool removeTime(Instance &instance,int frame) {
    const int start=startOf(instance,frame);
    if (start<instance.first() || frame>=instance.outFrame) return false;
    instance.time.remove(start);
    pairEnds(instance);
    return true;
}

bool moveTime(Instance &instance,int frame,int destination,int extent) {
    const int start=startOf(instance,frame);
    if (start<0 || destination<0 || destination>=extent || extent>MaxFrames || frame==destination) return false;
    const int target=start+(destination-frame);
    const auto key=instance.time.value(start);
    if (start<instance.first() || frame>=instance.outFrame || target<instance.first() ||
        target>std::min(extent,instance.outFrame)-key.duration) return false;
    // Reposition a complete action. Dragging cannot erase or interrupt
    // another one. Deliberate overrides are made with the pose picker.
    const auto &original=std::as_const(instance.time);
    for (auto it=original.cbegin(); it!=original.cend(); ++it) {
        if (it->endpoint || it.key()==start) continue;
        if (target<it.key()+it->duration && it.key()<target+key.duration) return false;
    }
    instance.time.remove(start);
    instance.time.insert(target,key);
    pairEnds(instance);
    return true;
}

int actionFrame(const Instance &instance,int frame) {
    const auto &keys=instance.time;
    auto it=keys.upperBound(frame);
    if (it==keys.cbegin()) return -1;
    --it;
    const int start=it->endpoint ? it.key()-it->duration+1 : it.key();
    if (it->duration==1) return it->begin;
    const int elapsed=frame-start;
    if (!it->loop && elapsed>=it->duration) return it->end-1;
    const int t=elapsed%it->duration;
    // Map both endpoints exactly, including when the rates differ.
    return it->begin+qRound(double(t)*(it->end-it->begin-1)/(it->duration-1));
}
} // namespace cel
