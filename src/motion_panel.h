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
    std::function<void(int,bool)> constraints; // Move freely, on X (1) or Y (2), plus snapping
    std::function<void(QString)> notice;
    void sync();
    std::function<QImage(QSize)> frameImage;
    void updateImage();
    int property() const { return current; }
    void setProperty(int index);
    void keyPose();
    void editCurve();
    void detailedCurve();
    void editLoop();
    void loopSelected(int end,int previous,const QVector<int> &channels);
    void setAutoKey(bool enabled);
    void setAnchorFirst(bool enabled);
    void setManualFirst(bool enabled) {manualFirst=enabled;}
    void toggleKey();
    void jump(int direction);
protected:
    bool eventFilter(QObject *target, QEvent *event) override;
private:
    class InlineCurve *inlineCurve;
    Session &s;
    QComboBox *rows, *curve;
    QSpinBox *step;
    QDoubleSpinBox *strength,*amplitude,*period;
    QPushButton *resetPreset;
    QLabel *kind, *interval, *graph, *state;
    QPushButton *intent,*mini;
    QLabel *framing;
    QPushButton *parentLink, *custom, *loop;
    class LoopEditor *loopEditor;
    QWidget *handleBox;
    std::array<QDoubleSpinBox*,4> handles{};
    QPushButton *autoKey, *anchor, *previous, *next, *keyAll, *reset, *bend, *controls;
    std::array<QPushButton*,ChannelCount> labels, diamonds;
    std::array<QDoubleSpinBox*,ChannelCount> values;
    bool manualFirst=false;
    bool curveDetails=false;
    void insertKey(Motion &,int channel,int frame) const;
    int current = PositionX;
    void focusProperty(int index);
    void changeValue(int index, double value);
    void edit(const std::function<void(Motion &,int)> &change,bool opacity=false);
    void refreshCurve();
    void editHandles();
    void editTiming(const std::function<void(Key &)> &change);
    int segment() const;
};
}
