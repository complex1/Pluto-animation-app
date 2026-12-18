#pragma once
#include "references.h"
#include <QCache>
#include <QWidget>
#include <functional>

namespace cel {

// A child of the canvas, in widget coordinates. The canvas keeps ownership
// of the pointer unless the press itself starts a reference gesture.
class ReferenceOverlay final : public QWidget {
public:
    explicit ReferenceOverlay(QWidget *canvas);
    void sync(const ReferenceBoards &,int selected,bool edit,bool sample,bool hidden);
    bool cancel();
    bool dragging() const;

    std::function<void(int)> select;
    std::function<void(int,const ReferenceImage &,bool)> change;
    std::function<void(QColor)> picked;
    std::function<void()> canceled;

protected:
    bool eventFilter(QObject *,QEvent *) override;
    void hideEvent(QHideEvent *) override;
    void paintEvent(QPaintEvent *) override;

private:
    enum class Action { None, Move, Scale, Rotate, Pan, Sample, Zoom };
    struct Gesture {
        Action action=Action::None;
        int index=-1;
        QPointF start;
        ReferenceImage before;
        bool tablet=false,changed=false;
    } gesture;
    struct Gray {
        QRectF crop;
        QImage pixels;
    };
    QCache<qint64,Gray> cache{24*1024}; // KiB, bounded independently of the project
    QVector<ReferenceImage> images;
    int board=-1,current=-1;
    bool editing=false,sampling=false,suppressed=true;
    QImage monochrome(const ReferenceImage &,QRectF crop,QSizeF frame);
    bool begin(QPointF,Qt::KeyboardModifiers,bool tablet);
    bool move(QPointF,Qt::KeyboardModifiers,bool tablet,bool final);
    bool wheel(QWheelEvent *);
    void apply(ReferenceImage,bool final);
};
} // namespace cel
