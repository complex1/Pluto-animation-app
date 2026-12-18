#pragma once
#include "motion.h"

class QWidget;

namespace cel {
std::optional<EaseCurve> easingDialog(QWidget *parent, const Key &key, int channel,
                                      int first, int last, std::optional<EaseCurve> &clipboard);

struct LoopSettings {
    QVector<int> channels;
    int end, previous;
};
int loopTarget(const Track &track, int playhead);
std::optional<LoopSettings> loopDialog(QWidget *parent, const Motion &motion, int channel,
                                       int playhead, int extent, bool noOpacity);
}
