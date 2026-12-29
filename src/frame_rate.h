#pragma once
#include "model.h"
#include <algorithm>

namespace cel {
struct RateLoss {
    int drawings=0,keys=0;
    struct SceneChange {QString name; int before,after,drawings,keys;};
    QVector<SceneChange> scenes;
};

// Boundaries are absolute, zero-based times. Rounding individual holds
// instead would accumulate an error over a long sequence of drawings.
struct FrameScale {
    int from,to,length;
    RateLoss *loss=nullptr;
    int frame(int n) const {return int((qint64(n)*to+from/2)/from);}
    int duration(int n) const {return std::max(1,frame(n));}
    int point(int n) const {
        const int t=frame(n);
        // A key on the last displayed frame must stay inside playback.
        return n<length ? std::min(t,duration(length)-1) : std::max(t,duration(length));
    }
    // On a slower clock a key between two frames can use either one.
    // Reserve room from the end, then pick the nearest free frame.
    bool place(const QVector<int> &times,QVector<int> &positions) const;
};

bool retimeLayerTracks(Layer &,const FrameScale &,QString &error);
bool retimeLayerMedia(Layer &,const FrameScale &,QString &error,const Symbol *source=nullptr);

// Returns an independent, validated edit. Audio clips already use sample
// positions and symbol definitions have their own independent frame rates.
// Callers opting into sampling crowded tracks must confirm the reported
// omissions before committing. By default no drawing or key can be dropped.
std::optional<Document> changeFrameRate(const Document &,int fps,bool keepDuration,QString &error,
                                        RateLoss *loss=nullptr);
}
