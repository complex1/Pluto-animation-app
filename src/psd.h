#pragma once
#include "model.h"

namespace cel {
// Topmost first. Group headers precede their descendants, just like the
// Pluto stack. Pixels are tightly cropped, premultiplied sRGB.
struct PsdKey { double time=0; int channel=0; Key key; };
struct PsdState { std::optional<bool> visible; std::optional<QPointF> offset; std::optional<double> alpha; };
struct PsdLayer {
    QString name;
    QImage image; // null for groups and empty pixel layers
    QPoint offset;
    Stack stack{};
    double opacity=1.;
    bool visible=true,locked=false,alphaLocked=false;
    QMap<int,PsdState> states{};
    double start=0,end=-1;
    QVector<PsdKey> keys{};
    int exposure=-1; // Output frame index in a rendered animation
    std::optional<Title> title{};
    std::optional<VectorArt> vectorArt{};
    // Conversion is opt-in. image always retains Photoshop's saved pixels.
    QImage unmasked{},mask{};
    QVector<Title> spans{};
    QVector<int> spanLines{};
    QString textWarp{};
    double bend=0;
    bool smart=false,unsupportedFilters=false;
    QByteArray embedded{};
    QPolygonF corners{};
    Effects filters{};
    QString smartId{};
    std::optional<QPainterPath> vectorMask{};
    bool convertible() const {
        return title || vectorArt || !mask.isNull() || !spans.isEmpty() || smart || vectorMask;
    }
};
struct PsdFile {
    QSize size;
    QVector<PsdLayer> layers;
    QImage composite; // full canvas, may be null if unavailable
    QStringList warnings;
    QString layersError;
    QVector<QPair<int,double>> timeline{}; // Frame ID and delay in seconds
    double duration=0;
    int rate=0;
    QByteArray source{}; // Explicit Pluto project resource, never opened implicitly
};
inline constexpr int PlutoPsdResource=4999;
inline constexpr auto PsdSourceMagic="Pluto.Project/1\n";
inline constexpr qint64 MaxPsdBytes=256ll*1024*1024;
inline constexpr qint64 MaxPsdPixels=64ll*1024*1024; // combined layer pixel budget
inline constexpr int MaxPsdLayers=256; // includes groups, excludes end markers
QByteArray psdBlendKey(Blend blend);
std::optional<Blend> psdBlendMode(QByteArrayView key);
QByteArray encodePsd(const PsdFile &,QString &error);
std::optional<PsdFile> decodePsd(const QByteArray &,QString &error);
}
