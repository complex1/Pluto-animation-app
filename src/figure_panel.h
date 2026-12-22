#pragma once
#include "canvas.h"
class QLabel;
class QComboBox;
class QSpinBox;
class QPushButton;

namespace cel {
class FigurePanel final : public QWidget {
public:
    explicit FigurePanel(Canvas &canvas);
    static QIcon toolIcon();
    void sync();
    void showMenu(QPoint global);
    std::function<void()> selected;
private:
    Canvas &canvas;
    QVector<QPushButton *> buttons;
    QLabel *name,*hint;
    QComboBox *style;
    QSpinBox *sides;
    void choose(FigureKind kind);
};
}
