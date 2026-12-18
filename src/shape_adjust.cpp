#include "shape_adjust.h"
#include "ui_theme.h"
#include <algorithm>
#include <cmath>
#include <numbers>

namespace cel {
namespace {
double angle(QPointF v) {return std::atan2(v.y(),v.x())*180/std::numbers::pi;}
double length(QPointF v) {return std::hypot(v.x(),v.y());}
QTransform turn(double degrees) {return QTransform().rotate(degrees);}
QTransform around(QPointF fixed,double rotation,double x,double y) {
    QTransform t;
    t.translate(fixed.x(),fixed.y());
    t.rotate(rotation);
    t.scale(x,y);
    t.rotate(-rotation);
    t.translate(-fixed.x(),-fixed.y());
    return t;
}
QPolygonF corners(QRectF b) {return {b.topLeft(),b.topRight(),b.bottomRight(),b.bottomLeft()};}
bool usable(const QPainterPath &path) {
    const auto b=path.boundingRect();
    constexpr double limit=MaxCanvasDimension*3.;
    return (b.width()>1 || b.height()>1) && b.left()>=-limit && b.top()>=-limit &&
           b.bottom()<=limit && b.right()<=limit;
}
}
bool ShapeAdjust::boxShape() const {
    return kind()==AssistKind::Rectangle || kind()==AssistKind::Ellipse;
}
bool ShapeAdjust::closed() const {return boxShape() || kind()==AssistKind::Polygon;}
ShapeAdjust::ShapeAdjust(QPolygonF input,AssistedShape fit,QPointF pointer):
    raw(std::move(input)),shape(std::move(fit)),drag(Hold),start(pointer),base(shape.path) {
    findOrientation();
    startAngle=orientation;
    pivot=closed() ? base.boundingRect().center() : base.elementAt(0);
}
void ShapeAdjust::findOrientation() {
    orientation=0;
    const auto &p=shape.path;
    if (kind()==AssistKind::Line) {
        orientation=std::remainder(angle(QPointF(p.elementAt(1))-QPointF(p.elementAt(0))),180.);
        return;
    }
    if (kind()==AssistKind::Rectangle) {
        orientation=angle(QPointF(p.elementAt(1))-QPointF(p.elementAt(0)));
    } else if (kind()==AssistKind::Ellipse) {
        // The axes of a rotated ellipse diagonalize the covariance of
        // evenly spaced points around its perimeter.
        const auto center=p.boundingRect().center();
        const auto outline=p.toSubpathPolygons(QTransform::fromScale(3,3)).value(0);
        double xx=0,yy=0,xy=0;
        for (int i=1;i<outline.size();++i) {
            const auto q=(outline[i]+outline[i-1])/6.-center;
            const double weight=length(outline[i]-outline[i-1]);
            xx+=q.x()*q.x()*weight;yy+=q.y()*q.y()*weight;xy+=q.x()*q.y()*weight;
        }
        if (std::hypot(xx-yy,2*xy)>.015*(xx+yy)) orientation=angle({xx-yy,2*xy})*.5;
    }
    orientation=std::remainder(orientation,90.);
}
bool ShapeAdjust::choose(AssistKind type) {
    if (type==kind()) return false;
    const auto candidate=fitShape(raw,type);
    if (!candidate || !usable(candidate->path)) return false;
    shape=*candidate;
    drag=Idle;
    findOrientation();
    return true;
}
bool ShapeAdjust::makeEqual() {
    if (!boxShape()) return false;
    const auto b=turn(-orientation).map(shape.path).boundingRect();
    if (b.width()<1 || b.height()<1) return false;
    const double size=(b.width()+b.height())*.5;
    const auto t=around(shape.path.boundingRect().center(),orientation,size/b.width(),size/b.height());
    const auto result=t.map(shape.path);
    if (!usable(result)) return false;
    shape.path=result;
    return true;
}
QVector<ShapeAdjust::Handle> ShapeAdjust::handles(const QTransform &view) const {
    QVector<Handle> out;
    const auto axis=turn(-orientation);
    const auto frame=axis.map(shape.path).boundingRect();
    const auto map=turn(orientation)*view;
    if (boxShape()) {
        const auto points=corners(frame);
        for (int i=0;i<4;++i) out.append({map.map(points.at(i)),Corner,i});
    } else {
        const int count=shape.path.elementCount()-(closed() ? 1 : 0);
        for (int i=0;i<count;++i) out.append({view.map(QPointF(shape.path.elementAt(i))),Node,i});
    }
    const auto top=map.map(QPointF(frame.center().x(),frame.top()));
    const auto normal=map.map(QPointF(0,-1))-map.map(QPointF(0,0));
    out.append({top+normal*(30./std::max(.0001,length(normal))),Turn});
    return out;
}
bool ShapeAdjust::press(QPointF screen,const QTransform &view) {
    if (drag!=Idle) return false;
    const auto map=view.inverted();
    start=map.map(screen);
    base=shape.path;
    startAngle=orientation;
    pivot=base.boundingRect().center();
    double best=12;
    for (const auto &handle:handles(view)) {
        const double distance=length(screen-handle.point);
        if (distance<best) {best=distance;drag=handle.type;node=handle.index;}
    }
    if (drag==Corner) {
        const auto local=turn(-orientation).map(base).boundingRect();
        pivot=turn(orientation).map(corners(local).at((node+2)%4));
    }
    if (drag!=Idle) return true;
    QPainterPathStroker stroke;
    stroke.setWidth(22);
    if ((closed() && shape.path.contains(start)) || length(screen-view.map(pivot))<12 ||
        stroke.createStroke(view.map(base)).contains(screen)) {
        drag=Move;
        return true;
    }
    return false;
}
bool ShapeAdjust::move(QPointF screen,const QTransform &view,bool shift) {
    if (drag==Idle) return false;
    const auto point=view.inverted().map(screen);
    if (drag==Hold && length(view.map(start)-screen)<3. && shape.path==base) return false;
    auto next=base;
    auto rotation=startAngle;
    if (drag==Move) next.translate(point-start);
    else if (drag==Node) {
        auto pos=QPointF(base.elementAt(node))+point-start;
        if (shift && kind()==AssistKind::Line) {
            const QPointF fixed=base.elementAt(1-node);
            pos=fixed+turn(15*std::round(angle(pos-fixed)/15.)).map(QPointF(length(pos-fixed),0));
        }
        next.setElementPositionAt(node,pos.x(),pos.y());
        if (closed() && node==0) next.setElementPositionAt(next.elementCount()-1,pos.x(),pos.y());
    } else if (drag==Corner) {
        const auto local=turn(-startAngle);
        const auto old=local.map(start-pivot),now=local.map(point-pivot);
        if (std::abs(old.x())<.01 || std::abs(old.y())<.01) return false;
        double sx=now.x()/old.x(),sy=now.y()/old.y();
        if (shift) sx=sy=std::max(sx,sy);
        if (sx<=0 || sy<=0) return false;
        next=around(pivot,startAngle,sx,sy).map(base);
        const auto size=local.map(next).boundingRect().size();
        if (size.width()<2 || size.height()<2) return false;
    } else {
        const auto old=start-pivot,now=point-pivot;
        if (length(old)<.01 || length(now)<.01) return false;
        const double scale=drag==Hold ? length(now)/length(old) : 1.;
        double degrees=angle(now)-angle(old);
        if (shift) {
            const auto ref=kind()==AssistKind::Line ?
                angle(QPointF(base.elementAt(1))-QPointF(base.elementAt(0))) : startAngle;
            degrees=15*std::round((degrees+ref)/15.)-ref;
        }
        QTransform t;
        t.translate(pivot.x(),pivot.y()).rotate(degrees).scale(scale,scale).translate(-pivot.x(),-pivot.y());
        next=t.map(base);
        rotation+=degrees;
    }
    if (next==shape.path || !usable(next)) return false;
    shape.path=next;
    orientation=rotation;
    if (kind()==AssistKind::Line && drag==Node) findOrientation();
    return true;
}

void ShapeAdjust::paint(QPainter &p,const QTransform &view) const {
    p.save();
    p.resetTransform();
    p.setClipping(false);
    p.setRenderHint(QPainter::Antialiasing);
    const auto nodes=handles(view);
    const auto frame=turn(-orientation).map(shape.path).boundingRect();
    const auto map=turn(orientation)*view;
    const auto stem=map.map(QPointF(frame.center().x(),frame.top()));
    const auto center=view.map(shape.path.boundingRect().center());
    const QColor handleColor(ui::accent),dark(ui::well);
    p.setBrush(Qt::NoBrush);
    for (auto pen:{QPen(ui::alpha(dark,180),2.8),QPen(handleColor,1.2)}) {
        p.setPen(pen);
        p.drawLine(stem,nodes.last().point);
        pen.setStyle(Qt::DashLine);
        p.setPen(pen);
        if (boxShape()) p.drawPolygon(map.map(corners(frame)));
        if (kind()==AssistKind::Curve && nodes.size()>=5) {
            p.drawLine(nodes[0].point,nodes[1].point);
            p.drawLine(nodes[nodes.size()-2].point,nodes[nodes.size()-3].point);
        }
    }
    if (closed()) {
        p.setPen(QPen(dark,3));
        p.drawEllipse(center,5,5);
        p.setPen(QPen(handleColor,1.5));
        p.drawEllipse(center,5,5);
    }
    for (const auto &h:nodes) {
        const auto point=h.point;
        p.setPen(QPen(dark,2));
        if (h.type==Turn) {
            p.setBrush(handleColor);
            p.drawEllipse(point,9,9);
            p.setBrush(Qt::NoBrush);
            p.setPen(QPen(dark,1.6));
            p.drawArc(QRectF(point-QPointF(4,4),QSizeF(8,8)),30*16,272*16);
            p.drawPolyline(QPolygonF{point+QPointF(0,-2),point+QPointF(4,-1),point+QPointF(4,-5)});
        } else {
            p.setBrush(h.type==Node && h.index>0 && h.index<shape.path.elementCount()-1 ? handleColor : QColor(ui::text));
            if (h.type==Corner) p.drawRoundedRect(QRectF(point-QPointF(5,5),QSizeF(10,10)),2,2);
            else p.drawEllipse(point,5,5);
        }
    }
    p.restore();
}

// Map stylus data by distance along the original stroke. Include the fitted
// path's own vertices too, so a sparse input never cuts across a corner.
Stroke ShapeAdjust::trace(const Stroke &source) const {
    const double detail=4.;
    auto line=shape.path.toSubpathPolygons(QTransform::fromScale(detail,detail)).value(0);
    if (line.size()<2 || source.points.size()<2) return source;
    QVector<double> ink{0},route{0};
    QVector<Sample> input{source.points.first()};
    for (int i=1;i<source.points.size();++i) {
        const auto &sample=source.points.at(i);
        const auto distance=length(sample.position-input.last().position);
        if (distance<.001) continue;
        input.append(sample);
        ink.append(ink.last()+distance);
    }
    for (int i=1;i<line.size();++i) route.append(route.last()+length(line.at(i)-line.at(i-1)));
    if (ink.last()<=0 || route.last()<=0) return source;
    const double rawLength=ink.last(),targetLength=route.last();
    for (auto &d:ink) d/=rawLength;
    for (auto &d:route) d/=targetLength;
    QVector<double> steps=route;
    if (source.device!="mouse" || source.brush.active()) {
        const int stride=std::max(1,int(input.size()/2048));
        for (int i=1;i+1<input.size();i+=stride) steps.append(ink.at(i));
        std::sort(steps.begin(),steps.end());
    }
    Stroke result=source;
    result.points.clear();
    int i=1,j=1;
    double previous=-1.;
    for (const auto d:std::as_const(steps)) {
        if (d-previous<1e-8) continue;
        previous=d;
        while (i+1<ink.size() && ink.at(i)<d) ++i;
        while (j+1<route.size() && route.at(j)<d) ++j;
        const double t=(d-ink.at(i-1))/std::max(1.e-10,ink.at(i)-ink.at(i-1));
        const double u=(d-route.at(j-1))/std::max(1.e-10,route.at(j)-route.at(j-1));
        const auto &a=input.at(i-1),&b=input.at(i);
        auto sample=a;
        sample.position=(line.at(j-1)*(1-u)+line.at(j)*u)/detail;
        sample.timeMs=a.timeMs+quint64(std::round(double(b.timeMs-a.timeMs)*t));
        sample.pressure=std::lerp(a.pressure,b.pressure,t);
        sample.tiltX=std::lerp(a.tiltX,b.tiltX,t);
        sample.tiltY=std::lerp(a.tiltY,b.tiltY,t);
        if (a.rotation && b.rotation)
            sample.rotation=std::remainder(*a.rotation+t*std::remainder(*b.rotation-*a.rotation,360.),360.);
        else if (t>.5) sample.rotation=b.rotation;
        result.points.append(sample);
    }
    return result;
}
}
