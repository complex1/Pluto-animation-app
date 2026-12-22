#include "store.h"
#include <QFile>
#include <QJsonDocument>
#include <QTemporaryDir>
#include <iostream>
#include <stdexcept>

using namespace cel;
namespace {
#define CHECK(expr) do { if (!(expr)) throw std::runtime_error("Line "+std::to_string(__LINE__)+" " #expr); } while (false)

// Schema 15 stored these exact track counts. The first appended track selects
// how to render old projects, independently of the defaults for new effects.
struct Legacy { Fx type; int tracks; int mode=-1; };
constexpr Legacy legacy[]={
    {Fx::Blur,2}, {Fx::Adjustments,4}, {Fx::Pixelate,3,0}, {Fx::Chroma,2,1},
    {Fx::Sharpness,2}, {Fx::Halftone,3,1}, {Fx::Turbulence,9,3}, {Fx::Stroke,3,2},
    {Fx::Shadow,5,0}, {Fx::Perspective,8}, {Fx::Warp,32}, {Fx::Noise,6},
    {Fx::Orient,1,0}, {Fx::Spin,2,2}, {Fx::Parallax,2}
};
static_assert(std::size(legacy)==int(Fx::Parallax)+1);

void migration() {
    CHECK(!decodeEffects(encodeEffects({makeEffect(Fx::LineBoil)}),15));
    Effects expected;
    QJsonArray old;
    for (const auto &[kind,count,mode]:legacy) {
        auto fx=makeEffect(kind);
        fx.name+=" 15";
        fx.enabled=kind!=Fx::Noise;
        if (kind==Fx::Spin) fx.params[0].base=-135;
        if (kind==Fx::Turbulence) fx.params[7].base=48;
        fx.params[0].keys.insert(11,Key{fx.params[0].base,Ease::EaseIn,2});
        if (mode>=0) fx.params[count].base=mode;
        expected.append(fx);
        auto entry=encodeEffects({fx}).first().toObject();
        auto tracks=entry["params"].toArray();
        while (tracks.size()>count) tracks.removeLast();
        entry["params"]=tracks;
        old.append(entry);
        if (mode>=0) CHECK(!decodeEffects({entry},16));
        tracks.append(tracks.last());
        entry["params"]=tracks;
        CHECK(!decodeEffects({entry},15));
        tracks.removeLast();
        tracks.removeLast();
        entry["params"]=tracks;
        CHECK(!decodeEffects({entry},15) && !decodeEffects({entry},16));
    }
    CHECK(decodeEffects(old,15)==expected);

    // Exercise the real project reader as well, including schema dispatch.
    QTemporaryDir dir;
    QString error;
    Project project{Document::create(false,{160,160},24,"Legacy",48),{},0};
    project.doc.layers[0].effects=expected;
    CHECK(dir.isValid() && save(dir.path(),project,error));
    QFile manifest(dir.filePath("manifest.json"));
    CHECK(manifest.open(QIODevice::ReadOnly));
    auto root=QJsonDocument::fromJson(manifest.readAll()).object();
    manifest.close();
    CHECK(root["schema"].toInt()==16);
    auto scenes=root["scenes"].toArray();
    auto scene=scenes[0].toObject();
    auto layers=scene["layers"].toArray();
    auto layer=layers[0].toObject();
    layer["effects"]=old;
    layers[0]=layer;
    scene["layers"]=layers;
    scenes[0]=scene;
    root["scenes"]=scenes;
    auto write=[&](int schema) {
        root["schema"]=schema;
        const auto bytes=QJsonDocument(root).toJson();
        CHECK(manifest.open(QIODevice::WriteOnly|QIODevice::Truncate));
        CHECK(manifest.write(bytes)==bytes.size());
        manifest.close();
    };
    write(16);
    CHECK(!load(dir.path(),error));
    write(15);
    auto migrated=load(dir.path(),error);
    CHECK(migrated && migrated->legacy && migrated->doc.layers[0].effects==expected);
    CHECK(save(dir.path(),*migrated,error));
    auto upgraded=load(dir.path(),error);
    CHECK(upgraded && !upgraded->legacy && upgraded->doc.layers[0].effects==expected);
}

void choices() {
    for (const auto &[kind,count,mode]:legacy) {
        const auto &specs=fxParams(kind);
        for (int i=0;i<specs.size();++i) {
            const int choices=specs[i].choices.size();
            if (!choices) continue;
            auto fx=makeEffect(kind);
            auto &track=fx.params[i];
            for (int option=0;option<choices;++option) {
                track.base=option;
                CHECK(fx.value(i,0)==option);
                CHECK(decodeEffects(encodeEffects({fx}),16)==Effects{fx});
            }
            track.base=choices;
            CHECK(!decodeEffects(encodeEffects({fx}),16));
            if (mode<0 || i!=count) continue;
            track.base=mode;
            track.keys.insert(2,Key{0});
            track.keys.insert(10,Key{double(choices-1)});
            CHECK(fx.value(i,0)==0 && fx.value(i,9)==0 && fx.value(i,10)==choices-1);
            CHECK(decodeEffects(encodeEffects({fx}),16)==Effects{fx});
        }
    }
}

void badColorKeys() {
    auto entry=encodeEffects({makeEffect(Fx::Stroke)}).first().toObject();
    auto reject=[&](QJsonValue payload) {
        entry["colorKeys"]=payload;
        CHECK(!decodeEffects({entry},16));
    };
    const QJsonArray key{5,"#80ff7700",int(Ease::Linear)};
    reject("invalid");
    reject(QJsonArray{});
    reject(QJsonArray{key,key});
    reject(QJsonArray{key,QJsonArray{4,"#12345678",0}});
    auto single=[](const QJsonArray &row) {
        QJsonArray payload;
        payload.append(row);
        return payload;
    };
    entry["colorKeys"]=single(key);
    CHECK(decodeEffects({entry},16));
    reject(single({2,"#12345678"}));
    reject(single({2,"#12345678",0,1}));
    auto invalid=[&](int index,QJsonValue value) {
        auto bad=key;
        bad[index]=value;
        reject(single(bad));
    };
    for (int frame:{-1,MaxFrames}) invalid(0,frame);
    invalid(0,1.5);
    invalid(0,"2");
    for (auto text:{"#987654","red","#1234567z","012345678"}) invalid(1,text);
    for (int ease:{-1,int(Ease::Custom),int(Ease::Count)}) invalid(2,ease);
    invalid(2,"Linear");
    auto blur=encodeEffects({makeEffect(Fx::Blur)}).first().toObject();
    blur["colorKeys"]=single(key);
    CHECK(!decodeEffects({blur},16));
    auto valid=makeEffect(Fx::Stroke);
    valid.colorKeys.insert(5,{Qt::red});
    entry=encodeEffects({valid}).first().toObject();
    auto tracks=entry["params"].toArray();
    tracks.removeLast();
    entry["params"]=tracks;
    CHECK(!decodeEffects({entry},15));
}

void animatedColors() {
    Project project{Document::create(false,{160,160},24,"Colors",48),{},0};
    auto &effects=project.doc.layers[0].effects;
    const QColor a(20,80,200,0),b(180,40,80,240);
    for (auto kind:{Fx::Stroke,Fx::Chroma,Fx::Shadow}) {
        auto fx=makeEffect(kind);
        CHECK(fx.colorAt(50)==fx.color);
        fx.colorKeys.insert(2,{a,Ease::Linear});
        fx.colorKeys.insert(10,{b,Ease::EaseIn});
        fx.colorKeys.insert(18,{a,Ease::Hold});
        fx.colorKeys.insert(MaxFrames-1,{b});
        fx.params[0].keys.insert(10,Key{fx.params[0].base});
        fx.params[0].keys.insert(13,Key{fx.params[0].base});
        CHECK(fx.colorAt(0)==a && fx.colorAt(2)==a);
        CHECK(fx.colorAt(6)==QColor(100,60,140,120));
        CHECK(fx.colorAt(10)==b && fx.colorAt(14)==QColor(140,50,110,180));
        CHECK(fx.colorAt(MaxFrames-2)==a && fx.colorAt(MaxFrames-1)==b && fx.colorAt(MaxFrames)==b);
        effects.append(fx);
    }
    CHECK(effectFrames(effects)==QVector<int>({2,10,13,18,MaxFrames-1}));
    CHECK(project.doc.valid() && project.doc.extent()==MaxFrames);
    QTemporaryDir dir;
    QString error;
    CHECK(dir.isValid() && save(dir.path(),project,error));
    auto copy=load(dir.path(),error);
    CHECK(copy && !copy->legacy && copy->doc.extent()==MaxFrames);
    CHECK(copy->doc.layers[0].effects==effects);
    for (auto &fx:copy->doc.layers[0].effects) fx.colorKeys.remove(MaxFrames-1);
    CHECK(copy->doc.extent()==48);
}
}
int main() {
    try {
        migration();
        choices();
        badColorKeys();
        animatedColors();
        std::cout<<"Effect schema upgrades, mode tracks, color interpolation and project round trips passed\n";
    } catch (const std::exception &e) {
        std::cerr<<e.what()<<'\n';
        return 1;
    }
}
