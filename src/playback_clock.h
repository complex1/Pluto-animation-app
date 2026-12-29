#pragma once
#include <QtGlobal>

namespace cel {
// Use the same origin for every deadline. Rounding individual frame delays
// would drift for common rates such as 24 and 36 fps.
enum class PreviewMode { Loop, Once, Boomerang };
struct PlaybackStep {
    int frame;
    int delayMs;
    bool finished=false;
};
inline PlaybackStep silentPlayback(qint64 elapsedMs,int fps,int start,int first,int last,PreviewMode mode=PreviewMode::Loop) {
    const qint64 ticks=elapsedMs*fps;
    auto frame=start+ticks/1000;
    if (frame>last) {
        if (mode==PreviewMode::Once) return {last,0,true};
        const int span=last-first;
        if (mode==PreviewMode::Boomerang && span>0) {
            const auto offset=(frame-first)%(2*span);
            frame=first+(offset>span ? 2*span-offset : offset);
        } else frame=first+(frame-first)%(span+1);
    }
    return {int(frame),int((1000-ticks%1000+fps-1)/fps)};
}
} // namespace cel
