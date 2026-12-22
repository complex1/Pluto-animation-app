#pragma once

#include "layer_ops.h"
#include "session.h"
#include <QCache>
#include <QIcon>
#include <QPointer>
#include <QWidget>
#include <functional>

class QAction;
class QLabel;
class QLineEdit;
class QMenu;
class QPushButton;
class QSlider;
class QSpinBox;
class QTreeWidgetItem;

namespace cel {
class LayerTree;
namespace layerops { enum class DropPosition; }
class Layers final : public QWidget {
public:
    explicit Layers(Session &session);
    std::function<void()> prepare, changed, editSymbol, transformGroup;
    std::function<void(QString)> notice;
    std::function<QImage()> selectionMask;
    std::function<void()> openMasks;
    QWidget *maskPanel();
    std::function<void(bool)> hierarchy;
    std::function<void(const Document *)> preview;
    std::function<void(int)> renameTimeline;
    QVector<int> selectedRows() const { return children ? QVector<int>{s.target.row} : batch().roots; }
    void sync();
    void clearSelection();
    bool cancel();
    void focusSearch();
    void renameCurrent();
    void showTimelineMenu(int row,QPoint globalPosition);

private:
    using Edit = layerops::Edit;
    Session &s;
    class MaskPanel;
    QPointer<MaskPanel> masks;
    LayerTree *list;
    QVector<QTreeWidgetItem *> nodes;
    QVector<int> depths;
    // Up to 256 thumbnails of 72 × 44 pixels in total. The inputs are
    // implicitly shared with the open document, including nested symbols.
    QVector<Symbol> thumbnailLibrary;
    QCache<QPair<QString,int>, QIcon> symbolIcons{128};
    struct GraphicSource {
        std::optional<Title> title;
        std::optional<VectorArt> vector;
        Morph morph;
        bool operator==(const GraphicSource &) const = default;
    };
    QVector<GraphicSource> graphicSources;
    QCache<QPair<int,int>, QIcon> graphicIcons{128};
    void syncThumbnails();
    bool thumbnailsDeferred=false;
    void showEvent(QShowEvent *) override;
    void hideEvent(QHideEvent *) override;
    QPushButton *rowsTab, *artworkTab, *blend, *searchButton;
    QHash<Edit, QPushButton *> buttons;
    QHash<Edit, QAction *> actions;
    QLineEdit *search,*rename;
    QSlider *opacity;
    QSpinBox *value;
    QLabel *empty;
    QVector<Layer> rowClipboard;
    QVector<Artwork> artClipboard;
    QSize clipboardSize;
    int displayedDrawing = 0, displayedScene = -1;
    bool children = false;
    struct Gesture {
        quint64 version;
        Selection target;
        QVector<int> roots;
        bool artwork;
    };
    std::optional<Gesture> gesture;

    layerops::Batch batch() const;
    layerops::Batch artworkBatch(const QVector<int> &) const;
    layerops::Batch timelineBatch(const QVector<int> &) const;
    void edit(Edit action,int timelineRow=-1);
    void applyEdit(Edit action,int timelineRow,int level);
    void updateActions();
    void disclosure(QTreeWidgetItem *, bool collapsed);
    void choose(QTreeWidgetItem *,int);
    void filter();
    void finishRename();
    bool matches() const;
    void setOpacity(int);
    void displayOpacity(const QVector<int> &roots);
    void contextMenu(QPoint);
    void layerCommands(QMenu *,int timelineRow=-1,bool groupsOnly=false);
    void bake(bool artwork,bool mergeDown);
    bool moveLayers(QTreeWidgetItem *,layerops::DropPosition,bool);
    bool eventFilter(QObject *,QEvent *) override;
};
} // namespace cel
