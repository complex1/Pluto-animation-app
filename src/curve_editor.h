#pragma once
#include "motion.h"
#include <QWidget>
#include <functional>

class QCheckBox;
class QSpinBox;
class QLabel;
class QPushButton;

namespace cel {
int loopTarget(const Track &track,int playhead);
class LoopEditor final : public QWidget {
    QSpinBox *end,*prior;
    QLabel *span;
    QLabel *seam,*cycle;
    QTimer *timer;
    QPushButton *remove;
    std::array<QCheckBox*,ChannelCount> boxes{};
    Track track;
    int channel=0,count=0;
    int limit=0,cursor=0,stop=0;
    QVector<int> channels() const;
    void updateRange(bool reset);
    void apply(bool removing);
public:
    std::function<void(QVector<int>,int,int)> commit;
    std::function<QImage(QVector<int>,int,int,int)> preview;
    LoopEditor();
    void open(const Motion &motion,int property,int frame,int length,bool noOpacity,
              int selectedPrior=0,const QVector<int> &selected={});
};
}
