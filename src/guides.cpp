#include "guides.h"
#include <QPainterPath>
#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <numbers>

namespace cel {
namespace {
constexpr double Pi=std::numbers::pi_v<double>;
QPointF position(QPointF normalized,QSize page) {
    return {normalized.x()*page.width(),normalized.y()*page.height()};
}
QPointF direction(double angle) { return {std::cos(angle),std::sin(angle)}; }
QPointF normal(QPointF v) { return {-v.y(),v.x()}; }
QPointF unit(QPointF v) {
    const double len=std::hypot(v.x(),v.y());
    return len>1e-8 ? v/len : QPointF{};
}
struct Axes {
    std::array<QPointF,3> vectors;
    int count=3;
    int fans=0;
};
Axes axes(const DrawingGuide &g,QSize page,QPointF start) {
    const auto first=position(g.first,page),second=position(g.second,page);
    const double a=g.angle*Pi/180;
    switch (g.mode) {
    case GuideMode::Grid: return {{direction(a),direction(a+Pi/2),{}},2};
    case GuideMode::Isometric: return {{direction(a+Pi/6),direction(a+Pi/2),direction(a+5*Pi/6)}};
    case GuideMode::OnePoint: return {{unit(first-start),QPointF(1,0),QPointF(0,1)},3,1};
    case GuideMode::TwoPoint: {
        const auto vertical=first==second ? QPointF(0,1) : unit(normal(second-first));
        return {{unit(first-start),unit(second-start),vertical},3,2};
    }
    case GuideMode::ThreePoint:
        return {{unit(first-start),unit(second-start),unit(position(g.third,page)-start)},3,3};
    case GuideMode::Fisheye: break; // Curved guides use the lens projection below.
    }
    return {{},0};
}

double lensRadius(const DrawingGuide &g,QSize page) {
    return g.radius*std::min(page.width(),page.height());
}

// Stereographic projection of the front hemisphere. In unit lens coordinates
// each horizontal is an arc through (-1,0), (1,0) and the start of the stroke.
// Verticals use the same construction with x and y exchanged.
QPointF horizontalArc(QPointF start,QPointF raw) {
    const double m=2*start.y(),n=std::max(0.,1.-QPointF::dotProduct(start,start));
    if (std::abs(m)<1.e-10) return {std::clamp(raw.x(),-1.,1.),0};
    // Circle center (0,-n/m), radius hypot(m,n)/abs(m). Project using the
    // signed distance to avoid large coordinates for nearly straight arcs.
    const QPointF radial(m*raw.x(),m*raw.y()+n);
    const double length=std::hypot(radial.x(),radial.y());
    if (length<1.e-12) return start;
    const double distance=(m*(QPointF::dotProduct(raw,raw)-1)+2*n*raw.y())/
                          (length+std::hypot(m,n));
    const auto point=raw-radial*(distance/length);
    // On the opposite arc the nearest in-lens point is one of the two ends.
    if (point.y()*m<0) return {raw.x()<0 ? -1. : 1.,0};
    return point;
}

QPointF lensPoint(const DrawingGuide &g,QSize page,QPointF start,QPointF raw,int &axis) {
    const auto center=position(g.origin,page);
    const double radius=lensRadius(g,page);
    if (!(radius>0) || QLineF(center,start).length()>radius+1.e-8) {
        axis=-1;
        return raw;
    }
    const auto x=direction(g.angle*Pi/180),y=normal(x);
    auto local=[&](QPointF p){
        p=(p-center)/radius;
        return QPointF(QPointF::dotProduct(p,x),QPointF::dotProduct(p,y));
    };
    const auto a=local(start),b=local(raw);
    // At the center all depth rays coincide. Keep the initial pen direction
    // in the stroke's axis token, so a reversal follows the same diameter.
    constexpr double precision=1.e7;
    auto project=[&](int family) {
        if (family==0) return horizontalArc(a,b);
        if (family==1) return horizontalArc(a.transposed(),b.transposed()).transposed();
        const auto ray=family==2 ? unit(a) : direction((family-3)/precision-Pi);
        return ray*std::clamp(QPointF::dotProduct(b,ray),-1.,1.);
    };
    if (axis<0) {
        if (QLineF(raw,start).length()<std::min(2.5,.025*radius)) return start;
        if (QPointF::dotProduct(a,a)<1.e-16) axis=3+qRound((std::atan2(b.y(),b.x())+Pi)*precision);
        else {
            double best=std::numeric_limits<double>::infinity();
            for (int i=0;i<3;++i) {
                const auto d=project(i)-b;
                const double error=QPointF::dotProduct(d,d);
                if (error<best) {axis=i;best=error;}
            }
        }
    }
    const auto point=project(axis);
    return center+radius*(x*point.x()+y*point.y());
}

void drawLens(QPainter &p,const DrawingGuide &g,QSize page,double step) {
    const auto center=position(g.origin,page);
    const double radius=lensRadius(g,page);
    if (!(radius>0) || !QRectF(center-QPointF(radius,radius),QSizeF(2*radius,2*radius))
                         .intersects(QRectF(QPointF(),page))) return;
    p.translate(center);
    p.rotate(g.angle);
    p.setBrush(Qt::NoBrush);
    auto ink=[&](QColor color) {
        QPen pen(color,1);
        pen.setCosmetic(true);
        p.setPen(pen);
    };
    const int count=std::clamp(qRound(Pi*radius/(4*step)),2,128);
    ink(g.thirdColor);
    p.drawEllipse(QPointF(),radius,radius);
    QPainterPath rays;
    for (int k=1;k<4*count;++k) {
        if (k==2*count) continue; // The two principal diameters are drawn below.
        auto end=direction(k*Pi/(4*count))*radius;
        rays.moveTo(-end);
        rays.lineTo(end);
    }
    p.drawPath(rays);
    // Each arc crosses the center meridian at radius*tan(bend). Four
    // circular Bézier segments keep the preview smooth even near the rim.
    QPainterPath arcs;
    arcs.moveTo(-radius,0);
    arcs.lineTo(radius,0);
    for (int i=1-count;i<count;++i) {
        if (i==0) continue;
        const auto bend=i*Pi/(4*count);
        const auto sag=std::tan(bend);
        const auto r=radius*(1+sag*sag)/(2*sag);
        const auto reach=(4./3)*r*std::tan(bend/4);
        const QPointF base(0,radius*sag-r);
        arcs.moveTo(-radius,0);
        for (int j=-1;j<=2;++j) {
            const auto tangent=direction(-j*bend);
            const auto end=base+normal(tangent)*r;
            arcs.cubicTo(arcs.currentPosition()+direction((1-j)*bend)*reach,
                         end-tangent*reach,end);
        }
    }
    ink(g.color);
    p.drawPath(arcs);
    p.rotate(90);
    ink(g.secondColor);
    p.drawPath(arcs);
}

// Clip an infinite line before painting it. With distant vanishing points,
// this avoids sending very large coordinates to the rasterizer.
void addLine(QVector<QLineF> &lines,QSize page,QPointF p,QPointF d) {
    double low=-std::numeric_limits<double>::infinity(),high=-low;
    auto clip=[&](double center,double delta,double edge) {
        if (std::abs(delta)<1e-10) return center>=0 && center<=edge;
        auto a=-center/delta,b=(edge-center)/delta;
        if (a>b) std::swap(a,b);
        low=std::max(low,a);
        high=std::min(high,b);
        return low<high;
    };
    if (clip(p.x(),d.x(),page.width()) && clip(p.y(),d.y(),page.height()) &&
        std::isfinite(low) && std::isfinite(high)) lines.append(QLineF(p+d*low,p+d*high));
}
} // namespace

QPointF guidePoint(const DrawingGuide &g,QSize page,QPointF start,QPointF raw,int &axis) {
    if (!g.assist || page.isEmpty()) { axis=-1;return raw; }
    if (g.mode==GuideMode::Fisheye) return lensPoint(g,page,start,raw,axis);
    const auto delta=raw-start;
    const auto map=axes(g,page,start);
    if (axis<0 || axis>=map.count) {
        // Wait past tablet jitter before committing the direction. Projection
        // stays anchored to the first sample, even as the stroke reverses.
        if (QPointF::dotProduct(delta,delta)<6.25) return start;
        double best=0;
        axis=-1;
        for (int i=0;i<map.count;++i) {
            const double distance=std::abs(QPointF::dotProduct(delta,map.vectors[i]));
            if (distance>best) { best=distance;axis=i; }
        }
    }
    if (axis<0) return raw;
    const auto d=map.vectors[axis];
    return start+d*QPointF::dotProduct(delta,d);
}

void drawGuide(QPainter &p,const DrawingGuide &g,QSize page) {
    if (!g.visible || page.isEmpty() || g.opacity<=0) return;
    p.save();
    p.setClipRect(QRectF(QPointF(),page),Qt::IntersectClip);
    p.setRenderHint(QPainter::Antialiasing);
    p.setOpacity(p.opacity()*std::clamp(g.opacity,0.,1.));
    const auto matrix=p.combinedTransform();
    const double zoom=std::max(1.e-8,std::hypot(matrix.m11(),matrix.m12()));
    // At low zoom, thin the guide without changing the assisted axes.
    const double space=std::max(1.,g.spacing*std::min(page.width(),page.height()));
    const double step=space*std::max(1.,std::ceil(5./(space*zoom)));
    if (g.mode==GuideMode::Fisheye) {
        drawLens(p,g,page,step);
        p.restore();
        return;
    }
    const QPointF center(page.width()*.5,page.height()*.5);
    const auto map=axes(g,page,center);
    const std::array<QPointF,3> points{position(g.first,page),position(g.second,page),position(g.third,page)};
    const std::array<QColor,3> colors{g.color,g.secondColor,g.thirdColor};
    QVector<QLineF> lines;
    QPen pen(g.color,1);
    pen.setCosmetic(true);
    auto paint=[&](QColor color) {
        pen.setColor(color);
        p.setPen(pen);
        p.drawLines(lines);
        lines.clear();
    };

    if (!map.fans) {
        const auto base=position(g.origin,page);
        for (int i=0;i<map.count;++i) {
            const auto d=map.vectors[i], n=normal(d);
            const auto distance=QPointF::dotProduct(center-base,n);
            const auto extent=std::abs(n.x()*center.x())+std::abs(n.y()*center.y());
            const int first=int(std::ceil((distance-extent)/step)),last=int(std::floor((distance+extent)/step));
            for (int k=first;k<=last;++k) addLine(lines,page,base+n*(k*step),d);
        }
        paint(g.color);
    } else {
        for (int i=0;i<map.fans;++i) {
            const auto point=points[i];
            const double radius=QLineF(point,center).length()+.5*std::max(page.width(),page.height());
            const int count=std::clamp(qRound(Pi*radius/step),6,2400);
            const double phase=map.fans==1 ? 0. : std::atan2(points[1].y()-points[0].y(),points[1].x()-points[0].x());
            for (int k=0;k<count;++k) {
                // Draw the shared horizon only once.
                if (i==1 && k==0 && points[0]!=points[1]) continue;
                addLine(lines,page,point,direction(phase+k*Pi/count));
            }
            paint(colors[i]);
        }
    }
    p.restore();
}
} // namespace cel
