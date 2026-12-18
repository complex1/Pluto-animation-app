#pragma once
#include "model.h"

namespace cel {
// Topmost first. Group headers precede their descendants, just like the
// Pluto stack. Pixels are tightly cropped, premultiplied sRGB.
struct PsdLayer {
    QString name;
    QImage image; // null for groups and empty pixel layers
    QPoint offset;
    Stack stack{};
    double opacity=1.;
    bool visible=true,locked=false,alphaLocked=false;
};
struct PsdFile {
    QSize size;
    QVector<PsdLayer> layers;
    QImage composite; // full canvas, may be null if unavailable
    QStringList warnings;
    QString layersError; // permits a composite-only fallback
};
inline constexpr qint64 MaxPsdBytes=256ll*1024*1024;
inline constexpr qint64 MaxPsdPixels=64ll*1024*1024; // combined layer pixel budget
inline constexpr int MaxPsdLayers=256; // includes groups, excludes end markers
QByteArray psdBlendKey(Blend blend);
std::optional<Blend> psdBlendMode(QByteArrayView key);
QByteArray encodePsd(const PsdFile &,QString &error);
std::optional<PsdFile> decodePsd(const QByteArray &,QString &error);
}
