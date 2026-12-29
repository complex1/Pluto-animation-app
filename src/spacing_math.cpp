#include "spacing_math.h"
#include "model.h"
#include <algorithm>
#include <cmath>
#include <limits>
#include <queue>

namespace cel {
namespace {
bool finitePoint(QPointF p) {
    return std::isfinite(p.x()) && std::isfinite(p.y());
}

double project(QPointF relative,QPointF edge) {
    const double squared=QPointF::dotProduct(edge,edge);
    return squared>0 ? std::clamp(QPointF::dotProduct(relative,edge)/squared,0.,1.) : 0.;
}

struct Span {
    qsizetype first,last,split;
    double error;
    int depth;
    bool operator<(const Span &other) const {
        return error==other.error ? last-first<other.last-other.first : error<other.error;
    }
};
}

SpacingCurve::SpacingCurve(const QVector<QPointF> &line) : vertices(line) {
    distances.reserve(line.size());
    double total=0;
    for (qsizetype i=0;i<line.size();++i) {
        if (i) {
            const auto delta=line[i]-line[i-1];
            total+=std::hypot(delta.x(),delta.y());
        }
        if (!finitePoint(line[i]) || !std::isfinite(total)) {
            vertices.clear();
            distances.clear();
            return;
        }
        distances.append(total);
    }
}

double SpacingCurve::length() const {
    return distances.isEmpty() ? 0. : distances.last();
}

QPointF SpacingCurve::at(double fraction) const {
    if (vertices.isEmpty()) return {};
    if (!(fraction>0) || !length()) return vertices.first();
    const double d=fraction*length();
    if (d>=length()) return vertices.last();
    // upper_bound skips repeated samples, including pauses at a corner.
    const auto i=std::upper_bound(distances.cbegin(),distances.cend(),d)-distances.cbegin();
    const double t=(d-distances[i-1])/(distances[i]-distances[i-1]);
    return vertices[i-1]+(vertices[i]-vertices[i-1])*t;
}

double SpacingCurve::nearest(QPointF pos) const {
    if (!length() || !finitePoint(pos)) return 0;
    double result=0,best=std::numeric_limits<double>::infinity();
    for (qsizetype i=1;i<vertices.size();++i) {
        const auto relative=pos-vertices[i-1],edge=vertices[i]-vertices[i-1];
        const double t=project(relative,edge);
        const auto residual=relative-edge*t;
        const double squared=QPointF::dotProduct(residual,residual);
        if (squared<best) {
            best=squared;
            result=distances[i-1]+t*(distances[i]-distances[i-1]);
        }
    }
    return std::clamp(result/length(),0.,1.);
}

QPointF SpacingCurve::position(const SpacingPoint &point) const {
    return at(point.distance)+point.offset;
}

QVector<QPointF> simplifySpacingLine(const QVector<QPointF> &raw,double tolerance) {
    if (!std::isfinite(tolerance) || !std::all_of(raw.cbegin(),raw.cend(),finitePoint)) return {};
    if (raw.size()<2) return raw;
    const double threshold=tolerance>0 ? tolerance*tolerance : 0.;
    // Split the worst fitting chord first. If the vertex budget runs out,
    // detail is still distributed over the entire stroke, including its tail.
    std::priority_queue<Span> spans;
    auto measure=[&](qsizetype first,qsizetype last,int depth) {
        if (last-first<2) return;
        const auto edge=raw[last]-raw[first];
        double worst=threshold;
        qsizetype split=first;
        for (auto i=first+1;i<last;++i) {
            const auto relative=raw[i]-raw[first];
            const auto residual=relative-edge*project(relative,edge);
            const double error=QPointF::dotProduct(residual,residual);
            if (error>worst) {
                worst=error;
                split=i;
            }
        }
        if (split==first) return;
        // Alternating pen noise can otherwise split off just one point at
        // a time. Balance deep branches to bound repeated scans of the input.
        if (depth>=24) split=first+(last-first)/2;
        spans.push({first,last,split,worst,depth});
    };
    measure(0,raw.size()-1,0);
    QVector<qsizetype> kept{0,raw.size()-1};
    while (!spans.empty() && kept.size()<MaxSpacingVertices) {
        const auto span=spans.top();
        spans.pop();
        kept.append(span.split);
        measure(span.first,span.split,span.depth+1);
        measure(span.split,span.last,span.depth+1);
    }
    if (kept.size()==2 && raw.first()==raw.last()) return {raw.first()};
    std::sort(kept.begin(),kept.end());
    QVector<QPointF> result;
    result.reserve(kept.size());
    for (auto i:kept) result.append(raw[i]);
    return result;
}

QVector<SpacingPoint> spaceEvenly(int first,int last,int step,SpacingEase ease,const EaseCurve &curve) {
    if (first<0 || last<first || last>=MaxFrames || step<=0) return {};
    const int count=(last-first)/step+1;
    if (count>MaxSpacingPoints) return {};
    QVector<SpacingPoint> points;
    points.reserve(count);
    for (int i=0;i<count;++i) {
        const double t=count>1 ? double(i)/(count-1) : 0.;
        double distance;
        switch (ease) {
        case SpacingEase::Linear: distance=t;break;
        case SpacingEase::Custom:
            if (!curve.valid() || curve.overshoot) return {};
            distance=curve.value(t);break;
        case SpacingEase::SlowIn: distance=t*t;break;
        case SpacingEase::SlowOut: distance=t*(2-t);break;
        case SpacingEase::Smooth: distance=t*t*(3-2*t);break;
        default: return {};
        }
        const auto kind=i==0 || i==count-1 ? SpacingKind::Key : SpacingKind::Inbetween;
        points.append({first+i*step,distance,kind});
    }
    return points;
}

int spacingHoldEnd(const SpacingPath &path,int index) {
    const auto it=std::upper_bound(path.points.cbegin()+index+1,path.points.cend(),path.points[index].frame,
        [](int f,const SpacingPoint &p){return f<p.frame;});
    return it==path.points.cend() ? path.last : it->frame-1;
}

int spacingIndexAt(const SpacingPath &path,int frame) {
    if (frame<path.first || frame>path.last) return -1;
    const auto it=std::upper_bound(path.points.cbegin(),path.points.cend(),frame,
        [](int f,const SpacingPoint &p){return f<p.frame;});
    return int(it-path.points.cbegin())-1;
}
} // namespace cel
