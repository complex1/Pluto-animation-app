#include "vector_segment.h"
#include "path_erase.h"
#include "model.h"
#include <QConicalGradient>
#include <QJsonArray>
#include <QLinearGradient>
#include <QRadialGradient>
#include <cmath>

namespace cel {
namespace {
bool pointOK(QPointF p) {
    return std::abs(p.x())<=131072 && std::abs(p.y())<=131072;
}
bool validShape(const VectorShape &s) {
    if (s.path.isEmpty() || !s.fill.isValid() || !s.stroke.isValid() ||
        !(s.width>=0 && s.width<=MaxBrushSize) ||
        (s.cap!=Qt::RoundCap && s.cap!=Qt::SquareCap && s.cap!=Qt::FlatCap) ||
        (s.join!=Qt::RoundJoin && s.join!=Qt::BevelJoin && s.join!=Qt::MiterJoin && s.join!=Qt::SvgMiterJoin))
        return false;
    if (s.alignment<0 || s.alignment>2 || !validStyle(s.trimStart,100) ||
        !validStyle(s.trimEnd,100) || !validStyle(s.corners,4096)) return false;
    if (!s.hiddenSegments.isEmpty()) {
        int count=0;
        for (int i=0;i<s.path.elementCount();++i) {
            const auto e=s.path.elementAt(i);
            if (e.isCurveTo() || e.isLineTo()) ++count;
        }
        double previous=-1;
        for (const auto &[a,b]:s.hiddenSegments) {
            if (!(a>=0 && a>previous && b>a && b<=count)) return false;
            previous=b;
        }
    }
    for (auto ptr:{&s.gradient,&s.strokeGradient}) if (*ptr) {
        const auto &g=**ptr;
        if (!pointOK(g.start) || !pointOK(g.end) || g.start==g.end ||
            !g.first.isValid() || !g.last.isValid()) return false;
        if (g.stops.size()>MaxGradientStops-2 ||
            (g.conical && (g.radial || g.spread!=QGradient::PadSpread)) ||
            (g.spread!=QGradient::PadSpread && g.spread!=QGradient::ReflectSpread &&
             g.spread!=QGradient::RepeatSpread)) return false;
        double previous=0;
        for (const auto &[offset,color] : g.stops) {
            if (!(offset>previous && offset<1.) || !color.isValid()) return false;
            previous=offset;
        }
    }
    for (int i=0;i<s.path.elementCount();++i)
        if (!pointOK(s.path.elementAt(i))) return false;
    return true;
}
QBrush brush(const VectorShape &shape,bool stroke=false) {
    const auto &gradient=stroke ? shape.strokeGradient : shape.gradient;
    if (!gradient) return stroke ? shape.stroke : shape.fill;
    const auto &g=*gradient;
    auto colors=[&](QGradient &grad) {
        grad.setStops(g.colors());
        grad.setSpread(g.spread);
        return QBrush(grad);
    };
    if (g.conical) {
        QConicalGradient grad(g.start,QLineF(g.start,g.end).angle());
        return colors(grad);
    }
    if (g.radial) {
        QRadialGradient grad(g.start,QLineF(g.start,g.end).length());
        return colors(grad);
    }
    QLinearGradient grad(g.start,g.end);
    return colors(grad);
}
QPainterPath prefix(const QPainterPath &path,double progress) {
#if QT_VERSION >= QT_VERSION_CHECK(6,10,0)
    return path.trimmed(0,progress);
#else
    // Older Qt releases lack trimmed(). Cut a single segment at the target
    // arc length and preserve all previous cubic control points and subpaths.
    QPainterPath part;
    double remaining=progress*path.length();
    for (int i=0;i<path.elementCount();++i) {
        auto e=path.elementAt(i);
        if (e.isMoveTo()) {part.moveTo(e);continue;}
        const QPointF a=part.currentPosition(),b=e;
        if (e.isLineTo()) {
            const QLineF line(a,b);
            if (line.length()>remaining) {
                part.lineTo(line.pointAt(remaining/line.length()));
                break;
            }
            remaining-=line.length();
            part.lineTo(b);
        } else if (e.isCurveTo() && i+2<path.elementCount()) {
            const QPointF c=path.elementAt(++i),d=path.elementAt(++i);
            QPainterPath segment(a);
            segment.cubicTo(b,c,d);
            const double length=segment.length();
            if (length>remaining) {
                const double t=segment.percentAtLength(remaining);
                auto lerp=[&](QPointF x,QPointF y){return x+(y-x)*t;};
                const auto p=lerp(a,b),q=lerp(b,c),r=lerp(c,d);
                part.cubicTo(p,lerp(p,q),lerp(lerp(p,q),lerp(q,r)));
                break;
            }
            remaining-=length;
            part.cubicTo(b,c,d);
        }
    }
    return part;
#endif
}
QJsonArray color(QColor value) {
    const auto rgba=value.rgba64();
    return {int(rgba.red()),int(rgba.green()),int(rgba.blue()),int(rgba.alpha())};
}
QColor readColor(const QJsonValue &value) {
    const auto rgba=value.toArray();
    if (rgba.size()!=4) return {};
    for (auto n : rgba) if (n.toInt(-1)<0 || n.toInt()>65535) return {};
    return QColor::fromRgba64(rgba[0].toInt(),rgba[1].toInt(),rgba[2].toInt(),rgba[3].toInt());
}
}

VectorShape vectorStroke(const Stroke &stroke,bool pressure) {
    VectorShape shape;
    if (stroke.points.isEmpty()) return shape;
    // Skip near-duplicate samples, including zero pressure pen-up events.
    QVector<QPointF> points;
    QVector<double> radius;
    const auto &samples=stroke.points;
    for (int i=0;i<samples.size();++i) {
        const auto &s=samples[i];
        if (!points.isEmpty() && QLineF(points.last(),s.position).length()<.45) continue;
        points.append(s.position);
        radius.append(.5*stroke.width*(pressure ?
            std::max(.03,stroke.brush.pressureAt(std::pow(std::clamp(s.pressure,0.,1.),stroke.pressureExponent))) : 1.));
    }
    auto &path=shape.path;
    if (pressure || points.size()==1) {
        shape.fill=stroke.color;
        shape.stroke=Qt::transparent;
        shape.width=0;
        path.setFillRule(Qt::WindingFill);
        if (points.size()==1) {
            path.addEllipse(points.first(),radius.first(),radius.first());
            return shape;
        }
        // Offset the two sides independently using the local stroke normal.
        auto normal=[&](int i) {
            const auto delta=points[std::min(i+1,int(points.size())-1)]-points[std::max(i-1,0)];
            const auto n=std::hypot(delta.x(),delta.y());
            return n>0 ? QPointF(-delta.y(),delta.x())/n : QPointF(0,1);
        };
        path.moveTo(points[0]+normal(0)*radius[0]);
        for (int i=1;i<points.size();++i) path.lineTo(points[i]+normal(i)*radius[i]);
        const int end=int(points.size())-1;
        auto cap=[&](int i,double side) {
            const auto n=normal(i)*radius[i]*side;
            const auto t=QPointF(n.y(),-n.x());
            path.cubicTo(points[i]+n+t*1.333333,points[i]-n+t*1.333333,points[i]-n);
        };
        cap(end,1);
        for (int i=end-1;i>=0;--i) path.lineTo(points[i]-normal(i)*radius[i]);
        cap(0,-1);
        path.closeSubpath();
    } else {
        shape.stroke=stroke.color;
        shape.width=stroke.width;
        path.moveTo(points[0]);
        for (int i=1;i+1<points.size();++i)
            path.quadTo(points[i],(points[i]+points[i+1])*.5);
        path.lineTo(points.last());
    }
    return shape;
}

QPainterPath wholePathSweep(const Stroke &stroke) {
    if (stroke.points.isEmpty()) return {};
    const auto eraser=vectorStroke(stroke,false);
    QPainterPathStroker stroker;
    stroker.setCapStyle(Qt::RoundCap);
    stroker.setJoinStyle(Qt::RoundJoin);
    stroker.setWidth(stroke.width);
    return eraser.width ? stroker.createStroke(eraser.path) : eraser.path;
}

bool wholePathHit(const QPainterPath &mask,const VectorShape &shape) {
    const auto pad=shape.width*2+.01;
    if (!mask.controlPointRect().intersects(shape.path.controlPointRect().adjusted(-pad,-pad,pad,pad))) return false;
    if ((shape.fill.alpha() || shape.gradient) && mask.intersects(shape.path)) return true;
    if ((!shape.stroke.alpha() && !shape.strokeGradient) || !shape.width) return false;
    QPainterPathStroker stroker;
    stroker.setWidth(shape.width);
    stroker.setCapStyle(shape.cap);
    stroker.setJoinStyle(shape.join);
    return mask.intersects(stroker.createStroke(visibleStroke(shape)));
}

bool erasePaths(VectorArt &art,const Stroke &stroke) {
    const auto mask=wholePathSweep(stroke);
    return !mask.isEmpty() && art.shapes.removeIf([&](const VectorShape &shape){
        return wholePathHit(mask,shape);
    })>0;
}

bool fillPathAt(VectorArt &art,QPointF point,QColor color) {
    for (auto it=art.shapes.rbegin();it!=art.shapes.rend();++it) {
        if (!it->path.contains(point)) continue;
        // Qt implicitly closes an open polyline for contains(). Only use
        // that convention for a shape which already has a visible fill.
        if (!it->fill.alpha() && !it->gradient) {
            if (!it->hiddenSegments.isEmpty()) continue;
            QPointF start;
            bool closed=true;
            for (int i=0;i<it->path.elementCount();++i) {
                const auto e=it->path.elementAt(i);
                if (e.isMoveTo()) {
                    if (i && QPointF(it->path.elementAt(i-1))!=start) {closed=false;break;}
                    start=e;
                }
            }
            if (!closed || it->path.currentPosition()!=start) continue;
        }
        if (!it->gradient && it->fill==color) return false;
        it->gradient.reset();
        it->fill=color;
        return true;
    }
    return false;
}

double Reveal::at(int frame) const {
    if (frame<start) return reverse ? 1. : 0.;
    double u=duration<2 ? 1. : std::min(1.,double(frame-start)/(duration-1));
    if (smooth) u=u*u*(3.-2.*u);
    return reverse ? 1.-u : u;
}
bool validVector(const VectorArt &art) {
    if (art.shapes.isEmpty() || art.shapes.size()>MaxVectorShapes) return false;
    int remaining=MaxVectorElements;
    for (const auto &shape : art.shapes) {
        remaining-=shape.path.elementCount()+shape.hiddenSegments.size();
        if (remaining<0 || !validShape(shape)) return false;
    }
    return true;
}
QRectF vectorBounds(const VectorArt &art) {
    QRectF bounds;
    for (const auto &s : art.shapes) {
        const double pad=1.+s.width*((s.join==Qt::MiterJoin || s.join==Qt::SvgMiterJoin) ? 2. : 1.);
        bounds |= s.path.controlPointRect().adjusted(-pad,-pad,pad,pad);
    }
    return bounds;
}
// Corners trim the adjacent segments by arc length at render time.
// A G1 join (such as an ellipse handle) is already smooth, so leave it
// intact. At a corner, join the two trimmed tangents with a short cubic.
QPainterPath roundedPath(const QPainterPath &path,double radius) {
    if (radius<=0 || path.isEmpty()) return path;
    using path_geometry::Segment;
    auto unit=[](QPointF v) {
        const auto len=std::hypot(v.x(),v.y());
        return len>1.e-9 ? v/len : QPointF{};
    };
    auto tangent=[&](const Segment &s,bool start) {
        if (s.cubic) {
            auto v=unit(start?s.b-s.a:s.d-s.c);
            if (v.isNull()) v=unit(start?s.c-s.a:s.d-s.b);
            if (!v.isNull()) return v;
        }
        return unit(s.d-s.a);
    };
    bool changed=false;
    QPainterPath out;
    out.setFillRule(path.fillRule());
    QVector<Segment> edges;
    for (int i=0;i<path.elementCount();) {
        edges.clear();
        ++i; // MoveTo
        for (;i<path.elementCount() && !path.elementAt(i).isMoveTo();++i)
            edges.append(path_geometry::readSegment(path,i));
        const int n=edges.size();
        if (!n) continue;
        const bool closed=edges.constFirst().a==edges.constLast().d;
        QVector<bool> round(n+1,false);
        for (int j=closed?0:1;j<n;++j) {
            const auto in=tangent(edges.at((j+n-1)%n),false),next=tangent(edges.at(j),true);
            round[j]=!in.isNull() && !next.isNull() && QPointF::dotProduct(in,next)<.999999;
            changed|=round.at(j);
        }
        round[n]=round.at(0);
        auto shorten=[&](const Segment &s,int j) {
            if (!(round.at(j) || round.at(j+1))) return s;
            if (!s.cubic) {
                const double length=QLineF(s.a,s.d).length();
                if (length<1.e-8) return s;
                const double t=std::min(radius/length,.5);
                return s.slice(round.at(j)?t:0.,round.at(j+1)?1.-t:1.);
            }
            QPainterPath part;
            s.append(part);
            const auto length=part.length();
            if (length<1.e-8) return s;
            const double span=std::min(radius,length*.5);
            const double lo=round.at(j)?part.percentAtLength(span):0.;
            const double hi=round.at(j+1)?part.percentAtLength(length-span):1.;
            return s.slice(lo,hi);
        };
        auto bridge=[&](const Segment &left,const Segment &right,QPointF vertex) {
            if (!left.cubic && !right.cubic) out.quadTo(vertex,right.a);
            else {
                const auto a=left.d+tangent(left,false)*(QLineF(vertex,left.d).length()*2./3.);
                const auto b=right.a-tangent(right,true)*(QLineF(vertex,right.a).length()*2./3.);
                out.cubicTo(a,b,right.a);
            }
        };
        auto prev=shorten(edges.first(),0);
        const auto start=prev;
        out.moveTo(start.a);
        prev.append(out);
        for (int j=1;j<n;++j) {
            const auto current=shorten(edges.at(j),j);
            if (round.at(j)) bridge(prev,current,edges.at(j).a);
            current.append(out);
            prev=current;
        }
        if (closed) {
            if (round.at(0)) bridge(prev,start,edges.at(0).a);
            out.closeSubpath();
        }
    }
    return changed?out:path;
}

// Map stored intervals back to a posed path. An erased section follows its
// original handles when those handles are animated, including on cubics.
static QPainterPath cutStroke(const VectorShape &shape) {
    if (shape.hiddenSegments.isEmpty()) return shape.path;
    QPainterPath line;
    line.setFillRule(shape.path.fillRule());
    int offset=0,k=0;
    bool detached=true;
    for (int i=0;i<shape.path.elementCount();++i) {
        if (shape.path.elementAt(i).isMoveTo()) { detached=true;continue; }
        const auto segment=path_geometry::readSegment(shape.path,i);
        auto draw=[&](double from,double to) {
            if (to<=from) return;
            auto slice=segment.slice(from,to);
            if (detached) line.moveTo(slice.a);
            slice.append(line);
            detached=false;
        };
        double from=0;
        while (k<shape.hiddenSegments.size()) {
            const auto [a,b]=shape.hiddenSegments.at(k);
            if (a>=offset+1) break;
            draw(from,a-offset);
            detached=true;
            from=b-offset;
            if (from>1) break;
            ++k;
        }
        draw(from,1.);
        ++offset;
    }
    return line;
}

static QPainterPath styledStroke(const VectorShape &s,QPainterPath line,int frame,double progress) {
    const double start=s.trimStart.value(frame)*.01,end=std::min(progress,s.trimEnd.value(frame)*.01);
    if (end<=start || line.isEmpty()) return {};
    if (end<1) line=prefix(line,end);
    if (start>0) line=prefix(line.toReversed(),1.-start/end).toReversed();
    return line;
}

QPainterPath visibleStroke(const VectorShape &shape,int frame,double progress) {
    return styledStroke(shape,roundedPath(cutStroke(shape),shape.corners.value(frame)),frame,progress);
}

void drawVector(QPainter &p,const VectorArt &art,double progress,int frame) {
    if (progress<=0) return;
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    const double opacity=p.opacity();
    const QRectF tile=p.deviceTransform().inverted().mapRect(QRectF(0,0,p.device()->width(),p.device()->height()));
    for (const auto &s : art.shapes) {
        const double pad=2+2*s.width;
        if (!tile.intersects(s.path.controlPointRect().adjusted(-pad,-pad,pad,pad))) continue;
        // Reveal each outline by its own arc length. Fade the original fill
        // without closing an unfinished contour across its interior.
        const bool outline=(s.strokeGradient || s.stroke.alpha()) && s.width>0;
        const auto path=roundedPath(s.path,s.corners.value(frame));
        const bool filled=s.gradient || s.fill.alpha();
        if (filled) {
            if (progress<1) p.setOpacity(opacity*progress);
            p.fillPath(path,brush(s));
            if (progress<1) p.setOpacity(opacity);
        }
        if (outline) {
            const auto line=s.hiddenSegments.isEmpty()?styledStroke(s,path,frame,progress):visibleStroke(s,frame,progress);
            if (line.isEmpty()) continue;
            const bool aligned=s.alignment && path.currentPosition()==QPointF(path.elementAt(0));
            if (aligned) {
                QPainterPathStroker pen;
                pen.setWidth(2*s.width);pen.setCapStyle(s.cap);pen.setJoinStyle(s.join);
                const auto area=pen.createStroke(line);
                p.fillPath(s.alignment==1 ? area.intersected(path) : area.subtracted(path),brush(s,true));
            } else p.strokePath(line,QPen(brush(s,true),s.width,Qt::SolidLine,s.cap,s.join));
        }
    }
    p.restore();
}

QJsonObject encodeVector(const VectorArt &art) {
    QJsonArray shapes;
    for (const auto &s : art.shapes) {
        QJsonArray parts;
        for (int i=0;i<s.path.elementCount();++i) {
            const auto e=s.path.elementAt(i);
            if (e.isCurveTo()) {
                const auto c=s.path.elementAt(++i),d=s.path.elementAt(++i);
                parts.append(QJsonArray{2,e.x,e.y,c.x,c.y,d.x,d.y});
            } else parts.append(QJsonArray{e.isMoveTo() ? 0 : 1,e.x,e.y});
        }
        QJsonObject data{{"path",parts},{"winding",s.path.fillRule()==Qt::WindingFill},
            {"fill",color(s.fill)},{"stroke",color(s.stroke)},{"width",s.width},
            {"cap",int(s.cap)},{"join",int(s.join)}};
        if (s.alignment) data["alignment"]=s.alignment;
        if (!s.hiddenSegments.isEmpty()) {
            QJsonArray cuts;
            for (const auto &[a,b]:s.hiddenSegments) cuts.append(QJsonArray{a,b});
            data["cuts"]=cuts;
        }
        if (s.trimStart!=Track{}) data["trimStart"]=encodeStyle(s.trimStart);
        if (s.trimEnd!=Track{100,{}}) data["trimEnd"]=encodeStyle(s.trimEnd);
        if (s.corners!=Track{}) data["corners"]=encodeStyle(s.corners);
        for (auto ptr:{&s.gradient,&s.strokeGradient}) if (*ptr) {
            const auto &g=**ptr;
            QJsonArray values{g.radial,g.start.x(),g.start.y(),g.end.x(),g.end.y(),
                              color(g.first),color(g.last)};
            if (!g.stops.isEmpty() || g.spread!=QGradient::PadSpread || g.conical) {
                QJsonArray stops;
                for (const auto &[offset,c] : g.stops) stops.append(QJsonArray{offset,color(c)});
                values.append(stops);
                values.append(int(g.spread));
                values.append(g.conical);
            }
            data.insert(ptr==&s.gradient ? "gradient" : "strokeGradient",values);
        }
        shapes.append(data);
    }
    return {{"shapes",shapes}};
}
std::optional<VectorArt> decodeVector(const QJsonObject &data) {
    VectorArt art;
    const auto list=data["shapes"].toArray();
    if (list.size()>MaxVectorShapes) return {};
    int remaining=MaxVectorElements;
    for (const auto value : list) {
        const auto entry=value.toObject();
        const auto parts=entry["path"].toArray();
        if (parts.isEmpty() || parts.size()>remaining || !entry["winding"].isBool()) return {};
        VectorShape s;
        s.path.setFillRule(entry["winding"].toBool() ? Qt::WindingFill : Qt::OddEvenFill);
        s.fill=readColor(entry["fill"]);
        s.stroke=readColor(entry["stroke"]);
        s.width=entry["width"].toDouble(-1);
        const int cap=entry["cap"].toInt(-1),join=entry["join"].toInt(-1);
        if (cap<0 || cap>int(Qt::RoundCap) || join<0 || join>int(Qt::SvgMiterJoin)) return {};
        s.cap=Qt::PenCapStyle(cap);
        s.join=Qt::PenJoinStyle(join);
        if (entry.contains("alignment")) s.alignment=entry["alignment"].toInt(-1);
        if (entry.contains("cuts")) {
            const auto cuts=entry["cuts"].toArray();
            if (cuts.isEmpty() || cuts.size()>remaining) return {};
            remaining-=cuts.size();
            for (const auto value:cuts) {
                const auto pair=value.toArray();
                if (pair.size()!=2 || !pair[0].isDouble() || !pair[1].isDouble()) return {};
                s.hiddenSegments.append({pair[0].toDouble(),pair[1].toDouble()});
            }
        }
        if (!readStyle(entry["trimStart"],s.trimStart) || !readStyle(entry["trimEnd"],s.trimEnd) ||
            !readStyle(entry["corners"],s.corners,4096)) return {};
        for (auto name:{QString("gradient"),QString("strokeGradient")}) if (entry.contains(name)) {
            auto &gradient=name=="gradient" ? s.gradient : s.strokeGradient;
            const auto g=entry[name].toArray();
            if ((g.size()!=7 && g.size()!=10) || !g[0].isBool()) return {};
            for (int i=1;i<5;++i) if (!g[i].isDouble()) return {};
            gradient=Gradient{g[0].toBool(),{g[1].toDouble(),g[2].toDouble()},{g[3].toDouble(),g[4].toDouble()},
                                readColor(g[5]),readColor(g[6])};
            if (g.size()==10) {
                const auto stops=g[7].toArray();
                const int spread=g[8].toInt(-1);
                if (!g[7].isArray() || stops.size()>MaxGradientStops-2 || !g[9].isBool() ||
                    spread<0 || spread>QGradient::RepeatSpread) return {};
                gradient->spread=QGradient::Spread(spread);
                gradient->conical=g[9].toBool();
                for (const auto &stop : stops) {
                    const auto pair=stop.toArray();
                    if (pair.size()!=2 || !pair[0].isDouble()) return {};
                    gradient->stops.append({pair[0].toDouble(),readColor(pair[1])});
                }
            }
        }
        bool first=true;
        for (const auto part : parts) {
            const auto p=part.toArray();
            const int type=p.at(0).toInt(-1);
            if (type<0 || type>2 || (first && type!=0) || p.size()!=(type==2 ? 7 : 3)) return {};
            remaining-=type==2 ? 3 : 1;
            if (remaining<0) return {};
            for (int j=1;j<p.size();++j)
                if (!p[j].isDouble() || std::abs(p[j].toDouble())>131072) return {};
            if (type==0) s.path.moveTo(p[1].toDouble(),p[2].toDouble());
            if (type==1) s.path.lineTo(p[1].toDouble(),p[2].toDouble());
            if (type==2) s.path.cubicTo(p[1].toDouble(),p[2].toDouble(),p[3].toDouble(),
                                       p[4].toDouble(),p[5].toDouble(),p[6].toDouble());
            first=false;
        }
        art.shapes.append(std::move(s));
    }
    if (!data["shapes"].isArray() || (!list.isEmpty() && !validVector(art))) return {};
    return art;
}
} // namespace cel
