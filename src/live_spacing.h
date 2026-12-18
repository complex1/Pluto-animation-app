#pragma once
#include "canvas_inspector.h"
#include "spacing_math.h"

class QSlider;
class QLabel;
class QSpinBox;
class QPushButton;
class QComboBox;

namespace cel {
class LiveSpacing final : public CanvasInspector {
public:
    explicit LiveSpacing(Session &);
    void open(int path=-1,int point=-1);
    void sync() override;
    bool drawsSpacing() const override {return true;}
    bool press(QPointF,const QTransform &,Qt::KeyboardModifiers) override;
    void move(QPointF,const QTransform &,Qt::KeyboardModifiers,bool final) override;
    void overlay(QPainter &,const QTransform &) const override;
    bool cancel() override;
    Qt::CursorShape cursorAt(QPointF,const QTransform &) const override;
    int activePath() const {return index;}
    void removeMark();
    std::function<void(int)> focusPath,createDrawings;
    std::function<void()> repaintCanvas;

private:
    enum class Mode { Freehand, Line, Points, Move };
    enum class Drag { None, Draw, Point, Path, Opacity };
    Session &s;
    Mode mode=Mode::Freehand;
    Drag drag=Drag::None;
    int index=-1,mark=-1,scene=-1;
    bool creating=true,busy=false;
    int lastCount=0;
    QPointF start,grab;
    quint64 version=0;
    SpacingGuide draft;
    QPushButton *create,*addPath,*visibility,*lock,*labels,*erasePath,*regenerate,*add,*remove,*previous,*next;
    QPushButton *modes[4],*kinds[3],*colors[5];
    QComboBox *paths,*ease;
    QSpinBox *first,*last,*step,*when,*hold;
    QSlider *opacity;
    QLabel *alpha,*hint,*counter;
    QWidget *markPane,*rangePane;
    const SpacingGuide &guide() const {return s.project.doc.spacing;}
    const SpacingPath *path() const;
    bool write(SpacingGuide);
    void change(std::function<void(SpacingGuide &)>);
    void refresh();
    void newPath();
    void selectPath(int);
    void choose(int point);
    void setMode(Mode);
    bool generate(SpacingPath &);
    void setRange(bool fromStart);
    void setFrame(int);
    void setHold(int);
    void setPoint(QPointF);
    int hit(QPointF,const QTransform &) const;
    void startDrag(Drag);
    void finishDrag();
};
} // namespace cel
