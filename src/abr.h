#pragma once
#include "brush.h"

namespace cel {
struct AbrPreset {
    Brush brush;
    double width=16,strength=100;
    QStringList warnings{};
};
struct AbrImport {
    QVector<AbrPreset> presets;
    QStringList warnings;
};
// Photoshop brushes have no direct representation in a Pluto project.
// Convert supported shapes into ordinary editable presets, with a loss report.
std::optional<AbrImport> readAbr(const QByteArray &bytes,QString &error);
}
