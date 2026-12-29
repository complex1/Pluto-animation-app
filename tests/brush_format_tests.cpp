#include "brush.h"
#include <QJsonArray>
#include <QJsonDocument>
#include <iostream>
#include <limits>
#include <stdexcept>

using namespace cel;
#define CHECK(expr) do { if (!(expr)) throw std::runtime_error("Line "+std::to_string(__LINE__)+" " #expr); } while(false)

namespace {
void roundTrip(const Brush &brush,int version) {
    const auto object=encodeBrush(brush);
    CHECK(object.value("version").toInt()==version);
    const auto bytes=QJsonDocument(object).toJson(QJsonDocument::Compact);
    CHECK(bytes.size()<2*1024*1024);
    const auto decoded=decodeBrush(QJsonDocument::fromJson(bytes).object());
    CHECK(decoded && *decoded==brush);
    CHECK(encodeBrush(*decoded)==object);
}

void presets() {
    for (int i=0;i<brushNames().size();++i) {
        const auto b=defaultBrush(i);
        CHECK(b.name==brushNames().at(i));
        roundTrip(b,i<=6 ? 1 : i<=10 ? 2 : 3);
        if (i<=10) {
            const auto data=encodeBrush(b);
            CHECK(!data.contains("dynamics"));
            CHECK(!data["dual"].toObject()["secondary"].toObject().contains("dynamics"));
        }
    }
    const auto dry=encodeBrush(defaultBrush(5));
    CHECK(!dry.contains("wet") && !dry.contains("dual"));
    CHECK(defaultBrush(7).wetActive() && defaultBrush(7).wet.load>0);
    const auto blender=defaultBrush(8);
    CHECK(blender.wetActive() && blender.wet.attack==0 && blender.wet.load==0);
    const auto ribbon=defaultBrush(10);
    CHECK(ribbon.dual.enabled && ribbon.dual.mode==DualMode::Subtract && ribbon.dual.size<100);
    const auto bristle=defaultBrush(9);
    CHECK(bristle.dual.enabled && bristle.dual.mode==DualMode::Multiply);
    CHECK(!bristle.dual.secondary.tip.isNull() && !bristle.dual.secondary.grain.isNull());
    CHECK(bristle.dual.secondary.tip!=bristle.tip && bristle.dual.secondary.spacing!=bristle.spacing);
    CHECK(dualModeNames().size()==int(DualMode::Count));
    const auto spray=defaultBrush(11),chisel=defaultBrush(12),mist=defaultBrush(13);
    CHECK(spray.dynamics.count>1 && spray.dynamics.scatter>0 && spray.dynamics.size.jitter>0);
    CHECK(chisel.dynamics.compression>0 && chisel.dynamics.rotationRoll>0);
    CHECK(mist.dynamics.gradation>0 && mist.dynamics.bleed>0 && mist.dynamics.flow.base<50);
}

void sizeLimits() {
    for (const int index:{0,9,12}) {
        auto b=defaultBrush(index);
        const auto original=encodeBrush(b);
        CHECK(!original.contains("minSize") && !original.contains("maxSize"));
        CHECK(b.allowsSize(1) && b.allowsSize(128));
        b.minSize=7;
        b.maxSize=31;
        CHECK(b.allowsSize(7) && b.allowsSize(31) && b.allowsSize(16.5));
        CHECK(!b.allowsSize(6.99) && !b.allowsSize(31.01));
        CHECK(b.active()==defaultBrush(index).active());
        roundTrip(b,original["version"].toInt());
        b.minSize=129;
        b.maxSize=MaxBrushSize;
        CHECK(b.allowsSize(512) && b.allowsSize(MaxBrushSize) && !b.allowsSize(MaxBrushSize+1));
        roundTrip(b,original["version"].toInt());
        b.maxSize=b.minSize;
        CHECK(b.allowsSize(129) && !b.allowsSize(130));
        roundTrip(b,original["version"].toInt());
    }
    Brush b;
    b.minSize=7;
    b.maxSize=31;
    const auto data=encodeBrush(b);
    for (const auto *field:{"minSize","maxSize"}) {
        auto bad=data;
        bad.remove(field);
        CHECK(!decodeBrush(bad));
        for (const auto &v:{QJsonValue(0),QJsonValue(MaxBrushSize+1),QJsonValue(10.5),QJsonValue("10")}) {
            bad[field]=v;
            CHECK(!decodeBrush(bad));
        }
    }
    b.minSize=32;
    CHECK(!validBrush(b) && encodeBrush(b).isEmpty());
    auto reversed=data;
    reversed["minSize"]=32;
    CHECK(!decodeBrush(reversed));
}

void portable() {
    Brush b;
    CHECK(!b.active());
    b.wet={84,22,91,-75,16,12,95,100,1};
    CHECK(b.active() && b.wetActive());
    b.dual.enabled=true;
    CHECK(b.active() && b.wetActive());
    auto legacy=encodeBrush(b);
    CHECK(legacy.take("wetWithDual").toBool());
    auto old=decodeBrush(legacy);
    CHECK(old && !old->wetActive() && old->dual.enabled && old->wet==b.wet);
    roundTrip(*old,2);
    legacy["wetWithDual"]=1;
    CHECK(!decodeBrush(legacy));
    b.dual.size=10;
    auto &stamp=b.dual.secondary;
    stamp.invertTip=stamp.invertGrain=stamp.flipTipX=stamp.flipGrainY=true;
    stamp.follow=true;
    stamp.mode=GrainMode::Stroke;
    stamp.seed=999999;
    stamp.scale=255;
    stamp.spacing=92;
    stamp.depth=0;
    stamp.brightness=-40;
    stamp.contrast=90;
    stamp.angle=-180;
    stamp.rotationJitter=41;
    stamp.movement=0;
    stamp.tip=QImage(15,9,QImage::Format_Grayscale8);
    stamp.tip.fill(0);
    stamp.tip.scanLine(1)[0]=234;
    CHECK(brushTexture(stamp,true).constScanLine(1)[14]==21);
    for (int i=0;i<int(DualMode::Count);++i) {
        b.dual.mode=DualMode(i);
        roundTrip(b,2);
    }
    b.dual.enabled=false;
    CHECK(b.wetActive());
    b.wet.wetness=0;
    CHECK(!b.active());
    roundTrip(b,2); // Retain dormant settings, even on an ordinary round brush.
    b.dual.enabled=true;
    b.dual.size=200;
    b.tip=QImage(MaxTexture,MaxTexture,QImage::Format_Grayscale8);
    b.tip.fill(125);
    b.grain=b.tip;
    stamp.tip=b.tip;
    stamp.grain=b.tip;
    roundTrip(b,2);
}

void dynamics() {
    Brush b;
    auto &d=b.dual.secondary.dynamics;
    d.count=8;d.countJitter=100;d.scatter=300;d.scatterAngle=-180;
    d.direction=ScatterMode::Fixed;d.scatterPressure=-100;d.scatterTilt=100;d.rotationRoll=-63;
    d.size={53,8,88,100,-100,42,100,-100};
    d.opacity={25,25,25,0,100,-100,72,-19};
    d.flow={0,0,100,15,-100,100,-83,100};
    d.compression=95;d.stretch=100;d.shift=-100;d.gradation=100;d.bleed=100;
    CHECK(!b.active());
    roundTrip(b,3); // A disabled secondary stamp retains all of its controls.
    b.dynamics.size.pressure=0;
    CHECK(b.active());
    b.wet.wetness=55;
    roundTrip(b,3);
    b.dual.enabled=true;
    roundTrip(b,3);
    b.dynamics={};
    d={};
    roundTrip(b,2);
    b.dual={};b.wet={};
    roundTrip(b,1);
}

void smudgeControls() {
    auto brush=defaultBrush(0);
    brush.smudge={63,-40,21,Blend::Difference};
    CHECK(!brush.active());
    roundTrip(brush,1);
    brush=defaultBrush(9);
    brush.smudge={72,45,25,Blend::Multiply};
    brush.blend=Blend::Difference;
    brush.autoFill=brush.behind=true;
    brush.mix=75;
    brush.spacing=61;
    brush.wetWithDual=false;
    const auto smear=brush.smudger();
    CHECK(smear.wetActive() && smear.wet.wetness==72 && smear.wet.wetnessPressure==45 &&
          smear.wet.wetnessJitter==25 && smear.wet.attack==0 && smear.wet.load==0);
    CHECK(smear.blend==Blend::Multiply && smear.dual==brush.dual && smear.spacing==brush.spacing);
    CHECK(smear.mix==0 && !smear.autoFill && !smear.behind);
    roundTrip(brush,2);
    roundTrip(smear,2);
    auto invalid=encodeBrush(brush);
    auto settings=invalid["smudge"].toObject();
    for (const auto value:{-1,int(Blend::PassThrough),int(Blend::Count)}) {
        settings["blend"]=value;
        invalid["smudge"]=settings;
        CHECK(!decodeBrush(invalid));
    }
    settings.remove("blend");
    for (const auto field:{"pressure","jitter","wetness"}) {
        auto bad=settings;
        bad[field]=101;
        invalid["smudge"]=bad;
        CHECK(!decodeBrush(invalid));
        bad.remove(field);
        invalid["smudge"]=bad;
        CHECK(!decodeBrush(invalid));
    }
    brush.smudge.blend.reset();
    CHECK(brush.smudger().blend==brush.blend);
}

void invalidDynamics() {
    const auto data=encodeBrush(defaultBrush(11));
    const auto settings=data["dynamics"].toObject();
    auto reject=[&](const QJsonValue &value) {
        auto bad=data;
        bad["dynamics"]=value;
        CHECK(!decodeBrush(bad));
        auto dual=data["dual"].toObject();
        auto secondary=dual["secondary"].toObject();
        secondary["dynamics"]=value;
        dual["secondary"]=secondary;
        bad=data;bad["dual"]=dual;
        CHECK(!decodeBrush(bad));
    };
    reject(QJsonValue::Undefined);
    for (const auto &name:settings.keys()) {
        auto invalid=settings;
        invalid.remove(name);
        reject(invalid);
        invalid[name]=QString("1");
        reject(invalid);
    }
    for (const auto &name:{"count","direction"}) {
        auto invalid=settings;
        invalid[name]=1.25;
        reject(invalid);
    }
    const QJsonObject outside{{"count",9},{"direction",4},{"scatter",-1},{"scatterAngle",181},
                              {"rotationRoll",-101},{"compression",96},{"shift",-101},{"bleed",101}};
    for (const auto &name:outside.keys()) {
        auto invalid=settings;
        invalid[name]=outside[name];
        reject(invalid);
    }
    for (const auto &name:{"size","opacity","flow"}) {
        const auto response=settings[name].toObject();
        auto invalid=settings;
        for (const auto &key:response.keys()) {
            auto r=response;
            r.remove(key);
            invalid[name]=r;reject(invalid);
            r[key]=101;
            invalid[name]=r;reject(invalid);
        }
        auto r=response;
        r["minimum"]=50;r["base"]=49;r["maximum"]=60;
        invalid[name]=r;reject(invalid);
        r["base"]=61;
        invalid[name]=r;reject(invalid);
    }
    auto bad=data;bad["version"]=2;
    CHECK(!decodeBrush(bad));
    bad.remove("dynamics");
    CHECK(!decodeBrush(bad)); // The secondary stamp still has a v3 block.
    bad=encodeBrush(defaultBrush(2));bad["dynamics"]=settings;
    CHECK(!decodeBrush(bad));
    bad=data;bad["version"]=4;
    CHECK(!decodeBrush(bad));
    auto b=defaultBrush(13);
    b.dual.secondary.dynamics.flow.roll=std::numeric_limits<double>::infinity();
    CHECK(!validBrush(b) && encodeBrush(b).isEmpty());
}

void customPressure() {
    auto b=defaultBrush(0);
    CHECK(!encodeBrush(b).contains("pressureCurve") && b.pressurePoints().size()==5);
    b.pressureCurve={{0,.15},{.18,.43},{.39,.9},{.53,.6},{.71,.66},{.82,.8},{1,.93}};
    CHECK(validBrush(b) && b.active());
    CHECK(std::abs(b.pressureAt(.09)-.29)<1.e-9 && b.pressureAt(.39)==.9);
    CHECK(b.pressureAt(-.2)==.15 && b.pressureAt(1.1)==.93);
    const auto data=encodeBrush(b);
    CHECK(decodeBrush(data)==b);
    auto invalid=data;
    for (const auto &input:{QJsonArray{},QJsonArray{QJsonArray{0,0},QJsonArray{0,1}},
                          QJsonArray{QJsonArray{0,0},QJsonArray{1,1.1}},
                          QJsonArray{QJsonArray{.1,0},QJsonArray{1,1}},
                          QJsonArray{QJsonArray{0,"bad"},QJsonArray{1,1}}}) {
        invalid["pressureCurve"]=input;
        CHECK(!decodeBrush(invalid));
    }
    b.pressureCurve.insert(1,{0,.5});
    CHECK(!validBrush(b));
}

void malformed() {
    auto b=defaultBrush(9);
    const auto data=encodeBrush(b);
    auto bad=data;
    bad["version"]=1;
    CHECK(!decodeBrush(bad));
    bad=data;
    bad.remove("wet");
    CHECK(!decodeBrush(bad));
    bad=data;
    bad.remove("dual");
    CHECK(!decodeBrush(bad));
    const auto wet=data["wet"].toObject();
    for (const auto &key:wet.keys()) {
        auto values=wet;
        values[key]=101;
        bad=data;
        bad["wet"]=values;
        CHECK(!decodeBrush(bad));
        values[key]=QString("0");
        bad["wet"]=values;
        CHECK(!decodeBrush(bad));
    }
    const auto dual=data["dual"].toObject();
    auto reject=[&](QJsonObject d) {
        auto input=data;
        input["dual"]=d;
        CHECK(!decodeBrush(input));
    };
    auto invalid=dual;
    invalid["mode"]=int(DualMode::Count);
    reject(invalid);
    invalid=dual;
    invalid["enabled"]=1;
    reject(invalid);
    for (const auto size:{9.,200.1}) {
        invalid=dual;
        invalid["size"]=size;
        reject(invalid);
    }
    const auto stamp=dual["secondary"].toObject();
    for (const auto &key:stamp.keys()) {
        auto copy=stamp;
        copy.remove(key);
        invalid=dual;
        invalid["secondary"]=copy;
        reject(invalid);
    }
    for (const auto *key:{"tip","grain"}) {
        auto copy=stamp;
        auto texture=copy[key].toObject();
        texture["sha256"]="wrong";
        copy[key]=texture;
        invalid=dual;
        invalid["secondary"]=copy;
        reject(invalid);
    }
    invalid=dual;
    invalid["secondary"]=data;
    reject(invalid);
    b.dual.secondary.spacing=0;
    CHECK(!validBrush(b) && encodeBrush(b).isEmpty());
    b=defaultBrush(7);
    b.wet.attack=std::numeric_limits<double>::quiet_NaN();
    CHECK(!validBrush(b) && encodeBrush(b).isEmpty());
}
}
int main() {
    try {
        presets();
        sizeLimits();
        portable();
        dynamics();
        smudgeControls();
        invalidDynamics();
        customPressure();
        malformed();
        std::cout<<"Dry, wet, dual and dynamic brush formats, full-size textures and malformed data passed\n";
    } catch (const std::exception &e) {
        std::cerr<<e.what()<<'\n';
        return 1;
    }
}
