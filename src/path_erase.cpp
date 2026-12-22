#include "path_erase.h"
#include "model.h"
#include <algorithm>
#include <cmath>
#include <utility>

namespace cel {
namespace {
// Each eraser segment sweeps out a capsule. Find the covered parameter
// intervals first, then split the original curves just at the cut boundaries.
// Subdivision for intersection tests never adds nodes to an untouched curve.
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
    void append(QPainterPath &path,double from,double to) const {
        if (to<=from) return;
        auto part=to==1. ? *this : split(to).first;
        if (from>0) part=part.split(from/to).second;
        if (path.isEmpty()) path.moveTo(part.a);
        if (cubic) path.cubicTo(part.b,part.c,part.d);
        else path.lineTo(part.d);
    }
};

Segment readSegment(const QPainterPath &path,int &i) {
    const QPointF start=path.elementAt(i-1);
    const auto e=path.elementAt(i);
    if (!e.isCurveTo()) return {start,start,e,e,false};
    i+=2;
    return {start,e,path.elementAt(i-1),path.elementAt(i),true};
}

double dot(QPointF a,QPointF b) { return QPointF::dotProduct(a,b); }
double squared(QPointF v) { return dot(v,v); }

struct Capsule {
    QPointF a,v;
    double length2;
    Capsule(QPointF start,QPointF end) : a(start),v(end-start),length2(squared(v)) {}
    QPointF nearest(QPointF p) const {
        return length2==0 ? a : a+v*std::clamp(dot(p-a,v)/length2,0.,1.);
    }
};
using Interval=std::pair<double,double>;
struct Cutter {
    QVector<Capsule> sweep;
    QVector<QRectF> blocks;
    QVector<Interval> cuts;
    // Bound pathological combinations of long, densely overlapping paths.
    int budget=8'000'000;

    // Nearby samples usually form a short, local portion of the eraser
    // stroke. Reject entire runs of samples before the more costly hull test.
    static constexpr int BlockSize=32;
    bool add(const Segment &s,double radius) {
        if (sweep.size()>=MaxVectorElements) return false;
        const auto a=s.a,b=s.d;
        const Capsule chord(a,b);
        // Measure against the finite chord. A collinear stroke can reverse
        // direction and extend well beyond both endpoints of the chord.
        auto flat=[&](QPointF p) {return squared(p-chord.nearest(p))<.0004;};
        if (s.cubic && (!flat(s.b) || !flat(s.c))) {
            const auto [left,right]=s.split(.5);
            return add(left,radius) && add(right,radius);
        }
        const auto box=QRectF(a,b).normalized().adjusted(-radius,-radius,radius,radius);
        if (sweep.size()%BlockSize==0) blocks.append(box);
        else blocks.last()|=box;
        sweep.append(chord);
        return true;
    }

    bool clip(const Segment &s,const Capsule &brush,double r2,double t0,double t1) {
        if (--budget<0) return false;
        const auto center=(s.a+s.b+s.c+s.d)*.25;
        const auto nearest=brush.nearest(center),axis=center-nearest;
        const double distance2=squared(axis);
        if (distance2>=r2) {
            // A supporting line of the capsule separates it from the entire
            // Bézier hull if every control point lies on the outside.
            const double limit=std::sqrt(distance2*r2);
            auto outside=[&](QPointF p) {return dot(p-nearest,axis)>=limit;};
            if (outside(s.a) && outside(s.d) && (!s.cubic || (outside(s.b) && outside(s.c)))) return true;
        }
        auto inside=[&](QPointF p) {return squared(p-brush.nearest(p))<r2;};
        auto near=[&](QPointF p) {return squared(p-center)<.0001;};
        // Capsules are convex. Recurse only while the hull straddles a
        // boundary, keeping an extra hundredth of a pixel clear at the cut.
        const bool covered=inside(s.a) && inside(s.d) && (!s.cubic || (inside(s.b) && inside(s.c)));
        const bool tiny=near(s.a) && near(s.d) && (!s.cubic || (near(s.b) && near(s.c)));
        if (!covered && !tiny && t1-t0>1.e-9) {
            const auto [left,right]=s.split(.5);
            const auto mid=(t0+t1)*.5;
            return clip(left,brush,r2,t0,mid) && clip(right,brush,r2,mid,t1);
        }
        if (!cuts.isEmpty() && cuts.last().second==t0) cuts.last().second=t1;
        else {
            if (cuts.size()>=MaxVectorElements) return false;
            cuts.append({t0,t1});
        }
        return true;
    }

    bool splitStroke(const VectorShape &shape,double radius,QVector<QPainterPath> &pieces,bool &changed,
                     bool squareCorner=false) {
        // A round end cap extends beyond the new node by half the pen width.
        // Cut back far enough that the cap does not paint the gap back in.
        const double pad=shape.width*(squareCorner ? std::sqrt(.5) : .5);
        const double reach=radius+pad;
        const auto &source=shape.path;
        int contour=0;
        QPointF start,previous;
        QPainterPath piece;
        auto finish=[&] {
            if (!piece.isEmpty()) {
                piece.setFillRule(source.fillRule());
                pieces.append(piece);
            }
            piece={};
        };
        auto close=[&] {
            finish();
            // Rejoin the two sides of a closed contour's original seam.
            if (pieces.size()>contour+1 && previous==start &&
                QPointF(pieces[contour].elementAt(0))==start && pieces.last().currentPosition()==start) {
                auto tail=pieces.takeLast();
                tail.connectPath(pieces[contour]);
                pieces[contour]=tail;
            }
        };
        for (int i=0;i<source.elementCount();++i) {
            const auto e=source.elementAt(i);
            if (e.isMoveTo()) {
                close();
                contour=int(pieces.size());
                start=previous=e;
                continue;
            }
            const auto seg=readSegment(source,i);
            previous=seg.d;
            cuts.clear();
            auto bounds=[pad](QPointF a,QPointF b) {
                return QRectF(a,b).normalized().adjusted(-pad,-pad,pad,pad);
            };
            auto box=bounds(seg.a,seg.d);
            if (seg.cubic) box|=bounds(seg.b,seg.c);
            for (int block=0;block<blocks.size();++block) {
                if (!box.intersects(blocks[block])) continue;
                const int end=std::min((block+1)*BlockSize,int(sweep.size()));
                for (int j=block*BlockSize;j<end;++j)
                    if (!clip(seg,sweep[j],reach*reach,0,1)) return false;
            }
            if (!cuts.isEmpty()) changed=true;
            std::sort(cuts.begin(),cuts.end());
            double at=0;
            for (auto [a,b] : std::as_const(cuts)) {
                if (a>at) seg.append(piece,at,a);
                finish();
                at=std::max(at,b);
            }
            seg.append(piece,at,1.);
            if (pieces.size()>MaxVectorElements) return false;
        }
        close();
        return true;
    }
};

// An interior dab can retain every original control point. contains(path)
// alone only checks the boundary, so also rule out a hole enclosed by the dab.
bool canPunch(const QPainterPath &source,const QPainterPath &dab) {
    if (source.fillRule()!=Qt::OddEvenFill || !source.contains(dab)) return false;
    for (int i=0;i<source.elementCount();++i) {
        const auto e=source.elementAt(i);
        if (e.isMoveTo() && dab.contains(e)) return false;
    }
    return true;
}
} // namespace

EraseResult erasePaths(VectorArt &art,const Stroke &trace,bool whole) {
    using enum EraseResult;
    if (trace.points.isEmpty() || art.shapes.isEmpty()) return Unchanged;
    if (!(trace.width>0 && trace.width<=MaxBrushSize) || trace.points.size()>10000 || !validVector(art))
        return TooComplex;
    const double radius=trace.width*.5;
    QRectF extent;
    for (const auto &sample : trace.points) {
        const auto p=sample.position;
        if (!(std::abs(p.x())<=131072 && std::abs(p.y())<=131072)) return TooComplex;
        extent|=QRectF(p,p).adjusted(-radius,-radius,radius,radius);
    }
    if (whole) return erasePaths(art,trace) ? Changed : Unchanged;
    // Morph hit-testing can feed one path at a time. Skip distant paths
    // before building a detailed brush mask, allowing room for miter joins.
    if (art.shapes.size()==1) {
        const auto &shape=art.shapes.constFirst();
        const double pad=shape.width*2.;
        if (!extent.intersects(shape.path.controlPointRect().adjusted(-pad,-pad,pad,pad))) return Unchanged;
    }

    const auto eraser=vectorStroke(trace,false);
    Cutter cutter;
    QPainterPath mask;
    if (eraser.width==0) {
        const auto center=trace.points.first().position;
        cutter.add({center,center,center,center,false},radius);
        mask=eraser.path;
    } else {
        // The canvas previews the smoothed centerline, not the raw samples.
        // Only approximate that centerline, at subpixel precision.
        for (int i=1;i<eraser.path.elementCount();++i)
            if (!cutter.add(readSegment(eraser.path,i),radius)) return TooComplex;
        QPainterPathStroker stroke;
        stroke.setWidth(trace.width);
        stroke.setCapStyle(Qt::RoundCap);
        stroke.setJoinStyle(Qt::RoundJoin);
        mask=stroke.createStroke(eraser.path);
    }
    if (mask.isEmpty() || mask.elementCount()>MaxVectorElements*4) return TooComplex;
    const auto bounds=mask.controlPointRect();
    VectorArt result;
    int remaining=MaxVectorElements;
    qint64 intersectionBudget=48'000'000;
    auto keep=[&](VectorShape shape) {
        if (shape.path.isEmpty()) return true;
        remaining-=shape.path.elementCount();
        if (remaining<0 || result.shapes.size()>=MaxVectorShapes) return false;
        result.shapes.append(std::move(shape));
        return true;
    };
    for (const auto &shape : std::as_const(art.shapes)) {
        const bool outline=shape.width>0 && shape.stroke.alpha();
        const double margin=outline ? shape.width*2. : 0.;
        if (!bounds.intersects(shape.path.controlPointRect().adjusted(-margin,-margin,margin,margin))) {
            if (!keep(shape)) return TooComplex;
            continue;
        }
        const bool filled=shape.gradient || shape.fill.alpha();
        if (filled) {
            intersectionBudget-=qint64(mask.elementCount())*shape.path.elementCount();
            if (intersectionBudget<0) return TooComplex;
        }
        // Touching an existing hole's boundary alone is not an edit.
        const bool cutFill=filled && mask.intersects(shape.path) && !mask.intersected(shape.path).isEmpty();
        bool cutStroke=false;
        QVector<QPainterPath> pieces;
        if (outline && !cutter.splitStroke(shape,radius,pieces,cutStroke)) return TooComplex;
        if (outline && (cutStroke || shape.cap==Qt::SquareCap) &&
            (shape.cap!=Qt::RoundCap || shape.join!=Qt::RoundJoin)) {
            QPainterPathStroker actual;
            actual.setWidth(shape.width);
            actual.setCapStyle(shape.cap);
            actual.setJoinStyle(shape.join);
            if (!mask.intersects(actual.createStroke(shape.path))) cutStroke=false;
            else if (!cutStroke) {
                // Only a square cap's outer corner was touched. Reach its
                // diagonal without widening ordinary cuts across the stroke.
                pieces.clear();
                if (!cutter.splitStroke(shape,radius,pieces,cutStroke,true)) return TooComplex;
            }
        }
        if (!cutFill && !cutStroke) {
            if (!keep(shape)) return TooComplex;
            continue;
        }
        // Keep the original stroke separate. Stroking the new boundary of a
        // punched-out fill would create a ring of ink inside the erased area.
        if (filled) {
            auto fill=shape;
            if (outline) {
                fill.stroke=Qt::transparent;
                fill.width=0;
            }
            if (cutFill) {
                if (eraser.width==0 && canPunch(shape.path,mask))
                    fill.path.addPath(mask);
                else fill.path=shape.path.subtracted(mask);
            }
            if (!keep(fill)) return TooComplex;
        }
        if (outline) {
            auto line=shape;
            if (filled) {
                line.fill=Qt::transparent;
                line.gradient.reset();
            }
            if (!cutStroke) {
                if (!keep(line)) return TooComplex;
            } else for (const auto &path : std::as_const(pieces)) {
                line.path=path;
                if (!keep(line)) return TooComplex;
            }
        }
    }
    if (result==art) return Unchanged;
    if (!result.shapes.isEmpty() && !validVector(result)) return TooComplex;
    art=std::move(result);
    return Changed;
}
}
