#pragma once
#include "canvas.h"
class QLabel;
class QComboBox;
class QSpinBox;
class QPushButton;
class QMenu;

namespace cel {
class FigurePanel final : public QWidget {
public:
    explicit FigurePanel(Canvas &canvas);
    static QIcon toolIcon();
    void sync();
    void addChoices(QMenu &menu);
    std::function<void()> selected;
private:
    Canvas &canvas;
    QVector<QPushButton *> buttons;
    QLabel *name,*hint;
    QComboBox *style;
    QSpinBox *sides;
    QPushButton *constraint;
    void choose(FigureKind kind);
};
}
