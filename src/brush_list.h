#pragma once
#include <QListWidget>
#include <QPainterPath>
#include <functional>

namespace cel {
struct Preset;
struct Stroke;
struct Surface;

// The preset dropdown, library rows, imports and studio preview use the
// same simulated pressure trail and tiled paint engine.
namespace brushpreview {
Stroke pen(const Preset &,QColor primary,QColor secondary,quint32 serial);
void trail(Surface &,Stroke,const QPainterPath &,int samples);
void swatches(Surface &,QSize area,QColor other);
QPixmap thumbnail(const Preset &);
} // namespace brushpreview

// Row positions can change under a filter. The item always carries its
// index in the complete library, shared with the secondary stamp picker.
class BrushList final : public QListWidget {
    enum class Intent { Idle, Choose, Favorite, Grip, Scroll, Reorder };
    Intent intent=Intent::Idle;
    QPersistentModelIndex pressed;
    QPoint origin;
    int scrollStart=0;
    bool tablet=false;
    int insertion=-1;
    void setInsertion(int row);
    void cancelGesture();
    void moveGesture(QPoint pos);
    void releaseGesture(QPoint pos);
    bool viewportEvent(QEvent *) override;
    void keyPressEvent(QKeyEvent *) override;
    void dragEnterEvent(QDragEnterEvent *) override;
    void dragMoveEvent(QDragMoveEvent *) override;
    void dropEvent(QDropEvent *) override;
    void paintEvent(QPaintEvent *) override;
public:
    enum Role { Index=Qt::UserRole, Star, Custom, Width };
    BrushList();
    static bool isolatedRun();
    bool reorderable=true,editable=true;
    std::function<void(int)> favorite;
    std::function<void(int,int)> reorder;
    std::function<void(QString)> importFile;
    std::function<void(int,QPoint)> menu;
    std::function<QPixmap(int)> render;
    QMap<int,QPixmap> previews;
    QString emptyMessage;
    void invalidate(int index);
};
}
