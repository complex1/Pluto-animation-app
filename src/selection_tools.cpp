#include "canvas.h"
#include "ui_theme.h"
#include "canvas_inspector.h"
#include <QKeyEvent>
#include <QMouseEvent>
#include <QToolTip>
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
}

bool Canvas::event(QEvent *e) {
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
            (polygonActive() && (polygonKey(key) || press->matches(QKeySequence::Undo))) ||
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
            if (!dragPath.boundingRect().isEmpty() && (shape!=Shape::Freehand || dragPath.elementCount()>=4))
                selection.apply(size,dragPath,operation,selectionOptions.feather);
            else if (operation==Operation::Replace) selection={};
        }
    }
    if (stop) cancelSelectionGesture();
    else update();
    if (start || stop) changed();
}

void Canvas::mouseDoubleClickEvent(QMouseEvent *e) {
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
    update();
    changed();
}

void Canvas::removeCorner() {
    if (!polygonActive()) return;
    if (polygon.size()==1) cancelSelectionGesture();
    else polygon.removeLast();
    update();
    changed();
}

void Canvas::closePolygon() {
    if (polygon.size()<3) return;
    QPainterPath path;
    path.addPolygon(polygon);
    path.closeSubpath();
    if (!path.simplified().isEmpty())
        selection.apply(s.project.doc.size,path,operation,selectionOptions.feather);
    cancelSelectionGesture();
    changed();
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
