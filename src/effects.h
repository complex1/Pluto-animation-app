#pragma once
#include "motion.h"
#include <QColor>
#include <QImage>
#include <QJsonArray>
#include <QStringList>

namespace cel {
// Effect IDs are written to project files. Append new effects before Count.
enum class Fx { Blur, Adjustments, Pixelate, Chroma, Sharpness, Halftone, Turbulence,
                Stroke, Shadow, Perspective, Warp, Noise, Orient, Spin, Parallax, LineBoil, Count };
constexpr bool spatialEffect(Fx type) {
    return (type>=Fx::Blur && type<=Fx::Warp) || type==Fx::LineBoil;
}
inline constexpr int MaxEffects=16;
struct FxParam {
    QString label;
    double min,max,initial;
    int decimals=1;
    QString suffix{};
    QStringList choices{}; // integer indices, 0-based
};
struct FxColorKey {
    QColor color;
    Ease ease=Ease::Linear;
    EaseCurve curve{};
    bool operator==(const FxColorKey &) const =default;
};
struct Effect {
    Fx type=Fx::Blur;
    QString name;
    bool enabled=true;
    QColor color;
    QVector<Track> params;
    QMap<int,FxColorKey> colorKeys{};
    // Transform-created Perspective corners refer to the full stage, even
    // when the camera shows a smaller, translated or rotated region.
    bool stageSpace=false;
    QColor colorAt(int frame) const;
    double value(int index,int frame) const;
    bool operator==(const Effect &) const =default;
};
using Effects=QVector<Effect>;
QString fxName(Fx);
const QVector<FxParam> &fxParams(Fx);
Effect makeEffect(Fx);
QVector<int> effectFrames(const Effects &);
bool validEffects(const Effects &);
QJsonArray encodeEffects(const Effects &);
std::optional<Effects> decodeEffects(const QJsonArray &,int schema=24);
// Pixel parameters use project pixels. Scale converts them to output pixels.
// For local shadows, the linear transform includes output scale.
QImage distortImage(const QImage &,const Effect &,int frame);
Motion modifiedMotion(const Motion &,const Effects &,int frame,int fps);
QImage filterImage(const QImage &source,const Effect &,int frame,double scale=1.,
                   QTransform localToOutput={},int fps=24);
}
