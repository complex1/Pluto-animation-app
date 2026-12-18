#include "navigator_map.h"
#include "ui_theme.h"
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QTabletEvent>
#include <QWheelEvent>
#include <algorithm>
#include <cmath>
#include <utility>

namespace cel {

NavigatorMap::NavigatorMap(QWidget *parent) : QWidget(parent) {
    setObjectName("navigatorMap");
    setAccessibleName(tr("Canvas navigator"));
    setAttribute(Qt::WA_OpaquePaintEvent);
}

void NavigatorMap::setImage(QImage value) {
    image=std::move(value);
    update();
}

void NavigatorMap::setView(QSize stage,QSize viewport,const QTransform &stageToView,bool interactive) {
    bool valid=false;
    viewToStage=stageToView.inverted(&valid);
    if (!valid) viewport={};
    active=interactive && !stage.isEmpty() && !viewport.isEmpty();
    if (!active || stage!=stageSize || viewport!=viewSize) stopPan();
    stageSize=stage;
    viewSize=viewport;
    if (drag.pointer==Pointer::None) setCursor(active ? Qt::OpenHandCursor : Qt::ArrowCursor);
    update();
}

QRectF NavigatorMap::imageRect() const {
    const auto area=QRectF(rect()).adjusted(5,5,-5,-5);
    if (stageSize.isEmpty() || area.isEmpty()) return {};
    QRectF result(QPointF(),QSizeF(stageSize).scaled(area.size(),Qt::KeepAspectRatio));
    result.moveCenter(area.center());
    return result;
}

QPolygonF NavigatorMap::viewportPolygon() const {
    const auto box=imageRect();
    if (box.isEmpty() || viewSize.isEmpty()) return {};
    QTransform stageToMap;
    stageToMap.translate(box.left(),box.top());
    stageToMap.scale(box.width()/stageSize.width(),box.height()/stageSize.height());
    const QRectF view{QPointF(),QSizeF(viewSize)};
    return (viewToStage*stageToMap).map(QPolygonF{
        view.topLeft(),view.topRight(),view.bottomRight(),view.bottomLeft()});
}

void NavigatorMap::paintEvent(QPaintEvent *) {
    QPainter p(this);
    p.fillRect(rect(),QColor(ui::well));
    const auto box=imageRect();
    if (box.isEmpty()) return;

    p.save();
    p.setClipRect(box);
    p.fillRect(box,QColor("#c6c8cf"));
    constexpr int tile=6;
    const QColor light("#e7e8ec");
    for (int y=0;y<box.height();y+=tile)
        for (int x=y/tile%2*tile;x<box.width();x+=2*tile)
            p.fillRect(QRectF(box.x()+x,box.y()+y,tile,tile),light);
    p.setRenderHint(QPainter::SmoothPixmapTransform);
    if (!image.isNull()) p.drawImage(box,image);
    p.restore();

    const auto polygon=viewportPolygon();
    if (polygon.isEmpty()) return;
    QPainterPath paper,view;
    paper.addRect(box);
    view.addPolygon(polygon);
    view.closeSubpath();
    // Intersect before stroking so the complete outline stays visible at Fit.
    const auto visible=paper.intersected(view);
    p.setRenderHint(QPainter::Antialiasing);
    p.fillPath(paper.subtracted(visible),QColor(12,13,14,124));
    if (visible.isEmpty()) return;
    p.strokePath(visible,QPen(ui::alpha(QColor(ui::well),180),3,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));
    p.strokePath(visible,QPen(QColor(ui::accent),1.6,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));
}

QPointF NavigatorMap::stagePoint(QPointF at) const {
    const auto box=imageRect();
    return (at-box.topLeft())*(stageSize.width()/box.width());
}

void NavigatorMap::beginPan(QPointF at,Pointer pointer) {
    if (drag.pointer!=Pointer::None || !active || !center || !imageRect().contains(at)) return;
    // Keep focus on the drawing surface. The editor routes Escape here.
    // A focus change would commit Shape Assist or discard a polygon.
    setCursor(Qt::ClosedHandCursor);
    const auto original=viewToStage.map(QRectF(QPointF(),viewSize).center());
    const bool inside=viewportPolygon().containsPoint(at,Qt::OddEvenFill);
    const auto anchor=inside ? original : stagePoint(at);
    drag={pointer,at,original,anchor,anchor,!inside};
    if (dragStarted) dragStarted();
    if (!inside && drag.pointer==pointer) center(anchor);
}

void NavigatorMap::updatePan(QPointF at,Pointer pointer,bool release) {
    if (drag.pointer!=pointer) return;
    // A tap inside the outline recenters. A drag keeps the grabbed point under
    // the pen, even as the canvas synchronously supplies new view transforms.
    if (QLineF(drag.start,at).length()>=3.) drag.moved=true;
    if (!drag.moved && !release) return;
    auto target=drag.moved ? drag.anchor+(stagePoint(at)-stagePoint(drag.start)) : stagePoint(drag.start);
    // Don't lose the stage when dragging past its edge. An already off-stage
    // center must still move smoothly back without snapping to the boundary.
    const auto limit=[](double value,double anchor,double span) {
        return std::clamp(value,std::min(0.,anchor),std::max(span,anchor));
    };
    target.setX(limit(target.x(),drag.anchor.x(),stageSize.width()));
    target.setY(limit(target.y(),drag.anchor.y(),stageSize.height()));
    const bool changed=target!=drag.last;
    drag.last=target;
    if (release) stopPan();
    if (changed && center) center(target);
}

void NavigatorMap::stopPan() {
    if (drag.pointer==Pointer::None) return;
    drag={};
    setCursor(active ? Qt::OpenHandCursor : Qt::ArrowCursor);
}

bool NavigatorMap::cancel() {
    if (drag.pointer==Pointer::None) return false;
    const auto previous=drag;
    stopPan();
    if (center && previous.last!=previous.original) center(previous.original);
    if (dragCancelled) dragCancelled();
    return true;
}

void NavigatorMap::wheelEvent(QWheelEvent *e) {
    const double ticks=e->pixelDelta().isNull() ? e->angleDelta().y()/120. : e->pixelDelta().y()/70.;
    e->accept();
    if (active && drag.pointer==Pointer::None && ticks && zoom) zoom(std::pow(1.15,ticks));
}

bool NavigatorMap::event(QEvent *e) {
    const auto type=e->type();
    if (type==QEvent::Hide || type==QEvent::Resize || type==QEvent::WindowDeactivate) stopPan();
    if ((type==QEvent::ShortcutOverride || type==QEvent::KeyPress) && drag.pointer!=Pointer::None &&
        static_cast<QKeyEvent *>(e)->key()==Qt::Key_Escape) {
        if (type==QEvent::KeyPress) cancel();
        e->accept();
        return true;
    }
    if (type==QEvent::TabletPress || type==QEvent::TabletMove || type==QEvent::TabletRelease) {
        auto *pen=static_cast<QTabletEvent *>(e);
        if (type==QEvent::TabletPress) beginPan(pen->position(),Pointer::Pen);
        else updatePan(pen->position(),Pointer::Pen,type==QEvent::TabletRelease);
        e->accept();
        return true;
    }
    if (type==QEvent::MouseButtonPress || type==QEvent::MouseButtonDblClick ||
        type==QEvent::MouseMove || type==QEvent::MouseButtonRelease) {
        auto *mouse=static_cast<QMouseEvent *>(e);
        if (mouse->source()==Qt::MouseEventNotSynthesized) {
            if (type==QEvent::MouseMove) updatePan(mouse->position(),Pointer::Mouse,false);
            else if (mouse->button()==Qt::LeftButton) {
                if (type==QEvent::MouseButtonPress) beginPan(mouse->position(),Pointer::Mouse);
                else if (type==QEvent::MouseButtonRelease) updatePan(mouse->position(),Pointer::Mouse,true);
                else if (active && drag.pointer==Pointer::None && fit) fit();
            }
        }
        e->accept();
        return true;
    }
    return QWidget::event(e);
}

} // namespace cel
