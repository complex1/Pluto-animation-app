#pragma once
#include "liquify.h"
#include <QWidget>
#include <functional>

class QButtonGroup;
class QCheckBox;
class QComboBox;
class QLabel;
class QPushButton;
class QSpinBox;

namespace cel {
class LiquifyControls final : public QWidget {
    QLabel *layer,*frames,*message;
    QWidget *brush;
    QButtonGroup *modes;
    QPushButton *gridButton,*original,*reset,*split,*cancel;
    QSpinBox *diameter,*intensity,*hardness;
    QCheckBox *pressure;
    QComboBox *sampling;

    void resizeEvent(QResizeEvent *) override;
    void fitLabels();
public:
    explicit LiquifyControls(QWidget *parent=nullptr);
    LiquifySettings settings() const;
    std::optional<LiquifySettings> previewBrush;
    bool usePressure() const;
    bool grid() const;
    LiquifyFilter filter() const;
    void setFilter(LiquifyFilter);
    void setSplitFrame(int frame);
    void resizeBrush(int direction);
    void sync(QString target,QString range,QString warning,bool writable,bool changed,bool busy);

    std::function<void()> closeRequested, resetRequested, changedSettings, splitRequested, cancelRequested;
    std::function<void(bool)> compare;
    std::function<void(LiquifyFilter)> filterChanged;
};
}
