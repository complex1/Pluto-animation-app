#pragma once
#include "session.h"
#include <QWidget>
#include <functional>

namespace cel {
// Live inspector and main canvas share a session and a single playhead.
// Points use widget coordinates. The matrix maps stage pixels to the widget.
class CanvasInspector : public QWidget {
public:
    using QWidget::QWidget;
    std::function<void()> closeRequested, prepare;
    // Canvas coordinates excluding an open left or right floating drawer.
    std::function<QRect()> actionViewport;
    std::function<void(const Document *)> preview; // nullptr clears a temporary preview
    std::function<bool(Document)> commit; // commits to current target and refreshes
    std::function<void(int)> chooseRow, seek;
    std::function<void(QString)> notice;
    std::function<void(std::function<void(QColor)>)> pick; // invalid color for Escape
    virtual void sync() = 0;
    virtual void overlay(QPainter &,const QTransform &) const = 0;
    // Hover and pressure come from the same device that owns the gesture.
    virtual void pointer(std::optional<QPointF>,double) {}
    // Return true to capture this press and its following moves and release.
    virtual bool press(QPointF,const QTransform &,Qt::KeyboardModifiers) = 0;
    virtual void move(QPointF,const QTransform &,Qt::KeyboardModifiers,bool final) = 0;
    virtual bool cancel() = 0; // cancel current gesture, false if idle
    virtual Qt::CursorShape cursorAt(QPointF,const QTransform &) const {return Qt::ArrowCursor;}
    // This inspector owns a draft between drags and draws its own moving selection.
    virtual bool transformsPixels() const {return false;}
    virtual bool editsPuppet() const {return false;}
    virtual bool drawsSpacing() const {return false;}
    virtual bool drawsSkeleton() const {return false;}
    virtual int restRig() const {return -1;}
    virtual bool keyPress(int,Qt::KeyboardModifiers) {return false;}
    virtual bool toggleKey() {return false;}
    virtual bool jumpKey(int) {return false;}
    virtual int previewFrame() const {return -1;} // temporarily evaluate a timing draft
    virtual bool allowsDrawing() const {return false;}
};
}
