#include "brush_pack.h"
#include "model.h"
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <iostream>
#include <limits>
#include <stdexcept>

using namespace cel;
#define CHECK(expr) do { if (!(expr)) throw std::runtime_error("Line "+std::to_string(__LINE__)+" " #expr); } while(false)

namespace {
QMap<int,QImage> paint(const Preset &p) {
    Surface page{64,{},QSize(192,96)};
    QImage stripe(page.size,QImage::Format_ARGB32_Premultiplied);
    stripe.fill(Qt::transparent);
    QPainter painter(&stripe);
    painter.fillRect(32,0,54,96,QColor("#3282af"));
    painter.end();
    page.importImage(stripe);
    Stroke s;
    s.brush=p.brush;
    s.width=p.width;
    s.variant=41;
    s.device="pen";
    s.color=QColor("#fb6823");
    s.color.setAlphaF(p.strength/100.);
    s.secondary=QColor("#19ae74");
    s.points={{0,{15,66},.35,0,0,-23.},{21,{60,50},.9,5,8,42.},
              {35,{109,22},.74,25,18,64.},{59,{179,67},.5,9,0,81.}};
    page.replay(s);
    return page.tiles;
}

void roundTrip(BrushPack pack) {
    QString error="old error";
    const auto data=encodePack(pack,error);
    CHECK(!data.isEmpty() && error.isEmpty() && !data.contains("\"draft\""));
    const auto root=QJsonDocument::fromJson(data).object();
    CHECK(root["format"]=="celstudio-brush-pack" && root["version"].toInt()==1);
    const auto items=root["presets"].toArray();
    CHECK(items.size()==pack.presets.size());
    error="old error";
    const auto decoded=decodePack(data,error);
    CHECK(decoded && error.isEmpty());
    for (auto &p:pack.presets) p.draft=false;
    CHECK(*decoded==pack);
    CHECK(encodePack(*decoded,error)==data);
    for (qsizetype i=0;i<items.size();++i) {
        const auto &p=pack.presets.at(i);
        CHECK(items.at(i).toObject()==encodePreset(p));
        CHECK(paint(p)==paint(decoded->presets.at(i)));
    }
}

void portable() {
    BrushPack pack{"海 · café",{}};
    for (int i=0;i<brushNames().size();++i) {
        Preset p{defaultBrush(i),21.75+i,79.5-i,true};
        // Preserve the previous single-preset envelope and all three brush formats.
        const QJsonObject old{{"format","celstudio-brush"},{"version",1},{"brush",encodeBrush(p.brush)},
                              {"width",p.width},{"strength",p.strength}};
        CHECK(encodePreset(p)==old);
        auto copy=decodePreset(old);
        CHECK(copy && !copy->draft && encodePreset(*copy)==old);
        pack.presets.append(p);
    }
    auto dual=defaultBrush(9);
    dual.minSize=53;
    dual.wet=defaultBrush(7).wet;
    dual.smudge={83,24,13,Blend::Overlay};
    dual.dual.secondary.dynamics=defaultBrush(12).dynamics;
    dual.dynamics=defaultBrush(11).dynamics;
    dual.tip=dual.tip.copy(18,32,47,65); // Odd row width with alignment padding.
    pack.presets.append({dual,128,1}); // Duplicate names stay in order.
    auto wide=defaultBrush(1);
    wide.minSize=200;
    wide.maxSize=MaxBrushSize;
    pack.presets.append({wide,1250,100});
    roundTrip(pack);
}

void malformed() {
    QString error;
    const Preset valid{defaultBrush(9)};
    const auto single=encodePreset(valid);
    const auto data=encodePack({"Ink",{valid,valid}},error);
    auto root=QJsonDocument::fromJson(data).object();
    auto reject=[&](const QByteArray &bytes) {
        error.clear();
        CHECK(!decodePack(bytes,error) && !error.isEmpty());
    };
    reject({});
    reject(data.chopped(1));
    reject(QJsonDocument(single).toJson());
    for (const auto &key:root.keys()) {
        auto bad=root;
        bad.remove(key);
        reject(QJsonDocument(bad).toJson());
    }
    for (const auto &badValue:{QJsonValue(2),QJsonValue(1.5),QJsonValue("1")}) {
        auto bad=root;
        bad["version"]=badValue;
        reject(QJsonDocument(bad).toJson());
    }
    auto rejectItem=[&](QJsonObject item) {
        CHECK(!decodePreset(item));
        auto bad=root;
        bad["presets"]=QJsonArray{single,item};
        reject(QJsonDocument(bad).toJson());
        CHECK(error.contains("2"));
    };
    for (const auto &key:single.keys()) {
        auto bad=single;
        bad.remove(key);
        rejectItem(bad);
    }
    auto bad=single;
    auto brush=bad["brush"].toObject();
    auto tip=brush["tip"].toObject();
    tip["sha256"]="wrong";
    brush["tip"]=tip;
    bad["brush"]=brush;
    rejectItem(bad);
    bad=single;bad["width"]="16";rejectItem(bad);
    bad=single;bad["strength"]=100.1;rejectItem(bad);
    bad=single;bad["width"]=129;rejectItem(bad);
    auto limited=valid;
    limited.brush.minSize=12;
    limited.brush.maxSize=40;
    bad=encodePreset(limited);
    CHECK(decodePreset(bad)==limited);
    for (const double width:{11.99,40.01}) {
        bad["width"]=width;
        rejectItem(bad);
        limited.width=width;
        CHECK(encodePreset(limited).isEmpty());
        CHECK(encodePack({"Ink",{valid,limited}},error).isEmpty() && !error.isEmpty());
    }
    auto invalid=valid;
    invalid.width=std::numeric_limits<double>::quiet_NaN();
    CHECK(encodePack({"Ink",{valid,invalid}},error).isEmpty() && !error.isEmpty());
    invalid=valid;
    invalid.brush.dual.secondary.spacing=0;
    CHECK(encodePack({"Ink",{invalid}},error).isEmpty() && !error.isEmpty());
}

void limits() {
    QString error;
    BrushPack pack{"Ink",{}};
    CHECK(encodePack(pack,error).isEmpty() && !error.isEmpty());
    pack.presets.fill(Preset{},MaxPackPresets);
    const auto data=encodePack(pack,error);
    CHECK(!data.isEmpty() && decodePack(data,error)==pack);
    auto root=QJsonDocument::fromJson(data).object();
    for (const auto &name:{QString("   "),QString(81,'a')}) {
        auto bad=root;
        bad["name"]=name;
        CHECK(!decodePack(QJsonDocument(bad).toJson(),error) && !error.isEmpty());
        CHECK(encodePack({name,pack.presets},error).isEmpty() && !error.isEmpty());
    }
    auto items=root["presets"].toArray();
    items.append(items.first().toObject());
    root["presets"]=items;
    CHECK(!decodePack(QJsonDocument(root).toJson(),error) && !error.isEmpty());
    pack.presets.append(Preset{});
    CHECK(encodePack(pack,error).isEmpty() && !error.isEmpty());
    auto dual=defaultBrush(9);
    QImage map(MaxTexture,MaxTexture,QImage::Format_Grayscale8);
    map.fill(170);
    dual.grain=dual.tip=dual.dual.secondary.grain=dual.dual.secondary.tip=map;
    pack.presets.fill(Preset{dual},MaxPackPresets);
    CHECK(encodePack(pack,error).isEmpty() && error.contains("64 MiB"));
    CHECK(!decodePack(QByteArray(MaxPackBytes+1,Qt::Uninitialized),error) && error.contains("64 MiB"));
}
}

int main(int argc,char **argv) {
    try {
        portable();
        malformed();
        limits();
        if (argc>1) {
            BrushPack previous{"Prior releases",{}};
            for (int i=1;i<argc;++i) {
                QFile file(QFile::decodeName(argv[i]));
                CHECK(file.open(QIODevice::ReadOnly));
                const auto object=QJsonDocument::fromJson(file.readAll()).object();
                const auto p=decodePreset(object);
                CHECK(p && encodePreset(*p)==object);
                previous.presets.append(*p);
            }
            roundTrip(previous);
            std::cout<<previous.presets.size()<<" previous .celbrush files matched after pack import and replay\n";
        }
        std::cout<<"Brush packs preserved textures, dynamics, wet and dual strokes and rejected malformed or oversized data\n";
    } catch (const std::exception &e) {
        std::cerr<<e.what()<<'\n';
        return 1;
    }
}
