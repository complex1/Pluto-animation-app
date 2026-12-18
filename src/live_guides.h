#pragma once
#include "canvas_inspector.h"
#include <memory>

namespace cel {
class LiveGuides final : public CanvasInspector {
    struct Panel;
    std::unique_ptr<Panel> panel;
public:
    explicit LiveGuides(Session &,QWidget *parent=nullptr);
    ~LiveGuides() override;
    void open(bool symmetry,bool fisheye=false);
    bool symmetryPage() const;
    void sync() override;
    void overlay(QPainter &,const QTransform &) const override;
    bool press(QPointF,const QTransform &,Qt::KeyboardModifiers) override;
    void move(QPointF,const QTransform &,Qt::KeyboardModifiers,bool final) override;
    bool cancel() override;
    Qt::CursorShape cursorAt(QPointF,const QTransform &) const override;
    bool allowsDrawing() const override;
};
}
