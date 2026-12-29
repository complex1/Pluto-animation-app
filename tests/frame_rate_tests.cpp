#include "frame_rate.h"
#include "session.h"
#include <QCoreApplication>
#include <QTemporaryDir>
#include <iostream>
#include <stdexcept>

using namespace cel;
namespace {
#define CHECK(expr) do { if (!(expr)) throw std::runtime_error("Line "+std::to_string(__LINE__)+" " #expr); } while (false)
#include "rate_media_tests.inc"
#include "rate_tracks_tests.inc"

void checkArtworkRate() {
    auto doc=Document::create(false,{96,72},12,"Host",24);
    auto source=Document::create(false,doc.size,12,"Face",8);
    doc.symbols.append({"face",source,doc.size,source.fps});
    auto &parts=doc.layers.first().drawings.first().artwork;
    parts.resize(3);
    for (auto &part:parts) part.pixels.size=doc.size;
    auto &label=parts[0].title.emplace();
    label.text="Hello";
    label.box={5,4,50,48};
    label.trimStart.keys={{3,{2}},{8,{15}}};
    parts[0].reveal={2,8};
    auto &shape=parts[1].vectorArt.emplace().shapes.emplaceBack();
    shape.path.addRect(8,10,18,12);
    shape.corners.keys={{2,{1}},{8,{2}}};
    parts[1].morph[{0,1}]={{2,{{26,10}}},{6,{{30,15}}}};
    auto &clip=parts[2].instance;
    clip.source="face";
    clip.start=3;
    clip.inFrame=4;
    clip.outFrame=20;
    CHECK(placeTime(clip,{"Blink",0,3,false},6,12,12) && doc.valid());
    QString error;
    const auto faster=changeFrameRate(doc,24,true,error);
    CHECK(faster && faster->valid());
    const auto &out=faster->layers.first().drawings.first().artwork;
    CHECK(out[0].title->trimStart.keys.contains(16) && out[0].reveal.start==4 && out[0].reveal.duration==16);
    CHECK(out[1].morph.first().contains(12) && out[1].vectorArt->shapes[0].corners.keys.contains(16));
    CHECK(out[2].instance.start==6 && out[2].instance.inFrame==8 && out[2].instance.outFrame==40);
    CHECK(out[2].instance.time.contains(12) && out[2].instance.time.value(17).endpoint);
    CHECK(faster->symbols[0].fps==12 && faster->symbols[0].scene.length==8);
    label.trimEnd.keys[Frames+40]={100};
    CHECK(doc.extent()==Frames+41);
}

void checkScenesAndSound() {
    Session session;
    auto &doc=session.project.doc;
    doc=Document::create(false,{80,64},12,"Sound check",36);
    doc.sceneName="Close up";
    auto &ink=doc.layers.first();
    CHECK(ink.split(6,doc.nextId++) && ink.split(24,doc.nextId++));
    ink.locked=true;
    ink.motion.tracks[PositionX].keys={{6,{0}},{24,{40}}};
    ink.effects={makeEffect(Fx::LineBoil)};
    doc.markers={{"Talk",6,24,true}};
    doc.spacing.paths={{6,23,{{0,0},{64,50}},{{6,0},{15,.5},{23,1}}}};
    QByteArray pcm(2*SampleRate,char(18));
    const auto onset=frameSample(6,12);
    doc.audio={{"Voice",pcm,onset,7,SampleRate-11,-3,false,{{7,-1},{1024,-4}}}};
    CHECK(doc.addScene("Wide shot",true));
    doc.length=48;
    doc.audio[0].start=onset+137; // Deliberately between frame boundaries.
    CHECK(doc.valid() && doc.activeScene==1);
    const auto original=doc;
    const auto voice=doc.mix(12);
    CHECK(!voice.isEmpty() && voice.at(int((onset+137)*2))!=0);
    session.select({0,6,0});
    QString error;
    const auto next=changeFrameRate(doc,24,true,error);
    CHECK(next && next->valid() && error.isEmpty() && next->fps==24);
    CHECK(next->activeScene==1 && next->length==96 && next->otherScenes[0].length==72);
    CHECK(next->audio==doc.audio && next->mix(24)==voice);
    CHECK(next->sceneAt(0).mix(24)==original.sceneAt(0).mix(12));
    for (int i=0;i<2;++i) {
        const auto &scene=next->sceneAt(i);
        const auto &row=scene.layers.first();
        CHECK(row.locked && row.drawings.size()==3 && row.drawings.first().end==12);
        CHECK(row.drawings[1].begin==12 && row.drawings[1].end==48);
        CHECK(row.drawings[1].id==doc.sceneAt(i).layers[0].drawings[1].id);
        CHECK(row.motion.tracks[PositionX].keys.contains(12) && row.motion.tracks[PositionX].keys.contains(48));
        CHECK(row.effects.first().value(2,0)==4);
        CHECK(scene.markers[0].begin==12 && scene.markers[0].end==48);
        CHECK(scene.spacing.paths[0].first==12 && scene.spacing.paths[0].last==47);
        CHECK(scene.spacing.paths[0].points[1].frame==30);
    }
    auto speed=changeFrameRate(doc,24,false,error);
    CHECK(speed && speed->length==48 && speed->layers.first().drawings[0].end==6);
    CHECK(speed->audio==doc.audio && speed->markers==doc.markers && speed->spacing==doc.spacing);
    CHECK(speed->layers[0].motion==doc.layers[0].motion && speed->layers[0].effects==doc.layers[0].effects);
    CHECK(session.commit(*next,{0,12,0}) && session.before.size()==1);
    CHECK(session.history(true) && doc.fps==12 && doc.length==48 && session.target.frame==6 && !session.dirty());
    CHECK(session.history(false) && doc.fps==24 && doc.mix(24)==voice && session.target.frame==12);
    QTemporaryDir dir;
    CHECK(dir.isValid() && save(dir.path(),session.project,error));
    const auto reopened=load(dir.path(),error);
    CHECK(reopened && reopened->doc.fps==24 && reopened->doc.audio==original.audio);
    CHECK(reopened->doc.mix(24)==voice && reopened->doc.sceneAt(0).length==72);
}

void checkRoundingAndLimits() {
    QString error;
    auto doc=Document::create(false,{24,24},24,"Cut",49);
    auto &row=doc.layers[0];
    for (int f=3;f<48;f+=3) CHECK(row.split(f,doc.nextId++));
    auto odd=changeFrameRate(doc,12,true,error);
    CHECK(odd && odd->length==25);
    CHECK(odd->layers[0].drawings.size()==16 && odd->layers[0].drawings.last().end==25);
    for (int i=0;i<16;++i) CHECK(odd->layers[0].drawings[i].begin==(i*3+1)/2);
    CHECK(!changeFrameRate(doc,0,false,error) && !changeFrameRate(doc,MaxFps+1,true,error));
    auto shortScene=Document::create(false,{24,24},24,"Short",1);
    auto single=changeFrameRate(shortScene,1,true,error);
    CHECK(single && single->length==1 && single->layers[0].at(0));
    auto accent=Document::create(false,{24,24},24,"Last pose",24);
    CHECK(accent.layers[0].split(23,accent.nextId++));
    auto cut=changeFrameRate(accent,12,true,error);
    CHECK(cut && cut->layers[0].drawings.size()==2 && cut->layers[0].drawings[0].end==11);
    CHECK(cut->layers[0].drawings[1].begin==11 && cut->layers[0].drawings[1].end==12);
    auto dense=Document::create(false,{24,24},24,"Dense",24);
    for (int i=1;i<24;++i) CHECK(dense.layers.first().split(i,dense.nextId++));
    CHECK(!changeFrameRate(dense,12,true,error) && !error.isEmpty());
    RateLoss dropped;
    const auto sampled=changeFrameRate(dense,12,true,error,&dropped);
    CHECK(sampled && dropped.drawings==12 && sampled->layers[0].drawings.size()==12);
    CHECK(dropped.scenes.size()==1 && dropped.scenes[0].before==24 &&
          dropped.scenes[0].after==12 && dropped.scenes[0].drawings==12);
    CHECK(dense.layers[0].drawings.size()==24 && dense.length==24);
    for (int i=0;i<12;++i) CHECK(sampled->layers[0].at(i)->id==dense.layers[0].at(i*2)->id);
    CHECK(doc.addScene("Other",true));
    doc.otherScenes[0].length=MaxFrames;
    CHECK(!changeFrameRate(doc,36,true,error) && error.contains("Scene 1"));
    CHECK(doc.length==49 && doc.fps==24 && doc.layers[0].drawings.last().end==49);
    doc.otherScenes[0].length=49;
    auto &keys=doc.otherScenes[0].layers[0].motion.tracks[Rotation].keys;
    keys={{1,{10}},{2,{20}}};
    auto sparse=changeFrameRate(doc,12,true,error);
    CHECK(sparse && sparse->otherScenes[0].layers[0].motion.tracks[Rotation].keys.contains(0));
    keys.insert(0,Key{0});
    CHECK(!changeFrameRate(doc,12,true,error) && error.contains("overlap"));
    CHECK(doc.otherScenes[0].layers[0].motion.tracks[Rotation].keys.size()==3);
    for (int i=3;i<24;++i) keys.insert(i,Key{double(i)});
    keys[23].loop=23;
    auto compact=changeFrameRate(doc,12,true,error,&dropped);
    CHECK(compact && dropped.keys==12 && dropped.drawings==0);
    CHECK(dropped.scenes.size()==2 && dropped.scenes[0].name=="Other" &&
          dropped.scenes[0].keys==0 && dropped.scenes[1].name=="Scene 1" && dropped.scenes[1].keys==12);
    const auto &loop=compact->otherScenes[0].layers[0].motion.tracks[Rotation];
    CHECK(loop.loopStart(11)==0 && loop.sampleFrame(12)==0);
}
}

int main(int argc,char **argv) {
    QCoreApplication app(argc,argv);
    try {
        checkArtworkRate();
        checkScenesAndSound();
        checkRoundingAndLimits();
        checkRateMedia();
        checkRateTracks();
        std::cout<<"Project frame rate, audio sync and timing checks passed\n";
    } catch (const std::exception &e) {std::cerr<<e.what()<<'\n';return 1;}
}
