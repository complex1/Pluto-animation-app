#pragma once
#include <QtGlobal>

namespace cel {
// Use the same origin for every deadline. Rounding individual frame delays
// would drift for common rates such as 24 and 36 fps.
struct PlaybackStep {
    int frame;
    int delayMs;
};
inline PlaybackStep silentPlayback(qint64 elapsedMs,int fps,int start,int first,int last) {
    const qint64 ticks=elapsedMs*fps;
    auto frame=start+ticks/1000;
    if (frame>last) frame=first+(frame-first)%(last-first+1);
    return {int(frame),int((1000-ticks%1000+fps-1)/fps)};
}
} // namespace cel
