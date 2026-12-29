#pragma once
#include <QPainterPath>
#include <utility>

namespace cel::path_geometry {
// Split on the original cubic. Only the two resulting handles change
// when a mask or an adjustable corner clips an end of a segment.
struct Segment {
    QPointF a,b,c,d;
    bool cubic;

    std::pair<Segment,Segment> split(double t) const {
        auto mix=[t](QPointF p,QPointF q) { return p+t*(q-p); };
        if (!cubic) {
            const auto p=mix(a,d);
            return {{a,a,p,p,false},{p,p,d,d,false}};
        }
        const auto ab=mix(a,b),bc=mix(b,c),cd=mix(c,d);
        const auto left=mix(ab,bc),right=mix(bc,cd),p=mix(left,right);
        return {{a,ab,left,p,true},{p,right,cd,d,true}};
    }
    Segment slice(double from,double to) const {
        auto part=to==1. ? *this : split(to).first;
        if (from>0) part=part.split(from/to).second;
        return part;
    }
    void append(QPainterPath &path,double from=0.,double to=1.) const {
        if (to<=from) return;
        const auto part=slice(from,to);
        if (path.isEmpty()) path.moveTo(part.a);
        if (cubic) path.cubicTo(part.b,part.c,part.d);
        else path.lineTo(part.d);
    }
};

inline Segment readSegment(const QPainterPath &path,int &i) {
    const QPointF start=path.elementAt(i-1);
    const auto e=path.elementAt(i);
    if (!e.isCurveTo()) return {start,start,e,e,false};
    i+=2;
    return {start,e,path.elementAt(i-1),path.elementAt(i),true};
}
}
