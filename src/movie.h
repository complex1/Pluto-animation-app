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
};

// Empty when this installation of FFmpeg offers ProRes 4444 with alpha.
QString alphaMovieError();
SequenceResult writeMovie(Document snapshot, MovieOptions options,
                          const std::function<bool(int)> &progress = {});
void exportMovie(QWidget *parent, const Document &doc, const QString &projectName);
} // namespace cel
