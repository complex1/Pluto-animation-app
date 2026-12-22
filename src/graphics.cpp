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
    if (s.gradient) {
        const auto &g=*s.gradient;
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
QBrush brush(const VectorShape &shape) {
    if (!shape.gradient) return shape.fill;
    const auto &g=*shape.gradient;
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
            std::max(.03,std::pow(std::clamp(s.pressure,0.,1.),stroke.pressureExponent)) : 1.));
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

bool erasePaths(VectorArt &art,const Stroke &stroke) {
    if (stroke.points.isEmpty()) return false;
    const auto eraser=vectorStroke(stroke,false);
    QPainterPathStroker stroker;
    stroker.setCapStyle(Qt::RoundCap);
    stroker.setJoinStyle(Qt::RoundJoin);
    stroker.setWidth(stroke.width);
    const auto mask=eraser.width ? stroker.createStroke(eraser.path) : eraser.path;
    return art.shapes.removeIf([&](const VectorShape &shape){
        if ((shape.fill.alpha() || shape.gradient) && mask.intersects(shape.path)) return true;
        if (!shape.stroke.alpha() || !shape.width) return false;
        stroker.setWidth(shape.width);
        stroker.setCapStyle(shape.cap);
        stroker.setJoinStyle(shape.join);
        return mask.intersects(stroker.createStroke(shape.path));
    })>0;
}

bool fillPathAt(VectorArt &art,QPointF point,QColor color) {
    for (auto it=art.shapes.rbegin();it!=art.shapes.rend();++it) {
        if (!it->path.contains(point)) continue;
        // Qt implicitly closes an open polyline for contains(). Only use
        // that convention for a shape which already has a visible fill.
        if (!it->fill.alpha() && !it->gradient) {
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
        remaining-=shape.path.elementCount();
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
void drawVector(QPainter &p,const VectorArt &art,double progress) {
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
        const bool outline=s.stroke.alpha() && s.width>0;
        const bool filled=s.gradient || s.fill.alpha();
        if (filled) {
            if (progress<1) p.setOpacity(opacity*progress);
            p.fillPath(s.path,brush(s));
            if (progress<1) p.setOpacity(opacity);
        }
        if (outline) {
            QPen pen(s.stroke,s.width,Qt::SolidLine,s.cap,s.join);
            p.strokePath(progress>=1 ? s.path : prefix(s.path,progress),pen);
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
        if (s.gradient) {
            const auto &g=*s.gradient;
            QJsonArray values{g.radial,g.start.x(),g.start.y(),g.end.x(),g.end.y(),
                              color(g.first),color(g.last)};
            if (!g.stops.isEmpty() || g.spread!=QGradient::PadSpread || g.conical) {
                QJsonArray stops;
                for (const auto &[offset,c] : g.stops) stops.append(QJsonArray{offset,color(c)});
                values.append(stops);
                values.append(int(g.spread));
                values.append(g.conical);
            }
            data.insert("gradient",values);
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
        if (entry.contains("gradient")) {
            const auto g=entry["gradient"].toArray();
            if ((g.size()!=7 && g.size()!=10) || !g[0].isBool()) return {};
            for (int i=1;i<5;++i) if (!g[i].isDouble()) return {};
            s.gradient=Gradient{g[0].toBool(),{g[1].toDouble(),g[2].toDouble()},{g[3].toDouble(),g[4].toDouble()},
                                readColor(g[5]),readColor(g[6])};
            if (g.size()==10) {
                const auto stops=g[7].toArray();
                const int spread=g[8].toInt(-1);
                if (!g[7].isArray() || stops.size()>MaxGradientStops-2 || !g[9].isBool() ||
                    spread<0 || spread>QGradient::RepeatSpread) return {};
                s.gradient->spread=QGradient::Spread(spread);
                s.gradient->conical=g[9].toBool();
                for (const auto &stop : stops) {
                    const auto pair=stop.toArray();
                    if (pair.size()!=2 || !pair[0].isDouble()) return {};
                    s.gradient->stops.append({pair[0].toDouble(),readColor(pair[1])});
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
