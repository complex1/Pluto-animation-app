#pragma once
#include "canvas.h"
#include <QWidget>
#include <array>
class QAbstractButton;
class QSlider;
class QSpinBox;
class QComboBox;
class QLabel;

namespace cel {
class FillPanel final : public QWidget {
    Canvas &canvas;
    Session &session;
    QComboBox *source,*mode,*vectorSource;
    QSpinBox *vectorGap;
    QSpinBox *gap,*expand,*feather;
    QAbstractButton *smart,*antialias;
    QWidget *raster,*vector;
    QVector<FillOptions> references;
    QWidget *retryBar;
    QComboBox *retryBoundary;
    QSpinBox *retryGap;
    QAbstractButton *retry;
    void previewRetry();
public:
    explicit FillPanel(Canvas &,Session &,const QList<QAction *> &vectorActions);
    void sync();
    void syncRetry(bool active);
    void placeRetry();
};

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
    QLabel *title,*hint;
    QSpinBox *value,*featherValue;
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
