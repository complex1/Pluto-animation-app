#include "canvas.h"
#include "composite.h"

#include <QPainter>
#include <array>
#include <cmath>

namespace cel {
namespace {
constexpr std::array<std::pair<int,int>,4> edges{{{0,1},{1,3},{3,2},{2,0}}};
const QColor mint("#68e2d0"),gold("#ffd277");
}

void Canvas::endEffects() {
    cancelEffectDrag();
    fx={};
    updateCursor();
    update();
}

void Canvas::cancelEffectDrag() {
    if (!effectDrag) return;
    const bool handles=!effectDrag->divider;
    effectDrag.reset();
    if (handles && cancelEffect) cancelEffect();
    update();
}

void Canvas::paintEffectView(QPainter &p,const Document &doc,bool through) const {
    const auto size=through ? doc.outputSize() : doc.size;
    const auto render=[&](const Document &content) {
        if (fx.draft && !fx.picking) {
            const QSize half(std::max(1,size.width()/2),std::max(1,size.height()/2));
            const auto scale=QTransform::fromScale(double(half.width())/size.width(),double(half.height())/size.height());
            const auto view=through ? content.cameraFrame(s.target.frame).inverted()*scale : scale;
            p.save();
            p.setTransform(scale.inverted(),true);
            compositeTimeline(p,content,s.target.frame,view,true,half,through);
            p.restore();
        } else if (through) content.render(p,s.target.frame,true);
        else content.renderStage(p,s.target.frame,true);
    };
    // Compare only the active stack. Other layers, parent transforms and
    // camera animation remain intact on both sides of the divider.
    const int mode=fx.picking ? 2 : fx.comparison;
    if (!mode) {
        if (fx.draft) render(doc);
        else renderScene(p,doc,through,true);
        return;
    }
    auto original=doc;
    original.layers[s.target.row].effects.clear();
    if (mode==2) { render(original); return; }
    const double x=fx.split*size.width();
    p.save();
    p.setClipRect(QRectF(0,0,x,size.height()),Qt::IntersectClip);
    render(original);
    p.restore();
    p.save();
    p.setClipRect(QRectF(x,0,size.width()-x,size.height()),Qt::IntersectClip);
    render(doc);
    p.restore();
    p.save();
    const auto view=p.transform();
    p.resetTransform();
    const QLineF line(view.map(QPointF(x,0)),view.map(QPointF(x,size.height())));
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(QPen(QColor(17,18,24,195),4));
    p.drawLine(line);
    p.setPen(QPen(Qt::white,1.5));
    p.drawLine(line);
    p.setBrush(QColor("#262432"));
    p.drawEllipse(line.center(),12,12);
    p.drawText(QRectF(line.center()-QPointF(11,11),QSizeF(22,22)),Qt::AlignCenter,"↔");
    for (int i=0;i<2;++i) {
        const auto point=view.map(QPointF(i?size.width():0,0));
        const auto w=(i?1.-fx.split:fx.split)*size.width()*std::hypot(view.m11(),view.m12());
        if (w<90) continue;
        const QRectF area(point+QPointF(i?-79:9,9),QSizeF(70,22));
        p.setPen(Qt::NoPen);
        p.drawRoundedRect(area,5,5);
        p.setPen(Qt::white);
        p.drawText(area,Qt::AlignCenter,i?"Result":"Before");
    }
    p.restore();
}

QVector<QPointF> Canvas::effectPoints() const {
    if (fx.comparison || fx.picking || bypassEffects || fx.index<0 || !s.atSource()) return {};
    const auto &doc=fx.preview ? *fx.preview : s.project.doc;
    const auto &layer=doc.layers.at(s.target.row);
    if (fx.index>=layer.effects.size() || stackLocked(doc.layers,s.target.row)) return {};
    const auto &effect=layer.effects.at(fx.index);
    if (!effect.enabled || (effect.type!=Fx::Perspective && effect.type!=Fx::Warp)) return {};
    const int n=effect.type==Fx::Warp ? 4 : 2;
    const auto size=cameraPreview ? doc.outputSize() : doc.size;
    QVector<QPointF> points;
    for (int i=0;i<n*n;++i) {
        const double x=double(i%n)/(n-1)+effect.value(i*2,s.target.frame)*.01;
        const double y=double(i/n)/(n-1)+effect.value(i*2+1,s.target.frame)*.01;
        points.append(QPointF(x*size.width(),y*size.height()));
    }
    return points;
}

void Canvas::paintEffectHandles(QPainter &p) const {
    auto points=effectPoints();
    if (points.isEmpty()) return;
    const int side=points.size()==4 ? 2 : 4;
    const auto view=sceneTransform();
    for (auto &point:points) point=view.map(point);
    p.save();p.setClipping(false);p.resetTransform();
    p.setRenderHint(QPainter::Antialiasing);
    for (const auto &pen:{QPen(QColor(12,15,26,165),3.5),QPen(mint,1.25)}) {
        p.setPen(pen);
        for (int i=0;i<points.size();++i) {
            if (i%side) p.drawLine(points[i-1],points[i]);
            if (i>=side) p.drawLine(points[i-side],points[i]);
        }
    }
    p.setPen(QPen(QColor("#211e30"),1.75));
    if (side==2) for (auto [a,b]:edges) {
        p.setBrush(effectDrag && effectDrag->linked==b ? gold : mint);
        p.drawRect(QRectF((points[a]+points[b])*.5-QPointF(4,4),QSizeF(8,8)));
    }
    for (int i=0;i<points.size();++i) {
        p.setBrush(effectDrag && effectDrag->handle==i ? gold : mint);
        p.drawEllipse(points[i],5.5,5.5);
    }
    p.restore();
}

void Canvas::effectEvent(bool start,bool stop,bool pen,QPointF point) {
    if (bypassEffects || playing) return;
    const auto view=sceneTransform();
    const auto pos=view.inverted().map(point);
    const auto size=cameraPreview ? s.project.doc.outputSize() : s.project.doc.size;
    if (start && fx.picking) {
        if (!QRectF({},size).contains(pos)) return;
        auto original=s.project.doc;
        original.layers[s.target.row].effects.clear();
        const auto image=cameraPreview ? original.image(s.target.frame,true) : original.stageImage(s.target.frame,true);
        const QPoint pixel(qFloor(pos.x()),qFloor(pos.y()));
        if (image.rect().contains(pixel) && effectPicked) {
            const auto color=image.pixelColor(pixel);
            if (color.alpha()) effectPicked(color);
        }
        return;
    }
    if (start && fx.comparison==1) effectDrag=EffectDrag{-1,-1,pen,true,{},{},{}};
    if (!effectDrag) {
        const auto points=effectPoints();
        if (points.isEmpty()) return;
        int handle=-1,linked=-1;
        for (int i=0;i<points.size();++i)
            if (QLineF(point,view.map(points[i])).length()<=11) {handle=i;break;}
        if (handle<0 && points.size()==4) for (auto [a,b]:edges) {
            const QLineF line(view.map(points[a]),view.map(points[b]));
            if (line.isNull()) continue;
            const double fraction=QPointF::dotProduct(point-line.p1(),line.p2()-line.p1())/
                                  (line.length()*line.length());
            if (fraction>=0 && fraction<=1 && QLineF(point,line.pointAt(fraction)).length()<=7) {
                handle=a;linked=b;break;
            }
        }
        setCursor(handle>=0 ? Qt::SizeAllCursor : Qt::ArrowCursor);
        if (!start || handle<0) return;
        effectDrag=EffectDrag{handle,linked,pen,false,pos,points[handle],points.value(linked)};
        update();
        return;
    }
    if (effectDrag->pen!=pen) return;
    const auto drag=*effectDrag;
    if (stop) effectDrag.reset();
    if (drag.divider) fx.split=std::clamp(pos.x()/size.width(),.02,.98);
    else if (effectMoved && (pos!=drag.start || fx.preview)) {
        const int side=drag.linked>=0 || effectPoints().size()==4 ? 2 : 4;
        const auto offset=[&](int i,QPointF origin) {
            const auto target=origin+pos-drag.start;
            return QPointF(100*(target.x()/size.width()-double(i%side)/(side-1)),
                           100*(target.y()/size.height()-double(i/side)/(side-1)));
        };
        effectMoved(drag.handle,offset(drag.handle,drag.original),stop,drag.linked,
                    drag.linked<0 ? QPointF{} : offset(drag.linked,drag.second));
    }
    update();
}
}
