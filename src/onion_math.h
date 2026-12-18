#pragma once
#include "spacing.h"
#include <QTransform>
#include <optional>

namespace cel {

// Stage coordinates for a temporary onion skin. Scale is a multiplier and
// angle is in Qt degrees. The pivot itself moves by exactly shift.
struct OnionPose {
    QPointF pivot{},shift{};
    double angle=0,scale=1;
    QTransform matrix() const;
    bool operator==(const OnionPose &) const = default;
};

struct OnionPins { QPointF a{},b{}; };
struct OnionAlignment {
    OnionPose before,after;
    QPointF target{};
};

// A is the common anchor. Optional B pins control orientation and size.
// A target from a spacing guide overrides both the anchor tween and bend.
std::optional<OnionAlignment> alignOnions(OnionPins before,OnionPins after,bool two,
    double fraction,QPointF bend={},std::optional<QPointF> target={});

// A guide mark remains fixed through its full hold, including free offsets.
std::optional<QPointF> onionPathPosition(const SpacingPath &path,int frame);

} // namespace cel
