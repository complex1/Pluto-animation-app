#include "frame_rate.h"
#include "store.h"
#include <utility>

namespace cel {
bool FrameScale::place(const QVector<int> &times,QVector<int> &positions) const {
    if (times.isEmpty()) return true;
    QVector<int> latest(times.size());
    int limit=MaxFrames-1;
    for (int i=int(times.size())-1;i>=0;--i) {
        const int t=times[i];
        if (t<length) limit=std::min(limit,duration(length)-1);
        // Loop boundaries must remain exact to keep repeated cycles in sync.
        const int last=positions[i]!=point(t) ? positions[i] : (t*to+from-1)/from;
        latest[i]=std::min(limit,last);
        const int first=std::max(t>=length ? duration(length) : 0,std::min(positions[i],t*to/from));
        if (latest[i]<first) return false;
        limit=latest[i]-1;
    }
    int first=0;
    for (int i=0;i<times.size();++i) {
        positions[i]=std::clamp(positions[i],first,latest[i]);
        first=positions[i]+1;
    }
    return true;
}

namespace {
bool retimeDrawings(Layer &row,const FrameScale &scale,int &omitted,QString &error) {
    auto &drawings=row.drawings;
    if (drawings.isEmpty()) return true;
    // Try to keep every exposure, including a one-frame accent at the
    // very end of a hold. Adjacent drawings share a single cut boundary.
    QVector<int> times,starts;
    for (const auto &d:std::as_const(drawings)) {
        times.append(d.begin);
        starts.append(scale.point(d.begin));
    }
    const bool fits=scale.place(times,starts);
    QVector<Drawing> result;
    result.reserve(drawings.size());
    for (int i=0;i<drawings.size();++i) {
        auto &d=drawings[i];
        auto begin=scale.frame(d.begin);
        auto end=scale.frame(d.end);
        const int limit=scale.duration(scale.length);
        if (d.begin>=scale.length) begin=std::max(begin,limit);
        if (d.end>=scale.length) end=std::max(end,limit);
        if (end>MaxFrames || begin>=MaxFrames) {
            error="A drawing would exceed the timeline limit. Choose a lower frame rate.";
            return false;
        }
        if (fits) {
            begin=starts[i];
            if (i+1<starts.size()) end=d.end==times[i+1] ? starts[i+1] : std::min(end,starts[i+1]);
            end=std::max(end,begin+1);
        } else if (begin==end) {
            // Keep an isolated sub-frame drawing when there's space on
            // either side. Never steal a sample from the next drawing.
            int next=i+1<drawings.size() ? scale.frame(drawings.at(i+1).begin) : MaxFrames;
            if (d.end<=scale.length) next=std::min(next,limit);
            if (begin<next) ++end;
            else if (begin>(result.isEmpty()?0:result.last().end) &&
                     (d.begin<scale.length || begin>limit)) --begin;
            else {++omitted;continue;}
        }
        d.begin=begin;
        d.end=end;
        result.append(std::move(d));
    }
    drawings.swap(result);
    return true;
}

bool retimeScene(Scene &scene,const Document &doc,int fps,RateLoss &loss,bool sampling,QString &error) {
    const FrameScale scale{doc.fps,fps,scene.length,sampling?&loss:nullptr};
    const int length=scale.duration(scene.length);
    if (length>MaxFrames) {
        error=QString("The new duration would exceed %1 frames. Choose a lower frame rate.").arg(MaxFrames);
        return false;
    }
    for (auto &marker:scene.markers) {
        marker.begin=scale.point(marker.begin);
        marker.end=std::max(marker.begin+(marker.loop?2:1),scale.frame(marker.end));
        if (marker.end>MaxFrames) {
            error="A marker would exceed the timeline limit. Choose a lower frame rate.";
            return false;
        }
    }
    for (auto &path:scene.spacing.paths) {
        path.first=scale.point(path.first);
        path.last=std::max(path.first,scale.frame(path.last+1)-1);
        path.step=std::clamp(scale.frame(path.step),1,MaxFrames);
        int previous=-1,original=-1;
        for (auto &mark:path.points) {
            const int prior=original;
            original=mark.frame;
            mark.frame=std::min(path.last,scale.point(mark.frame));
            if (mark.frame<=previous && original!=prior) {
                error="Two timing guide points would overlap. Choose a higher frame rate.";
                return false;
            }
            previous=mark.frame;
        }
        if (path.last>=MaxFrames) {
            error="A timing guide would exceed the timeline limit. Choose a lower frame rate.";
            return false;
        }
    }
    for (auto &row:scene.layers) {
        const auto *source=row.instance.source.isEmpty()?nullptr:doc.symbol(row.instance.source);
        if (!retimeDrawings(row,scale,loss.drawings,error) || !retimeLayerTracks(row,scale,error) ||
            !retimeLayerMedia(row,scale,error,source)) {
            error=row.name+" · "+error;
            return false;
        }
        for (auto &pose:row.drawings) for (auto &part:pose.artwork) {
            if (part.instance.source.isEmpty()) continue;
            auto sub=artworkLayer(part);
            if (!retimeLayerMedia(sub,scale,error,doc.symbol(part.instance.source))) {
                error=row.name+" / "+part.name+" · "+error;
                return false;
            }
            part.instance=std::move(sub.instance);
        }
    }
    scene.length=length;
    return true;
}
}

std::optional<Document> changeFrameRate(const Document &doc,int fps,bool keepDuration,QString &error,
                                        RateLoss *loss) {
    error.clear();
    if (loss) *loss={};
    if (fps<1 || fps>MaxFps || doc.fps<1 || doc.fps>MaxFps) {
        error=QString("Choose a frame rate from 1 to %1 fps.").arg(MaxFps);
        return {};
    }
    auto next=doc;
    if (fps==doc.fps) return next;
    RateLoss omitted;
    if (keepDuration) {
        auto convert=[&](Scene &scene) {
            const int before=scene.length,drawings=omitted.drawings,keys=omitted.keys;
            if (retimeScene(scene,doc,fps,omitted,loss!=nullptr,error)) {
                omitted.scenes.push_back({scene.sceneName,before,scene.length,
                                          omitted.drawings-drawings,omitted.keys-keys});
                return true;
            }
            error=scene.sceneName+" · "+error;
            return false;
        };
        if (!convert(next)) return {};
        for (auto &scene:next.otherScenes) if (!convert(scene)) return {};
        if (omitted.drawings && !loss) {
            error="Some drawings would have no frames left. Choose a higher frame rate.";
            return {};
        }
    }
    next.fps=fps;
    if (!next.valid()) {
        error="This rate cannot represent all the timing in the project. Choose a different rate.";
        return {};
    }
    if (!fitsStorage(next,error)) return {};
    if (loss) *loss=omitted;
    return next;
}
}
