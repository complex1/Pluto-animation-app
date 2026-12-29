#include "canvas.h"
#include "slider_style.h"
#include "ui_theme.h"
#include "canvas_inspector.h"
#include <QChildEvent>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QToolTip>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QSlider>
#include <QToolButton>
#include <algorithm>
#include <cmath>

namespace cel {
namespace {
using Shape=SelectionOptions::Shape;
using Operation=SelectionOptions::Operation;

Operation combineMode(Operation fallback,Qt::KeyboardModifiers modifiers) {
    const bool add=modifiers.testFlag(Qt::ShiftModifier);
    const bool subtract=modifiers.testFlag(Qt::AltModifier);
    if (add && subtract) return Operation::Intersect;
    if (add) return Operation::Add;
    if (subtract) return Operation::Subtract;
    return fallback;
}

bool polygonKey(int key) {
    return key==Qt::Key_Return || key==Qt::Key_Enter || key==Qt::Key_Backspace || key==Qt::Key_Delete;
}

QFrame *selectionStrip(Canvas *canvas,QString id) {
    auto *frame=new QFrame(canvas);
    frame->setObjectName(id);
    frame->setCursor(Qt::ArrowCursor);
    frame->setStyleSheet(ui::style(R"(
        QFrame {background:@panel;border:1px solid @line;border-radius:8px;}
        QLabel {border:0;color:@text;font-size:11px;}
        QToolButton {background:@control;color:@text;border:1px solid transparent;
                     border-radius:4px;padding:0;font-size:11px;}
        QToolButton:hover {background:@hover;}
        QToolButton:disabled {color:@muted;background:@panel;}
        QToolButton:checked,QToolButton[primary="true"]:enabled {background:@selected;color:@onSelected;}
    )"));
    auto *column=new QVBoxLayout(frame);
    column->setContentsMargins(5,5,5,5);
    column->setSpacing(3);
    return frame;
}

QHBoxLayout *stripRow(QWidget *strip) {
    auto *row=new QHBoxLayout;
    row->setSpacing(3);
    static_cast<QVBoxLayout *>(strip->layout())->addLayout(row);
    return row;
}

QToolButton *stripAction(QHBoxLayout *row,QString name,QString text,QString tip,int width,bool primary=false) {
    auto *b=new QToolButton;
    b->setObjectName(name);
    b->setText(text);
    b->setAccessibleName(text);
    b->setFocusPolicy(Qt::NoFocus);
    b->setCursor(Qt::PointingHandCursor);
    b->setToolTip(tip);
    b->setProperty("primary",primary);
    b->setFixedSize(width,30);
    row->addWidget(b);
    return b;
}

QPolygonF corners(const QRectF &r) {
    return {r.topLeft(),r.topRight(),r.bottomRight(),r.bottomLeft()};
}

QPainterPath regionPath(Shape shape,const QRectF &bounds) {
    QPainterPath path;
    if (shape==Shape::Ellipse) path.addEllipse(bounds);
    else path.addRect(bounds);
    return path;
}
}

bool Canvas::event(QEvent *e) {
    // Ordinary buttons ignore tablet events so Qt can deliver the equivalent
    // mouse click. Never consume that pen press as a new stroke underneath
    // a canvas toolbar, including its padding and disabled controls.
    if (e->type()==QEvent::ChildPolished) {
        auto *child=static_cast<QChildEvent *>(e)->child();
        if (auto *overlay=qobject_cast<QWidget *>(child); overlay && !overlay->isWindow())
            overlay->setAttribute(Qt::WA_NoMousePropagation);
    }
    if (figureActive() && e->type()==QEvent::WindowDeactivate) cancelFigure();
    if (inspector && e->type()==QEvent::Leave) inspector->pointer(std::nullopt,0.);
    if (inspecting && (e->type()==QEvent::WindowDeactivate || e->type()==QEvent::UngrabMouse))
        cancelInspectorGesture();
    if (e->type()==QEvent::Resize && editingShape()) positionShapeBar();
    // The main window also binds Return to playback and Backspace to
    // deleting drawings. Keep those shortcuts out of an open polygon.
    if (e->type()==QEvent::ShortcutOverride) {
        const auto *press=static_cast<QKeyEvent *>(e);
        const int key=press->key();
        if (inspector && !inspector->allowsDrawing() && !readOnlyPreview() &&
            !(press->modifiers() & (Qt::ControlModifier|Qt::AltModifier|Qt::MetaModifier)) &&
            (key==Qt::Key_Return || key==Qt::Key_Enter || key==Qt::Key_Delete ||
             key==Qt::Key_Backspace || (key>=Qt::Key_Left && key<=Qt::Key_Down))) {
            e->accept();
            return true;
        }
        if ((rulerMode && !readOnlyPreview() && (key==Qt::Key_Escape || key==Qt::Key_Return ||
                key==Qt::Key_Enter || key==Qt::Key_Backspace || key==Qt::Key_Delete)) ||
            (editingShape() && (key==Qt::Key_Escape || key==Qt::Key_Return || key==Qt::Key_Enter ||
            (key>=Qt::Key_1 && key<=Qt::Key_6))) ||
            (figureActive() && (key==Qt::Key_Escape || polygonKey(key) || press->matches(QKeySequence::Undo))) ||
            ((polygonActive() || editingSelection()) && (polygonKey(key) || press->matches(QKeySequence::Undo))) ||
            ((hasSelection() || selectingPixels()) && (key==Qt::Key_Backspace || key==Qt::Key_Delete)) ||
            (selectingPixels() && key==Qt::Key_Escape)) {
            e->accept();
            return true;
        }
    }
    return QWidget::event(e);
}

void Canvas::cancelSelectionGesture() {
    if (!selectingPixels()) return;
    if (polygonBar) polygonBar->hide();
    if (selectionEdit) {
        selectionEdit.reset();
        regionBar->hide();
        regionBar->deleteLater();
        regionBar=nullptr;
    }
    if (movingVectors) shapePreview.reset();
    movingVectors=false;
    selecting=false;
    polygon.clear();
    setMouseTracking(motion);
    dragPath={};
    reference={};
    wandPreview={};
    picker.cancel();
    update();
}

void Canvas::selectGesture(bool start,bool stop,QPointF point,Qt::KeyboardModifiers modifiers) {
    const auto shape=selectionOptions.shape;
    const auto local=artworkTransform().inverted().map(point);
    const auto size=s.project.doc.size;
    if (start) {
        if (selecting || filling || polygonActive() || picker.active()) return;
        const bool replaying=!traceImage.isNull();
        prepare();
        if (replaying) {changed();return;}
        operation=combineMode(selectionOptions.operation,modifiers);
        if (shape==Shape::Wand) {
            seed={qFloor(local.x()),qFloor(local.y())};
            if (!QRect({},size).contains(seed) ||
                !QRectF({},size).contains(sceneTransform().inverted().map(point))) return;
            if (!wandOptions.visible && (!s.artwork() || s.artwork()->stack.group)) {
                QToolTip::showText(mapToGlobal(point.toPoint()),"Select pixel artwork or sample all visible layers.",this);
                return;
            }
            FillOptions options;
            if (wandOptions.visible) options.reference=FillOptions::Reference::Visible;
            reference=sampleLayer(options);
            if (reference.isNull()) return;
            dragStart=point;
            previewThreshold=-1;
        } else {
            dragStart=local;
            dragPath=QPainterPath(local);
        }
        selecting=true;
    }
    if (shape==Shape::Wand) {
        const int tolerance=std::clamp(wandOptions.tolerance+qRound(point.x()-dragStart.x()),0,255);
        if (previewThreshold!=tolerance) {
            previewThreshold=tolerance;
            const auto mask=wandMask(reference,seed,tolerance,wandOptions.contiguous,selectionOptions.feather);
            if (mask.isNull()) { cancelSelectionGesture();changed();return; }
            wandPreview=selection;
            wandPreview.combine(mask,operation);
        }
        if (stop) {
            wandOptions.tolerance=previewThreshold;
            lastRegion=RegionSource{s.target,s.version,wandPreview.mask.cacheKey(),selectionOptions,
                                    wandOptions,seed,{},operation==Operation::Replace ? PixelSelection{} : selection};
            lastRegion->options.operation=operation;
            selection=std::move(wandPreview);
        }
    } else {
        if (shape==Shape::Freehand) {
            if (local!=dragPath.currentPosition()) dragPath.lineTo(local);
            if (stop) dragPath.closeSubpath();
        } else {
            dragPath={};
            const auto bounds=QRectF(dragStart,local).normalized();
            if (shape==Shape::Ellipse) dragPath.addEllipse(bounds);
            else dragPath.addRect(bounds);
        }
        if (stop) {
            if (!dragPath.boundingRect().isEmpty() && (shape!=Shape::Freehand || dragPath.elementCount()>=4)) {
                lastRegion.reset();
                if (shape==Shape::Ellipse || shape==Shape::Rectangle) {
                    lastRegion=RegionSource{s.target,s.version,0,selectionOptions,{}, {},dragPath.boundingRect(),
                                            operation==Operation::Replace ? PixelSelection{} : selection};
                    lastRegion->options.operation=operation;
                }
                selection.apply(size,dragPath,operation,selectionOptions.feather);
                if (lastRegion) lastRegion->maskKey=selection.mask.cacheKey();
            } else if (operation==Operation::Replace) {selection={};lastRegion.reset();}
        }
    }
    if (stop) cancelSelectionGesture();
    else update();
    if (start || stop) changed();
}

void Canvas::mouseDoubleClickEvent(QMouseEvent *e) {
    if (motionInput() && e->button()==Qt::LeftButton && !playing && !cameraPreview && !readOnlyPreview() &&
        !inspector && !fx.active && !panning && !handles.dragging() && s.row().stack.group) {
        const int child=motionChildAt(e->position());
        if (child>=0) {
            if (prepare) prepare();
            s.artworkScope=false;
            if (s.row().stack.collapsed) {
                auto next=s.project.doc;
                next.layers[s.target.row].stack.collapsed=false;
                if (!s.commit(std::move(next),{child,s.target.frame,0})) return;
            }
            if (motionChildSelected) motionChildSelected(child);
            else {s.select({child,s.target.frame,0});if (changed) changed();}
            updateCursor();update();
        }
        e->accept();
        return;
    }
    if (tool==Tool::Select && !motion && !cameraPreview && !playing &&
        selectionOptions.shape==Shape::Polygon && e->button()==Qt::LeftButton) {
        // Qt already delivered the first of the pair as a normal click.
        if (polygonActive()) polygonPoint(e->position(),true,e->modifiers());
        e->accept();
        return;
    }
    QWidget::mouseDoubleClickEvent(e);
}

void Canvas::polygonPoint(QPointF point,bool last,Qt::KeyboardModifiers modifiers) {
    if (!polygonActive()) {
        const bool replaying=!traceImage.isNull();
        prepare();
        if (replaying) {changed();return;}
        setFocus(Qt::MouseFocusReason);
        setMouseTracking(true);
        operation=combineMode(selectionOptions.operation,modifiers);
    }
    const auto view=artworkTransform();
    if (polygon.size()>=3 && QLineF(view.map(polygon.first()),point).length()<=8) {
        closePolygon();
        return;
    }
    polygonHover=point;
    if (polygon.isEmpty() || QLineF(view.map(polygon.last()),point).length()>(last ? 4. : 1.))
        polygon.append(view.inverted().map(point));
    if (last && polygon.size()>=3) {closePolygon();return;}
    positionSelectionBar();
    update();
    changed();
}

void Canvas::removeCorner() {
    if (!polygonActive()) return;
    if (polygon.size()==1) cancelSelectionGesture();
    else {polygon.removeLast();positionSelectionBar();}
    update();
    changed();
}

void Canvas::closePolygon() {
    if (polygon.size()<3) return;
    QPainterPath path;
    path.addPolygon(polygon);
    path.closeSubpath();
    if (!path.simplified().isEmpty()) {
        lastRegion.reset();
        selection.apply(s.project.doc.size,path,operation,selectionOptions.feather);
    }
    cancelSelectionGesture();
    changed();
}

void Canvas::positionSelectionBar() {
    const auto map=artworkTransform();
    QRectF anchor;
    QWidget *bar=nullptr;
    if (polygonActive()) {
        if (!polygonBar) {
            polygonBar=selectionStrip(this,"polygonActions");
            auto *row=stripRow(polygonBar);
            auto *undo=stripAction(row,"polygonUndoPoint","Undo point","Remove the last vertex · Backspace",79);
            auto *cancel=stripAction(row,"polygonCancel","Cancel","Discard these vertices · Esc",58);
            auto *close=stripAction(row,"polygonClose","Close","Join the last point to the first · Enter",53,true);
            connect(undo,&QToolButton::clicked,this,&Canvas::removeCorner);
            connect(cancel,&QToolButton::clicked,this,[this]{cancelSelectionGesture();if (changed) changed();});
            connect(close,&QToolButton::clicked,this,&Canvas::closePolygon);
        }
        polygonBar->findChild<QToolButton *>("polygonClose")->setEnabled(polygonCorners()>=3);
        anchor=QRectF(map.map(polygon.last()),QSizeF(0,0));
        bar=polygonBar;
    } else if (selectionEdit) {
        const auto &source=selectionEdit->source;
        bar=regionBar;
        if (selectionEdit->handle>=0) {bar->hide();return;}
        anchor=source.options.shape==Shape::Wand ? QRectF(map.map(QPointF(source.seed)),QSizeF(0,0)) :
                map.mapRect(source.bounds);
    } else return;
    bar->layout()->activate();
    bar->adjustSize();
    const int x=qRound(anchor.center().x())-bar->width()/2;
    const int below=qRound(anchor.bottom())+20,above=qRound(anchor.top())-bar->height()-20;
    const int y=below+bar->height()+6<=height() ? below : above>=6 ? above : height()-bar->height()-6;
    bar->move(std::clamp(x,6,std::max(6,width()-bar->width()-6)),
              std::clamp(y,6,std::max(6,height()-bar->height()-6)));
    bar->show();
    bar->raise();
}

bool Canvas::currentRegion() const {
    if (!lastRegion || !hasSelection() || lastRegion->maskKey!=selection.mask.cacheKey() ||
        lastRegion->version!=s.version || lastRegion->options.shape!=selectionOptions.shape ||
        tool!=Tool::Select || readOnlyPreview() || playing || cameraPreview || !traceImage.isNull()) return false;
    const auto &target=lastRegion->target;
    return target.row==s.target.row && target.art==s.target.art && target.frame==s.target.frame;
}

bool Canvas::canAdjustOutline() const {
    return !selectingPixels() && currentRegion() && (selectionOptions.shape==Shape::Rectangle ||
                                                    selectionOptions.shape==Shape::Ellipse);
}

bool Canvas::canRefineWand() const {
    return !selectingPixels() && currentRegion() && selectionOptions.shape==Shape::Wand;
}

bool Canvas::beginSelectionEdit() {
    if (!canAdjustOutline() && !canRefineWand()) return false;
    setFocus(Qt::OtherFocusReason);
    selectionEdit=RegionEdit{*lastRegion,selection,{},{}};
    regionBar=selectionStrip(this,"selectionEditBar");
    const auto shape=selectionOptions.shape;
    auto *row=stripRow(regionBar);
    if (shape==Shape::Wand) {
        const auto &settings=selectionEdit->source.wand;
        row->addWidget(new QLabel("Tolerance"));
        auto *slider=makePropertySlider();
        slider->setObjectName("refineTolerance");
        slider->setAccessibleName("Tolerance");
        slider->setRange(0,255);
        slider->setValue(settings.tolerance);
        slider->setFocusPolicy(Qt::NoFocus);
        row->addWidget(slider,1);
        auto *label=new QLabel(QString::number(settings.tolerance));
        label->setFixedWidth(28);
        label->setAlignment(Qt::AlignRight|Qt::AlignVCenter);
        row->addWidget(label);
        connect(slider,&QSlider::valueChanged,this,[this,label](int n){
            if (!selectionEdit) return;
            label->setText(QString::number(n));
            selectionEdit->source.wand.tolerance=n;
            previewRegion();
        });
        row=stripRow(regionBar);
        auto *contiguous=stripAction(row,"refineContiguous","Contiguous","Limit matches to connected pixels",77);
        contiguous->setCheckable(true);
        contiguous->setChecked(settings.contiguous);
        connect(contiguous,&QToolButton::clicked,this,[this](bool on){
            selectionEdit->source.wand.contiguous=on;
            previewRegion();
        });
        auto *source=stripAction(row,"refineSource",settings.visible?"All visible":"Artwork",
                                 "Switch between all visible layers and the current artwork",76);
        source->setEnabled(s.artwork() && !s.artwork()->stack.group);
        connect(source,&QToolButton::clicked,this,[this,source]{
            auto &visible=selectionEdit->source.wand.visible;
            visible=!visible;
            source->setText(visible?"All visible":"Artwork");
            source->setAccessibleName(source->text());
            reference={};
            previewRegion();
        });
    } else {
        auto *move=new QLabel("Move outline");
        row->addWidget(move);
        auto *equal=stripAction(row,"selectionEqual",shape==Shape::Ellipse?"Circle":"Square",
                                "Constrain both dimensions equally · Shift while resizing",59);
        equal->setCheckable(true);
        connect(equal,&QToolButton::clicked,this,[this](bool on){
            selectionEdit->equal=on;
            if (!on) return;
            auto &r=selectionEdit->source.bounds;
            const auto center=r.center();
            const double side=std::min(r.width(),r.height());
            r.setSize({side,side});
            r.moveCenter(center);
            previewRegion();
            positionSelectionBar();
        });
    }
    auto *cancel=stripAction(row,"selectionEditCancel","Cancel","Keep the original selection · Esc",54);
    auto *apply=stripAction(row,"selectionEditApply","Apply","Keep this selection · Enter",54,true);
    connect(cancel,&QToolButton::clicked,this,[this]{cancelSelectionGesture();if (changed) changed();});
    connect(apply,&QToolButton::clicked,this,&Canvas::acceptRegion);
    positionSelectionBar();
    update();
    if (changed) changed();
    return true;
}

void Canvas::previewRegion() {
    auto &edit=*selectionEdit;
    const auto &src=edit.source;
    auto next=src.base;
    if (src.options.shape==Shape::Wand) {
        if (reference.isNull()) {
            FillOptions options;
            if (src.wand.visible) options.reference=FillOptions::Reference::Visible;
            reference=sampleLayer(options);
        }
        const auto mask=wandMask(reference,src.seed,src.wand.tolerance,src.wand.contiguous,src.options.feather);
        if (mask.isNull()) next={};
        else next.combine(mask,src.options.operation);
    } else {
        next.apply(s.project.doc.size,regionPath(src.options.shape,src.bounds),src.options.operation,src.options.feather);
    }
    edit.preview=std::move(next);
    regionBar->findChild<QToolButton *>("selectionEditApply")->setEnabled(!edit.preview.mask.isNull());
    update();
}

void Canvas::acceptRegion() {
    if (!selectionEdit || selectionEdit->handle>=0 || selectionEdit->preview.mask.isNull()) return;
    if (currentRegion()) {
        lastRegion=std::move(selectionEdit->source);
        selection=std::move(selectionEdit->preview);
        lastRegion->maskKey=selection.mask.cacheKey();
        if (lastRegion->options.shape==Shape::Wand) wandOptions=lastRegion->wand;
    }
    cancelSelectionGesture();
    if (changed) changed();
}

void Canvas::regionGesture(bool start,bool stop,bool pen,QPointF point,Qt::KeyboardModifiers modifiers) {
    auto &edit=*selectionEdit;
    if (edit.source.options.shape==Shape::Wand) return;
    const auto map=artworkTransform();
    if (!map.isInvertible()) return;
    auto &r=edit.source.bounds;
    const auto local=map.inverted().map(point);
    if (start) {
        if (edit.handle>=0) return;
        edit.initial=r;
        edit.grab=local;
        const auto handles=map.map(corners(r));
        double nearest=14.;
        for (int i=0;i<4;++i) {
            const auto distance=QLineF(point,handles[i]).length();
            if (distance<nearest) {edit.handle=i;nearest=distance;}
        }
        if (edit.handle<0 && r.contains(local)) edit.handle=4;
        tablet=pen;
        positionSelectionBar();
        return;
    }
    if (edit.handle<0 || tablet!=pen) return;
    if (edit.handle==4) r=edit.initial.translated(local-edit.grab);
    else {
        const auto points=corners(edit.initial);
        const auto fixed=points[(edit.handle+2)%4];
        auto offset=points[edit.handle]+(local-edit.grab)-fixed;
        if (edit.equal || modifiers.testFlag(Qt::ShiftModifier)) {
            const double length=std::max(std::abs(offset.x()),std::abs(offset.y()));
            offset={std::copysign(length,offset.x()),std::copysign(length,offset.y())};
        }
        if (std::abs(offset.x())>=1 && std::abs(offset.y())>=1)
            r=QRectF(fixed,fixed+offset).normalized();
    }
    if (stop) {
        edit.handle=-1;
        previewRegion();
        positionSelectionBar();
    }
    update();
}

void Canvas::paintRegion(QPainter &p) const {
    const auto &edit=*selectionEdit;
    const auto &src=edit.source;
    // Use geometry while dragging. Rasterize and feather only once on release.
    if (edit.handle<0) edit.preview.paintOverlay(p);
    if (src.options.shape==Shape::Wand) return;
    const auto map=artworkTransform();
    p.save();
    p.resetTransform();
    p.setClipping(false);
    p.setRenderHint(QPainter::Antialiasing);
    const QColor ink(ui::accent);
    const auto path=map.map(regionPath(src.options.shape,src.bounds));
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(QColor(ui::well),3));
    p.drawPath(path);
    p.setPen(QPen(ink,1.5));
    p.drawPath(path);
    p.setPen(QPen(QColor(ui::well),1.5));
    p.setBrush(ink);
    for (const auto pt:map.map(corners(src.bounds))) p.drawEllipse(pt,5.,5.);
    p.restore();
}

void Canvas::paintPolygon(QPainter &p) const {
    p.save();
    QPolygonF points=artworkTransform().map(polygon);
    p.resetTransform();
    p.setRenderHint(QPainter::Antialiasing);
    const QColor tint=operation==Operation::Subtract ? QColor(ui::danger) : QColor(ui::accent);
    const bool close=points.size()>=3 && QLineF(points.first(),polygonHover).length()<=8;
    const auto hover=close ? points.first() : polygonHover;
    QPainterPath region;
    region.addPolygon(points);
    region.lineTo(hover);
    p.fillPath(region,ui::alpha(tint,38));
    p.setPen(QPen(QColor(ui::well),3,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));
    p.drawPath(region);
    p.setPen(QPen(tint,1.6,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));
    p.drawPath(region);
    if (points.size()>1 && !close) {
        p.setPen(QPen(QColor(ui::well),2,Qt::DotLine));
        p.drawLine(hover,points.first());
        p.setPen(QPen(Qt::white,1,Qt::DashLine));
        p.drawLine(hover,points.first());
    }
    p.setPen(QPen(QColor(ui::well),1.6));
    p.setBrush(Qt::white);
    for (const auto &vertex:points) p.drawEllipse(vertex,3.8,3.8);
    p.setBrush(tint);
    const double radius=close ? 7 : 5;
    p.drawEllipse(points.first(),radius,radius);
    p.restore();
}
}
