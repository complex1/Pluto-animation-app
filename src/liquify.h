#pragma once
#include "session.h"
#include <memory>

namespace cel {
enum class LiquifyMode { Push, Clockwise, Counterclockwise, Pinch, Expand, Reconstruct };
enum class LiquifyFilter { Nearest, Bilinear, Bicubic };
struct LiquifySettings {
    LiquifyMode mode=LiquifyMode::Push;
    double diameter=180; // 4..1024 drawing pixels
    double intensity=65; // 0..100%
    double hardness=25; // 0..100%
};

// Coordinates refer to the untransformed artwork. Each stroke edits a
// displacement field. The original pixels are sampled only for display.
class LiquifyWarp {
    struct Impl;
    std::unique_ptr<Impl> data;
public:
    explicit LiquifyWarp(const Surface &source,const QImage &selection={},bool alphaLocked=false);
    ~LiquifyWarp();
    bool valid() const;
    const Surface &source() const;
    const QImage &original() const;
    const QImage &image() const;
    LiquifyFilter filter() const;
    void setFilter(LiquifyFilter filter);
    // Begin also stamps stationary tools. Move interpolates between samples.
    void begin(QPointF point,const LiquifySettings &settings,double pressure=1);
    void move(QPointF point,double pressure=1);
    // A pending displacement can be invisible on a flat patch of color.
    bool strokeModified() const;
    void end();
    void cancelStroke();
    bool canUndo() const;
    bool canRedo() const;
    bool undo();
    bool redo();
    void reset();
    bool changed() const;
    // Start with a copy of source() and keep passing the same surface.
    // Also works mid-stroke. Returns true if any displayed pixel changed.
    bool updateSurface(Surface &surface);
    Surface result() const;
    // Return false on no-op or error. Apply as one project undo step.
    bool commit(Session &session,QString &error) const;
};
}
