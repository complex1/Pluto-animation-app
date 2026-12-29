#pragma once
#include "model.h"
#include <QAbstractScrollArea>
#include <QTimer>
#include <functional>

namespace cel {
// The sheet keeps viewport-sized geometry even for a 100,000-frame scene.
// Callbacks and cellRect use document rows and zero-based scene frames.
class ExposureGrid final : public QAbstractScrollArea {
public:
    explicit ExposureGrid(const Document &doc,QWidget *parent=nullptr);
    void sync(int row,int frame,int anchor,int path,bool follow);
    void setOnions(int before,int after,QColor earlier,QColor later);
    void setResizeValid(bool valid);
    void showShift(int frames) {shift=frames;viewport()->update();}
    void reveal();
    bool selectingRange=false, pickingPin=false;
    bool cancel();
    QRect cellRect(int row,int frame) const;
    std::function<void(int row,int frame,bool extend)> choose;
    std::function<void(int row,int frame)> split;
    std::function<void(int row,int frame,int duration,bool final)> resizeHold;
    std::function<void()> canceled;
    std::function<void(int frame)> pin;

protected:
    void paintEvent(QPaintEvent *) override;
    void resizeEvent(QResizeEvent *) override;
    void scrollContentsBy(int,int) override;
    bool event(QEvent *) override;
    bool viewportEvent(QEvent *) override;
    void mousePressEvent(QMouseEvent *) override;
    void mouseDoubleClickEvent(QMouseEvent *) override;
    void mouseMoveEvent(QMouseEvent *) override;
    void mouseReleaseEvent(QMouseEvent *) override;

private:
    const Document &doc;
    QVector<int> columns;
    static constexpr int line=24,header=30;
    int extent=0,cellWidth=68,gutter=52;
    int currentRow=-1,currentFrame=-1,anchor=-1,pathIndex=-1;
    int earlier=-1,later=-1;
    QColor earlierColor,laterColor;
    bool follow=false;

    enum class Mode { Idle,Scrub,Resize };
    struct Drag {
        Mode mode=Mode::Idle;
        int scene=-1,row=-1,layerId=-1,first=-1,last=-1,drawId=-1;
        int initialY=0,initialDuration=0,duration=0;
        bool extend=false,preview=false,valid=true;
        QPoint pointer;
    } drag;
    QTimer scroll;
    const SpacingPath *path() const;
    void layoutSheet();
    int xAt(int column) const;
    int yAt(int frame) const;
    int rowAt(int x) const;
    int frameAt(int y) const;
    const Drawing *grip(int row,int frame,int y) const;
    bool dragValid() const;
    void moveTo(QPoint pos);
    void paintHeader(QPainter &) const;
    void paintGutter(QPainter &,int frame,int y) const;
    void paintCell(QPainter &,int row,int frame,int x,int y) const;
    int shift=0;
    void paintDrag(QPainter &) const;
    QString help(QPoint) const;
};
} // namespace cel
