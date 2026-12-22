#include "figure.h"
#include "canvas_limits.h"
#include <QTransform>
#include <algorithm>
#include <cmath>
#include <numbers>

namespace cel {
namespace {
constexpr double pi=std::numbers::pi;
bool bounded(QPointF p) {
    return std::abs(p.x())<=3.*MaxCanvasDimension && std::abs(p.y())<=3.*MaxCanvasDimension;
}
double length(QPointF p) {return std::hypot(p.x(),p.y());}
QPointF normal(QPointF p) {return {-p.y(),p.x()};}

// Split at the bend itself so the editable Bézier path passes through all
// three requested points exactly, even for a sweep greater than 180 degrees.
bool appendArc(QPainterPath &path,QPointF end,QPointF center,bool positive) {
    const auto origin=path.currentPosition()-center,target=end-center;
    double sweep=std::atan2(QPointF::dotProduct(normal(origin),target),QPointF::dotProduct(origin,target));
    if (positive && sweep<0) sweep+=2*pi;
    if (!positive && sweep>0) sweep-=2*pi;
    const int count=std::max(1,int(std::ceil(std::abs(sweep)/(pi/4))));
    const double angle=sweep/count,k=4./3*std::tan(angle/4);
    for (int i=1;i<=count;++i) {
        const auto a=path.currentPosition();
        const auto b=i==count ? end : center+QTransform().rotateRadians(angle*i).map(origin);
        const auto c1=a+normal(a-center)*k,c2=b-normal(b-center)*k;
        if (!bounded(c1) || !bounded(c2) || !bounded(b)) return false;
        path.cubicTo(c1,c2,b);
    }
    return true;
}

QPainterPath arc(QPointF start,QPointF end,QPointF bend) {
    const auto n=normal(end-start);
    const double cross=QPointF::dotProduct(n,bend-start);
    // On the chord or either endpoint the circumcircle is undefined.
    // Ignore subpixel noise before dividing by the perpendicular distance.
    if (std::abs(cross)<.01*length(n)) return {};
    const auto center=(start+end)*.5+n*(QPointF::dotProduct(bend-start,bend-end)/(2*cross));
    QPainterPath path(start);
    if (!appendArc(path,bend,center,cross<0) || !appendArc(path,end,center,cross<0)) return {};
    return path;
}
}

QString figureName(FigureKind kind) {
    switch (kind) {
    case FigureKind::Line:return "Line";
    case FigureKind::Arc:return "Arc";
    case FigureKind::Rectangle:return "Rectangle";
    case FigureKind::Square:return "Square";
    case FigureKind::Ellipse:return "Ellipse";
    case FigureKind::Circle:return "Circle";
    case FigureKind::Triangle:return "Triangle";
    case FigureKind::Polygon:return "Polygon";
    }
    return {};
}

bool closedFigure(FigureKind kind) {
    return kind>=FigureKind::Rectangle && kind<=FigureKind::Polygon;
}

QPainterPath figurePath(FigureKind kind,QPointF start,QPointF end,std::optional<QPointF> bend,
                        bool shift,int sides) {
    if (!bounded(start) || !bounded(end) || start==end) return {};
    const auto delta=end-start;
    if (kind==FigureKind::Line || kind==FigureKind::Arc) {
        if (shift) {
            const double direction=std::round(std::atan2(delta.y(),delta.x())/(pi/4))*(pi/4);
            end=start+QTransform().rotateRadians(direction).map(QPointF(length(delta),0));
            if (!bounded(end)) return {};
        }
        if (kind==FigureKind::Arc && bend) {
            if (!bounded(*bend)) return {};
            const auto curve=arc(start,end,*bend);
            if (!curve.isEmpty()) return curve;
        }
        QPainterPath line(start);
        line.lineTo(end);
        return line;
    }
    if (!closedFigure(kind)) return {};
    QPolygonF vertices;
    if (kind==FigureKind::Triangle || kind==FigureKind::Polygon) {
        const int count=kind==FigureKind::Triangle ? 3 : std::clamp(sides,3,32);
        for (int i=0;i<count;++i) {
            const double a=2*pi*i/count;
            vertices.append({std::sin(a),-std::cos(a)});
        }
    }
    const auto unit=vertices.isEmpty() ? QRectF(0,0,1,1) : vertices.boundingRect();
    if (shift || kind==FigureKind::Square || kind==FigureKind::Circle) {
        const double scale=std::max(std::abs(delta.x())/unit.width(),std::abs(delta.y())/unit.height());
        end=start+QPointF(std::copysign(scale*unit.width(),delta.x()),
                          std::copysign(scale*unit.height(),delta.y()));
        if (!bounded(end)) return {};
    }
    const auto box=QRectF(start,end).normalized();
    if (box.isEmpty()) return {};
    QPainterPath path;
    if (!vertices.isEmpty()) {
        QTransform fit;
        fit.translate(box.left(),box.top()).scale(box.width()/unit.width(),box.height()/unit.height())
           .translate(-unit.left(),-unit.top());
        path.addPolygon(fit.map(vertices));
        path.closeSubpath();
    } else if (kind==FigureKind::Circle || kind==FigureKind::Ellipse) path.addEllipse(box);
    else path.addRect(box);
    return path;
}

QPolygonF figureSamples(const QPainterPath &path,double step) {
    if (path.isEmpty() || !(step>0) || !std::isfinite(step)) return {};
    // Flatten cubic segments at high precision, then subdivide each edge
    // independently so even a large brush step cannot round off a corner.
    constexpr double detail=4.;
    const auto lines=path.toSubpathPolygons(QTransform::fromScale(detail,detail));
    if (lines.size()!=1) return {};
    const auto &line=lines.first();
    constexpr int maxSamples=100000; // Same limit as a recorded brush stroke.
    if (line.size()<2 || line.size()>=maxSamples) return {};
    double distance=0;
    for (int i=0;i<line.size();++i) {
        if (!bounded(line.at(i)/detail)) return {};
        if (i) distance+=length(line.at(i)-line.at(i-1))/detail;
    }
    step=std::max(step,distance/(maxSamples-line.size()));
    QPolygonF points;
    points.append(line.first()/detail);
    for (int i=1;i<line.size();++i) {
        const auto a=line.at(i-1)/detail,b=line.at(i)/detail;
        if (a==b) continue;
        const int pieces=int(std::ceil(length(b-a)/step));
        for (int j=1;j<pieces;++j) points.append(a+(b-a)*(double(j)/pieces));
        points.append(b);
    }
    return points;
}
}
