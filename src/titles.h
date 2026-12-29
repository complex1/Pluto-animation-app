#pragma once
#include "style_track.h"
#include <QColor>
#include <QJsonObject>
#include <QRectF>
#include <QLineF>
#include <QVector>
#include <optional>

class QPainter;

namespace cel {
// Text and dimensions are stored in document space. Fonts are referenced
// by family so a temporary fallback never replaces the original name.
struct Title {
    QString text, family;
    double size=72;
    QColor fill=Qt::white, stroke=Qt::black;
    double width=0;
    QRectF box;
    Qt::Alignment alignment=Qt::AlignHCenter;
    double letterSpacing=0, lineSpacing=1;
    bool bold=false, italic=false;
    Track trimStart{},trimEnd{100,{}};
    bool operator==(const Title &) const = default;
};

inline constexpr int MaxTitleLength=4096;
bool validTitle(const Title &);
bool titleClipped(const Title &);
// Caret positions in the same layout and coordinates as drawTitle.
QVector<QLineF> titleCarets(const Title &);
void titleFontsChanged();
void drawTitle(QPainter &,const Title &,double progress=1.,int frame=0);
QJsonObject encodeTitle(const Title &);
std::optional<Title> decodeTitle(const QJsonObject &);
} // namespace cel
