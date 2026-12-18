#pragma once
#include "session.h"
#include <QWidget>
#include <functional>

class QComboBox;
class QDoubleSpinBox;
class QSpinBox;
class QPushButton;
class QLabel;

namespace cel {
class MotionPanel final : public QWidget {
public:
    explicit MotionPanel(Session &session);
    std::function<void()> prepare, changed, editParent;
    std::function<void(int)> chooseRow, propertySelected, seek;
    std::function<void(bool,bool)> options;
    std::function<void(QString)> notice;
    void sync();
    int property() const { return current; }
    void setProperty(int index);
    void keyPose();
    void editCurve();
    void editLoop();
    void setAutoKey(bool enabled);
    void toggleKey();
    void jump(int direction);
protected:
    bool eventFilter(QObject *target, QEvent *event) override;
private:
    Session &s;
    QComboBox *rows, *curve;
    QSpinBox *step;
    QLabel *kind, *interval, *graph, *state;
    QPushButton *parentLink, *custom, *loop;
    std::optional<EaseCurve> curveClipboard;
    QPushButton *autoKey, *anchor, *previous, *next, *keyAll, *reset, *bend, *controls;
    std::array<QPushButton*,ChannelCount> labels, diamonds;
    std::array<QDoubleSpinBox*,ChannelCount> values;
    int current = PositionX;
    void focusProperty(int index);
    void changeValue(int index, double value);
    void edit(const std::function<void(Motion &,int)> &change);
    void refreshCurve();
    void editHandles();
    void editTiming(const std::function<void(Key &)> &change);
    int segment() const;
};
}
