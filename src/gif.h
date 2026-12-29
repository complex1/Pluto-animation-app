#pragma once
#include "export.h"

namespace cel {
struct GifOptions {
    QString path;
    bool allScenes=false;
    int first=1,last=Frames; // one-based, inclusive
    QSize size;
    int fps=Rate;
    int depth=8; // 2–8 bits including the transparency index
    bool dither=true;
    int quality=90; // 1–100, histogram precision and palette refinement
    int cutoff=128; // lower alpha becomes transparent, zero uses matte
    bool loop=true;
    bool omitBackground=false;
    QColor matte=Qt::white;
    int sampling=0;
};

int gifFrames(const GifOptions &options,int projectRate);
int gifCentiseconds(const GifOptions &options,int projectRate);
// Rounded start of output frame i. For i == gifFrames, the end of the loop.
int gifBoundary(const GifOptions &,int projectRate,int i);
int gifSourceFrame(const GifOptions &options,int projectRate,int index);
// The caller supplies the rendered image at preview size.
QImage gifPreview(const QImage &image,const GifOptions &options);
SequenceResult writeGif(Document snapshot,GifOptions options,
                        const std::function<bool(int)> &progress={});
}
