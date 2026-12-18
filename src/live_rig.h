#pragma once
#include "canvas_inspector.h"
#include "rig_editor.h"
#include <memory>

namespace cel {
class LiveRig final : public CanvasInspector {
    struct Panel;
    std::unique_ptr<Panel> panel;
public:
    explicit LiveRig(Session &,QWidget *parent=nullptr);
    ~LiveRig() override;
    void open(RigPage);
    RigPage page() const;
    bool drawsSkeleton() const override {return true;}
    int restRig() const override;
    void sync() override;
    void overlay(QPainter &,const QTransform &) const override;
    bool press(QPointF,const QTransform &,Qt::KeyboardModifiers) override;
    void move(QPointF,const QTransform &,Qt::KeyboardModifiers,bool final) override;
    bool cancel() override;
    Qt::CursorShape cursorAt(QPointF,const QTransform &) const override;
    bool keyPress(int,Qt::KeyboardModifiers) override;
    bool toggleKey() override;
    bool jumpKey(int direction) override;
};
}
