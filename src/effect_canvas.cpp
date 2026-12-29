#include "canvas.h"
#include "composite.h"
#include "artwork_space.h"

#include <QPainter>
#include <array>
#include <cmath>

namespace cel {
namespace {
constexpr std::array<std::pair<int,int>,4> edges{{{0,1},{1,3},{3,2},{2,0}}};
const QColor mint("#68e2d0"),gold("#ffd277");

struct EffectCoordinates {
    QSize size;
    QTransform toView;
};
EffectCoordinates effectCoordinates(const Session &s,const Document &doc,const Effect &effect,bool camera) {
    // Artwork effects run after the child and its drawing-group motion in
    // shared drawing pixels. Only the outer timeline pose remains to apply.
    const auto at=s.target;
    const bool child=s.childTarget();
    if (camera && !child && !effect.stageSpace) return {doc.outputSize(),{}};
    auto space=child ? worldTransform(doc,doc.size,at.row,at.frame) : QTransform{};
    if (camera) space*=doc.cameraFrame(at.frame).inverted();
    return {doc.size,space};
}

// Offset vectors are transformed by the same axes as the filter. Child
// effects run in drawing space before the timeline applies its outer pose.
QTransform effectAxes(const Session &s,const Document &doc,bool camera,bool local) {
    auto outer=worldTransform(doc,doc.size,s.target.row,s.target.frame);
    if (camera) outer*=doc.cameraFrame(s.target.frame).inverted();
    if (!s.childTarget()) return local?outer:QTransform{};
    if (!local) return outer;
    return artworkSpace(doc,s.target.row,*s.drawing(),s.target.art,s.target.frame,s.target.frame)*outer;
}
QPointF vectorIn(QTransform axes,QPointF v) {
    return axes.map(v)-axes.map(QPointF{});
}
QPointF handleCenter(const Session &s,const Document &doc,bool camera) {
    return effectAxes(s,doc,camera,true).map(s.propertyMotion().pivot(doc.size,s.sourceFrame()));
}
}

QRectF Canvas::splitReturnRect() const {
    const auto size=cameraPreview?s.project.doc.outputSize():s.project.doc.size;
    const auto mid=sceneTransform().map(QPointF(fx.split*size.width(),.5*size.height()));
    return {std::clamp(mid.x()-63.,4.,std::max(4.,width()-130.)),
            std::clamp(mid.y()+21.,4.,std::max(4.,height()-33.)),126,29};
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
    const auto inspect=fx.inspect;
    if (inspect.cycleFrame>=0 && !playing) {
        if (through) doc.render(p,inspect.cycleFrame,true);
        else doc.renderStage(p,inspect.cycleFrame,true);
        return;
    }
    const auto render=[&](const Document &content) {
        if ((fx.draft || effectDivisor>1) && !fx.picking && !inspect.full) {
            renderDraft(p,content,through,true,std::max(fx.draft?2:1,effectDivisor));
        } else if (through) content.render(p,s.target.frame,true);
        else content.renderStage(p,s.target.frame,true);
    };
    if (!playing && ((fx.picking && inspect.layerOnly) || (!fx.picking && inspect.matte))) {
        auto isolated=doc;
        if (fx.picking) s.propertyEffects(isolated).clear();
        isolateEffectSource(isolated,s.target.row,s.target.frame,s.childTarget()?s.target.art:-1);
        if (fx.picking || inspect.matte==3) {
            QPixmap tile(32,32);
            tile.fill(QColor("#888888"));
            QPainter grid(&tile);
            grid.fillRect(0,0,16,16,QColor("#bbbbbb"));
            grid.fillRect(16,16,16,16,QColor("#bbbbbb"));
            grid.end();
            p.fillRect(QRectF({},size),QBrush(tile));
        } else p.fillRect(QRectF({},size),inspect.matte==1?Qt::black:Qt::white);
        render(isolated);
        return;
    }
    // Compare only the active stack. Other layers, parent transforms and
    // camera animation remain intact on both sides of the divider.
    const int mode=fx.picking ? 2 : fx.comparison;
    if (!mode) {
        if (fx.draft || inspect.full) render(doc);
        else renderScene(p,doc,through,true);
        return;
    }
    auto original=doc;
    s.propertyEffects(original).clear();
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
    if (!playing) {
        const auto back=splitReturnRect();
        p.drawRoundedRect(back,6,6);
        p.drawText(back,Qt::AlignCenter,"Back to editing");
    }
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
    if (fx.comparison || fx.picking || bypassEffects || fx.index<0 || !s.atSource() || fx.inspect.cycleFrame>=0) return {};
    const auto &doc=fx.preview ? *fx.preview : s.project.doc;
    const auto &effects=s.propertyEffects(doc);
    if (fx.index>=effects.size() || s.targetLocked() || stackLocked(doc.layers,s.target.row)) return {};
    const auto &effect=effects.at(fx.index);
    if (effect.enabled && (effect.type==Fx::Shadow || effect.type==Fx::Stroke ||
                           effect.type==Fx::Blur || effect.type==Fx::Sharpness)) {
        const int f=s.sourceFrame();
        const bool shadow=effect.type==Fx::Shadow;
        auto center=handleCenter(s,doc,cameraPreview);
        QVector<QPointF> points;
        if (shadow) {
            const auto axes=effectAxes(s,doc,cameraPreview,effect.value(4,f));
            if (!axes.isInvertible()) return {};
            center+=vectorIn(axes,{effect.value(0,f),effect.value(1,f)});
            points.append(center);
        }
        // Radius is measured independently of the shadow displacement. Add
        // a constant screen-space gap so even a zero radius has a usable grip.
        const auto axes=effectAxes(s,doc,cameraPreview,shadow && effect.value(4,f) && effect.value(5,f));
        if (!axes.isInvertible()) return {};
        const auto axis=vectorIn(axes,{1,0});
        const auto px=QLineF({},vectorIn(sceneTransform(),axis)).length();
        if (px<=.00001) return {};
        const auto radius=effect.value(shadow ? 2 : effect.type==Fx::Sharpness ? 1 : 0,f);
        points.append(center+axis*(radius+36./px));
        return points;
    }
    if (!effect.enabled || (effect.type!=Fx::Perspective && effect.type!=Fx::Warp)) return {};
    const int n=effect.type==Fx::Warp ? 4 : 2;
    const auto [size,toView]=effectCoordinates(s,doc,effect,cameraPreview);
    if (!toView.isInvertible()) return {};
    QVector<QPointF> points;
    for (int i=0;i<n*n;++i) {
        const double x=double(i%n)/(n-1)+effect.value(i*2,s.target.frame)*.01;
        const double y=double(i/n)/(n-1)+effect.value(i*2+1,s.target.frame)*.01;
        points.append(toView.map(QPointF(x*size.width(),y*size.height())));
    }
    return points;
}

void Canvas::paintEffectHandles(QPainter &p) const {
    if (fx.inspect.arrow && !fx.picking && !fx.comparison && s.atSource()) {
        const auto &doc=fx.preview?*fx.preview:s.project.doc;
        const auto &list=s.propertyEffects(doc);
        const int f=s.sourceFrame();
        const bool hold=fx.index>=0 && fx.index<list.size() && list[fx.index].type==Fx::Orient && list[fx.index].value(1,f);
        const auto delta=pathHeading(s.propertyMotion(),f,hold);
        if (!delta.isNull()) {
            const auto axes=modifiedMotion(s.propertyMotion(),list,f,doc.fps).matrix(doc.size,f).inverted()*
                effectAxes(s,doc,cameraPreview,true)*sceneTransform();
            const QLineF dir({},vectorIn(axes,delta));
            if (!dir.isNull()) {
                const auto u=dir.unitVector().p2(),v=QPointF(-u.y(),u.x());
                const auto from=sceneTransform().map(handleCenter(s,doc,cameraPreview)),to=from+u*65.;
                p.save();p.resetTransform();p.setRenderHint(QPainter::Antialiasing);
                for (const auto &pen:{QPen(Qt::black,4),QPen(gold,2)}) {
                    p.setPen(pen);
                    p.drawLine(from,to);p.drawLine(to,to-u*10+v*6);p.drawLine(to,to-u*10-v*6);
                }
                p.restore();
            }
        }
    }
    auto points=effectPoints();
    if (points.isEmpty()) return;
    const int side=points.size()==4 ? 2 : 4;
    const auto view=sceneTransform();
    for (auto &point:points) point=view.map(point);
    p.save();p.setClipping(false);p.resetTransform();
    p.setRenderHint(QPainter::Antialiasing);
    if (points.size()<=2) {
        const auto &doc=fx.preview?*fx.preview:s.project.doc;
        const auto &effect=s.propertyEffects(doc).at(fx.index);
        const bool shadow=effect.type==Fx::Shadow;
        const auto center=view.map(handleCenter(s,doc,cameraPreview));
        const auto start=shadow?points.first():center;
        const auto grip=points.last();
        const int channel=shadow ? 2 : effect.type==Fx::Sharpness ? 1 : 0;
        const auto &spec=fxParams(effect.type).at(channel);
        for (const auto &pen:{QPen(Qt::black,4),QPen(mint,1.5)}) {
            p.setPen(pen);
            if (shadow) p.drawLine(center,start);
            p.drawLine(start,grip);
        }
        p.setPen(QPen(Qt::black,1.5));
        if (shadow) {
            p.setBrush(fx.property==0 || fx.property==1 ? gold : mint);
            p.drawEllipse(start,8.,8.);
        }
        p.setBrush(fx.property==channel ? gold : mint);
        p.drawRect(QRectF(grip-QPointF(7,7),QSizeF(14,14)));
        const bool moving=shadow && effectDrag && effectDrag->handle==0;
        const auto f=s.sourceFrame();
        const QString label=moving ?
            QString("%1 · %2, %3 px").arg(effect.value(4,f)?"Local":"Global")
                .arg(effect.value(0,f),0,'f',1).arg(effect.value(1,f),0,'f',1) :
            QString("%1 · %2 px").arg(spec.label).arg(effect.value(channel,f),0,'f',1);
        const int w=p.fontMetrics().horizontalAdvance(label)+16;
        const auto at=moving?start:grip;
        const QRectF text(std::clamp(at.x()-w*.5,4.,std::max(4.,double(width()-w-4))),
                          std::clamp(at.y()>50?at.y()-43:at.y()+17,4.,std::max(4.,height()-28.)),w,24);
        p.setBrush(QColor("#262432"));p.drawRoundedRect(text,4,4);
        p.setPen(Qt::white);p.drawText(text,Qt::AlignCenter,label);
        p.restore();
        return;
    }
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
        p.setBrush((effectDrag && effectDrag->handle==i) || (fx.property>=0 && fx.property/2==i) ? gold : mint);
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
        s.propertyEffects(original).clear();
        if (fx.inspect.layerOnly)
            isolateEffectSource(original,s.target.row,s.target.frame,s.childTarget()?s.target.art:-1);
        const auto image=cameraPreview ? original.image(s.target.frame,true) : original.stageImage(s.target.frame,true);
        const QPoint pixel(qFloor(pos.x()),qFloor(pos.y()));
        if (image.rect().contains(pixel) && effectPicked) {
            const auto color=image.pixelColor(pixel);
            if (color.alpha()) effectPicked(color);
        }
        return;
    }
    if (start && fx.comparison==1 && splitReturnRect().contains(point) && returnToEffect) {
        returnToEffect();
        return;
    }
    if (start && fx.comparison==1) effectDrag=EffectDrag{-1,-1,pen,true,{},{},{}};
    if (!effectDrag) {
        const auto points=effectPoints();
        if (points.isEmpty()) return;
        int handle=-1,linked=-1;
        double nearest=18.;
        for (int i=0;i<points.size();++i) {
            const auto gap=QLineF(point,view.map(points[i])).length();
            if (gap<=nearest) {handle=i;nearest=gap;}
        }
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
        fx.property=s.propertyEffects().at(fx.index).type==Fx::Sharpness ? 1 : handle*2;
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
        const auto &doc=fx.preview ? *fx.preview : s.project.doc;
        const auto &effects=s.propertyEffects(doc);
        if (fx.index<0 || fx.index>=effects.size()) return;
        const auto &effect=effects.at(fx.index);
        if (effect.type==Fx::Shadow || effect.type==Fx::Stroke || effect.type==Fx::Blur || effect.type==Fx::Sharpness) {
            const bool shadow=effect.type==Fx::Shadow;
            const bool offset=shadow && drag.handle==0;
            const int f=s.sourceFrame();
            const auto axes=effectAxes(s,doc,cameraPreview,shadow && effect.value(4,f) && (offset || effect.value(5,f)));
            if (!axes.isInvertible() || fx.index>=s.propertyEffects().size()) return;
            const auto delta=vectorIn(axes.inverted(),pos-drag.start);
            const auto &before=s.propertyEffects().at(fx.index);
            const int channel=offset ? 0 : shadow ? 2 : effect.type==Fx::Sharpness ? 1 : 0;
            const auto round=[](double n){return std::round(10.*n)*.1;};
            const QPointF value(round(before.value(channel,f)+delta.x()),offset ? round(before.value(1,f)+delta.y()) : 0.);
            effectMoved(drag.handle,value,stop,-1,{});
            update();
            return;
        }
        const auto [chart,toView]=effectCoordinates(s,doc,effects.at(fx.index),cameraPreview);
        if (!toView.isInvertible()) return;
        const auto toChart=toView.inverted();
        const auto offset=[&](int i,QPointF origin) {
            const auto target=toChart.map(origin+pos-drag.start);
            return QPointF(100*(target.x()/chart.width()-double(i%side)/(side-1)),
                           100*(target.y()/chart.height()-double(i/side)/(side-1)));
        };
        effectMoved(drag.handle,offset(drag.handle,drag.original),stop,drag.linked,
                    drag.linked<0 ? QPointF{} : offset(drag.linked,drag.second));
    }
    update();
}
}
