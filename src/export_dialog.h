#pragma once
#include "gif.h"
#include "movie.h"
#include "image_sequence.h"
#include <variant>

namespace cel {
enum class ExportKind { Gif, AlphaMovie, Images, ReviewMovie };
using OutputSettings=std::variant<GifOptions,MovieOptions,ImageOptions>;
// The editor playhead and preview loop are zero-based, both endpoints inclusive.
std::optional<OutputSettings> chooseOutput(QWidget *parent,const Document &,const QString &name,
                                           ExportKind kind,int playhead,int loopFirst=0,int loopLast=-1);
void exportAnimation(QWidget *parent,const Document &,const QString &name,ExportKind kind,int playhead,
                     int loopFirst=0,int loopLast=-1);
}
