#include "puppet_animation.h"
#include <algorithm>
#include <cmath>

namespace cel {
Motion PuppetPinTrack::motion() const {
    Motion result;
    result.tracks[PositionX]=x;
    result.tracks[PositionY]=y;
    result.tracks[Rotation]=rotation;
    return result;
}

QVector<PuppetPin> puppetPose(const PuppetAnimation &puppet,int frame) {
    QVector<PuppetPin> pose;
    pose.reserve(puppet.pins.size());
    // Overshooting curves are evaluated before limiting the output, just
    // like the scene transform tracks. Leave multi-turn angles unwrapped.
    const auto sample=[frame](const Track &track,int channel) {
        return std::clamp(track.value(frame),channelMin(channel),channelMax(channel));
    };
    for (const auto &pin:puppet.pins)
        pose.append({pin.rest,{sample(pin.x,PositionX),sample(pin.y,PositionY)},sample(pin.rotation,Rotation)});
    return pose;
}

QVector<int> puppetFrames(const PuppetAnimation &puppet) {
    QSet<int> frames;
    for (const auto &pin:puppet.pins)
        for (const auto *track:{&pin.x,&pin.y,&pin.rotation})
            for (auto it=track->keys.cbegin();it!=track->keys.cend();++it)
                frames.insert(it.key());
    auto sorted=frames.values();
    std::sort(sorted.begin(),sorted.end());
    return sorted;
}

bool validPuppet(const PuppetAnimation &puppet,QSize canvas) {
    if (canvas.isEmpty() || puppet.pins.isEmpty() || puppet.pins.size()>MaxPuppetPins ||
        (puppet.grid!=PuppetGrid::Triangles && puppet.grid!=PuppetGrid::Rectangles) ||
        puppet.density<4 || puppet.density>48 || puppet.expansion<0 || puppet.expansion>64 ||
        (!puppet.mask.isNull() && (puppet.mask.size()!=canvas ||
                                  puppet.mask.format()!=QImage::Format_Alpha8))) return false;
    for (int i=0;i<puppet.pins.size();++i) {
        const auto &pin=puppet.pins.at(i);
        if (!(std::abs(pin.rest.x())<=HandleLimit && std::abs(pin.rest.y())<=HandleLimit) ||
            !pin.motion().valid()) return false;
        for (int j=0;j<i;++j)
            if ((pin.rest-puppet.pins.at(j).rest).manhattanLength()<1.e-7) return false;
    }
    return true;
}
}
