#include "reference_overlay.h"
#include "ui_theme.h"
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QTabletEvent>
#include <QWheelEvent>
#include <algorithm>
#include <cmath>

namespace cel {
namespace {
const QColor handleColor(ui::accent), ink(ui::well);

QPointF constrain(QPointF point,double margin=0) {
    return {std::clamp(point.x(),margin,1-margin),std::clamp(point.y(),margin,1-margin)};
}

bool shown(const ReferenceImage &r) {
    return r.visible && !r.pixels.isNull();
}

// All hit testing, sampling and painting use the same local frame. Only
// the contents are mirrored, so rotating and moving still follow the pen.
struct Frame {
    QTransform view;
    QRectF box,crop,grip;
    QPointF pivot,turn,focus;
    double sign;

    Frame(const ReferenceImage &r,QSize viewport) {
        pivot={viewport.width()*r.center.x(),viewport.height()*r.center.y()};
        view.translate(pivot.x(),pivot.y());
        view.rotate(r.angle);
        const double scale=r.size*std::min(viewport.width(),viewport.height())/
                           std::max(r.pixels.width(),r.pixels.height());
        const QSizeF size=QSizeF(r.pixels.size())*scale;
        box=QRectF(-size.width()/2,-size.height()/2,size.width(),size.height());
        turn={0,box.top()-24};
        grip=QRectF(-17,box.top()-7,34,14);
        // Keep a grip reachable if the artist parked most of a photo
        // outside the viewport. Slide it down the image's own axis.
        const auto top=view.map(grip.center());
        const QRectF viewportRect({},QSizeF(viewport));
        if (!viewportRect.contains(top)) {
            double fraction=1;
            const auto delta=top-pivot;
            if (top.x()<0) fraction=std::min(fraction,-pivot.x()/delta.x());
            if (top.y()<0) fraction=std::min(fraction,-pivot.y()/delta.y());
            if (top.x()>viewport.width()) fraction=std::min(fraction,(viewport.width()-pivot.x())/delta.x());
            if (top.y()>viewport.height()) fraction=std::min(fraction,(viewport.height()-pivot.y())/delta.y());
            grip.moveCenter({0,std::min(0.,box.top()*fraction+10)});
        }
        sign=r.mirror ? -1 : 1;
        focus=constrain(r.focus,.5/r.zoom);
        const auto source=QSizeF(r.pixels.size());
        crop=QRectF({},source/r.zoom);
        crop.moveCenter({source.width()*focus.x(),source.height()*focus.y()});
    }
    QPointF local(QPointF point) const {return view.inverted().map(point);}
    QPointF fraction(QPointF point) const {
        return {sign*point.x()/box.width(),point.y()/box.height()};
    }
    QColor sample(const ReferenceImage &r,QPointF point) const {
        const auto uv=fraction(point);
        const int x=std::clamp(int(crop.center().x()+uv.x()*crop.width()),0,r.pixels.width()-1);
        const int y=std::clamp(int(crop.center().y()+uv.y()*crop.height()),0,r.pixels.height()-1);
        const auto c=r.pixels.pixelColor(x,y);
        if (!c.alpha()) return {};
        if (!r.gray) return c;
        const int l=qGray(c.rgb());
        return {l,l,l,c.alpha()};
    }
    bool atCorner(QPointF point) const {
        return std::hypot(std::abs(point.x())-box.right(),std::abs(point.y())-box.bottom())<=10;
    }
};

void drawHandles(QPainter &p,const Frame &frame) {
    const auto box=frame.box;
    const double arm=std::min({12.,box.width()*.3,box.height()*.3});
    QPainterPath handles;
    for (auto pt:{box.topLeft(),box.topRight(),box.bottomLeft(),box.bottomRight()}) {
        handles.moveTo(pt+QPointF(pt.x()<0?arm:-arm,0));
        handles.lineTo(pt);
        handles.lineTo(pt+QPointF(0,pt.y()<0?arm:-arm));
    }
    handles.moveTo(0,box.top());
    handles.lineTo(frame.turn);
    p.setPen(QPen(ink,5,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));
    p.drawPath(handles);
    p.setPen(QPen(handleColor,2.5,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));
    p.drawPath(handles);
    p.setPen(QPen(ink,2));p.setBrush(handleColor);
    p.drawEllipse(frame.turn,6,6);
    p.setPen(Qt::NoPen);p.setBrush(ink);
    p.drawEllipse(frame.turn,2,2);
}

void drawGrip(QPainter &p,const QRectF &grip) {
    p.setBrush(ink);p.setPen(QPen(ui::alpha(QColor(ui::text),155),1));
    p.drawRoundedRect(grip,7,7);
    p.setBrush(QColor(ui::text));p.setPen(Qt::NoPen);
    for (int x=-6;x<=6;x+=6) p.drawEllipse(grip.center()+QPointF(x,0),1.55,1.55);
}
} // namespace

ReferenceOverlay::ReferenceOverlay(QWidget *canvas):QWidget(canvas) {
    setObjectName("referenceOverlay");
    setStyleSheet("QWidget#referenceOverlay{background:transparent;}");
    setAttribute(Qt::WA_TransparentForMouseEvents);
    setFocusPolicy(Qt::NoFocus);
    setGeometry(canvas->rect());
    canvas->installEventFilter(this);
    hide();
}

void ReferenceOverlay::sync(const ReferenceBoards &state,int selected,bool edit,bool sample,bool hidden) {
    const auto active=state.active;
    auto next=active>=0 && active<state.boards.size() ? state.boards.at(active).images :
                                                        QVector<ReferenceImage>{};
    const bool off=hidden || !state.visible || next.isEmpty();
    if (!dragging() && suppressed==off && isHidden()==off && board==active &&
        current==selected && editing==edit && sampling==(sample && !off) && images.isSharedWith(next))
        return;
    const int index=gesture.index;
    const bool interrupted=off || active!=board || (sampling && !sample) ||
        (dragging() && gesture.action!=Action::Sample &&
         (sample || (editing && !edit) || index<0 || index>=next.size() ||
          !shown(next.at(index)) || next.at(index).locked ||
          next.at(index).pixels.cacheKey()!=gesture.before.pixels.cacheKey()));
    if (dragging() && !interrupted && index>=0 && gesture.changed)
        next[index]=images.at(index);
    const bool notify=interrupted && (dragging() || (sampling && off));
    if (interrupted) gesture={};
    if (board!=active || next.isEmpty()) cache.clear();
    board=active;
    images=std::move(next);
    current=selected;
    suppressed=off;
    editing=edit;
    sampling=sample && !off;
    setVisible(!off);
    update();
    if (notify && canceled) canceled();
}

bool ReferenceOverlay::dragging() const {return gesture.action!=Action::None;}

bool ReferenceOverlay::cancel() {
    if (!dragging() && !sampling) return false;
    if (gesture.changed) images[gesture.index]=gesture.before;
    gesture={};sampling=false;
    update();
    if (canceled) canceled();
    return true;
}

// Cache only the visible crop at display resolution. Even a board full
// of very large originals should never need a second full-size copy.
QImage ReferenceOverlay::monochrome(const ReferenceImage &r,QRectF crop,QSizeF frame) {
    const auto key=r.pixels.cacheKey();
    const auto size=(frame*std::min(devicePixelRatioF(),2048./std::max(frame.width(),frame.height())))
                    .toSize().expandedTo(QSize(1,1));
    if (auto *hit=cache.object(key);hit && hit->crop==crop && hit->pixels.size()==size)
        return hit->pixels;
    QImage gray(size,QImage::Format_ARGB32_Premultiplied);
    if (gray.isNull()) return {};
    gray.fill(Qt::transparent);
    QPainter painter(&gray);
    painter.setRenderHint(QPainter::SmoothPixmapTransform);
    painter.setCompositionMode(QPainter::CompositionMode_Source);
    painter.drawImage(gray.rect(),r.pixels,crop);
    painter.end();
    for (int y=0;y<gray.height();++y) {
        auto *line=reinterpret_cast<QRgb *>(gray.scanLine(y));
        for (int x=0;x<gray.width();++x) {
            const int l=qGray(line[x]);
            line[x]=qRgba(l,l,l,qAlpha(line[x]));
        }
    }
    cache.insert(key,new Gray{crop,gray},int(gray.sizeInBytes()/1024)+1);
    return gray;
}

void ReferenceOverlay::hideEvent(QHideEvent *event) {
    QWidget::hideEvent(event);
    cancel();
}

QRectF ReferenceOverlay::edgeBar() const {
    if (!editing || sampling || current<0 || current>=images.size() || width()<198 || height()<68) return {};
    const auto &r=images.at(current);
    if (!shown(r) || r.locked) return {};
    const Frame f(r,size());
    const auto box=f.view.mapRect(f.box);
    const auto area=actionViewport ? actionViewport().intersected(rect()) : rect();
    if (area.width()<198) return {};
    const auto x=std::clamp(box.center().x()-94,area.left()+5.,area.right()-192.);
    const auto y=box.bottom()+46<=height()?box.bottom()+12:box.top()-64;
    return {x,std::clamp(y,5.,height()-35.),188,30};
}

void ReferenceOverlay::paintEvent(QPaintEvent *) {
    if (suppressed || size().isEmpty()) return;
    QPainter p(this);
    p.setRenderHints(QPainter::Antialiasing|QPainter::SmoothPixmapTransform);
    for (int i=0;i<images.size();++i) {
        const auto &r=images.at(i);
        if (!shown(r)) continue;
        Frame f(r,size());
        p.save();
        p.setTransform(f.view);
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(0,0,0,22));
        for (int radius:{7,4,2}) {
            QPainterPath shadow;
            shadow.addRoundedRect(f.box.adjusted(-radius,2-radius,radius,3+radius),radius,radius);
            shadow.addRect(f.box);
            p.drawPath(shadow);
        }
        p.save();
        p.setOpacity(r.opacity/100.);
        p.scale(f.sign,1);
        if (r.gray) p.drawImage(f.box,monochrome(r,f.crop,f.box.size()));
        else p.drawImage(f.box,r.pixels,f.crop);
        p.restore();
        const bool active=editing && current==i && !sampling;
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(ui::alpha(ink,195),2));p.drawRect(f.box);
        p.setPen(QPen(active ? handleColor : ui::alpha(QColor(ui::text),160),1));p.drawRect(f.box);
        if (!r.locked && !sampling) {
            if (active) drawHandles(p,f);
            else if (!editing) drawGrip(p,f.grip);
        }
        p.restore();
    }
    const auto bar=edgeBar();
    if (!bar.isEmpty()) {
        const int opacity=images.at(current).opacity;
        p.translate(bar.topLeft());
        p.setPen(QColor(ui::edge));p.setBrush(QColor(ui::panel));p.drawRoundedRect(QRectF(0,0,188,30),6,6);
        p.setPen(QColor(ui::text));
        auto font=p.font();font.setPixelSize(12);p.setFont(font);
        p.drawText(QRect(0,0,48,30),Qt::AlignCenter,"Lock");
        p.drawText(QRect(141,0,47,30),Qt::AlignCenter,QString::number(opacity)+"%");
        p.setPen(QPen(QColor(ui::edge),3));p.drawLine(56,15,136,15);
        p.setPen(QPen(handleColor,3));p.drawLine(QPointF(56,15),QPointF(56+opacity*.8,15));
        p.setBrush(QColor(ui::text));p.drawEllipse(QPointF(56+opacity*.8,15),4,4);
    }
}

bool ReferenceOverlay::begin(QPointF point,Qt::KeyboardModifiers mods,bool tablet) {
    // A click can interrupt trackpad momentum before the ScrollEnd event.
    if (gesture.action==Action::Zoom) apply(images.at(gesture.index),true);
    if (dragging()) return true;
    const auto bar=edgeBar();
    if (!bar.isEmpty() && bar.contains(point)) {
        const auto kind=point.x()-bar.left()<48 ? Action::Lock : Action::Opacity;
        gesture={kind,current,point,images.at(current),tablet};
        if (kind==Action::Opacity) move(point,mods,tablet,false);
        return true;
    }
    for (int i=int(images.size())-1;i>=0;--i) {
        const auto &r=images.at(i);
        if (!shown(r) || (r.locked && !sampling)) continue;
        const Frame f(r,size());
        const auto pt=f.local(point);
        Action action=Action::None;
        if (sampling) {
            if (f.box.contains(pt)) action=Action::Sample;
        } else if (!editing) {
            if (f.grip.contains(pt)) action=Action::Move;
        } else if (current==i && QLineF(pt,f.turn).length()<=11) {
            action=Action::Rotate;
        } else if (current==i && f.atCorner(pt)) {
            action=Action::Scale;
        } else if (f.box.contains(pt)) {
            action=(panInside || mods.testFlag(Qt::AltModifier)) ? Action::Pan : Action::Move;
        }
        if (action==Action::None) continue;
        gesture={action,i,point,r,tablet};
        if (!sampling) {
            current=i;
            update();
            if (select) select(i);
        }
        return true;
    }
    if (!sampling) return false;
    // Consume the entire click, including its release, when dismissing
    // the picker outside any image.
    gesture={Action::Sample,-1,point,{},tablet};
    return true;
}

void ReferenceOverlay::apply(ReferenceImage value,bool final) {
    const int i=gesture.index;
    const auto &r=images.at(i);
    const bool changed=value.center!=r.center || value.size!=r.size || value.angle!=r.angle ||
                       value.focus!=r.focus || value.zoom!=r.zoom || value.locked!=r.locked || value.opacity!=r.opacity;
    if (changed) {
        images[i]=value;
        gesture.changed=true;
        update();
    }
    const bool send=final ? gesture.changed : changed;
    if (final) gesture={};
    if (send && change) change(i,value,final);
}

bool ReferenceOverlay::move(QPointF point,Qt::KeyboardModifiers mods,bool tablet,bool final) {
    if (!dragging() || gesture.tablet!=tablet || gesture.action==Action::Zoom) return false;
    if (gesture.action==Action::Sample) {
        if (!final) return true;
        const int i=gesture.index;
        if (i<0 || i>=images.size() || !shown(images.at(i))) return cancel();
        const auto &r=images.at(i);
        const Frame f(r,size());
        const auto pt=f.local(point);
        if (!f.box.contains(pt)) return cancel();
        auto color=f.sample(r,pt);
        // A transparent cutout shows the image underneath. The opacity
        // slider is a drawing aid and does not affect the sampled color.
        for (int j=i-1;j>=0 && !color.isValid();--j) {
            const auto &under=images.at(j);
            if (!shown(under)) continue;
            const Frame frame(under,size());
            const auto local=frame.local(point);
            if (frame.box.contains(local)) color=frame.sample(under,local);
        }
        if (!color.isValid()) return cancel();
        gesture={};sampling=false;
        update();
        if (picked) picked(color);
        return true;
    }

    auto value=gesture.before;
    const Frame f(value,size());
    const QPointF start=gesture.start;
    const QPointF delta=point-start;
    if (gesture.action==Action::Lock) {
        if (!final) return true;
        value.locked=edgeBar().contains(point) && point.x()<edgeBar().left()+48;
    } else if (gesture.action==Action::Opacity) {
        value.opacity=std::clamp(qRound((point.x()-edgeBar().left()-56)/.8),0,100);
    } else if (gesture.action==Action::Move) {
        value.center=constrain(value.center+QPointF(delta.x()/width(),delta.y()/height()));
    } else if (gesture.action==Action::Scale) {
        const double distance=QLineF(start,f.pivot).length();
        if (distance>0) value.size=std::clamp(value.size*QLineF(point,f.pivot).length()/distance,.08,1.5);
    } else if (gesture.action==Action::Rotate) {
        const auto a=start-f.pivot,b=point-f.pivot;
        double angle=value.angle+qRadiansToDegrees(std::atan2(b.y(),b.x())-std::atan2(a.y(),a.x()));
        if (mods.testFlag(Qt::ShiftModifier)) angle=std::round(angle/15.)*15.;
        value.angle=std::remainder(angle,360.);
    } else if (gesture.action==Action::Pan) {
        const auto offset=f.fraction(f.local(point)-f.local(start));
        if (value.zoom>1) value.focus=constrain(f.focus-offset/value.zoom,.5/value.zoom);
    }
    apply(value,final);
    return true;
}

bool ReferenceOverlay::wheel(QWheelEvent *e) {
    if (!editing || sampling) return false;
    if (dragging() && gesture.action!=Action::Zoom) return true;
    const QPointF at=e->position();
    if (!dragging()) {
        for (int i=int(images.size())-1;i>=0;--i) {
            const auto &r=images.at(i);
            if (!shown(r) || r.locked) continue;
            const Frame f(r,size());
            if (!f.box.contains(f.local(at))) continue;
            gesture={Action::Zoom,i,at,r};
            current=i;
            update();
            if (select) select(i);
            break;
        }
    }
    if (!dragging()) return false;
    auto value=images.at(gesture.index);
    const Frame f(value,size());
    const auto units=e->pixelDelta().y()!=0 ? e->pixelDelta().y()/60. : e->angleDelta().y()/120.;
    const double zoom=std::clamp(value.zoom*std::pow(1.2,units),1.,12.);
    if (zoom!=value.zoom) {
        // Preserve the pixel under the pointer, even after rotation or reflection.
        const auto offset=f.fraction(f.local(at));
        value.focus=constrain(f.focus+offset*(1/value.zoom-1/zoom),.5/zoom);
        value.zoom=zoom;
    }
    apply(value,e->phase()==Qt::NoScrollPhase || e->phase()==Qt::ScrollEnd);
    return true;
}

bool ReferenceOverlay::eventFilter(QObject *object,QEvent *event) {
    if (object!=parentWidget()) return false;
    const auto type=event->type();
    if (type==QEvent::Resize || type==QEvent::Show) setGeometry(parentWidget()->rect());
    if (type==QEvent::WindowDeactivate || type==QEvent::Hide) cancel();
    if (suppressed || isHidden() || size().isEmpty()) return false;
    if ((type==QEvent::ShortcutOverride || type==QEvent::KeyPress) && (sampling || dragging()) &&
        static_cast<QKeyEvent *>(event)->key()==Qt::Key_Escape) {
        if (type==QEvent::KeyPress) cancel();
        event->accept();return true;
    }
    bool handled=false;
    if (type==QEvent::MouseButtonPress || type==QEvent::MouseButtonDblClick ||
        type==QEvent::MouseMove || type==QEvent::MouseButtonRelease) {
        const auto *e=static_cast<QMouseEvent *>(event);
        if (e->source()!=Qt::MouseEventNotSynthesized) return false;
        if (type==QEvent::MouseMove) handled=move(e->position(),e->modifiers(),false,false);
        else if (e->button()==Qt::LeftButton) {
            handled=type==QEvent::MouseButtonRelease ? move(e->position(),e->modifiers(),false,true)
                                                     : begin(e->position(),e->modifiers(),false);
        }
    } else if (type==QEvent::TabletPress || type==QEvent::TabletMove || type==QEvent::TabletRelease) {
        const auto *e=static_cast<QTabletEvent *>(event);
        handled=type==QEvent::TabletPress ? begin(e->position(),e->modifiers(),true)
                                         : move(e->position(),e->modifiers(),true,type==QEvent::TabletRelease);
    } else if (type==QEvent::Wheel) handled=wheel(static_cast<QWheelEvent *>(event));
    if (handled) event->accept();
    return handled;
}
} // namespace cel
