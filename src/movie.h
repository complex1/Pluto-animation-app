#pragma once
#include "export.h"

namespace cel {
struct MovieOptions {
    QString path;
    bool allScenes = false;
    // One-based inclusive source frames, counted across the chosen scenes.
    int first = 1;
    int last = Frames;
    QSize size;
    int fps = Rate;
    bool sound = true;
    bool proResAlpha = false;
    // Omit only the scene background color. Painted background layers
    // remain part of the artwork, as do nested symbol backgrounds.
    bool omitBackground = false;
    bool hevcAlpha = false; // Alternative codec for a transparent MOV.
    int sampling=0;
    bool webmAlpha=false; // Portable VP9 alpha with optional Opus audio.
};

// Empty when this installation of FFmpeg offers ProRes 4444 with alpha.
QString alphaMovieError(bool hevc=false);
QString webmAlphaError(bool sound);
SequenceResult writeMovie(Document snapshot, MovieOptions options,
                          const std::function<bool(int)> &progress = {});
QString reviewMovieError(bool sound);
} // namespace cel
