#pragma once
#include "canvas_inspector.h"
#include "exposure_edit.h"
#include <array>

class QLabel;
class QSpinBox;
class QComboBox;
class QPushButton;

namespace cel {
class Canvas;
class ExposureGrid;

// A second view of the active scene. The sheet never owns a copy of the
// timeline or the playhead. Only a pending hold drag has a temporary frame.
class LiveSheet final : public CanvasInspector {
public:
    LiveSheet(Session &,Canvas &);
    void open(int path);
    void resetScene();
    void sync() override;
    bool cancel() override;
    bool allowsDrawing() const override {return true;}
    void overlay(QPainter &,const QTransform &) const override {}
    bool press(QPointF,const QTransform &,Qt::KeyboardModifiers) override {return false;}
    void move(QPointF,const QTransform &,Qt::KeyboardModifiers,bool) override {}
    int previewFrame() const override {return draftFrame;}
    int activePath() const {return pathIndex;}
    void selectCell(int row,int frame,bool extend);
    std::function<void(int row,int frame)> navigate;
    std::function<bool(Document,int row,int frame)> publish;
    std::function<void(int)> pinFrame,focusPath;
    bool handleEdit(ExposureEdit);
    std::function<bool(const QKeySequence &,bool)> shortcut;
protected:
    bool eventFilter(QObject *,QEvent *) override;
    void hideEvent(QHideEvent *) override;
private:
    Session &s;
    Canvas &canvas;
    ExposureGrid *grid;
    QPushButton *ripple,*add,*split,*copy,*remove,*all,*match,*prev,*next;
    std::array<QPushButton *,4> cadence;
    QLabel *readout,*span;
    QComboBox *paths;
    QSpinBox *hold;
    QWidget *pathBar;
    int row=-1,frame=-1,anchor=-1,scene=-1,layer=-1,pathIndex=0,draftFrame=-1;
    quint64 version=0;
    bool internal=false,updating=false;
    void selectAll();
    void run(SheetAction,int value=1);
    void resizeHold(int row,int frame,int value,bool final);
    void clearDraft();
    void configureControls();
    bool key(QKeyEvent *,bool execute);
};
} // namespace cel
