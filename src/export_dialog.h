#pragma once
#include "gif.h"
#include "movie.h"
#include "image_sequence.h"
#include <variant>

namespace cel {
enum class ExportKind { Gif, AlphaMovie, Images };
using OutputSettings=std::variant<GifOptions,MovieOptions,ImageOptions>;
std::optional<OutputSettings> chooseOutput(QWidget *parent,const Document &,const QString &name,
                                           ExportKind kind,int playhead);
void exportAnimation(QWidget *parent,const Document &,const QString &name,ExportKind kind,int playhead);
}
