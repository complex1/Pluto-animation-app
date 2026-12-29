#include "symbols.h"
#include <QCoreApplication>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QTemporaryDir>
#include <iostream>
#include <stdexcept>

using namespace cel;
namespace {
#define CHECK(expr) do { if (!(expr)) throw std::runtime_error("Line " + std::to_string(__LINE__) + " " #expr); } while (false)
const FrameMarker open{"Open",0,1,false}, blink{"Blink",1,6,false}, call{"Call",2,5,true};

void timing() {
    Instance a{"clip",5,0,Playback::Loop,true};
    CHECK(!placeTime(a,open,4,12,24) && !placeTime(a,call,MaxFrames-2,12,24));
    CHECK(placeTime(a,open,5,12,24) && a.time.size()==1 && actionFrame(a,4)==-1);
    CHECK(placeTime(a,blink,13,12,24) && a.time.size()==3 && validTime(a));
    for (int f=5; f<13; ++f) CHECK(actionFrame(a,f)==0);
    for (int i=0; i<5; ++i) CHECK(actionFrame(a,13+i)==1+i);
    CHECK(actionFrame(a,22)==5);
    CHECK(placeTime(a,call,23,12,24) && a.time.size()==5);
    for (int i=0; i<43; ++i) CHECK(actionFrame(a,23+i)==2+i%3);
    CHECK(placeTime(a,open,30,12,24) && actionFrame(a,29)==2 && actionFrame(a,30)==0);
    CHECK(actionFrame(a,MaxFrames-1)==0 && validTime(a));
    // Interrupt during the first cycle. Removing the override restores the pair.
    CHECK(placeTime(a,open,24,12,24) && !a.time.contains(25) && validTime(a));
    CHECK(actionFrame(a,23)==2 && actionFrame(a,29)==0);
    CHECK(removeTime(a,24) && a.time.value(25).endpoint && actionFrame(a,25)==4);
    CHECK(placeTime(a,open,25,12,24) && !a.time.value(25).endpoint && actionFrame(a,25)==0);
    CHECK(removeTime(a,25) && a.time.value(25).endpoint);
    const auto old=a;
    CHECK(!moveTime(a,25,30,60) && !moveTime(a,23,59,60) && a==old);
    CHECK(moveTime(a,25,28,60) && !a.time.contains(23) && a.time.value(28).endpoint);
    CHECK(removeTime(a,28) && !a.time.contains(26) && actionFrame(a,29)==5);
    CHECK(!removeTime(a,28) && validTime(a));
    CHECK(!placeTime(a,{"",0,1},34,12,12) && !placeTime(a,{"Loop",1,2,true},34,12,12));
    CHECK(!validMarkers({open,{"open",1,2}}) && !validMarkers({{"Open",-1,1}}));
    CHECK(!validMarkers({{"Open",0,MaxFrames+1}}) && !validMarkers({{"Open",1,1}}));
    a.matchFrames=false;
    CHECK(placeTime(a,blink,33,12,24) && a.time.value(42).endpoint);
    for (int i=0;i<10;++i) CHECK(actionFrame(a,33+i)==1+i/2);
    CHECK(placeTime(a,call,53,24,12) && a.time.value(54).endpoint);
    CHECK(actionFrame(a,53)==2 && actionFrame(a,54)==4 && actionFrame(a,55)==2);
    CHECK(placeTime(a,open,MaxFrames-1,24,12) && validTime(a));
    CHECK(placeTime(a,call,101,24,12) && actionFrame(a,MaxFrames-1)==0);
    auto bad=a;
    bad.time.remove(42);
    CHECK(!validTime(bad));
    bad=a;
    bad.time[42].name="Other";
    CHECK(!validTime(bad));
}

Document sample() {
    auto source=Document::create(false,{16,16},11,"Eyes",6);
    auto &row=source.layers.first();
    row.drawings.clear();
    for (int f=0;f<6;++f) {
        QImage image(source.size,QImage::Format_ARGB32_Premultiplied);
        image.fill(QColor(30*f,30,120));
        auto d=source.blankDrawing(f,f+1);
        d.artwork.first().pixels.importImage(image);
        row.drawings.append(d);
    }
    source.markers={open,blink,call};
    auto doc=Document::create(false,{64,64},24,"Twins",120);
    doc.symbols.append({"eyes",source,source.size,source.fps});
    for (int i : {-1,1}) {
        Layer layer{doc.nextId++,i<0 ? "Left" : "Right",true,false,{}};
        layer.instance={"eyes",2,1,Playback::PingPong,false};
        layer.motion.tracks[PositionX].base=15*i;
        layer.motion.tracks[PositionY].keys={{0,{0}},{40,{4,Ease::Sine}},{100,{-4}}};
        if (i<0) {
            CHECK(placeTime(layer.instance,call,19,11,24));
            CHECK(placeTime(layer.instance,open,79,11,24));
        } else CHECK(placeTime(layer.instance,blink,19,11,24));
        doc.layers.append(layer);
    }
    CHECK(doc.valid());
    return doc;
}

void splitAndSave(const QString &path) {
    const auto original=sample();
    CHECK(original.image(19).pixelColor(17,32).red()==60);
    CHECK(original.image(19).pixelColor(47,32).red()==30);
    for (int f : {3,12,20,23,25,43,79,81,119}) {
        Session s{Project{original,{},0},{1,f,0},{},{},{},{}};
        CHECK(symbolops::split(s));
        CHECK(s.target.row==2 && s.before.size()==1 && s.row().instance.first()==f);
        const auto &doc=s.project.doc;
        CHECK(doc.valid() && doc.layers[1].instance.outFrame==f);
        for (int i=0;i<doc.length;++i) CHECK(doc.image(i)==original.image(i));
        CHECK(s.history(true) && s.target.row==1 && doc.layers.size()==3);
        CHECK(s.history(false) && s.target.row==2 && doc.layers.size()==4);
    }
    Session s{Project{original,{},0},{1,23,0},{},{},{},{}};
    s.project.doc.layers[1].locked=true;
    CHECK(!symbolops::split(s) && !s.dirty());
    s.project.doc.layers[1].locked=false;
    CHECK(symbolops::split(s));
    auto &doc=s.project.doc;
    CHECK(!placeTime(doc.layers[1].instance,open,23,11,24));
    CHECK(placeTime(doc.layers[2].instance,open,23,11,24));
    CHECK(doc.image(22)==original.image(22) && doc.image(23)!=original.image(23));
    // A named cue captures the chosen range, and a source trim clamps safely.
    doc.symbols[0].scene.markers.clear();
    CHECK(doc.image(22)==original.image(22));
    doc.symbols[0].scene.markers=original.symbols.first().scene.markers;
    doc.symbols[0].scene.length=2;
    CHECK(doc.valid() && symbolFrame(doc.symbols.first(),doc.layers[1].instance,19,24)==1);
    doc.symbols[0].scene.length=6;
    CHECK(doc.image(22)==original.image(22));
    QString error;
    doc.markers={{"Take",3,11,true,QColor("#71d59c"),"Wait for dialogue."}};
    auto tooLong=doc.markers;
    tooLong[0].comment=QString(1025,'x');
    CHECK(!validMarkers(tooLong));
    CHECK(save(path,s.project,error));
    auto copy=load(path,error);
    CHECK(copy && copy->doc.markers==doc.markers);
    CHECK(copy && !copy->legacy && copy->doc.symbols.first().scene.markers==doc.symbols.first().scene.markers);
    for (int i=0;i<doc.layers.size();++i) CHECK(copy->doc.layers[i].instance==doc.layers[i].instance);
    for (int i=0;i<doc.length;++i) CHECK(copy->doc.image(i)==doc.image(i));
    QFile file(path+"/manifest.json");
    CHECK(file.open(QIODevice::ReadOnly));
    auto root=QJsonDocument::fromJson(file.readAll()).object();
    file.close();
    // Non-default marker metadata must survive without an older reader
    // silently dropping the color and comment on its next save.
    CHECK(root["schema"].toInt()==23 && root["baseSchema"].toInt()==16);
    auto reject=[&](QJsonObject bad) {
        CHECK(file.open(QIODevice::WriteOnly));
        CHECK(file.write(QJsonDocument(bad).toJson(QJsonDocument::Compact))>0);
        file.close();
        CHECK(!load(path,error));
    };
    auto scene=root["scenes"].toArray().first().toObject();
    auto rows=scene["layers"].toArray();
    auto row=rows[1].toObject();
    const auto link=row["instance"].toObject();
    auto time=link["time"].toArray();
    auto checkField=[&](QString field,QJsonValue value) {
        auto bad=link;
        bad[field]=value;
        row["instance"]=bad;
        rows[1]=row;
        scene["layers"]=rows;
        root["scenes"]=QJsonArray{scene};
        reject(root);
    };
    checkField("out",0);
    checkField("in",-1);
    checkField("time",true);
    time.removeAt(1);
    checkField("time",time);
    auto keys=link["time"].toArray();
    auto start=keys[0].toObject();
    start["endpoint"]=1;
    keys[0]=start;
    checkField("time",keys);
    row["instance"]=link;
    rows[1]=row;
    scene["layers"]=rows;
    root["scenes"]=QJsonArray{scene};
    auto symbol=root["symbols"].toArray().first().toObject();
    auto src=symbol["scene"].toObject();
    auto markers=src["markers"].toArray();
    markers.append(markers.first());
    src["markers"]=markers;
    symbol["scene"]=src;
    root["symbols"]=QJsonArray{symbol};
    reject(root);
}
}
int main(int argc,char **argv) {
    QCoreApplication app(argc,argv);
    try {
        QTemporaryDir dir;
        CHECK(dir.isValid());
        timing();
        splitAndSave(dir.path());
        std::cout<<"Time holds, loops, interrupts, splits, shared instances and persistence passed.\n";
        return 0;
    } catch (const std::exception &e) {
        std::cerr<<e.what()<<'\n';
        return 1;
    }
}
