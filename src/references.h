#pragma once

#include <QImage>
#include <QPointF>
#include <QString>
#include <QVector>

namespace cel {

inline constexpr int MaxReferenceBoards=12, MaxBoardImages=32, MaxReferenceImages=96,
                     MaxReferenceSide=4096, MaxReferencePixels=32*1024*1024;

struct ReferenceImage {
    QString name;
    QImage pixels;
    QPointF center{.5,.5};
    double size=.32, angle=0;
    int opacity=100;
    bool mirror=false, gray=false, visible=true, locked=false;
    double zoom=1;
    QPointF focus{.5,.5};
    bool operator==(const ReferenceImage &) const = default;
};

struct ReferenceBoard {
    QString name;
    QVector<ReferenceImage> images;
    bool operator==(const ReferenceBoard &) const = default;
};

struct ReferenceBoards {
    QVector<ReferenceBoard> boards;
    int active=0;
    bool visible=true;
    bool operator==(const ReferenceBoards &) const = default;
};

bool validReferences(const ReferenceBoards &);

} // namespace cel
