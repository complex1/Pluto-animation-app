#pragma once
#include <QImage>
#include <QPolygonF>
#include <QTransform>
#include <QWidget>
#include <functional>

namespace cel {

class NavigatorMap final : public QWidget {
public:
    explicit NavigatorMap(QWidget *parent=nullptr);
    void setImage(QImage);
    void setView(QSize stage,QSize viewport,const QTransform &stageToView,bool interactive);
    bool cancel();
    QRectF imageRect() const;
    QPolygonF viewportPolygon() const; // Four corners in widget coordinates, before clipping

    std::function<void(QPointF)> center; // Stage coordinates
    std::function<void(double)> zoom;
    std::function<void()> fit;
    std::function<void()> dragStarted,dragCancelled;

protected:
    bool event(QEvent *) override;
    void paintEvent(QPaintEvent *) override;
    void wheelEvent(QWheelEvent *) override;

private:
    enum class Pointer { None, Mouse, Pen };
    struct Drag {
        Pointer pointer=Pointer::None;
        QPointF start,original,anchor,last;
        bool moved=false;
    } drag;
    QImage image;
    QSize stageSize,viewSize;
    QTransform viewToStage;
    bool active=false;
    QPointF stagePoint(QPointF) const;
    void beginPan(QPointF,Pointer);
    void updatePan(QPointF,Pointer,bool release);
    void stopPan();
};

} // namespace cel
