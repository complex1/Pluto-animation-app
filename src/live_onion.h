#pragma once
#include "canvas_inspector.h"
#include <memory>

namespace cel {
class Canvas;

class LiveOnion final : public CanvasInspector {
public:
    LiveOnion(Session &, Canvas &);
    ~LiveOnion() override;
    void open();
    void resetScene();
    void pin(int frame);
    void flip(int slot); // 0 previous, 1 current, 2 next, -1 release
    void syncView(); // also applies while drawing with the inspector closed
    std::function<void(const QVector<int> &,const QVector<int> &)> framesChanged;
    std::function<void()> controlsChanged,flipChanged;
    bool allowsDrawing() const override;
    void sync() override;
    void overlay(QPainter &,const QTransform &) const override;
    bool press(QPointF,const QTransform &,Qt::KeyboardModifiers) override;
    void move(QPointF,const QTransform &,Qt::KeyboardModifiers,bool final) override;
    bool cancel() override;
    Qt::CursorShape cursorAt(QPointF,const QTransform &) const override;
protected:
    void hideEvent(QHideEvent *) override;
    bool eventFilter(QObject *,QEvent *) override;
private:
    struct Panel;
    std::unique_ptr<Panel> panel;
};
} // namespace cel
