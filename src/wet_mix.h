#pragma once
#include <QColor>

namespace cel {
struct WetMix;

// One independent reservoir per stroke and symmetry copy. The carried
// pigment is premultiplied in the stroke's working color space.
struct WetState {
    double red=0,green=0,blue=0,alpha=0;
    double load=0;
    bool started=false;
};

// Distance is measured in brush diameters since the previous stamp. Sensor
// inputs are normalized to [0,1], and the seeded jitter samples to [-1,1].
QColor wetPigment(WetState &state,const WetMix &settings,QColor ink,QColor picked,
                  double pressure,double tilt,double rotation,double distance,
                  double variationWet,double variationAttack,bool linear);
}
