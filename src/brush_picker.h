#pragma once
#include "brush_library.h"
#include <QPushButton>
#include <functional>

class QFrame;
class QLineEdit;
namespace cel {
class BrushList;

class BrushPicker final : public QPushButton {
public:
    BrushPicker();
    void sync(const Brush &,double width=16,double strength=100);
    std::function<void(const Preset &)> selected;

private:
    Preset current;
    QPixmap sample;
    QFrame *popup;
    QLineEdit *search;
    BrushList *list;
    BrushLibrary library;
    bool writable=false;
    void open();
    void choose(int row);
    void filter(const QString &);
    void paintEvent(QPaintEvent *) override;
    void keyPressEvent(QKeyEvent *) override;
    bool eventFilter(QObject *,QEvent *) override;
};

QIcon brushWrenchIcon();
} // namespace cel
