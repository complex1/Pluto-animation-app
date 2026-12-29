#pragma once
#include "canvas_inspector.h"
#include "pixel_handles.h"
#include "group_transform.h"
#include "transform_actions.h"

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
    std::function<void()> historyChanged,animate,reopen;
    bool open();
    bool openDuplicate();
    bool openPaste(const PixelClip &,bool merge);
    void closeTool();
    bool active() const {return lift.has_value() || group.has_value();}
    bool canUndo() const {return step>0;}
    bool canRedo() const {return step+1<steps.size();}
    void history(bool back);
    bool apply();
    bool resolvePreview();
    void quickSelect();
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
    QVector<QRectF> targets;
    QVector<QLineF> guides;
    QPointF pressOffset;
    QRectF movingInk;
    void alignEdges(Qt::KeyboardModifiers mods);
    TransformActions actionBox() const;
    TransformActions::Action held=TransformActions::None;
    bool pressing=false;
    std::optional<PixelLift> lift;
    std::optional<GroupTransform> group;
    std::optional<PastePlan> paste;
    bool startPaste(PixelClip clip,bool merge,bool duplicate);
    bool begin(QString operation={});
    void resetPose();
    void showModes();
    QTransform viewTransform() const;
    QRectF ink;
    bool clipped=false;
    QRectF bounds() const {return group ? group->bounds : QRectF(lift->clip.bounds);}
    bool timelineGroup() const {return group && group->timeline;}
    bool effectGroup() const {return group && group->usesEffects();}
    std::optional<Document> draft;
    QTransform sampledMatrix;
    bool sampledBilinear=true;
    // Rebuild each preview from the original pixels, keeping only the pose
    // and sampling option for each completed edit.
    struct Step {PixelPose pose; int sampling;};
    QVector<Step> steps;
    qsizetype step=-1;
    QDoubleSpinBox *previewField=nullptr;
    void setField(QDoubleSpinBox *,double);
    void restoreField();
    void recordStep();
    struct Source {
        quint64 version;
        int scene,layer,drawing,art,frame;
        qint64 mask;
        bool operator==(const Source &) const = default;
    };
    Source source{};
    Source current() const;
    bool matches() const;
    void updatePerspective();
    void rebuild();
    void dismiss();
    void focusSource();
    bool eventFilter(QObject *,QEvent *) override;
    QLabel *target,*frames,*message,*samplingLabel;
    QDoubleSpinBox *x,*y,*angle,*widthPercent,*heightPercent;
    QButtonGroup *modes;
    QPushButton *flipX,*flipY,*snap,*applyButton;
    QComboBox *sampling;
};
} // namespace cel
