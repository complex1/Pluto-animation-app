#include "rulers.h"
#include <QPainter>
#include <QPainterPath>
#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <numbers>

namespace cel {
namespace {
using Kind=RulerKind;
constexpr double pi=std::numbers::pi_v<double>;
constexpr double epsilon=1.e-6;
double dot(QPointF a,QPointF b) {return QPointF::dotProduct(a,b);}
double length(QPointF d) {return std::hypot(d.x(),d.y());}
QPointF normal(QPointF d) {return {-d.y(),d.x()};}
QPointF unit(QPointF d) {return d/length(d);}
double minor(const Ruler &r) {return dot(r.c-r.a,normal(unit(r.b-r.a)));}
bool finite(QPointF p) {return std::abs(p.x())<=1.e6 && std::abs(p.y())<=1.e6;}
bool threeHandles(const Ruler &r) {return r.kind==Kind::Curve || (r.kind==Kind::Ellipse || r.kind==Kind::Rectangle);}

// Closest point of a quadratic Bézier. Its squared distance has a cubic
// derivative. Split at that cubic's turning points to bracket every minimum,
// including the two competing minima on opposite arms of a tight bend.
QPointF curvePoint(const Ruler &r,QPointF raw) {
    const auto offset=r.a-raw,v=2*(r.c-r.a),w=r.a-2*r.c+r.b;
    const double a=2*dot(w,w),b=3*dot(v,w),c=dot(v,v)+2*dot(offset,w),d=dot(offset,v);
    auto slope=[&](double t){return ((a*t+b)*t+c)*t+d;};
    std::array<double,4> cuts{0};
    int n=1;
    const double disc=b*b-3*a*c;
    if (a>0 && disc>0) {
        const double k=-b-std::copysign(std::sqrt(disc),b);
        for (double t:{k/(3*a),c/k}) if (t>0 && t<1) cuts[n++]=t;
        if (n==3 && cuts[1]>cuts[2]) std::swap(cuts[1],cuts[2]);
    }
    cuts[n++]=1;
    auto best=r.a;
    double minSquared=dot(offset,offset);
    auto consider=[&](double t){
        const auto point=r.a+t*(v+t*w);
        const auto distance=dot(point-raw,point-raw);
        if (distance<minSquared) {best=point;minSquared=distance;}
    };
    for (int i=1;i<n;++i) {
        double l=cuts[i-1],h=cuts[i];
        consider(h);
        if (slope(l)>=0 || slope(h)<=0) continue;
        for (int k=0;k<44;++k) {
            const double t=(l+h)*.5;
            if (slope(t)<0) l=t; else h=t;
        }
        consider((l+h)*.5);
    }
    return best;
}

// Solve the normal to the ellipse in its first quadrant. Radial projection
// would miss the nearest edge by many pixels on a long, narrow ellipse.
QPointF ellipsePoint(const Ruler &r,QPointF start,QPointF raw) {
    auto u=unit(r.b-r.a),v=normal(u);
    double a=length(r.b-r.a),b=std::abs(minor(r));
    if (a<b) {std::swap(a,b);std::swap(u,v);}
    const double x=dot(raw-r.a,u),y=dot(raw-r.a,v);
    const double delta=(a-b)*(a+b),ax=a*std::abs(x),by=b*std::abs(y);
    if (delta==0 && ax==0 && by==0) {
        return length(start-r.a)>epsilon ? r.a+a*unit(start-r.a) : r.b;
    }
    double px,py;
    if (std::abs(y)<1.e-10) {
        // Two equally close points on the major axis. Stay on the side of
        // the original stroke until the pointer actually crosses the axis.
        px=ax<delta ? a*ax/delta : a;
        py=b*std::sqrt(std::max(0.,1.-(px/a)*(px/a)));
    } else {
        // w = Lagrange multiplier + b². The sum of squared normalized
        // coordinates decreases monotonically between these two bounds.
        double lo=std::max(ax-delta,by),hi=std::hypot(ax,by);
        for (int i=0;i<56;++i) {
            const double w=(lo+hi)*.5;
            const double h=ax/(w+delta),k=by/w;
            if (h*h+k*k>1) lo=w;
            else hi=w;
        }
        px=a*ax/(hi+delta);
        py=b*by/hi;
    }
    const double side=std::abs(y)<1.e-10 ? dot(start-r.a,v) : y;
    return r.a+std::copysign(px,x)*u+std::copysign(py,side)*v;
}

QPointF project(const Ruler &r,QPointF start,QPointF raw) {
    if (r.kind==Kind::Curve) return curvePoint(r,raw);
    if (r.kind==Kind::Rectangle) {
        const auto u=unit(r.b-r.a),v=normal(u);
        const double a=length(r.b-r.a),b=std::abs(minor(r));
        const double x=dot(raw-r.a,u),y=dot(raw-r.a,v);
        if (a-std::abs(x)<b-std::abs(y))
            return r.a+u*std::copysign(a,x)+v*std::clamp(y,-b,b);
        return r.a+u*std::clamp(x,-a,a)+v*std::copysign(b,y);
    }
    if (r.kind==Kind::Ellipse) return ellipsePoint(r,start,raw);
    const auto anchor=r.kind==Kind::Parallel ? start : r.a;
    const auto d=unit(r.b-r.a);
    return anchor+dot(raw-anchor,d)*d;
}

QPointF thirdHandle(const Ruler &r) {
    return (r.kind==Kind::Ellipse || r.kind==Kind::Rectangle) ? r.a+minor(r)*normal(unit(r.b-r.a)) : r.c;
}
QPointF snapAngle(QPointF anchor,QPointF pos) {
    const auto d=pos-anchor;
    const auto step=pi/12.;
    const auto angle=std::round(std::atan2(d.y(),d.x())/step)*step;
    return anchor+length(d)*QPointF(std::cos(angle),std::sin(angle));
}
}

Ruler makeRuler(RulerKind kind,QSize page,int index) {
    const double w=std::max(1,page.width()),h=std::max(1,page.height());
    // Offset additional instruments to keep their handles accessible.
    const auto span=std::min(w,h);
    const auto center=QPointF(w*.5,h*.5)+QPointF(.034,.040)*span*((index*4LL+4)%9-4);
    const auto along=w>=h ? QPointF(1,0) : QPointF(0,1);
    const auto half=std::max(w,h)*.30;
    const auto bend=normal(along)*span;
    Ruler r{kind,center-along*half,center+along*half,center};
    if (kind==Kind::Curve) {
        r.a+=.13*bend;
        r.b+=.13*bend;
        r.c=center-.30*bend;
    } else if (kind==Kind::Ellipse || kind==Kind::Rectangle) {
        r.a=center;
        r.b=center+along*(half*.83);
        r.c=center-.19*bend;
    } else if (kind==Kind::Measure) {
        r.a+=.10*bend;
        r.b-=.10*bend;
        r.assist=false;
    } else if (kind==Kind::Parallel) {
        r.a+=.13*bend;
        r.b-=.13*bend;
    }
    return r;
}

bool validRuler(const Ruler &r) {
    return r.kind>=Kind::Straight && r.kind<=Kind::Rectangle &&
           finite(r.a) && finite(r.b) && finite(r.c) && length(r.b-r.a)>epsilon &&
           ((r.kind!=Kind::Ellipse && r.kind!=Kind::Rectangle) || std::abs(minor(r))>epsilon);
}

QPointF rulerPoint(const Ruler &r,QPointF start,QPointF raw) {
    if (!r.visible || !r.assist || r.kind==Kind::Measure || !validRuler(r)) return raw;
    return project(r,start,raw);
}

int snapRuler(const Rulers &rulers,QPointF start,double tolerance) {
    int match=-1,parallel=-1;
    double nearestParallel=std::numeric_limits<double>::infinity();
    for (int i=0;i<rulers.size();++i) {
        const auto &r=rulers[i];
        if (!r.assist || !r.visible || r.kind==Kind::Measure || !validRuler(r)) continue;
        if (r.kind==Kind::Parallel) {
            const auto distance=std::abs(dot(start-r.a,normal(unit(r.b-r.a))));
            if (distance<=nearestParallel) {parallel=i;nearestParallel=distance;}
            continue;
        }
        const auto distance=length(project(r,start,start)-start);
        if (distance<=tolerance) {match=i;tolerance=distance;}
    }
    return match<0 ? parallel : match;
}

int hitRuler(const Rulers &rulers,QPointF pos,double tolerance,int selected,int &handle) {
    handle=-1;
    int match=-1;
    auto hit=[&](int i,int h,QPointF point) {
        const double d=length(point-pos);
        if (d<=tolerance) {match=i;handle=h;tolerance=d;}
    };
    // Visit the selected ruler last so it wins ties for overlapping controls.
    auto indexAt=[&](int i) {
        if (selected<0 || selected>=rulers.size() || i<selected) return i;
        return i==rulers.size()-1 ? selected : i+1;
    };
    for (int k=0;k<rulers.size();++k) {
        const int i=indexAt(k);
        const auto &r=rulers[i];
        if (!r.visible || !validRuler(r)) continue;
        hit(i,0,r.a);
        hit(i,1,r.b);
        if (threeHandles(r)) hit(i,2,thirdHandle(r));
    }
    if (match>=0) return match;
    for (int k=0;k<rulers.size();++k) {
        const int i=indexAt(k);
        const auto &r=rulers[i];
        if (!r.visible || !validRuler(r)) continue;
        if (threeHandles(r)) hit(i,-1,project(r,pos,pos));
        else {
            const auto d=r.b-r.a;
            hit(i,-1,r.a+d*std::clamp(dot(pos-r.a,d)/dot(d,d),0.,1.));
        }
    }
    return match;
}

void moveRuler(Ruler &r,int handle,QPointF pos,bool constrain) {
    if (!validRuler(r) || !finite(pos) || handle<0 || handle>2) return;
    auto next=r;
    if ((r.kind==Kind::Ellipse || r.kind==Kind::Rectangle)) {
        if (handle==0) {
            next.a=pos;
            next.b+=pos-r.a;
            next.c+=pos-r.a;
        } else if (handle==1) {
            next.b=constrain ? snapAngle(r.a,pos) : pos;
            if (length(next.b-r.a)<=epsilon) return;
            next.c=r.a+minor(r)*normal(unit(next.b-r.a));
        } else {
            const auto v=normal(unit(r.b-r.a));
            const double radius=dot(pos-r.a,v);
            next.c=r.a+v*(constrain ? std::copysign(length(r.b-r.a),radius) : radius);
        }
    } else if (handle==0) next.a=constrain ? snapAngle(r.b,pos) : pos;
    else if (handle==1) next.b=constrain ? snapAngle(r.a,pos) : pos;
    else if (r.kind==Kind::Curve) next.c=constrain ? snapAngle((r.a+r.b)*.5,pos) : pos;
    if (validRuler(next)) r=next;
}

namespace {
const QColor ink("#19182b"),mint("#7af2d5"),violet("#c9b3ff"),amber("#ffcf75");
QColor alpha(QColor color,int a) {color.setAlpha(a);return color;}
QPainterPath edge(const Ruler &r) {
    QPainterPath path;
    if ((r.kind==Kind::Ellipse || r.kind==Kind::Rectangle)) {
        const auto u=r.b-r.a,v=thirdHandle(r)-r.a;
        if (r.kind==Kind::Rectangle) path.addRect(QRectF(-1,-1,2,2));
        else path.addEllipse(QRectF(-1,-1,2,2));
        return QTransform(u.x(),u.y(),v.x(),v.y(),r.a.x(),r.a.y()).map(path);
    }
    path.moveTo(r.a);
    if (r.kind==Kind::Curve) path.quadTo(r.c,r.b);
    else path.lineTo(r.b);
    return path;
}

// Select a 1, 2 or 5 multiple of a power of ten so major graduations
// stay readable regardless of canvas magnification.
double stepSize(double minimum) {
    const auto base=std::pow(10.,std::floor(std::log10(minimum)));
    for (double k:{1.,2.,5.}) if (k*base>=minimum) return k*base;
    return 10*base;
}

void graduations(QPainter &p,QPointF a,QPointF b,double pixels,QColor color,QRectF view) {
    const auto span=length(b-a);
    if (span<20) return;
    const auto u=unit(b-a),v=normal(u);
    const auto step=stepSize(6*pixels/span)*span/pixels;
    const auto center=dot(view.center()-a,u);
    const auto extent=(std::abs(u.x())*view.width()+std::abs(u.y())*view.height())*.5+16;
    const int first=int(std::ceil(std::max(0.,center-extent)/step));
    const int last=int(std::floor(std::min(span,center+extent)/step));
    p.setPen(QPen(alpha(ink,110),1));
    p.setBrush(alpha(ink,86));
    p.drawPolygon(QPolygonF{a,b,b+v*14,a+v*14});
    QVector<QLineF> marks;
    for (int i=first;i<=last;++i) {
        const auto at=a+u*(i*step);
        const auto size=i%10==0 ? 12. : i%5==0 ? 8.5 : 5.;
        marks.append(QLineF(at,at+v*size));
    }
    p.setPen(QPen(alpha(color,206),1));
    p.drawLines(marks);
}

void pointHandle(QPainter &p,QPointF pos,QColor color,bool selected,bool control) {
    p.save();
    p.translate(pos);
    p.setPen(QPen(ink,1.7));
    p.setBrush(color);
    const auto size=selected ? 5.7 : 3.7;
    if (control) {
        p.rotate(45);
        const double d=size*.86;
        p.drawRoundedRect(QRectF(-d,-d,2*d,2*d),1.6,1.6);
    } else p.drawEllipse(QPointF(),size,size);
    if (selected) {
        p.setPen(Qt::NoPen);
        p.setBrush(ink);
        p.drawEllipse(QPointF(),2.,2.);
    }
    p.restore();
}

QString decimal(double value) {
    const auto rounded=std::round(value*10)/10;
    return QString::number(rounded,'f',rounded==std::trunc(rounded)?0:1);
}
QString reading(const Ruler &r,const QPainterPath &path) {
    const auto axis=r.b-r.a;
    const auto angle=std::atan2(axis.y(),axis.x())*180/pi;
    // Positive Y points down on the stage, so positive angles run clockwise.
    const auto degrees=std::fmod(std::round(angle*10)/10+360.,360.);
    if (r.kind==Kind::Curve) return decimal(path.length())+" px arc";
    QString size=decimal(length(axis));
    if ((r.kind==Kind::Ellipse || r.kind==Kind::Rectangle)) size=decimal(2*length(axis))+" × "+decimal(2*std::abs(minor(r)));
    return size+" px   ·   "+decimal(degrees)+"°";
}

void label(QPainter &p,QPointF at,QPointF outward,const QString &text,QColor color,QRectF view) {
    auto font=p.font();
    font.setPixelSize(12);
    font.setWeight(QFont::DemiBold);
    p.setFont(font);
    const double width=p.fontMetrics().horizontalAdvance(text)+20;
    // Keep the badge horizontal and clear of angled lines and controls.
    const auto gap=std::abs(outward.x())*width*.5+std::abs(outward.y())*11+10;
    const auto center=at+outward*gap;
    if (view.width()<width+6 || view.height()<28 || !view.adjusted(-35,-35,35,35).contains(center)) return;
    const double x=std::clamp(center.x()-width*.5,view.left()+3,view.right()-width-3);
    const double y=std::clamp(center.y()-11,view.top()+3,view.bottom()-25);
    const QRectF area(x,y,width,22);
    p.setPen(QPen(alpha(color,162),1));
    p.setBrush(alpha(ink,240));
    p.drawRoundedRect(area,6,6);
    p.setPen(color);
    p.drawText(area,Qt::AlignCenter,text);
}

void drawOne(QPainter &p,const Ruler &r,const QTransform &view,QRectF bounds,bool active,bool edit) {
    if (!r.visible || !validRuler(r)) return;
    const auto a=view.map(r.a),b=view.map(r.b),c=view.map(thirdHandle(r));
    const auto u=unit(b-a),n=normal(u);
    const bool measure=r.kind==Kind::Measure;
    const auto color=measure ? amber : active ? mint : violet;
    const auto path=edge(r);
    const auto screen=view.map(path);
    p.setBrush(Qt::NoBrush);
    if (r.kind==Kind::Straight || r.kind==Kind::Parallel) {
        const auto half=std::hypot(bounds.width(),bounds.height());
        const auto foot=a+u*dot(bounds.center()-a,u);
        p.setPen(QPen(alpha(color,160),1,Qt::DashLine));
        p.drawLine(foot-u*half,foot+u*half);
        if (r.kind==Kind::Parallel) {
            const double step=std::clamp(length(b-a)*.135,28.,75.);
            for (double sign:{-1.,1.}) for (int i=1;i<=4;++i) {
                const auto at=foot+sign*i*step*n;
                p.setPen(QPen(alpha(ink,90-i*14),2));
                p.drawLine(at-u*half,at+u*half);
                p.setPen(QPen(alpha(color,155-i*24),1));
                p.drawLine(at-u*half,at+u*half);
            }
        }
        graduations(p,a,b,length(r.b-r.a),color,bounds);
    } else if (edit && active && threeHandles(r)) {
        p.setPen(QPen(alpha(ink,132),3));
        const QPolygonF controls=(r.kind==Kind::Ellipse || r.kind==Kind::Rectangle) ? QPolygonF{b,a,c} : QPolygonF{a,c,b};
        p.drawPolyline(controls);
        p.setPen(QPen(alpha(color,230),1,Qt::DashLine));
        p.drawPolyline(controls);
    }
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(alpha(ink,172),active ? 4.5 : 3.4,Qt::SolidLine,Qt::RoundCap));
    p.drawPath(screen);
    p.setPen(QPen(color,active ? 2. : 1.5,r.assist || measure ? Qt::SolidLine : Qt::DashLine,Qt::RoundCap));
    p.drawPath(screen);
    if (measure) {
        p.setPen(QPen(ink,3));
        for (auto endpoint:{a,b}) p.drawLine(endpoint-n*8,endpoint+n*8);
        p.setPen(QPen(color,1.5));
        for (auto endpoint:{a,b}) p.drawLine(endpoint-n*8,endpoint+n*8);
    }
    if (edit) {
        pointHandle(p,a,color,active,false);
        pointHandle(p,b,color,active,false);
        if (threeHandles(r)) pointHandle(p,c,color,active,true);
    }
    if (measure || (edit && active)) {
        auto pos=(a+b)*.5,outward=-n;
        if (r.kind==Kind::Curve) {
            if (dot(c-pos,n)<0) outward=n;
            pos=screen.pointAtPercent(.5);
        } else if ((r.kind==Kind::Ellipse || r.kind==Kind::Rectangle)) {
            pos=2*a-c;
            outward=unit(a-c);
        }
        label(p,pos,outward,reading(r,path),color,bounds);
    }
}
}

void drawRulers(QPainter &p,const Rulers &rulers,QSize page,int selected,bool handles) {
    if (rulers.isEmpty() || page.isEmpty() || !p.transform().isInvertible()) return;
    p.save();
    p.setClipRect(QRectF(QPointF(),page),Qt::IntersectClip);
    const auto view=p.transform();
    p.resetTransform();
    p.setRenderHint(QPainter::Antialiasing);
    const auto bounds=p.clipBoundingRect().intersected(QRectF(p.viewport()));
    if (!bounds.isEmpty()) {
        for (int i=0;i<rulers.size();++i)
            if (i!=selected) drawOne(p,rulers[i],view,bounds,false,handles);
        if (selected>=0 && selected<rulers.size()) drawOne(p,rulers[selected],view,bounds,true,handles);
    }
    p.restore();
}
} // namespace cel
