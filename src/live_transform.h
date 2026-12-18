#pragma once
#include "canvas_inspector.h"
#include "pixel_handles.h"

class QButtonGroup;
class QDoubleSpinBox;
class QComboBox;
class QLabel;
class QPushButton;

namespace cel {
class Canvas;
class LiveTransform final : public CanvasInspector {
public:
    LiveTransform(Session &,Canvas &,QWidget *parent=nullptr);
    bool open();
    void closeTool();
    bool active() const {return lift.has_value();}
    bool apply();
    bool transformsPixels() const override {return active();}
    void sync() override;
    void overlay(QPainter &,const QTransform &) const override;
    bool press(QPointF,const QTransform &,Qt::KeyboardModifiers) override;
    void move(QPointF,const QTransform &,Qt::KeyboardModifiers,bool final) override;
    bool cancel() override;
    bool keyPress(int,Qt::KeyboardModifiers) override;
    Qt::CursorShape cursorAt(QPointF,const QTransform &) const override;

private:
    Session &s;
    Canvas &canvas;
    PixelHandles handles;
    std::optional<PixelLift> lift;
    std::optional<Document> draft;
    QTransform sampledMatrix;
    bool sampledBilinear=true;
    struct Source {
        quint64 version;
        int scene,layer,drawing,art,frame;
        qint64 mask;
        bool operator==(const Source &) const = default;
    };
    Source source{};
    Source current() const;
    bool matches() const;
    void rebuild();
    void dismiss();
    void focusSource();
    bool eventFilter(QObject *,QEvent *) override;
    QLabel *target,*frames,*message;
    QDoubleSpinBox *x,*y,*angle,*widthPercent,*heightPercent;
    QButtonGroup *modes;
    QPushButton *flipX,*flipY,*snap,*applyButton;
    QComboBox *sampling;
};
} // namespace cel
