#pragma once
#include <QMap>
#include <QJsonArray>
#include <QSize>
#include <QString>
#include <QTransform>
#include <QVector>
#include <array>
#include <optional>

namespace cel {
// Pixel offsets from the page center, degrees clockwise, and percentages.
// Key times use the same zero-based scene clock as the playhead.
enum Channel { PositionX, PositionY, Rotation, ScaleX, ScaleY, PivotX, PivotY, Opacity, ChannelCount };
enum class Ease { Linear, Hold, EaseIn, EaseOut, EaseInOut, Sine, Back, Bounce, Elastic, Circular, Exponential, Custom, Count };
QString channelName(int channel);
QString easeName(Ease ease);
double channelMin(int channel);
double channelMax(int channel);
double channelDefault(int channel);

// Control points in normalized (time, progress) coordinates.
struct EaseCurve {
    double x1=.25, y1=.1, x2=.25, y2=1.;
    bool overshoot=false;
    // Preset controls stay independent of the custom Bézier handles.
    double strength=1., amplitude=1., period=.3;
    bool tuned() const {return strength!=1. || amplitude!=1. || period!=.3;}
    QJsonArray encode() const;
    static std::optional<EaseCurve> decode(const QJsonArray &,int schema=23);
    bool valid() const;
    double value(double t) const;
    bool operator==(const EaseCurve &) const = default;
};
struct Key {
    double value = 0;
    Ease ease = Ease::Linear;
    int step = 1;
    // Spatial Bézier handles travel with the endpoint as signed pixel offsets.
    std::optional<double> incoming{}, outgoing{};
    EaseCurve curve{};
    int loop = 0; // Number of prior keys to repeat through this key, inclusively.
    bool operator==(const Key &) const = default;
};
double keyProgress(const Key &,int elapsed,int span);
inline constexpr double HandleLimit = 131072;
struct PositionPath {
    int first = -1, last = -1;
    QPointF start, end, outgoing, incoming;
    bool curved = false;
    bool valid() const { return first >= 0 && last > first; }
};
struct Track {
    double base = 0;
    QMap<int,Key> keys;
    int loopStart(int keyFrame) const;
    int sampleFrame(int frame) const;
    void reconcileLoops();
    double value(int frame) const;
    bool operator==(const Track &) const = default;
};
struct Motion {
    std::array<Track,ChannelCount> tracks;
    Motion();
    double value(int channel, int frame) const;
    QTransform matrix(QSize size, int frame) const;
    QPointF pivot(QSize size, int frame) const;
    bool valid() const;
    bool empty() const;
    bool keyed() const;
    bool setValue(int channel, int frame, double value, bool autoKey, bool anchorFirst);
    bool setKey(int channel, int frame);
    bool deleteKey(int channel, int frame);
    bool setLoop(int channel, int frame, int previousKeys);
    bool loopTogether(const QVector<int> &channels, int frame, int previousKeys);
    PositionPath pathAt(int frame) const;
    bool hasPath(int frame) const { return pathAt(frame).curved; }
    bool canPath(int frame) const { return pathAt(frame).valid(); }
    bool setPath(int frame, bool enable);
    bool setPathHandle(int frame, bool incoming, QPointF offset);
    bool linkedPosition(int frame) const;
    bool operator==(const Motion &) const = default;
};
struct Scene;
QTransform worldTransform(const Scene &scene, QSize size, int row, int frame);
} // namespace cel
