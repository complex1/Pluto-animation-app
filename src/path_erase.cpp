#include "vector_segment.h"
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
using path_geometry::Segment;
using path_geometry::readSegment;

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
                     bool squareCorner=false,QVector<Interval> *hidden=nullptr) {
        // A round end cap extends beyond the new node by half the pen width.
        // Cut back far enough that the cap does not paint the gap back in.
        const double pad=shape.width*(squareCorner ? std::sqrt(.5) : .5);
        const double reach=radius+pad;
        const auto &source=shape.path;
        int contour=0,offset=0;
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
                if (hidden) {
                    if (hidden->size()>=MaxVectorElements) return false;
                    hidden->append({offset+a,offset+b});
                }
                if (a>at) seg.append(piece,at,a);
                finish();
                at=std::max(at,b);
            }
            seg.append(piece,at,1.);
            ++offset;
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

static void consolidate(QVector<Interval> &cuts) {
    std::sort(cuts.begin(),cuts.end());
    int size=0;
    for (auto [a,b]:std::as_const(cuts)) {
        if (b<=a) continue;
        if (size && cuts.at(size-1).second>=a-1.e-8)
            cuts[size-1].second=std::max(cuts.at(size-1).second,b);
        else cuts[size++]={a,b};
    }
    cuts.resize(size);
}

// Subdivide for hit tests only. Keep the source parameter on each chord
// so the surviving portions are cut from the original cubic.
static EraseResult trimNetwork(VectorArt &art,const Stroke &trace,bool preserve) {
    using enum EraseResult;
    if (trace.points.isEmpty() || art.shapes.isEmpty()) return Unchanged;
    struct Edge { QLineF line; int contour; double start,end; };
    struct Run { int shape,offset; QVector<Segment> parts; QVector<double> cuts,hits; };
    QVector<Run> runs;
    QVector<Edge> edges;
    for (int i=0;i<art.shapes.size();++i) {
        const auto &shape=art.shapes.at(i);
        if (shape.width<=0 || !(shape.stroke.alpha() || shape.strokeGradient)) continue;
        int offset=0,hidden=0;
        for (int j=0;j<shape.path.elementCount();++j) {
            if (shape.path.elementAt(j).isMoveTo()) {
                runs.append(Run{i,offset,{},{},{}});
                continue;
            }
            const auto s=readSegment(shape.path,j);
            auto flatten=[&](auto &&self,const Segment &p,double lo,double hi,int depth)->void {
                const Capsule chord(p.a,p.d);
                if (p.cubic && depth && (squared(chord.nearest(p.b)-p.b)>.01 ||
                                         squared(chord.nearest(p.c)-p.c)>.01)) {
                    auto [l,r]=p.split(.5);
                    self(self,l,lo,(lo+hi)*.5,depth-1);
                    self(self,r,(lo+hi)*.5,hi,depth-1);
                } else if (p.a!=p.d) edges.append(Edge{{p.a,p.d},int(runs.size()-1),lo,hi});
            };
            const int k=runs.last().parts.size();
            double from=0;
            while (hidden<shape.hiddenSegments.size()) {
                const auto [a,b]=shape.hiddenSegments.at(hidden);
                if (a>=offset+1) break;
                if (a>=offset) runs.last().cuts.append(k+a-offset);
                if (a>offset+from) flatten(flatten,s.slice(from,a-offset),k+from,k+a-offset,10);
                from=b-offset;
                if (from>1.) break;
                runs.last().cuts.append(k+from);
                ++hidden;
            }
            if (from<1.) flatten(flatten,s.slice(from,1.),k+from,k+1,10);
            runs.last().parts.append(s);
            ++offset;
            if (edges.size()>12000) return TooComplex;
        }
    }
    if (trace.points.size()*edges.size()>18000000) return TooComplex;
    auto t=[](const Edge &e,QPointF p) {
        const auto v=e.line.p2()-e.line.p1();
        return std::lerp(e.start,e.end,std::clamp(dot(v,p-e.line.p1())/squared(v),0.,1.));
    };
    auto bounds=[](const Edge &e){return QRectF(e.line.p1(),e.line.p2()).normalized().adjusted(-.001,-.001,.001,.001);};
    std::sort(edges.begin(),edges.end(),[&](auto &a,auto &b){return bounds(a).left()<bounds(b).left();});
    int budget=8000000;
    for (int i=0;i<edges.size();++i) {
        const auto &a=edges.at(i);
        auto &run=runs[a.contour];
        const auto box=bounds(a);
        for (int j=i+1;j<edges.size();++j) {
            const auto &b=edges.at(j);
            if (bounds(b).left()>box.right()) break;
            if (--budget<0) return TooComplex;
            if (!box.intersects(bounds(b))) continue;
            QPointF p;
            if (a.line.intersects(b.line,&p)!=QLineF::BoundedIntersection) continue;
            double x=t(a,p),y=t(b,p);
            if (a.contour==b.contour && (std::abs(x-y)<1.e-6 ||
                std::abs(x-y)>run.parts.size()-1.e-6)) continue;
            run.cuts.append(x);
            runs[b.contour].cuts.append(y);
        }
        const Capsule line(a.line.p1(),a.line.p2());
        const double radius=(trace.width+art.shapes.at(run.shape).width)*.5;
        for (int k=0;k<trace.points.size();++k) {
            const auto b=trace.points.at(k).position,c=trace.points.at(std::max(k-1,0)).position;
            QPointF p;
            if (a.line.intersects(QLineF(b,c),&p)==QLineF::BoundedIntersection) run.hits.append(t(a,p));
            else {
                const Capsule drag(c,b);
                for (auto pos:{b,drag.nearest(a.line.p1()),drag.nearest(a.line.p2())}) {
                    auto near=line.nearest(pos);
                    if (squared(near-pos)<=radius*radius) run.hits.append(t(a,near));
                }
            }
            if (run.hits.size()>100000) return TooComplex;
        }
    }
    VectorArt out;
    int runIndex=0;
    for (int i=0;i<art.shapes.size();++i) {
        auto shape=art.shapes.at(i);
        const int begin=runIndex;
        bool hit=false;
        while (runIndex<runs.size() && runs.at(runIndex).shape==i)
            hit|=!runs.at(runIndex++).hits.isEmpty();
        if (!hit) {out.shapes.append(shape);continue;}
        const bool mask=preserve || !shape.hiddenSegments.isEmpty();
        if (!mask && (shape.gradient || shape.fill.alpha())) {
            auto fill=shape;fill.width=0;fill.stroke=Qt::transparent;
            out.shapes.append(fill);
            shape.gradient.reset();shape.fill=Qt::transparent;
        }
        for (int j=begin;j<runIndex;++j) {
            auto &run=runs[j];
            if (run.parts.isEmpty()) continue;
            const int n=run.parts.size();
            const bool loop=run.parts.first().a==run.parts.last().d;
            if (loop) {
                for (auto &cut:run.cuts) if (cut>=n-1.e-6) cut=0;
            } else run.cuts.append(0);
            if (run.cuts.isEmpty()) run.cuts.append(0);
            std::sort(run.cuts.begin(),run.cuts.end());
            std::sort(run.hits.begin(),run.hits.end());
            run.cuts.append(loop ? run.cuts.first()+n : double(n));
            if (loop && !run.hits.isEmpty()) run.hits.append(run.hits.first()+n);
            QPainterPath piece;
            auto flush=[&] {
                if (!piece.isEmpty()) {shape.path=piece;out.shapes.append(shape);}
                piece={};
            };
            for (int k=1;k<run.cuts.size();++k) {
                const double l=run.cuts.at(k-1),h=run.cuts.at(k);
                if (h-l<1.e-6) continue;
                auto it=std::lower_bound(run.hits.cbegin(),run.hits.cend(),l-1.e-7);
                if (it!=run.hits.cend() && *it<=h+1.e-7) {
                    if (mask) {
                        shape.hiddenSegments.append({run.offset+l,run.offset+std::min(h,double(n))});
                        if (h>n) shape.hiddenSegments.append({double(run.offset),run.offset+h-n});
                        if (shape.hiddenSegments.size()>MaxVectorElements) return TooComplex;
                    }
                    flush();
                    continue;
                }
                if (mask) continue;
                for (int m=int(l);m<h;++m)
                    run.parts.at(m%n).append(piece,std::max(0.,l-m),std::min(1.,h-m));
            }
            flush();
        }
        if (mask) {
            consolidate(shape.hiddenSegments);
            out.shapes.append(shape);
        }
    }
    if (out==art) return Unchanged;
    if (!out.shapes.isEmpty() && !validVector(out)) return TooComplex;
    art=std::move(out);
    return Changed;
}

EraseResult trimPaths(VectorArt &art,const Stroke &trace) {
    return trimNetwork(art,trace,false);
}

EraseResult trimAnimatedPaths(Layer &layer,const Stroke &trace,int frame) {
    if (!layer.vectorArt) return EraseResult::Unchanged;
    auto pose=layer.vectorAt(frame);
    const auto result=trimNetwork(pose,trace,true);
    if (result==EraseResult::Changed)
        for (int i=0;i<pose.shapes.size();++i)
            layer.vectorArt->shapes[i].hiddenSegments=pose.shapes.at(i).hiddenSegments;
    return result;
}

bool pushPoints(VectorArt &art,const Stroke &trace,int first,const QImage &mask) {
    bool changed=false;
    for (int i=std::max(1,first);i<trace.points.size();++i) {
        const auto &a=trace.points.at(i-1),&b=trace.points.at(i);
        const double radius=.5*trace.width;
        if (radius<=0 || a.position==b.position) continue;
        const Capsule line(a.position,b.position);
        const auto box=QRectF(a.position,b.position).normalized().adjusted(-radius,-radius,radius,radius);
        for (auto &shape:art.shapes) {
            if (!shape.path.controlPointRect().adjusted(-.01,-.01,.01,.01).intersects(box)) continue;
            for (int j=0;j<shape.path.elementCount();++j) {
                const QPointF p=shape.path.elementAt(j);
                const auto near=line.nearest(p);
                const double d=squared(p-near)/(radius*radius);
                if (d>=1) continue;
                const auto px=p.toPoint();
                const double select=mask.isNull() ? 1. : mask.rect().contains(px) ? mask.constScanLine(px.y())[px.x()]/255. : 0.;
                const auto q=p+(b.position-near)*((1-d)*(1-d)*trace.color.alphaF()*select*
                    (trace.device=="mouse" ? 1. : a.pressure));
                if (q==p) continue;
                shape.path.setElementPositionAt(j,q.x(),q.y());
                changed=true;
            }
        }
    }
    return changed;
}

// A narrow outline creates separate contours for all bounded faces, even
// when the enclosing edges were drawn as different paths. A seed in the
// unbounded exterior has no containing contour. Preserve nested islands.
bool encloseRegion(VectorArt &art,QPointF seed,QColor color,bool merge) {
    // An existing closed figure takes precedence, including a repeated tap
    // with its current color. Only synthesize a face for a network of lines.
    for (const auto &s:std::as_const(art.shapes))
        if ((s.fill.alpha() || s.gradient) && s.path.contains(seed)) return false;
    QPainterPath lines;
    for (const auto &s:std::as_const(art.shapes))
        if (s.width>0 && (s.stroke.alpha() || s.strokeGradient)) lines.addPath(visibleStroke(s));
    return insertVectorFace(art,vectorFace(lines,seed),color,merge);
}

QPainterPath vectorFace(const QPainterPath &lines,QPointF seed) {
    if (lines.isEmpty() || lines.elementCount()>12000) return {};
    QPainterPathStroker stroker;
    stroker.setWidth(.125);
    stroker.setCapStyle(Qt::RoundCap);
    const auto walls=stroker.createStroke(lines).simplified();
    if (walls.contains(seed)) return {};
    QVector<QPainterPath> loops;
    double best=1.e30;
    QPainterPath face;
    for (const auto &poly:walls.toSubpathPolygons()) {
        QPainterPath loop;
        loop.addPolygon(poly);
        if (!loop.contains(seed)) {loops.append(loop);continue;}
        double area=0;
        for (int i=1;i<poly.size();++i) area+=poly.at(i-1).x()*poly.at(i).y()-poly.at(i-1).y()*poly.at(i).x();
        if (std::abs(area)<best) {best=std::abs(area);face=loop;}
    }
    if (face.isEmpty()) return {};
    for (const auto &loop:loops)
        if (face.boundingRect().contains(loop.boundingRect()) && face.contains(loop))
            face=face.subtracted(loop);
    if (face.isEmpty() || !face.contains(seed)) return {};
    return face;
}

bool insertVectorFace(VectorArt &art,const QPainterPath &face,QColor color,bool merge) {
    if (face.isEmpty()) return false;
    QPainterPathStroker stroker;
    stroker.setWidth(.5);
    VectorArt next=art;
    VectorShape shape;
    shape.path=face;shape.fill=color;shape.width=0;shape.stroke=Qt::transparent;
    for (int i=next.shapes.size()-1;i>=0;--i) {
        auto &s=next.shapes[i];
        if (s.gradient || s.width>0 || !s.fill.alpha()) continue;
        if (s.path==face) {
            if (s.fill==color) return false;
            s.fill=color;art=std::move(next);return true;
        }
        if (merge && s.fill==color && stroker.createStroke(shape.path).intersects(s.path)) {
            shape.path=shape.path.united(s.path);
            next.shapes.removeAt(i);
        }
    }
    next.shapes.prepend(shape);
    if (!validVector(next)) return false;
    art=std::move(next);
    return true;
}

bool recolorConnected(VectorArt &art,QPointF seed,QColor color) {
    for (int i=art.shapes.size()-1;i>=0;--i) {
        const auto &s=art.shapes.at(i);
        if (s.width<=0 || !s.stroke.alpha()) continue;
        QPainterPathStroker stroke;
        stroke.setWidth(s.width);stroke.setCapStyle(s.cap);stroke.setJoinStyle(s.join);
        auto ink=stroke.createStroke(visibleStroke(s));
        if (!ink.contains(seed)) continue;
        const auto original=s.stroke;
        if (color==original) return false;
        QVector<QPainterPath> pending{ink};
        art.shapes[i].stroke=color;
        while (!pending.isEmpty()) {
            const auto part=pending.takeLast();
            for (auto &other:art.shapes) {
                if (other.stroke!=original || !other.width ||
                    !other.path.controlPointRect().adjusted(-other.width,-other.width,other.width,other.width)
                        .intersects(part.boundingRect())) continue;
                stroke.setWidth(other.width);stroke.setCapStyle(other.cap);stroke.setJoinStyle(other.join);
                auto test=stroke.createStroke(visibleStroke(other));
                if (!test.intersects(part)) continue;
                other.stroke=color;
                pending.append(test);
            }
        }
        return true;
    }
    return false;
}

// Commit a deformed pose as sparse point keys. Keep the old position on the
// adjacent poses, including points which had no track yet. Updating an
// existing key retains its authored easing and custom curve.
static bool keyPose(Layer &layer,const VectorArt &before,const VectorArt &after,int frame,int firstFrame) {
    const auto frames=morphFrames(layer.morph);
    auto next=std::upper_bound(frames.cbegin(),frames.cend(),frame);
    auto prev=std::lower_bound(frames.cbegin(),frames.cend(),frame);
    const int anchor=prev==frames.cbegin()?firstFrame:*std::prev(prev);
    Morph keys=layer.morph;
    for (int i=0;i<after.shapes.size();++i) {
        const auto &path=after.shapes.at(i).path;
        const auto &original=before.shapes.at(i).path;
        for (int j=0;j<path.elementCount();++j) {
            const QPointF point=path.elementAt(j);
            if (point==QPointF(original.elementAt(j))) continue;
            const auto &source=layer.morph.value({i,j});
            auto &track=keys[{i,j}];
            auto support=[&](int f) {
                if (!track.contains(f)) {
                    auto key=source.isEmpty()?PointKey{original.elementAt(j)}:source.first();
                    if (!source.isEmpty()) {
                        auto upper=source.upperBound(f);
                        if (upper!=source.cbegin()) key=std::prev(upper).value();
                        key.value=pointAt(source,f);
                    }
                    track.insert(f,key);
                }
            };
            if (anchor<frame) support(anchor);
            if (next!=frames.cend()) support(*next);
            support(frame);
            track[frame].value=point;
        }
    }
    if (keys==layer.morph || !validMorph(*layer.vectorArt,keys)) return false;
    layer.morph=std::move(keys);
    return true;
}

bool pushAnimatedPoints(Layer &layer,const Stroke &trace,int frame,int firstFrame,const QImage &mask) {
    if (!layer.vectorArt) return false;
    if (layer.morph.isEmpty()) return pushPoints(*layer.vectorArt,trace,1,mask);
    const auto pose=layer.vectorAt(frame);
    auto pushed=pose;
    return pushPoints(pushed,trace,1,mask) && keyPose(layer,pose,pushed,frame,firstFrame);
}

bool moveAnimatedPoints(Layer &layer,const QPainterPath &area,QPointF delta,int frame,int firstFrame) {
    if (!layer.vectorArt || area.isEmpty() || delta.isNull()) return false;
    const auto pose=layer.vectorAt(frame);
    auto shifted=pose;
    return shiftRegion(shifted,area,delta,true,false) && keyPose(layer,pose,shifted,frame,firstFrame);
}

namespace {
// Intersect the editable centerline with the lasso boundary. The cubic's
// signed distance to an edge is itself a cubic. Isolate its roots between
// derivative extrema so even an S-curve crossing one edge three times can
// be split on the original Bézier without converting it to filled shapes.
void lassoCuts(const Segment &s,const Capsule &edge,QVector<double> &cuts) {
    auto distance=[&](QPointF point) {
        auto d=point-edge.a;
        return d.x()*edge.v.y()-d.y()*edge.v.x();
    };
    const double a=distance(s.a),d=distance(s.d);
    auto add=[&](double t) {
        if (t<=1.e-9 || t>=1.-1.e-9) return;
        const double p=dot(s.split(t).first.d-edge.a,edge.v)/edge.length2;
        if (p>=-1.e-8 && p<=1.+1.e-8) cuts.append(t);
    };
    if (!s.cubic) {
        if (d!=a) add(a/(a-d));
        return;
    }
    const double b=distance(s.b),c=distance(s.c);
    if (std::min({a,b,c,d})>=0 || std::max({a,b,c,d})<=0) return;
    const double A=d-3*c+3*b-a,B=2*(c-2*b+a),C=b-a;
    double span[4]={0,1};
    int count=2;
    auto extremum=[&](double t){if (t>0 && t<1) span[count++]=t;};
    if (std::abs(A)<1.e-12) {
        if (std::abs(B)>1.e-12) extremum(-C/B);
    } else if (const auto disc=B*B-4*A*C;disc>=0) {
        const auto root=std::sqrt(disc);
        extremum((-B-root)/(2*A));
        extremum((-B+root)/(2*A));
    }
    std::sort(span,span+count);
    auto at=[&](double t){return ((A*t+1.5*B)*t+3*C)*t+a;};
    for (int i=1;i<count;++i) {
        double lo=span[i-1],hi=span[i];
        const auto left=at(lo),right=at(hi);
        if (left==0) add(lo);
        if ((left>0)==(right>0)) continue;
        for (int k=0;k<38;++k) {
            const double mid=.5*(lo+hi);
            if ((at(mid)>0)==(left>0)) lo=mid;
            else hi=mid;
        }
        add(.5*(lo+hi));
    }
}

struct StrokePieces {
    struct Piece {QPainterPath path;bool inside;};
    QVector<Piece> pieces;
    bool selected=false;
    bool split(const QPainterPath &path,const QPainterPath &area,const QVector<Capsule> &edges,int &budget) {
        QVector<double> cuts;
        for (int i=0;i<path.elementCount();) {
            const int base=pieces.size();
            const QPointF start=path.elementAt(i++);
            for (;i<path.elementCount() && !path.elementAt(i).isMoveTo();++i) {
                const auto s=readSegment(path,i);
                if (edges.size()>budget) return false;
                budget-=edges.size();
                cuts={0.,1.};
                for (const auto &edge:edges) lassoCuts(s,edge,cuts);
                std::sort(cuts.begin(),cuts.end());
                double from=0;
                for (const double to:std::as_const(cuts)) {
                    if (to-from<1.e-8) continue;
                    const bool inside=area.contains(s.split((from+to)*.5).first.d);
                    selected|=inside;
                    if (pieces.size()==base || pieces.last().inside!=inside) {
                        if (pieces.size()>=MaxVectorShapes) return false;
                        pieces.append(Piece{{},inside});
                    }
                    s.append(pieces.last().path,from,to);
                    from=to;
                }
            }
            if (pieces.size()>base+1 && pieces[base].inside==pieces.last().inside &&
                pieces.last().path.currentPosition()==start) {
                auto tail=pieces.takeLast();
                tail.path.connectPath(pieces.at(base).path);
                pieces[base]=std::move(tail);
            }
        }
        return true;
    }
};
}

bool shiftRegion(VectorArt &art,const QPainterPath &area,QPointF delta,bool pointsOnly,bool remove) {
    if (area.isEmpty() || (!remove && delta.isNull())) return false;
    VectorArt result,moved;
    int budget=8'000'000;
    QVector<Capsule> edges;
    if (!pointsOnly || remove) {
        if (area.elementCount()>MaxVectorElements) return false;
        constexpr double resolution=16.;
        for (const auto &poly:area.toSubpathPolygons(QTransform::fromScale(resolution,resolution))) {
            if (poly.size()>MaxVectorElements-edges.size()) return false;
            for (int i=0;i<poly.size();++i) {
                const auto a=poly.at(i),b=poly.at((i+1)%poly.size());
                if (a!=b) edges.append(Capsule{a/resolution,b/resolution});
            }
        }
    }
    for (auto s:std::as_const(art.shapes)) {
        if (pointsOnly && !remove) {
            for (int i=0;i<s.path.elementCount();++i) {
                const QPointF p=s.path.elementAt(i);
                if (!area.contains(p)) continue;
                const auto q=p+delta;
                s.path.setElementPositionAt(i,q.x(),q.y());
            }
            result.shapes.append(s);
            continue;
        }
        auto move=[&](VectorShape part) {
            if (remove) return;
            part.path.translate(delta);
            if (part.gradient) {
                part.gradient->start+=delta;part.gradient->end+=delta;
            }
            if (part.strokeGradient) {
                part.strokeGradient->start+=delta;part.strokeGradient->end+=delta;
            }
            moved.shapes.append(part);
        };
        if (area.contains(s.path)) {move(s);continue;}
        if (!area.intersects(s.path) && !area.boundingRect().adjusted(-s.width,-s.width,s.width,s.width)
            .intersects(s.path.controlPointRect().adjusted(-.01,-.01,.01,.01))) {result.shapes.append(s);continue;}
        StrokePieces lines;
        const bool stroke=s.width>0 && (s.stroke.alpha() || s.strokeGradient);
        const bool fill=s.gradient || s.fill.alpha();
        if (stroke && !lines.split(s.path,area,edges,budget)) return false;
        const auto inside=fill?s.path.intersected(area):QPainterPath{};
        if (!lines.selected && inside.isEmpty()) {result.shapes.append(s);continue;}
        // Changing the segment count would attach reversible cuts to the
        // wrong handles. Point mode can still edit those paths.
        if (!s.hiddenSegments.isEmpty()) return false;
        if (fill) {
            auto part=s;
            part.width=0;
            part.stroke=Qt::transparent;
            part.strokeGradient.reset();
            const auto outside=s.path.subtracted(area);
            if (!outside.isEmpty()) {part.path=outside;result.shapes.append(part);}
            if (!inside.isEmpty()) {part.path=inside;move(part);}
        }
        if (stroke) {
            s.fill=Qt::transparent;
            s.gradient.reset();
            for (const auto &piece:std::as_const(lines.pieces)) {
                if (piece.path.isEmpty()) continue;
                s.path=piece.path;
                if (piece.inside) move(s);
                else result.shapes.append(s);
            }
        }
        if (result.shapes.size()+moved.shapes.size()>MaxVectorShapes) return false;
    }
    result.shapes+=moved.shapes;
    if ((!result.shapes.isEmpty() && !validVector(result)) || result==art) return false;
    art=std::move(result);return true;
}

static bool eraserSweep(const Stroke &trace,Cutter &cutter,QPainterPath &mask) {
    const double radius=trace.width*.5;
    const auto eraser=vectorStroke(trace,false);
    if (eraser.width==0) {
        const auto center=trace.points.first().position;
        cutter.add({center,center,center,center,false},radius);
        mask=eraser.path;
    } else {
        // The canvas previews the smoothed centerline, not the raw samples.
        // Only approximate that centerline, at subpixel precision.
        for (int i=1;i<eraser.path.elementCount();++i)
            if (!cutter.add(readSegment(eraser.path,i),radius)) return false;
        QPainterPathStroker stroke;
        stroke.setWidth(trace.width);
        stroke.setCapStyle(Qt::RoundCap);
        stroke.setJoinStyle(Qt::RoundJoin);
        mask=stroke.createStroke(eraser.path);
    }
    return true;
}

EraseResult cutAnimatedStroke(VectorShape &shape,const QPainterPath &pose,const Stroke &trace) {
    if (trace.points.isEmpty() || shape.width<=0 || !(shape.strokeGradient || shape.stroke.alpha()))
        return EraseResult::Unchanged;
    if (!(trace.width>0 && trace.width<=MaxBrushSize) || trace.points.size()>10000)
        return EraseResult::TooComplex;
    Cutter cutter;
    QPainterPath mask;
    if (!eraserSweep(trace,cutter,mask)) return EraseResult::TooComplex;
    auto posed=shape;
    posed.path=pose;
    QVector<QPainterPath> pieces;
    bool changed=false;
    if (!cutter.splitStroke(posed,trace.width*.5,pieces,changed,false,&posed.hiddenSegments))
        return EraseResult::TooComplex;
    if (!changed) return EraseResult::Unchanged;
    consolidate(posed.hiddenSegments);
    if (shape.hiddenSegments==posed.hiddenSegments) return EraseResult::Unchanged;
    shape.hiddenSegments=std::move(posed.hiddenSegments);
    return EraseResult::Changed;
}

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

    Cutter cutter;
    QPainterPath mask;
    if (!eraserSweep(trace,cutter,mask)) return TooComplex;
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
        const bool outline=shape.width>0 && (shape.stroke.alpha() || shape.strokeGradient);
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
                fill.strokeGradient.reset();
                fill.width=0;
            }
            if (cutFill) {
                if (cutter.sweep.size()==1 && cutter.sweep.first().length2==0 && canPunch(shape.path,mask))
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
