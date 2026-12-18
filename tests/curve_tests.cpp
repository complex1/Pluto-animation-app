#include "timeline.h"
#include <QApplication>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>
#include <cmath>
#include <iostream>
#include <limits>
#include <stdexcept>

using namespace cel;

namespace {
#define CHECK(expr) do { if (!(expr)) throw std::runtime_error("Line " + std::to_string(__LINE__) + " " #expr); } while (false)

bool close(double a,double b) { return std::abs(a-b)<1.e-8; }

Key custom(double value) {
    Key key{value,Ease::Custom};
    key.curve={.2,.9,.6,1.5,true};
    return key;
}

void curves() {
    // x(u)=u^3, y(u)=u. Sampling y(t) directly would give t, not cbrt(t).
    const EaseCurve root{0,1./3.,0,2./3.,false};
    CHECK(root.valid() && close(root.value(.125),.5) && close(root.value(.421875),.75));
    CHECK(root.value(0)==0 && root.value(1)==1);
    const EaseCurve flat{1,1./3.,0,2./3.,false};
    CHECK(flat.valid() && close(flat.value(.5),.5));
    for (int i=0;i<=100;++i) {
        const double u=i/100., t=3*u-6*u*u+4*u*u*u;
        CHECK(close(flat.value(t),u));
    }
    auto bad=custom(0).curve;
    CHECK(bad.valid() && bad.value(.7)>1);
    bad.overshoot=false;
    CHECK(!bad.valid());
    bad.y2=1;
    CHECK(bad.valid() && bad.value(.7)<=1);
    bad.x1=1.00001;
    CHECK(!bad.valid());
    bad.x1=std::numeric_limits<double>::quiet_NaN();
    CHECK(!bad.valid());

    Motion m;
    auto &x=m.tracks[PositionX];
    x.keys={{0,custom(0)},{20,{200}}};
    m.tracks[Rotation].keys={{5,custom(-10)},{45,{90}}};
    for (int f=0;f<=20;++f)
        CHECK(close(m.value(PositionX,f)/200.,(m.value(Rotation,5+2*f)+10.)/100.));
    CHECK(m.value(PositionX,14)>200 && m.value(PositionX,20)==200);
    m.tracks[Opacity].keys={{0,custom(0)},{20,{100}}};
    CHECK(m.value(Opacity,14)==100);
    x.keys[0].step=4;
    CHECK(close(x.value(3),0) && close(x.value(7),x.value(4)));
    CHECK(m.setPath(3,true) && m.tracks[PositionY].keys[0].curve==custom(0).curve);
    CHECK(m.tracks[PositionY].keys[0].step==4);
    CHECK(m.setKey(PositionX,8) && x.keys[8].curve==custom(0).curve);
    CHECK(m.valid());
    x.keys[0].curve.y1=-2.1;
    CHECK(!m.valid());
}

void loops() {
    Motion m;
    auto &x=m.tracks[PositionX];
    // UI keys at 1, 4, 6, 20. Frame 7 restarts at 4. The next authored
    // key interrupts the loop without easing toward its new value.
    x.keys={{0,{0}},{3,{30}},{5,{50}},{19,{190}}};
    CHECK(m.setLoop(PositionX,5,1) && !m.setLoop(PositionX,5,1));
    CHECK(x.loopStart(5)==3 && x.loopStart(4)==-1 && x.loopStart(19)==-1);
    for (int f=0; f<19; ++f) {
        CHECK(x.sampleFrame(f)==(f<=5 ? f : 3+f%3));
        CHECK(x.value(f)==10*x.sampleFrame(f));
    }
    CHECK(x.value(19)==190 && x.value(MaxFrames-1)==190);
    CHECK(!m.setLoop(PositionX,4,1) && !m.setLoop(PositionX,0,1));
    CHECK(!m.setLoop(PositionX,5,3) && !m.setLoop(PositionX,5,-1));
    CHECK(m.setLoop(PositionX,5,0) && x.value(6)==60);
    CHECK(m.setLoop(PositionX,5,2));
    CHECK(m.deleteKey(PositionX,3) && x.keys[5].loop==1 && x.loopStart(5)==0);
    CHECK(m.deleteKey(PositionX,0) && x.keys[5].loop==0 && m.valid());
    x.keys[5].loop=1;
    CHECK(!m.valid());
    x.keys={{0,{0}},{2,{2}},{7,{7}}};
    CHECK(m.setLoop(PositionX,2,1) && m.setLoop(PositionX,7,2));
    for (int f : {8,10,11,12,100,MaxFrames-1})
        CHECK(x.value(f)==x.value(f%8));
    CHECK(m.setKey(PositionX,32) && x.keys[32].loop==0);
    CHECK(x.value(31)==7 && x.value(32)==0 && x.value(36)==0);
}

void aligned() {
    Motion m;
    const QVector<int> channels{PositionX,Rotation,ScaleY};
    m.tracks[PositionX].keys={{1,{5}},{4,custom(10)},{10,{40}}};
    m.tracks[Rotation].keys={{2,{0}},{6,{40}},{8,{20}},{22,{90}}};
    m.tracks[ScaleY].base=88;
    const auto before=m;
    CHECK(!m.loopTogether(channels,3,2) && !m.loopTogether({},10,1));
    CHECK(!m.loopTogether({PositionX,PositionX},10,1) && !m.loopTogether({PositionX,-1},10,1));
    CHECK(m==before && m.loopTogether(channels,10,1));
    for (auto c : channels) {
        const auto &t=m.tracks[c];
        CHECK(t.loopStart(10)==4 && t.value(4)==before.value(c,4) && t.value(10)==before.value(c,10));
        for (int f=11;f<22;++f) CHECK(close(t.value(f),t.value(4+(f-4)%7)));
    }
    CHECK(m.tracks[Rotation].keys[10].loop==3 && m.value(Rotation,22)==90);
    CHECK(m.tracks[ScaleY].keys.size()==2 && !m.loopTogether(channels,10,1));
    CHECK(m.loopTogether(channels,10,0) && !m.loopTogether(channels,10,0));
    CHECK(m.loopTogether(channels,18,2));
    for (auto c : channels) CHECK(m.tracks[c].loopStart(18)==4);
    CHECK(m.valid());
}

void rejectMalformedTiming(const QTemporaryDir &dir) {
    QFile manifest(dir.filePath("manifest.json"));
    CHECK(manifest.open(QIODevice::ReadOnly));
    auto data=QJsonDocument::fromJson(manifest.readAll()).object();
    manifest.close();
    auto scene=data["scenes"].toArray().first().toObject();
    auto layers=scene["layers"].toArray();
    auto layer=layers.first().toObject();
    auto track=layer["motion"].toArray().first().toObject();
    const auto keys=track["keys"].toArray();
    CHECK(keys.size()==2 && keys.first().toArray().size()==8 && keys.last().toArray().size()==8);
    auto reject=[&](int i,QJsonArray key) {
        auto invalid=keys;
        invalid[i]=key;
        track["keys"]=invalid;
        layer["motion"]=QJsonArray{track};
        layers[0]=layer;
        scene["layers"]=layers;
        data["scenes"]=QJsonArray{scene};
        const auto bytes=QJsonDocument(data).toJson(QJsonDocument::Compact);
        CHECK(manifest.open(QIODevice::WriteOnly) && manifest.write(bytes)==bytes.size());
        manifest.close();
        QString error;
        CHECK(!load(dir.path(),error));
    };
    auto key=keys.first().toArray();
    key[6]=QJsonArray{.2,.9,.6,1.5,false};
    reject(0,key); // Overshoot is disabled.
    key[6]=QJsonArray{.2,.9,1.01,1.5,true};
    reject(0,key); // A time handle exceeds the interval.
    key=keys.last().toArray();
    key[7]=2;
    reject(1,key); // Only one prior key exists.
    key[7]=-1;
    reject(1,key);
}

void keysAndRendering() {
    auto doc=Document::create(false,{64,32},24,"Timing",MaxFrames);
    auto &layer=doc.layers[0];
    QImage dot(doc.size,QImage::Format_ARGB32_Premultiplied);
    dot.fill(Qt::transparent);
    dot.setPixelColor(4,16,Qt::red);
    layer.drawings.first().artwork.first().pixels.importImage(dot);
    auto &m=layer.motion;
    m.tracks[PositionX].keys={{0,custom(0)},{10,{20}}};
    CHECK(m.setLoop(PositionX,10,1) && doc.valid());
    CHECK(doc.image(11)==doc.image(0) && doc.image(10)!=doc.image(0));
    CHECK(doc.image(MaxFrames-1)==doc.image((MaxFrames-1)%11));
    const KeySet pair{{0,PositionX,0},{0,PositionX,10}};
    const auto flip=editKeys(doc,pair,{KeyEdit::Reverse});
    CHECK(flip.next);
    const auto &reversed=flip.next->layers[0].motion.tracks[PositionX];
    CHECK(reversed.loopStart(10)==0 && reversed.loopStart(0)==-1);
    for (int f=0; f<=10; ++f) CHECK(close(reversed.value(f),m.value(PositionX,10-f)));
    const auto stretch=editKeys(doc,pair,{KeyEdit::Stretch,21});
    CHECK(stretch.next);
    const auto &twice=stretch.next->layers[0].motion.tracks[PositionX];
    CHECK(twice.loopStart(20)==0 && twice.value(21)==0);
    for (int f=0;f<=10;++f) CHECK(close(twice.value(f*2),m.value(PositionX,f)));
    const auto copied=editKeys(doc,{},{KeyEdit::Paste,100,0},KeyClip::capture(doc,pair));
    CHECK(copied.next && copied.next->layers[0].motion.tracks[PositionX].loopStart(110)==100);
    const auto isolated=editKeys(doc,{},{KeyEdit::Paste,0,0},KeyClip::capture(doc,{{0,PositionX,10}}));
    CHECK(isolated.next && isolated.next->layers[0].motion.tracks[PositionX].keys[0].loop==0);
    const auto cut=editKeys(doc,{{0,PositionX,0}},{KeyEdit::Delete,0});
    CHECK(cut.next && cut.next->layers[0].motion.tracks[PositionX].keys[10].loop==0);
    const auto moved=editKeys(doc,pair,{KeyEdit::Move,45});
    CHECK(moved.next && moved.next->layers[0].motion.tracks[PositionX].loopStart(55)==45);

    // Include offscreen loops and the terminal diamond when rendering.
    Timeline view(doc);
    view.setMotionMode(true);
    view.sync(0,5);
    CHECK(!view.grab(QRect(0,0,650,200)).isNull());

    QTemporaryDir dir;
    QString error;
    Project project{doc,{},0};
    CHECK(dir.isValid() && save(dir.path(),project,error));
    const auto copy=load(dir.path(),error);
    CHECK(copy && !copy->legacy && copy->doc.layers.at(0).motion==doc.layers.at(0).motion);
    CHECK(doc.image(MaxFrames-1)==copy->doc.image(MaxFrames-1));
    rejectMalformedTiming(dir);
}
}

int main(int argc,char **argv) {
    QApplication app(argc,argv);
    try {
        curves();
        loops();
        aligned();
        keysAndRendering();
        std::cout<<"Custom timing, keyed loops, aligned boundaries and retiming passed.\n";
        return 0;
    } catch (const std::exception &e) {
        std::cerr<<e.what()<<'\n';
        return 1;
    }
}
