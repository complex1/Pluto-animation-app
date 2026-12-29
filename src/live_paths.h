#pragma once
#include "canvas_inspector.h"
#include <memory>

namespace cel {

class LivePaths final : public CanvasInspector {
    struct Panel;
    std::unique_ptr<Panel> panel;
public:
    explicit LivePaths(Session &,QWidget *parent=nullptr);
    ~LivePaths() override;
    void open(bool morph,bool drawing=false);
    void setInk(QColor);
    bool morphing() const;
    std::function<void(int)> gradientRequested;
    std::function<void(QString)> propertyRequested;
    void sync() override;
    void overlay(QPainter &,const QTransform &) const override;
    bool press(QPointF,const QTransform &,Qt::KeyboardModifiers) override;
    void move(QPointF,const QTransform &,Qt::KeyboardModifiers,bool final) override;
    bool cancel() override;
    bool keyPress(int,Qt::KeyboardModifiers) override;
    bool toggleKey() override;
    bool jumpKey(int direction) override;
    Qt::CursorShape cursorAt(QPointF,const QTransform &) const override;
};
}
