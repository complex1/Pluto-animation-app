#pragma once
#include "session.h"

class QWidget;
namespace cel {
struct VideoInfo {
    QSize size; // Display pixels after rotation and sample aspect correction.
    int durationMs=0;
    bool hasAudio=false;
    QString codec;
    int audioDurationMs=0; // An audio-only import may extend beyond the last picture.
    bool hasAlpha=false; // WebM declares an auxiliary alpha plane.
    int audioChannels=1; // Stereo pair for stereo and multichannel sources.
};
struct VideoOptions {
    int fps=Rate;
    int startMs=0, durationMs=0; // Zero duration selects the rest of the movie.
    QSize fit{}; // Preserve aspect ratio without upscaling.
    bool includeAudio=true, audioOnly=false, place=true, referenceOnly=true;
    double opacity=.45;
    bool preserveAlpha=false;
};

// A cancelled operation returns failure with an empty error and leaves the
// session untouched. A successful library import and placement share one undo.
std::optional<VideoInfo> probeVideo(const QString &path,QString &error,QWidget *parent=nullptr);
bool importVideo(Session &s,const QString &path,const VideoOptions &options,QString &error,
                 const QString &folder={},QWidget *parent=nullptr);
bool videoDialog(QWidget *parent,Session &s,QString path={},QString folder={},bool placeByDefault=true);
bool isVideoFile(const QString &path);
}
