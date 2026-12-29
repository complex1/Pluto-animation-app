#pragma once
#include "puppet_animation.h"
#include <QWidget>
#include <functional>

class QComboBox;
class QDoubleSpinBox;
class QPushButton;

namespace cel {
// The editor owns the playhead and history. Focused pin properties are
// shared with its key lanes, just like the layer effects inspector.
class PuppetKeys final : public QWidget {
public:
    explicit PuppetKeys(QWidget *parent=nullptr);
    void sync(const PuppetAnimation &,const QSet<int> &selected,int frame,int first,int end,bool playing);
    void showPose(const PuppetPin &);
    int property() const {return channel;}
    void setProperty(int channel);
    void setAutoKey(bool enabled);
    void setAnchorFirst(bool enabled) {anchorFirst=enabled;}
    bool toggleKey();
    bool jumpKey(int direction);
    bool cancelPreview();
    std::function<void(int)> seek,pinSelected,propertySelected;
    std::function<void(int,double)> valueChanged;
    std::function<void(bool)> autoKeyChanged;
    std::function<void()> keyAll;
    std::function<void(const PuppetAnimation &)> preview;
    std::function<void(PuppetAnimation)> changed;
private:
    class Graph;
    Graph *graph;
    class InlineCurve *tuning;
    struct Field {
        QPushButton *label,*diamond;
        QDoubleSpinBox *number;
    };
    std::array<Field,3> fields;
    QPushButton *previous,*next,*automatic,*all,*overshoot;
    QComboBox *pins,*ease;
    QWidget *custom;
    std::array<QDoubleSpinBox *,4> values;
    PuppetAnimation animation;
    QSet<int> selection;
    int frame=0,begin=0,end=1,channel=PositionX;
    bool playing=false,anchorFirst=true;
    bool chosen(int i) const {return selection.isEmpty() || selection.contains(i);}
    void focusProperty(int);
    int adjacent(int direction) const;
    bool eventFilter(QObject *,QEvent *) override;
    void syncEasing();
    void syncCurve(const EaseCurve &);
    PuppetAnimation eased(Ease mode,std::optional<EaseCurve> curve) const;
    void changeEase(Ease,std::optional<EaseCurve> curve={});
};
} // namespace cel
