#pragma once
#include "canvas_limits.h"
#include "wet_mix.h"
#include "blend.h"
#include <QImage>
#include <QMap>
#include <QVector>
#include <QTransform>
#include <QJsonObject>
#include <QStringList>
#include <optional>
namespace cel {
// A saved slider range is independent of the largest supported diameter.
// Older presets omit the range and keep their original slider sensitivity.
inline constexpr int DefaultBrushMaxSize=128;
inline constexpr int MaxBrushSize=MaxCanvasDimension;
enum class GrainMode { Paper, Stroke, Stamp };
// Percent values are relative to the brush diameter or full coverage.
// Positive pressure tapers toward the minimum at light pressure.
// Tilt, speed and roll are signed changes over the min-to-max range.
struct BrushResponse {
    double base=100,minimum=0,maximum=100,jitter=0; // all 0..100, minimum <= base <= maximum
    double pressure=0,tilt=0,speed=0,roll=0; // -100..100
    bool operator==(const BrushResponse &) const =default;
};
enum class ScatterMode {Radial,Across,Along,Fixed};
struct StampDynamics {
    int count=1; // 1..8 impressions per step
    double countJitter=0,scatter=0,scatterAngle=0; // 0..100%, 0..300% diameter, -180..180 degrees
    ScatterMode direction=ScatterMode::Radial;
    double scatterPressure=0,scatterTilt=0,rotationRoll=0; // -100..100%
    BrushResponse size{100,8,100,0,100},opacity,flow;
    double compression=0,stretch=0,shift=0; // 0..95% across tip, 0..100% along tip, -100..100% offset
    double gradation=0,bleed=0; // 0..100% edge fade and ink spread
    bool operator==(const StampDynamics &) const =default;
};
struct BrushStamp {
    QImage tip,grain; // grayscale8 white paints, black clears coverage. Null tip means round
    bool invertTip=false,flipTipX=false,flipTipY=false;
    bool invertGrain=false,flipGrainX=false,flipGrainY=false;
    double spacing=15, angle=0, rotationJitter=0; // 1-200% diameter, -180..180 deg, 0..180 deg
    bool follow=false;
    GrainMode mode=GrainMode::Paper;
    double scale=100, depth=60, brightness=0, contrast=0, movement=100; // 5..500%, 0..100%, -100..100, -100..100, 0..100%
    int seed=1; // 0..999999
    StampDynamics dynamics;
    double depthPressure=0,depthTilt=0,depthSpeed=0,depthJitter=0;
    bool operator==(const BrushStamp &) const =default;
};
struct WetMix {
    double wetness=0,attack=50,load=100;
    double wetnessPressure=0,wetnessJitter=0;
    double attackPressure=0,attackTilt=0,attackRotation=0,attackJitter=0;
    bool operator==(const WetMix &) const =default;
};
// Smudge carries existing pigment only. Inherit the brush blend unless the
// artist saved a separate mode for moving paint.
struct SmudgeSettings {
    double wetness=100,pressure=0,jitter=0;
    std::optional<Blend> blend{};
    bool operator==(const SmudgeSettings &) const =default;
};
enum class DualMode {Multiply,Darken,Lighten,Screen,Add,Subtract,Difference,Overlay,Count};
QStringList dualModeNames();
struct DualBrush {
    bool enabled=false;
    BrushStamp secondary;
    double size=65; // percent of primary diameter
    DualMode mode=DualMode::Multiply;
    bool operator==(const DualBrush &) const =default;
};
enum class InkTarget { Automatic,Pixel,VectorShape,VectorStroke };
struct Brush : BrushStamp {
    InkTarget target=InkTarget::Automatic;
    Blend blend=Blend::Normal;
    bool behind=false,antialias=true,pixelPerfect=false,autoFill=false;
    // Empty keeps legacy fixed quarter samples. Custom points have unique
    // increasing inputs including both endpoints, in normalized units.
    static constexpr int MaxPressurePoints=32;
    QVector<QPointF> pressureCurve{};
    QVector<QPointF> pressurePoints() const;
    double light=25,medium=50,firm=75;
    double falloff=0,gap=0,catchUp=12;
    double pressureAt(double p) const;
    QString name="Solid";
    WetMix wet;
    DualBrush dual;
    bool wetWithDual=true;
    SmudgeSettings smudge{};
    bool wetActive() const {return wet.wetness>0 && (!dual.enabled || wetWithDual);}
    Brush smudger() const;
    double mix=0, mixJitter=0, hue=0, saturation=0, brightnessJitter=0; // 0..100%, hue 0..180 degrees
    bool perDab=false;
    // Selectable pen diameter in pixels. Stamp dynamics scale this size independently.
    int minSize=1,maxSize=DefaultBrushMaxSize;
    bool allowsSize(double width) const {return width>=minSize && width<=maxSize;}
    bool active() const;
    bool operator==(const Brush &) const =default;
};
inline constexpr int MaxTexture=512;
QStringList brushNames();
Brush defaultBrush(int index);
bool validBrush(const Brush &);
QJsonObject encodeBrush(const Brush &);
std::optional<Brush> decodeBrush(const QJsonObject &);
QImage loadTexture(const QString &path,QString &error);
// Transient paint data. Start each stroke with a fresh state and discard
// it on release. Only the resulting pixels belong to the drawing.
struct DualTile {
    QImage original,primary,secondary,ink,secondaryInk;
    QRect changed;
};
struct DabState {
    WetState wet,secondaryWet;
    QMap<int,QImage> pickup;
    QMap<int,DualTile> dual;
    QMap<int,QImage> coverage; // Opacity already deposited by this stroke, per touched tile.
};
struct Surface;
struct Stroke;
QRect paintDabs(Surface &,const Stroke &,qsizetype index,const QImage &selection={},bool locked=false,
                double priorDistance=-1,const QTransform &copy={},DabState *state=nullptr);
QImage brushTexture(const BrushStamp &,bool tip); // processed preview
}
