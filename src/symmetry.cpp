#include "symmetry.h"
#include <QPainter>
#include <QtMath>
#include <algorithm>
#include <cmath>

namespace cel {
double Symmetry::axisDegrees() const {
    if (mode==SymmetryMode::Horizontal) return 90;
    if (mode==SymmetryMode::Vertical || mode==SymmetryMode::Rotation) return 0;
    return angle;
}

int Symmetry::rotationCount() const {
    switch (mode) {
    case SymmetryMode::Dual: return 2;
    case SymmetryMode::Octagon: return 4;
    case SymmetryMode::Rotation:
    case SymmetryMode::Kaleidoscope: return std::clamp(sectors,2,12);
    default: return 1;
    }
}

QVector<QTransform> symmetryTransforms(const Symmetry &s,QSize page) {
    QVector<QTransform> copies{QTransform{}};
    if (!s.enabled || page.isEmpty()) return copies;
    const QPointF center(s.center.x()*page.width(),s.center.y()*page.height());
    const int n=s.rotationCount();
    const bool mirrored=s.mode!=SymmetryMode::Rotation;
    copies.reserve(mirrored ? n*2 : n);
    for (int k=1;k<n;++k) {
        QTransform t;
        t.translate(center.x(),center.y()).rotate(360.*k/n).translate(-center.x(),-center.y());
        copies.append(t);
    }
    // The other half of the symmetry group consists of reflections. Their
    // axes repeat every half turn, so consecutive axes differ by 180/n.
    if (mirrored) for (int k=0;k<n;++k) {
        const double axis=s.axisDegrees()+180.*k/n;
        QTransform t;
        t.translate(center.x(),center.y()).rotate(axis).scale(-1,1).rotate(-axis)
            .translate(-center.x(),-center.y());
        copies.append(t);
    }
    return copies;
}

void drawSymmetry(QPainter &p,const Symmetry &s,QSize page) {
    if (!s.enabled || !s.visible || page.isEmpty()) return;
    p.save();
    p.setClipRect(QRectF(QPointF(),page),Qt::IntersectClip);
    p.setRenderHint(QPainter::Antialiasing);
    const QPointF center(s.center.x()*page.width(),s.center.y()*page.height());
    const auto length=std::hypot(page.width(),page.height());
    const int n=s.rotationCount();
    const bool radial=s.mode==SymmetryMode::Rotation;
    const double step=(radial ? 360. : 180.)/n;
    QVector<QLineF> axes;
    for (int i=0;i<n;++i) {
        const double a=qDegreesToRadians(s.axisDegrees()+step*i);
        const auto d=QPointF(std::sin(a),-std::cos(a))*length;
        axes.append(QLineF(radial ? center : center-d,center+d));
    }
    // Cosmetic strokes keep the guide legible over both light and dark ink.
    QPen pen(QColor(20,18,40,90),2);
    pen.setCosmetic(true);
    p.setPen(pen);
    p.drawLines(axes);
    pen.setWidthF(1);
    pen.setColor(QColor(199,176,255,208));
    if (radial) pen.setDashPattern({5.,4.});
    p.setPen(pen);
    p.drawLines(axes);
    pen.setStyle(Qt::SolidLine);
    p.setPen(pen);
    p.setBrush(QColor("#201b32"));
    const auto matrix=p.combinedTransform();
    const double radius=3.5/std::max(1.e-8,std::hypot(matrix.m11(),matrix.m12()));
    p.drawEllipse(center,radius,radius);
    p.restore();
}
} // namespace cel
