#pragma once
#include "canvas_inspector.h"
#include <memory>

namespace cel {
// Text and path reveals share the same source-frame interval.
class LiveTitle final : public CanvasInspector {
    struct Panel;
    std::unique_ptr<Panel> panel;
public:
    explicit LiveTitle(Session &,QWidget *parent=nullptr);
    ~LiveTitle() override;
    void open(bool reveal=false,bool selectText=false);
    bool revealing() const;
    QRectF moveGrip() const;
    std::function<void(bool)> history;
    quint64 continueTypingFrom() const;
    std::function<void(QString)> propertyRequested;
    void sync() override;
    void overlay(QPainter &,const QTransform &) const override;
    bool press(QPointF,const QTransform &,Qt::KeyboardModifiers) override;
    void move(QPointF,const QTransform &,Qt::KeyboardModifiers,bool final) override;
    bool cancel() override;
    bool keyPress(int,Qt::KeyboardModifiers) override;
    Qt::CursorShape cursorAt(QPointF,const QTransform &) const override;
};
}
