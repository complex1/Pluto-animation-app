#pragma once

#include "canvas_inspector.h"
#include <memory>

namespace cel {

class LiveMesh final : public CanvasInspector {
public:
    explicit LiveMesh(Session &,QWidget *parent=nullptr);
    ~LiveMesh() override;
    void open();
    void sync() override;
    void overlay(QPainter &,const QTransform &) const override;
    bool press(QPointF,const QTransform &,Qt::KeyboardModifiers) override;
    void move(QPointF,const QTransform &,Qt::KeyboardModifiers,bool final) override;
    bool cancel() override;
    Qt::CursorShape cursorAt(QPointF,const QTransform &) const override;
    bool keyPress(int,Qt::KeyboardModifiers) override;
    bool toggleKey() override;
    bool jumpKey(int direction) override;
private:
    struct Panel;
    std::unique_ptr<Panel> panel;
};

}
