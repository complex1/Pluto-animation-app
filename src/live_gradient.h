#pragma once
#include "canvas_inspector.h"
#include <memory>

namespace cel {
class ColorStudio;
class LiveGradient final : public CanvasInspector {
    struct Panel;
    std::unique_ptr<Panel> panel;
public:
    explicit LiveGradient(Session &,QWidget *parent=nullptr);
    ~LiveGradient() override;
    void open(int shape=-1);
    void setLibrary(ColorStudio *library);
    bool useGradient(const Gradient &gradient,bool pair=false);
    std::function<void()> createLayer;
    void sync() override;
    void overlay(QPainter &,const QTransform &) const override;
    bool press(QPointF,const QTransform &,Qt::KeyboardModifiers) override;
    void move(QPointF,const QTransform &,Qt::KeyboardModifiers,bool final) override;
    bool cancel() override;
    Qt::CursorShape cursorAt(QPointF,const QTransform &) const override;
};
}
