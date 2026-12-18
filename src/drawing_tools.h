#pragma once
#include "rulers.h"
#include "guides.h"
#include "symmetry.h"
#include <QJsonObject>
#include <QMargins>

namespace cel {
inline constexpr int MaxRulers=32;

// One drawing setup per project canvas. Symbols use their own coordinate
// space, so each editable symbol has a separate setup inside the project.
struct DrawingTools {
    DrawingGuide guide{};
    Symmetry symmetry{};
    Rulers rulers{};
    bool operator==(const DrawingTools &) const=default;
    bool configured() const {return *this!=DrawingTools{};}
    bool validTools() const;
    void extendTools(QSize before,QMargins extra);
};
QJsonObject encodeTools(const DrawingTools &);
bool decodeTools(const QJsonValue &,DrawingTools &);
}
