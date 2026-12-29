#pragma once
#include <QTransform>
#include <QSet>

namespace cel {
// Scene-view state only. Registration never becomes a transform on a cel.
struct OnionSide {
    int pinned=-1;             // scene frame, or -1 to follow the playhead
    QTransform registration;  // nearest reference in stage coordinates
};
struct OnionState {
    int layerId=-1;            // follow the selected artwork layer
    OnionSide before,after;
    bool original=false,fade=true,behind=false,wrap=false,linked=false;
    QSet<int> extraLayers{};
    int first=0,last=-1;
    int end(int length) const {return last<0 ? length-1 : qMin(last,length-1);}
    bool cycles(int frame,int length) const {
        return wrap && frame>=first && frame<=end(length);
    }
    bool validSide(int frame,int playhead,int length,int direction) const {
        if (cycles(playhead,length)) return frame>=first && frame<=end(length) && frame!=playhead;
        return (frame-playhead)*direction>0;
    }
    int flipFrame=-1;          // momentary unmodified stage preview
    OnionSide &side(int direction) {return direction<0?before:after;}
    const OnionSide &side(int direction) const {return direction<0?before:after;}
};
} // namespace cel
