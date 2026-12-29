#pragma once
#include "motion.h"
namespace cel {
// A keyed opacity always follows the playhead, in both Layers and Motion.
// Other transform properties retain the manual single-pose workflow.
inline bool keyAtPlayhead(int channel,qsizetype keys,bool automatic) {
    return automatic || keys>=2 || (channel==Opacity && keys>0);
}
inline QString keyIntent(const Motion &motion,int channel,int frame,bool automatic) {
    const auto &keys=motion.tracks[channel].keys;
    if (keys.contains(frame)) return QString("Update key F%1").arg(frame+1);
    if (keyAtPlayhead(channel,keys.size(),automatic)) return QString("Add key F%1").arg(frame+1);
    if (!keys.isEmpty()) return QString("Edit key F%1").arg(keys.firstKey()+1);
    return "Static";
}
// Earlier projects can combine a fixed multiplier with animated opacity.
template<class Item> void normalizeOpacity(Item &item) {
    if (item.opacity==1.) return;
    auto &track=item.motion.tracks[Opacity];
    track.base*=item.opacity;
    for (auto &key:track.keys) key.value*=item.opacity;
    item.opacity=1.;
}
}
