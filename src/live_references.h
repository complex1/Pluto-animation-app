#pragma once

#include "references.h"
#include <QPointer>
#include <QWidget>
#include <array>
#include <functional>
#include <optional>

class QComboBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QPushButton;
class QSlider;
class QSpinBox;
class QStackedWidget;

namespace cel {
class Canvas;
class ReferenceOverlay;
struct Session;

// The panel manages project data. The overlay lives on the canvas even
// while another inspector is active, with only its grips interactive.
class LiveReferences final : public QWidget {
public:
    LiveReferences(Session &,Canvas &);
    void sync(bool replay);
    void open();
    void draw();
    bool cancel();
    void resetProject();
    void setActionViewport(std::function<QRect()>);
    void toggleVisibility();
    bool importFiles(const QStringList &);
    std::function<void()> changed,closeRequested;
protected:
    void showEvent(QShowEvent *) override;
    void hideEvent(QHideEvent *) override;
    bool eventFilter(QObject *,QEvent *) override;
private:
    Session &s;
    Canvas &canvas;
    QPointer<ReferenceOverlay> overlay;
    QComboBox *boards;
    QStackedWidget *title;
    QLineEdit *boardName,*imageName;
    QListWidget *gallery;
    QWidget *details;
    QLabel *hint,*empty;
    QPushButton *master,*add,*rename,*remove,*arrange,*ink,*pick,*eye,*lock,*gray,*mirror,
                *front,*back,*reset,*panImage=nullptr;
    enum Property {Opacity, Size, Angle, Zoom, Count};
    struct Field {QSlider *slider;QSpinBox *value;};
    std::array<Field,Count> fields;
    int selected=-1;
    bool editing=false,sampling=false,replay=false,updating=false;
    quint64 previewVersion=0;
    std::optional<ReferenceBoards> preview;
    const ReferenceBoards &data() const;
    void updateView();
    void showValues(const ReferenceImage &);
    void updateGallery(const QVector<ReferenceImage> &);
    void adjust(Property,int,bool final);
    bool apply(ReferenceBoards,int index);
    void modify(std::function<void(ReferenceImage &)> edit);
    bool addImages(QVector<ReferenceImage> images);
    void paste();
    void reorder(int delta);
    bool fail(const QString &);
};
} // namespace cel
