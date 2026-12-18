#include "sound.h"
#include "store.h"
#include <QtWidgets>
#include <QtEndian>
#include <iostream>
#include <stdexcept>

using namespace cel;
namespace {
#define REQUIRE(expr) do { if (!(expr)) throw std::runtime_error("Line "+std::to_string(__LINE__)+" " #expr); } while (false)
AudioClip tone(int n,int value=10000) {
    QByteArray data(n*2,0);
    for (int i=0;i<n;++i) qToLittleEndian<qint16>(value,data.data()+2*i);
    return {"Tone",data,0,0,n};
}
int sample(const QByteArray &pcm,int n=0) {
    REQUIRE(n>=0 && pcm.size()>=n*2+2);
    return qFromLittleEndian<qint16>(pcm.constData()+2*n);
}
Document shot(int fps=24,int length=24) {
    return Document::create(false,{80,80},fps,"Audio",length);
}
Layer placed(Scene &parent,QString id) {
    Layer row{parent.nextId++,id,true,false,{}};
    row.instance.source=id;
    return row;
}
void envelope() {
    auto doc=shot();
    auto clip=tone(50000);
    clip.offset=200;
    clip.count=44100;
    clip.gainKeys={{200,-20},{22000,0},{44299,-96}};
    doc.audio={clip};
    REQUIRE(clip.gainAt(0)==-20 && clip.gainAt(11100)==-10 && clip.gainAt(44999)==-96);
    const auto mixed=doc.mix(24);
    REQUIRE(sample(mixed)==1000 && sample(mixed,10900)==3162 && sample(mixed,21800)==10000);
    REQUIRE(sample(mixed,44099)==0);
    REQUIRE(mixed.mid(4000,60414)==doc.mixRange(24,2000,30207));
    auto tail=clip;
    tail.offset+=5301;
    tail.count-=5301;
    tail.start+=5301;
    doc.audio[0].count=5301;
    doc.audio.append(tail);
    REQUIRE(doc.mix(24)==mixed && doc.valid());
    QString why;
    QTemporaryDir dir;
    Project project{doc,{},0};
    REQUIRE(save(dir.path(),project,why));
    auto copy=load(dir.path(),why);
    REQUIRE(copy && copy->doc.audio==doc.audio && copy->doc.mix(24)==mixed);
    QFile file(dir.filePath("manifest.json"));
    REQUIRE(file.open(QIODevice::ReadOnly));
    auto bytes=file.readAll();file.close();
    REQUIRE(bytes.contains("[22000,0]"));
    bytes.replace("[22000,0]","[200,1]");
    REQUIRE(file.open(QIODevice::WriteOnly) && file.write(bytes)==bytes.size());
    file.close();
    REQUIRE(!load(dir.path(),why));
    doc.audio[0].gainKeys[0]=13;
    REQUIRE(!doc.valid());
    doc.audio[0].gainKeys={{-1,0}};
    REQUIRE(!doc.valid());
    doc.audio[0].gainKeys={{50000,0}};
    REQUIRE(!doc.valid());
}
void nested() {
    auto doc=shot();
    Symbol child{"voice",shot(12,3),doc.size,12};
    child.scene.audio={tone(11025,20000)};
    Symbol parent{"host",shot(),doc.size,24};
    parent.scene.layers.prepend(placed(parent.scene,child.id));
    doc.symbols={child,parent};
    doc.layers.prepend(placed(doc,parent.id));
    auto &row=doc.layers[0];
    row.instance.start=2;
    REQUIRE(doc.valid() && doc.hasSound());
    REQUIRE(sample(doc.mixRange(24,3674,2))==0 && sample(doc.mixRange(24,3674,2),1)==20000);
    REQUIRE(sample(doc.mixRange(24,3675+11025,1))==20000);
    row.referenceOnly=true;
    REQUIRE(!doc.hasSound() && doc.hasSound(true));
    REQUIRE(sample(doc.mixRange(24,4000,1))==0 && sample(doc.mixRange(24,4000,1,true))==20000);
    row.referenceOnly=false;
    row.audioMuted=true;
    REQUIRE(!doc.hasSound(true));
    row.audioMuted=false;
    row.visible=false;
    REQUIRE(!doc.hasSound());
    row.visible=true;
    auto &link=doc.symbols[1].scene.layers.first();
    link.instance.mode=Playback::Hold;
    REQUIRE(sample(doc.mixRange(24,3675+11025,1))==0);
    link.instance.mode=Playback::Freeze;
    REQUIRE(sample(doc.mixRange(24,4000,1))==0);
    link.instance.mode=Playback::PingPong;
    REQUIRE(sample(doc.mixRange(24,3675+11025,1))==0);
    REQUIRE(sample(doc.mixRange(24,3675+14700,1))==20000);
    link.instance.mode=Playback::Loop;
    link.instance.matchFrames=true;
    REQUIRE(sample(doc.mixRange(24,4000,1))==0);
    link.instance.matchFrames=false;
    row.instance.inFrame=3;
    row.instance.outFrame=6;
    REQUIRE(sample(doc.mixRange(24,4000,1))==0);
    REQUIRE(sample(doc.mixRange(24,6000,1))==20000);
    REQUIRE(sample(doc.mixRange(24,11025,1))==0);
    REQUIRE(placeTime(row.instance,{"Pose",1,2},4,24,24));
    REQUIRE(sample(doc.mixRange(24,7350,1))==0);
    row.instance.time.clear();
    row.instance.inFrame=0;
    row.instance.outFrame=MaxFrames;
    row.instance.start=0;
    doc.layers[0].stack.depth=1;
    Layer group{doc.nextId++,"Group",true,false,{}};
    group.stack.group=true;
    group.playback=GroupPlayback{0,3,12,Playback::Loop};
    doc.layers.prepend(group);
    REQUIRE(doc.valid());
    doc.layers[0].audioMuted=true;
    REQUIRE(!doc.hasSound());
    doc.layers[0].audioMuted=false;
    REQUIRE(sample(doc.mixRange(24,20000,1))==20000);
    REQUIRE(sample(doc.mixRange(24,22050,1))==0);
    doc.symbols[0].scene.audio.append(tone(11025,20000));
    doc.audio={tone(44100,-15000)};
    REQUIRE(sample(doc.mixRange(24,0,1))==25000);
    doc.layers[0].audioMuted=true;
    QString error;
    QTemporaryDir dir;
    Project project{doc,{},0};
    REQUIRE(save(dir.path(),project,error));
    const auto copy=load(dir.path(),error);
    REQUIRE(copy && copy->doc.layers.first().audioMuted && sample(copy->doc.mixRange(24,0,1))==-15000);
}
void longSeek() {
    auto loop=shot();
    Symbol tick{"loop",shot(24,1),loop.size,24};
    tick.scene.audio={tone(1838)};
    loop.symbols={tick};
    loop.layers.prepend(placed(loop,tick.id));
    REQUIRE(sample(loop.mixRange(24,3674,1))==0);
    REQUIRE(sample(loop.mixRange(24,3675,1))==10000);
    auto doc=shot(1,MaxFrames);
    const auto base=frameSample(90000,1);
    auto late=tone(1024,5000);
    late.start=base;
    doc.audio={tone(100),late};
    REQUIRE(doc.valid() && sample(doc.mixRange(1,base,4000))==5000);
    REQUIRE(sample(doc.mixRange(1,base+1024,10))==0);
}
void dialog() {
    auto doc=shot();
    doc.audio={tone(44100)};
    bool ok=false;
    QTimer::singleShot(0,[&]{
        auto *dlg=qobject_cast<QDialog *>(QApplication::activeModalWidget());
        if (!dlg) return;
        dlg->findChild<QDoubleSpinBox *>("keyGain")->setValue(-9.5);
        dlg->findChild<QPushButton *>("setGainKey")->click();
        dlg->findChild<QDoubleSpinBox *>("fadeSeconds")->setValue(.2);
        for (auto *button : dlg->findChildren<QPushButton *>())
            if (button->text()=="Fade in" || button->text()=="Fade out") button->click();
        ok=true;
        dlg->accept();
    });
    REQUIRE(editSound(nullptr,doc,12) && ok);
    const auto &keys=doc.audio[0].gainKeys;
    REQUIRE(keys.size()==5 && keys[0]==-96 && keys[8820]==-9.5 && keys[22050]==-9.5 && keys[44099]==-96);
    const auto mix=doc.mix(24);
    QTimer::singleShot(0,[&]{
        auto *dlg=qobject_cast<QDialog *>(QApplication::activeModalWidget());
        if (!dlg) return;
        for (auto *button : dlg->findChildren<QPushButton *>())
            if (button->text()=="Split") button->click();
        dlg->accept();
    });
    REQUIRE(editSound(nullptr,doc,12) && doc.audio.size()==2 && doc.mix(24)==mix);
}
} // namespace
int main(int argc,char **argv) {
    QApplication app(argc,argv);
    try { envelope();nested();longSeek();dialog(); }
    catch (const std::exception &e) { std::cerr<<e.what()<<'\n';return 1; }
    std::cout<<"Volume keys, fades, nested playback, references, clock boundaries and storage passed.\n";
}
