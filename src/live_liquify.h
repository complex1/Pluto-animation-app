#pragma once
#include "canvas_inspector.h"
#include <memory>

namespace cel {
class LiveLiquify final : public CanvasInspector {
    struct Panel;
    std::unique_ptr<Panel> panel;
public:
    explicit LiveLiquify(Session &,QWidget *parent=nullptr);
    ~LiveLiquify() override;
    void open();
    void closeTool();
    void resizeBrush(int direction);
    std::function<QImage()> selectionMask;
    std::function<bool()> editingRest;
    std::function<bool(QPointF)> canEditAt;
    std::function<QTransform()> artworkTransform;
    std::function<void()> repaintCanvas;
    void sync() override;
    void overlay(QPainter &,const QTransform &) const override;
    void pointer(std::optional<QPointF>,double pressure) override;
    bool press(QPointF,const QTransform &,Qt::KeyboardModifiers) override;
    void move(QPointF,const QTransform &,Qt::KeyboardModifiers,bool final) override;
    bool cancel() override;
    Qt::CursorShape cursorAt(QPointF,const QTransform &) const override;
};
}
