#pragma once
#include "brush.h"
#include <QByteArray>
#include <QVector>

namespace cel {
struct Preset {
    Brush brush;
    double width=16,strength=100;
    bool draft=false; // Local to the editor until Apply. Never shared.
    bool operator==(const Preset &) const =default;
};
QJsonObject encodePreset(const Preset &);
std::optional<Preset> decodePreset(const QJsonObject &);

inline constexpr int MaxPackBytes=64*1024*1024;
inline constexpr int MaxPackPresets=128;
struct BrushPack {
    QString name;
    QVector<Preset> presets;
    bool operator==(const BrushPack &) const =default;
};
// An ordered collection of self-contained .celbrush presets. Reject the
// whole pack on failure so an import can be staged as a single operation.
QByteArray encodePack(const BrushPack &,QString &error);
std::optional<BrushPack> decodePack(const QByteArray &,QString &error);
}
