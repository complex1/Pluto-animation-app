#pragma once

#include <QTimer>
#include <QElapsedTimer>
#include <QWidget>
#include <functional>

class QDoubleSpinBox;
class QPushButton;
class QSlider;
class QSpinBox;

namespace cel {
class Canvas;
class NavigatorMap;
struct WorkspaceLayout;

// A sibling of the canvas, so native tablet input over the controls cannot
// propagate to a drawing tool. Only placement lives in the workspace.
class NavigatorPanel final : public QWidget {
public:
    explicit NavigatorPanel(Canvas *canvas);
    void restore(const WorkspaceLayout &layout);
    void store(WorkspaceLayout &layout) const;
    void sync(bool artworkChanged=false);
    void queuePreview();
    void renderNow();
    bool cancel();
    void forgetView();
    std::function<void()> closeRequested, placementChanged;

protected:
    bool eventFilter(QObject *,QEvent *) override;
    void showEvent(QShowEvent *) override;
    void hideEvent(QHideEvent *) override;
    void mousePressEvent(QMouseEvent *) override;
    void mouseMoveEvent(QMouseEvent *) override;
    void mouseReleaseEvent(QMouseEvent *) override;
    void mouseDoubleClickEvent(QMouseEvent *) override;
    void paintEvent(QPaintEvent *) override;

private:
    Canvas *canvas;
    NavigatorMap *map;
    QWidget *controls;
    QPushButton *fold, *automatic, *horizontal, *vertical;
    QSlider *zoom, *angle;
    QDoubleSpinBox *percent;
    QSpinBox *degrees;
    QTimer repaintTimer;
    QElapsedTimer holding;
    QPushButton *back;
    std::function<void()> previous;
    void fit();
    void restorePrevious();
    bool folded=false, fittingBeforeDrag=false;
    QPointF position{1,0};
    int panelWidth=274;
    enum class Drag { None, Move, Left, Right } drag=Drag::None;
    QPoint startPointer;
    QPointF startPosition;
    QRect startBox;
    int startWidth=0;
    void toggleFold();
    QRect area() const;
    void place();
    void moveGrip(QPoint point);
    Drag hit(QPoint point) const;
    double scaleAt(int value) const;
    int sliderAt(double scale) const;
};
} // namespace cel
