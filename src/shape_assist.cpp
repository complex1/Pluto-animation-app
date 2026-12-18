#include "shape_assist.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <limits>

namespace cel {
namespace {
using Kind=AssistKind;
constexpr int steps=128;
double dot(QPointF a,QPointF b) {return QPointF::dotProduct(a,b);}
double cross(QPointF a,QPointF b) {return a.x()*b.y()-a.y()*b.x();}
double length(QPointF v) {return std::hypot(v.x(),v.y());}
QPointF normal(QPointF p) {return {-p.y(),p.x()};}
QPointF unit(double angle) {return {std::cos(angle),std::sin(angle)};}
QPointF project(QPointF p,QPointF a,QPointF b) {
    const auto v=b-a;
    return a+v*std::clamp(dot(p-a,v)/std::max(1.e-15,dot(v,v)),0.,1.);
}
double distance(const QPolygonF &points) {
    double d=0;
    for (int i=1;i<points.size();++i) d+=length(points[i]-points[i-1]);
    return d;
}
double signedArea(const QPolygonF &p) {
    double area=0;
    for (int i=2;i<p.size();++i) area+=cross(p[i-1]-p[0],p[i]-p[0]);
    return area*.5;
}
int farthest(const QPolygonF &p,int start) {
    int result=start;
    double best=0;
    for (int i=0;i<p.size();++i) {
        const double d=length(p[i]-p[start]);
        if (d>best) {best=d;result=i;}
    }
    return result;
}

// Give the same weight to each part of the gesture regardless of when
// the artist slowed down, paused or received extra tablet events.
QPolygonF uniform(const QPolygonF &p) {
    const double total=distance(p);
    double offset=0;
    int i=1;
    QPolygonF result;
    result.reserve(steps+1);
    result.append(p.first());
    for (int j=1;j<steps;++j) {
        const double target=j*total/steps;
        double span=length(p[i]-p[i-1]);
        while (i+1<p.size() && offset+span<target) {
            offset+=span;
            ++i;
            span=length(p[i]-p[i-1]);
        }
        result.append(p[i-1]+(p[i]-p[i-1])*std::clamp((target-offset)/std::max(span,1.e-12),0.,1.));
    }
    result.append(p.last());
    return result;
}

struct Trace {
    QPolygonF points;
    double extent=0;
    bool closed=false;
    QPointF lineEnd() const {return closed ? points[farthest(points,0)] : points.last();}
};
std::optional<Trace> trace(const QPolygonF &p,double minimum) {
    if (p.size()<2 || !std::isfinite(minimum) || minimum<0) return {};
    for (auto v:p) if (!(std::abs(v.x())<1.e7 && std::abs(v.y())<1.e7)) return {};
    const auto bounds=p.boundingRect();
    const double d=std::hypot(bounds.width(),bounds.height());
    if (d<minimum || d<1.e-4) return {};
    QPolygonF points{p.first()};
    for (auto v:p) if (length(points.last()-v)>.005*d) points.append(v);
    if (points.size()<2) return {};
    if (length(p.last()-points.last())>1.e-6) points.append(p.last());
    const auto gap=length(p.last()-p.first());
    const bool closed=gap<=.23*d && distance(points)>1.55*d;
    if (points.size()>2048) points=uniform(points);
    return Trace{points,d,closed};
}

// Split at the largest deviation from each chord. Cap the work on
// highly irregular input instead of recursively processing every sample.
QPolygonF simplify(QPolygonF points,bool closed,double tolerance) {
    if (closed) {
        const int start=farthest(points,farthest(points,0));
        std::rotate(points.begin(),points.begin()+start,points.end());
        if (points.last()!=points.first()) points.append(points.first());
    }
    QVector<int> corners{0,int(points.size())-1};
    while (corners.size()<21) {
        double best=tolerance;
        int index=0,slot=0;
        for (int j=1;j<corners.size();++j) {
            const int begin=corners[j-1],end=corners[j];
            for (int i=begin+1;i<end;++i) {
                const double d=length(points[i]-project(points[i],points[begin],points[end]));
                if (d>best) {best=d;index=i;slot=j;}
            }
        }
        if (!slot) break;
        corners.insert(slot,index);
    }
    if (closed) corners.removeLast();
    QPolygonF result;
    for (int i:corners) result.append(points[i]);
    return result;
}

bool simple(const QPolygonF &vertices,bool closed) {
    const int n=vertices.size(),segments=closed ? n : n-1;
    for (int i=0;i<segments;++i) {
        const QLineF a(vertices[i],vertices[(i+1)%n]);
        for (int j=i+2;j<segments;++j) {
            if (closed && i==0 && j==n-1) continue;
            const QLineF b(vertices[j],vertices[(j+1)%n]);
            if (a.intersects(b)==QLineF::BoundedIntersection) return false;
        }
    }
    return true;
}

// A smooth arc and an angular stroke can have the same simplified
// outline. At a corner, much of the turn occurs within a short distance.
int sharpCorners(const QPolygonF &vertices,const QPolygonF &samples,bool closed) {
    const int n=vertices.size();
    int count=0;
    const double total=distance(samples);
    const auto smooth=[&](int j) {
        auto point=[&](int k){return samples[closed ? (k+steps)%steps : std::clamp(k,0,steps)];};
        return (point(j-1)+point(j)*2+point(j+1))*.25;
    };
    for (int i=closed ? 0 : 1;i<(closed ? n : n-1);++i) {
        const auto p=vertices[i];
        int at=0;
        for (int j=1;j<samples.size();++j)
            if (length(p-samples[j])<length(p-samples[at])) at=j;
        const auto a=p-vertices[(i+n-1)%n],b=vertices[(i+1)%n]-p;
        const double turn=std::atan2(std::abs(cross(a,b)),dot(a,b));
        if (turn<.37) continue;
        const int span=std::clamp(qRound(.38*std::min(length(a),length(b))*steps/total),4,9);
        if (!closed && (at<span || at>steps-span)) continue;
        const auto center=smooth(at);
        const auto before=center-smooth(at-span),after=smooth(at+span)-center;
        const double local=std::atan2(std::abs(cross(before,after)),dot(before,after));
        if (local>.62*turn) ++count;
    }
    return count;
}

QPainterPath polygon(const QPolygonF &v,QPointF start,bool closed) {
    if (!closed) {
        QPainterPath path(v.first());
        for (int i=1;i<v.size();++i) path.lineTo(v[i]);
        return path;
    }
    const int n=v.size();
    int first=0;
    double best=std::numeric_limits<double>::max();
    QPointF base;
    for (int i=0;i<n;++i) {
        const QPointF p=project(start,v[i],v[(i+1)%n]);
        if (const auto d=length(p-start);d<best) {first=i;base=p;best=d;}
    }
    // Do not leave a second, almost coincident handle at the seam.
    const auto next=v[(first+1)%n];
    const double margin=.025*length(v[first]-next);
    if (length(base-v[first])<margin) base=v[first];
    if (length(base-next)<margin) base=next;
    QPainterPath path(base);
    for (int i=1;i<=n;++i) path.lineTo(v[(first+i)%n]);
    path.closeSubpath();
    return path;
}

struct Frame {
    QPointF center,x,y;
    double width,height; // radii in the local basis
    QPointF local(QPointF p) const {return {dot(p-center,x)/width,dot(p-center,y)/height};}
    QPointF map(QPointF p) const {return center+x*(width*p.x())+y*(height*p.y());}
};
Frame frame(const QPolygonF &p,double theta,double extent,int trim=1) {
    const auto x=unit(theta),y=normal(x);
    auto limits=[&](QPointF axis){
        std::array<double,steps> projections;
        for (int i=0;i<steps;++i) projections[i]=dot(p[i],axis);
        std::sort(projections.begin(),projections.end());
        return std::pair{projections[trim],projections[steps-1-trim]};
    };
    const auto [left,right]=limits(x);
    const auto [top,bottom]=limits(y);
    const auto center=x*((left+right)*.5)+y*((top+bottom)*.5);
    const auto radius=[&](double v){return v<extent*.025 ? extent*.18 : v*.5;};
    return {center,x,y,radius(right-left),radius(bottom-top)};
}
Frame ellipseFrame(const QPolygonF &p,double extent) {
    QPointF mean;
    for (int i=0;i<steps;++i) mean+=p[i]/steps;
    double dx=0,dy=0;
    for (int i=0;i<steps;++i) {
        const auto u=p[i]-mean;
        dx+=u.x()*u.x()-u.y()*u.y();
        dy+=2*u.x()*u.y();
    }
    return frame(p,.5*std::atan2(dy,dx),extent);
}
Frame rectangleFrame(const QPolygonF &v,const QPolygonF &samples,double extent) {
    // All four edges vote for a common orientation modulo 90 degrees.
    QPointF vote;
    for (int i=0;i<v.size();++i) {
        const auto edge=v[(i+1)%v.size()]-v[i];
        vote+=unit(4*std::atan2(edge.y(),edge.x()))*length(edge);
    }
    return frame(samples,.25*std::atan2(vote.y(),vote.x()),extent,3);
}
QPainterPath ellipse(const Frame &f,QPointF start,bool reverse) {
    const auto anchor=f.local(start);
    QPointF u=unit(std::atan2(anchor.y(),anchor.x()));
    QPainterPath path(f.map(u));
    constexpr double kappa=.5522847498307936;
    for (int i=0;i<4;++i) {
        const auto v=reverse ? -normal(u) : normal(u);
        path.cubicTo(f.map(u+v*kappa),f.map(v+u*kappa),f.map(v));
        u=v;
    }
    path.closeSubpath();
    return path;
}
QPolygonF rectangle(const Frame &f,bool reverse) {
    QPolygonF v{f.map({-1,-1}),f.map({1,-1}),f.map({1,1}),f.map({-1,1})};
    if (reverse) std::reverse(v.begin(),v.end());
    return v;
}

// Fit one cubic with fixed endpoints. Re-estimating the sample parameters
// lets a sharp, short bend and a long sweep share one smooth curve.
struct Cubic {
    QPointF a,b,c,d;
    double error=0,worst=0;
    QPainterPath path() const {
        QPainterPath p(a);
        p.cubicTo(b,c,d);
        return p;
    }
};
Cubic curve(const QPolygonF &p) {
    Cubic fit{p.first(),{}, {},p.last()};
    std::array<double,steps+1> parameters;
    for (int j=0;j<=steps;++j) parameters[j]=double(j)/steps;
    for (int round=0;round<5;++round) {
        double xx=0,xy=0,yy=0;
        QPointF bx,by;
        for (int j=1;j<steps;++j) {
            const double t=parameters[j],s=1.-t,x=3*s*s*t,y=3*s*t*t;
            const auto residual=p[j]-fit.a*(s*s*s)-fit.d*(t*t*t);
            xx+=x*x;xy+=x*y;yy+=y*y;
            bx+=residual*x;by+=residual*y;
        }
        const double det=xx*yy-xy*xy;
        fit.b=(bx*yy-by*xy)/det;
        fit.c=(by*xx-bx*xy)/det;
        fit.error=fit.worst=0;
        for (int j=1;j<steps;++j) {
            const double t=parameters[j],s=1.-t;
            const auto v=fit.a*(s*s*s)+fit.b*(3*s*s*t)+fit.c*(3*s*t*t)+fit.d*(t*t*t);
            const auto tangent=(fit.b-fit.a)*(3*s*s)+(fit.c-fit.b)*(6*s*t)+(fit.d-fit.c)*(3*t*t);
            const auto delta=p[j]-v;
            fit.error+=dot(delta,delta)/steps;
            fit.worst=std::max(fit.worst,length(delta));
            const double shift=dot(delta,tangent)/std::max(1.e-12,dot(tangent,tangent));
            parameters[j]=std::clamp(t+shift,parameters[j-1],parameters[j+1]);
        }
    }
    return fit;
}

std::optional<AssistedShape> openShape(const Trace &trace,std::optional<Kind> forced) {
    const auto &p=trace.points;
    const auto a=p.first(),b=trace.lineEnd();
    const auto d=trace.extent;
    auto line=[&] {
        QPainterPath path(a);path.lineTo(b);
        return AssistedShape{Kind::Line,path};
    };
    if (forced==Kind::Line) return line();
    const auto samples=uniform(p);
    const auto vertices=simplify(p,false,.028*d);
    if (forced==Kind::Polyline) {
        if (vertices.size()<3) return AssistedShape{Kind::Polyline,polygon({a,(a+b)/2+normal(b-a)*.18,b},a,false)};
        return AssistedShape{Kind::Polyline,polygon(vertices,a,false)};
    }
    if (forced==Kind::Curve) {
        if (trace.closed || vertices.size()<3) {
            QPainterPath path(a);
            path.quadTo((a+b)/2+normal(b-a)*.4,b);
            return AssistedShape{Kind::Curve,path};
        }
        return AssistedShape{Kind::Curve,curve(samples).path()};
    }
    if (vertices.size()>12 || !simple(vertices,false) || distance(vertices)>2.7*d) return {};
    for (int i=2;i<vertices.size();++i) {
        const auto u=vertices[i-1]-vertices[i-2],v=vertices[i]-vertices[i-1];
        if (dot(u,v)<-.98*length(u)*length(v)) return {};
    }
    if (length(a-b)>.90*d && distance(vertices)<1.12*d) {
        double worst=0,sum=0;
        for (auto sample:samples) {
            const double error=length(sample-project(sample,a,b));
            worst=std::max(worst,error);
            sum+=error*error;
        }
        if (worst<=.071*d && std::sqrt(sum/steps)<=.037*d) return line();
    }
    const auto bends=sharpCorners(vertices,samples,false);
    const bool angular=vertices.size()>=3 && bends*2>=vertices.size()-2;
    const auto fit=curve(samples);
    // A near-perfect cubic wins over little corners introduced by jitter.
    const bool smooth=vertices.size()>3 && std::sqrt(fit.error)<.016*d && fit.worst<.042*d;
    if (smooth || (!angular && std::sqrt(fit.error)<.037*d && fit.worst<.093*d))
        return AssistedShape{Kind::Curve,fit.path()};
    if (angular) return AssistedShape{Kind::Polyline,polygon(vertices,a,false)};
    return {};
}

std::optional<AssistedShape> closedShape(const Trace &trace,std::optional<Kind> forced) {
    auto p=trace.points;
    const auto first=p.first();
    const double d=trace.extent;
    // A final edge can run a little past the start. Trim that overshoot
    // before closing so it cannot turn a corner into a self-intersection.
    if (trace.closed && length(p.last()-first)>.02*d) {
        const auto limit=std::min(.04*d,.7*length(p.last()-first));
        double tail=0;
        for (int i=p.size()-1;i>1 && tail<.24*d;--i) {
            const auto q=project(first,p[i-1],p[i]);
            if (tail+length(q-p[i])<.24*d && length(q-first)<limit) {
                p.resize(i);
                break;
            }
            tail+=length(p[i]-p[i-1]);
        }
    }
    if (p.last()!=first) p.append(first);
    const double area=signedArea(p);
    const bool reverse=area<0;
    const auto samples=uniform(p);
    const auto vertices=simplify(p,true,.028*d);
    const auto box=rectangleFrame(vertices,samples,d);
    if (forced==Kind::Rectangle) return AssistedShape{Kind::Rectangle,polygon(rectangle(box,reverse),first,true)};
    if (forced==Kind::Polygon) {
        if (vertices.size()>=3 && std::abs(area)>.015*d*d)
            return AssistedShape{Kind::Polygon,polygon(vertices,first,true)};
        auto v=rectangle(box,reverse);
        return AssistedShape{Kind::Polygon,polygon({v[0],v[1],(v[2]+v[3])/2},first,true)};
    }
    const auto oval=ellipseFrame(samples,d);
    if (forced==Kind::Ellipse) return AssistedShape{Kind::Ellipse,ellipse(oval,first,reverse)};
    if (vertices.size()<3 || vertices.size()>16 || !simple(vertices,true) ||
        std::abs(area)<.041*d*d || distance(samples)>3.8*d) return {};

    const int corners=sharpCorners(vertices,samples,true);
    if (vertices.size()>=4 && vertices.size()<=9 && corners>=2) {
        double sum=0,worst=0;
        for (auto sample:samples) {
            const auto v=box.local(sample);
            const double u=(std::abs(v.x())-1)*box.width,w=(std::abs(v.y())-1)*box.height;
            const double error=std::abs(std::max(u,w));
            sum+=error*error;
            worst=std::max(worst,error);
        }
        const double coverage=std::abs(area)/(4*box.width*box.height);
        if (coverage>(vertices.size()>5 ? .86 : .80) && std::sqrt(sum/steps)<.026*d && worst<.062*d)
            return AssistedShape{Kind::Rectangle,polygon(rectangle(box,reverse),first,true)};
    }
    if (corners*2<vertices.size() || vertices.size()>=8) {
        double sum=0,worst=0;
        for (auto sample:samples) {
            const double error=std::abs(1.-length(oval.local(sample)));
            sum+=error*error;
            worst=std::max(worst,error);
        }
        const auto limit=corners*2<vertices.size() ? .098 : vertices.size()>8 ? .060 : .025;
        if (std::sqrt(sum/steps)<limit && worst<.25)
            return AssistedShape{Kind::Ellipse,ellipse(oval,first,reverse)};
    }
    if (corners*2>=vertices.size() && vertices.size()<=12)
        return AssistedShape{Kind::Polygon,polygon(vertices,first,true)};
    return {};
}
}

std::optional<AssistedShape> recognizeShape(const QPolygonF &input,double minExtent) {
    const auto t=trace(input,minExtent);
    if (!t) return {};
    return t->closed ? closedShape(*t,{}) : openShape(*t,{});
}
std::optional<AssistedShape> fitShape(const QPolygonF &input,AssistKind kind) {
    const auto t=trace(input,0);
    if (!t || kind<Kind::Line || kind>Kind::Ellipse) return {};
    return kind<=Kind::Polyline ? openShape(*t,kind) : closedShape(*t,kind);
}
QString assistName(AssistKind kind) {
    switch (kind) {
    case Kind::Line:return "Line";
    case Kind::Curve:return "Curve";
    case Kind::Polyline:return "Polyline";
    case Kind::Polygon:return "Polygon";
    case Kind::Rectangle:return "Rectangle";
    case Kind::Ellipse:return "Ellipse";
    }
    return {};
}
}
