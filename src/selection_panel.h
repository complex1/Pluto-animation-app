#pragma once
#include "canvas.h"
#include <QWidget>
#include <array>
class QAbstractButton;
class QSlider;
class QComboBox;
class QLabel;

namespace cel {
class SelectionPanel final : public QWidget {
public:
    explicit SelectionPanel(Canvas &canvas);
    static QIcon icon(SelectionOptions::Shape shape);
    static QString name(SelectionOptions::Shape shape);
    std::function<void(SelectionOptions::Shape)> choose;
    std::function<void()> invert, deselect;
    void sync();
private:
    Canvas &canvas;
    QLabel *title,*value,*featherValue,*hint;
    QWidget *wandFields,*polygonFields;
    std::array<QAbstractButton *,5> modes{};
    std::array<QAbstractButton *,4> operations{};
    QAbstractButton *connected,*visible,*close,*remove,*clear,*inverse;
    QSlider *tolerance,*feather;
};

class PickerPanel final : public QWidget {
public:
    explicit PickerPanel(Canvas &canvas);
    void sync();
private:
    Canvas &canvas;
    QComboBox *source,*sizeBox;
    QAbstractButton *primary,*secondary;
};
}
