#pragma once
#include <QTransform>

namespace cel {
// Scene-view state only. Registration never becomes a transform on a cel.
struct OnionSide {
    int pinned=-1;             // scene frame, or -1 to follow the playhead
    QTransform registration;  // nearest reference in stage coordinates
};
struct OnionState {
    int layerId=-1;            // follow the selected artwork layer
    OnionSide before,after;
    bool original=false,fade=true;
    int flipFrame=-1;          // momentary unmodified stage preview
    OnionSide &side(int direction) {return direction<0?before:after;}
    const OnionSide &side(int direction) const {return direction<0?before:after;}
};
} // namespace cel
