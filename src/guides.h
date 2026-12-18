#pragma once
#include <QColor>
#include <QPainter>
#include <QPointF>
#include <QSize>

namespace cel {
enum class GuideMode { Grid, Isometric, OnePoint, TwoPoint, ThreePoint, Fisheye };
struct DrawingGuide {
    bool visible=false, assist=false;
    GuideMode mode=GuideMode::Grid;
    // Fractions of the page let guides survive a change of canvas size.
    double spacing=.08, angle=0, opacity=.50;
    QPointF origin{.5,.5};
    QPointF first{.16,.44}, second{.84,.44}, third{.5,-.28};
    QColor color{"#67dbff"}, secondColor{"#ffae68"}, thirdColor{"#c3a0ff"};
    double radius=.48; // Fisheye lens radius as a fraction of the shorter side.
    bool operator==(const DrawingGuide &) const = default;
};

// Both functions operate in stage pixels. The painter supplies the current view.
void drawGuide(QPainter &,const DrawingGuide &,QSize page);
QPointF guidePoint(const DrawingGuide &,QSize page,QPointF start,QPointF raw,int &axis);
} // namespace cel
