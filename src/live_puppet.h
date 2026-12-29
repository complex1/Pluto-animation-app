#pragma once
#include "canvas_inspector.h"
#include "puppet_animation.h"
#include "transform.h"
#include "transform_actions.h"
#include <QTimer>

class QDoubleSpinBox;
class QComboBox;
class QLabel;
class QHBoxLayout;
class QSlider;
class QSpinBox;

namespace cel {
class Canvas;

class PuppetKeys;
class LivePuppet final : public CanvasInspector {
public:
    LivePuppet(Session &,Canvas &,QWidget *parent=nullptr);
    std::function<void()> historyChanged;
    bool open();
    void closeTool();
    bool active() const {return lift.has_value();}
    bool transformsPixels() const override {return active();}
    bool apply();
    bool animating() const {return active() && animated;}
    bool editsPuppet() const override {return animating();}
    bool toggleKey() override;
    bool jumpKey(int direction) override;
    bool keyPose();
    int focusPin() const {return state.single()<animation.pins.size()?state.single():-1;}
    int property() const;
    void focusProperty(int pin,int channel);
    std::function<void()> focusChanged,canvasPressed;
    std::function<void(int)> chooseArtwork;
    std::function<void(bool)> autoKeyChanged;
    std::function<void()> modeChanged;
    bool canUndo() const {return !before.isEmpty();}
    bool canRedo() const {return !after.isEmpty();}
    void history(bool back);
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
    struct Source {
        quint64 version;
        int scene,layer,drawing,art,frame;
        qint64 mask;
        bool rest;
        bool operator==(const Source &) const = default;
    } source{};
    int selectionDrawing=-1,selectionArtwork=-1;
    Source current() const;
    bool matches() const;
    struct State {
        QVector<PuppetPin> pins;
        PuppetBasis basis;
        QSet<int> selected;
        PuppetGrid grid=PuppetGrid::Triangles;
        int density=20,expansion=3;
        bool selection=false;
        int single() const {return selected.size()==1?*selected.cbegin():-1;}
    } state;
    struct Gesture {
        State original;
        QPointF start;
        int index;
        bool rotate,added;
    };
    std::optional<Gesture> drag;
    std::optional<PixelLift> lift;
    QImage coverage;
    PuppetMesh surface;
    QVector<State> before,after;
    // Animated edits go straight to the document. Only Pixels mode keeps
    // a private history of intermediate poses until Apply.
    bool animated=true,committing=false,curveDraft=false;
    PuppetAnimation animation;
    int begin=0,end=1;
    PuppetKeys *keys;
    QPushButton *animateMode,*pixelsMode,*discard;
    QWidget *pinActions;
    QPushButton *selectPins;
    QWidget *settings,*pixelRotation;
    QHBoxLayout *animatedPins,*pixelPins;
    bool bind(bool preserveSelection=false);
    bool saveAnimation(PuppetAnimation next);
    void recordKeys();
    void updateAnimation();
    void syncMode();
    QTimer renderTimer;
    quint64 generation=0;
    bool busy=false,queued=false;
    bool valid=false,comparing=false;
    TransformActions::Action held=TransformActions::None;
    bool pressing=false;
    QComboBox *target;
    QLabel *pinCount,*message;
    QPushButton *selectedArea,*whole,*triangles,*rectangles,*showMesh,*compare,*reset,*remove,*resetPin,*applyButton;
    QDoubleSpinBox *angle;
    QSpinBox *density,*expansion;
    bool rebuild(State next);
    void setParameters(State next);
    void record(State original);
    void updateControls();
    void pose(bool defer=false);
    void render();
    void previewDrag();
    void display(Surface pixels);
    void fitMesh();
    void dismiss();
    void removeSelected();
    void rotatePin(double value);
    int pinAt(QPointF point) const;
    QPointF rotationGrip() const;
    bool onRing(QPointF point) const;
    TransformActions actionBox() const;
    bool eventFilter(QObject *,QEvent *) override;
};
}
