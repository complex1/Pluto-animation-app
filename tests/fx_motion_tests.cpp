#include "model.h"
#include <cmath>
#include <iostream>
#include <stdexcept>

using namespace cel;
namespace {
#define CHECK(expr) do {if (!(expr)) throw std::runtime_error("Line "+std::to_string(__LINE__)+" " #expr);} while (false)

bool angleIs(const Effect &effect,int frame,double degrees,int fps=24,const Motion &motion={}) {
    const double angle=modifiedMotion(motion,{effect},frame,fps).value(Rotation,frame);
    return std::abs(std::remainder(angle-degrees,360.))<1.e-7;
}

void spinRate() {
    auto spin=makeEffect(Fx::Spin);
    CHECK(angleIs(spin,24,90));
    spin.params[3].base=1;
    CHECK(angleIs(spin,6,90));
    CHECK(angleIs(spin,3,90,12));
    spin.params[2].base=1;
    CHECK(angleIs(spin,6,-90));
    spin.params[1].base=30;
    Motion motion;
    motion.tracks[Rotation].base=12;
    CHECK(angleIs(spin,6,-48,24,motion));
    spin.params[2].base=2;
    spin.params[0].keys={{0,Key{0}},{24,Key{-120}}};
    CHECK(angleIs(spin,12,0)); // Original signed-rate formula, including the 30° offset.
    CHECK(angleIs(spin,24,-90));
    auto old=encodeEffects({spin}).first().toObject();
    auto tracks=old["params"].toArray();
    tracks.removeLast();
    tracks.removeLast();
    old["params"]=tracks;
    const auto migrated=decodeEffects({old},15);
    CHECK(migrated && migrated->first().value(2,12)==2 && angleIs(migrated->first(),12,0));
    CHECK(!decodeEffects({old},16));
    spin.enabled=false;
    CHECK(angleIs(spin,24,12,24,motion));
}

void spinAnimation() {
    auto spin=makeEffect(Fx::Spin);
    auto &speed=spin.params[3].keys;
    speed={{6,Key{0}},{30,Key{1}}};
    CHECK(angleIs(spin,30,180));
    CHECK(angleIs(spin,18,45));
    CHECK(angleIs(spin,6,0));
    CHECK(angleIs(spin,36,270));
    speed={{0,Key{0}},{12,Key{1}},{24,Key{0}}};
    CHECK(angleIs(spin,24,180));
    CHECK(angleIs(spin,6,22.5));
    CHECK(angleIs(spin,MaxFrames-1,180));
    speed[12].value=2;
    CHECK(angleIs(spin,6,45)); // Recompute on edits, including previously cached frames.
    CHECK(angleIs(spin,6,90,12));
    speed={{0,Key{.5,Ease::Hold}},{12,Key{1}}};
    CHECK(angleIs(spin,12,90));
    CHECK(angleIs(spin,13,105));
    speed={{0,Key{0,Ease::Linear,6}},{12,Key{1}}};
    CHECK(angleIs(spin,6,0));
    CHECK(angleIs(spin,12,45));

    // A direction key reverses future travel only, including when speed is animated.
    speed.clear();
    spin.params[3].base=1;
    spin.params[2].keys={{0,Key{0}},{6,Key{1}},{12,Key{0}}};
    CHECK(angleIs(spin,12,0));
    CHECK(angleIs(spin,6,90));
    CHECK(angleIs(spin,7,75));
    CHECK(angleIs(spin,20,120));
    speed={{0,Key{0}},{12,Key{1}}};
    CHECK(angleIs(spin,12,-45));
    CHECK(angleIs(spin,6,22.5));
    CHECK(angleIs(spin,13,-30));
    CHECK(validEffects({spin}) && decodeEffects(encodeEffects({spin}))==Effects{spin});
    spin.params[2].keys.clear();
    speed={{0,Key{0,Ease::EaseIn}},{4,Key{1}}};
    // InQuad samples at 0, 1/16, 4/16, 9/16, 1. Half-weight both ends.
    CHECK(angleIs(spin,4,20.625));
    CHECK(angleIs(spin,2,2.8125));
    CHECK(angleIs(spin,6,50.625));
}

void orientation() {
    auto orient=makeEffect(Fx::Orient);
    orient.params[0].base=6;
    Motion motion;
    motion.tracks[Rotation].base=12;
    motion.tracks[PositionY].keys={{10,Key{0}},{20,Key{12}},{40,Key{12}}};
    CHECK(angleIs(orient,11,108,24,motion));
    CHECK(angleIs(orient,41,12,24,motion)); // Default at rest preserves legacy playback.
    orient.params[1].base=1;
    CHECK(angleIs(orient,0,108,24,motion));
    CHECK(angleIs(orient,22,108,24,motion));
    CHECK(angleIs(orient,MaxFrames-1,108,24,motion));
    motion.tracks[PositionY].keys.clear();
    CHECK(angleIs(orient,25,12,24,motion));
    motion.tracks[PositionX].keys={{0,Key{0}},{24,Key{60}}};
    motion.tracks[PositionY].keys={{0,Key{0}},{24,Key{0}}};
    motion.tracks[PositionX].keys[24].incoming=0;
    motion.tracks[PositionY].keys[24].incoming=20;
    CHECK(angleIs(orient,30,-72,24,motion));
    CHECK(validEffects({orient}) && decodeEffects(encodeEffects({orient}))==Effects{orient});
}
}

int main() {
    try {
        spinRate();
        spinAnimation();
        orientation();
        std::cout<<"Spin direction, animated rates, reverse seeks, classic timing and path heading passed.\n";
        return 0;
    } catch (const std::exception &e) {
        std::cerr<<e.what()<<'\n';
        return 1;
    }
}
