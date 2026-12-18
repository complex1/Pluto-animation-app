#pragma once
#include "canvas_inspector.h"
class QPushButton;
namespace cel {
class InlineColor;
class LiveBackground final : public CanvasInspector {
    Session &s;
    InlineColor *editor;
    QPushButton *clear;
    bool previewing=false;
    void change(QColor color,bool final);
public:
    explicit LiveBackground(Session &,QWidget *parent=nullptr);
    void sync() override;
    bool cancel() override;
    void overlay(QPainter &,const QTransform &) const override {}
    bool press(QPointF,const QTransform &,Qt::KeyboardModifiers) override {return false;}
    void move(QPointF,const QTransform &,Qt::KeyboardModifiers,bool) override {}
    bool allowsDrawing() const override {return true;}
};
}
