#include "brush.h"
#include <cmath>
#include <iostream>
#include <stdexcept>

using namespace cel;
namespace {
#define CHECK(x) do {if (!(x)) throw std::runtime_error("Line "+std::to_string(__LINE__)+" " #x);} while (false)

QColor dab(WetState &state,const WetMix &mix,QColor sample,double travel=0,QColor ink=Qt::red,
           bool linear=false) {
    return wetPigment(state,mix,ink,sample,1,0,0,travel,0,0,linear);
}

void pickup() {
    WetState state;
    WetMix blender;
    blender.attack=blender.load=0;
    const QColor ink(10,23,89,223);
    CHECK(dab(state,blender,Qt::green,0,ink)==ink && !state.started);
    blender.wetness=100;
    CHECK(dab(state,blender,Qt::transparent).alpha()==0);
    CHECK(dab(state,blender,QColor(255,255,0,0),2).alpha()==0);
    const auto blue=dab(state,blender,Qt::blue,2);
    CHECK(blue.blue()==255 && blue.red()==0 && blue.alpha()>0);
    const auto tail=dab(state,blender,Qt::transparent,1);
    CHECK(tail.blue()==255 && tail.red()==0 && tail.alpha()>0 && tail.alpha()<blue.alpha());
    CHECK(dab(state,blender,Qt::transparent,40).alpha()==0);
    state={};
    CHECK(dab(state,blender,QColor(40,80,120,128),0,QColor(255,0,0,128))==QColor(40,80,120,64));
    CHECK(dab(state,blender,Qt::blue,1,Qt::transparent).alpha()==0);
    auto carry=[](double wetness) {
        WetMix mix;
        mix.wetness=wetness;
        mix.load=mix.attack=0;
        WetState brush;
        const auto first=dab(brush,mix,Qt::blue);
        return double(dab(brush,mix,Qt::transparent,1).alpha())/first.alpha();
    };
    CHECK(carry(100)>carry(50) && carry(50)>carry(10));
}

void supply() {
    WetMix mix;
    mix.wetness=100;mix.attack=0;mix.load=100;
    WetState full;
    CHECK(dab(full,mix,Qt::transparent)==Qt::red);
    const auto middle=dab(full,mix,Qt::transparent,4);
    CHECK(middle.red()==255 && middle.alpha()>0 && middle.alpha()<255);
    CHECK(dab(full,mix,Qt::transparent,50).alpha()==0);
    mix.load=25;
    WetState light;
    CHECK(dab(light,mix,Qt::transparent).alpha()==64);
    CHECK(dab(light,mix,Qt::transparent,4).alpha()<middle.alpha());
    mix.load=0;mix.attack=50;
    WetState srgb,linear;
    CHECK(dab(srgb,mix,Qt::blue)==QColor(128,0,128));
    CHECK(dab(linear,mix,Qt::blue,0,Qt::red,true)==QColor(188,0,188));
    CHECK(dab(srgb,mix,Qt::transparent,50)==QColor(255,0,0,128));
    mix.attack=100;
    CHECK(dab(srgb,mix,Qt::green,2)==Qt::red);
}

void dynamics() {
    WetMix mix;
    mix.wetness=100;mix.attack=100;mix.load=0;
    auto start=[&](double pressure,double tilt=0,double rotation=0,double wetJitter=0,double attackJitter=0) {
        WetState state;
        return wetPigment(state,mix,Qt::red,Qt::blue,pressure,tilt,rotation,0,wetJitter,attackJitter,false);
    };
    mix.attackPressure=100;
    CHECK(start(0)==Qt::blue && start(1)==Qt::red);
    mix.attackPressure=-100;
    CHECK(start(0)==Qt::red && start(1)==Qt::blue);
    mix.attack=mix.attackPressure=0;
    mix.wetnessPressure=100;
    CHECK(start(.25).alpha()==64 && start(1)==Qt::blue);
    mix.wetnessPressure=-100;
    CHECK(start(.75).alpha()==64 && start(0)==Qt::blue);
    mix.wetnessPressure=0;
    mix.attackTilt=mix.attackRotation=100;
    CHECK(start(1,1)==Qt::red && start(1,0,1)==Qt::red && start(1)==Qt::blue);
    mix.wetnessJitter=mix.attackJitter=50;
    CHECK(start(1,0,0,-1).alpha()==128);
    CHECK(start(1,0,0,0,1)==QColor(128,0,128));
}

void travel() {
    WetMix mix;
    mix.wetness=85;mix.attack=18;mix.load=81;
    WetState a,b;
    dab(a,mix,Qt::blue);
    dab(b,mix,Qt::blue);
    QColor last;
    for (int i=0;i<16;++i) last=dab(a,mix,Qt::green,.125);
    CHECK(last==dab(b,mix,Qt::green,2));
    CHECK(std::abs(a.load-b.load)<1e-12 && std::abs(a.blue-b.blue)<1e-12);
    CHECK(dab(a,mix,Qt::green,2)!=dab(b,mix,Qt::transparent,2));
}
}
int main() {
    try {
        pickup();
        supply();
        dynamics();
        travel();
        std::cout<<"Wet paint pickup, carry, depletion, pressure, tilt, rotation, jitter and linear mixing passed\n";
    } catch (const std::exception &e) {
        std::cerr<<e.what()<<"\n";
        return 1;
    }
}
