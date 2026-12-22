#pragma once
#include <functional>

namespace cel {
class Canvas;
struct Session;
struct Document;
enum class StrokeScene { HD, Brushes4K, Studio4K };
Document strokeProject(StrokeScene scene,int frames);
struct StrokeBench {
    Canvas &canvas;
    Session &session;
    std::function<void(int)> selectFrame;
    std::function<void()> backup;
    std::function<bool()> finishBackup;
    bool run(int frames,int strokes,int ghosts,int stride,int period,bool overlap,StrokeScene scene) const;
};
}
