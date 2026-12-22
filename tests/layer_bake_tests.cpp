#include "layer_bake.h"
#include <QGuiApplication>
#include <QTemporaryDir>
#include <iostream>
#include <stdexcept>

using namespace cel;
using namespace cel::layerops;
namespace {
#define CHECK(expr) do { if (!(expr)) throw std::runtime_error("Line "+std::to_string(__LINE__)+" " #expr); } while (false)

Layer paint(Document &doc,QString name,QRect rect,QColor color,int begin,int end) {
    Layer layer{doc.nextId++,name,true,false,{doc.blankDrawing(begin,end)}};
    QImage image(doc.size,QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    QPainter p(&image);
    p.fillRect(rect,color);
    p.end();
    layer.drawings.first().artwork.first().pixels.importImage(image);
    return layer;
}

void sameShot(const Document &a,const Document &b) {
    CHECK(a.valid() && b.valid() && a.length==b.length);
    for (int f=0;f<a.length;++f) CHECK(a.stageImage(f)==b.stageImage(f));
}

void mergeExposureRanges() {
    Session s;
    auto &d=s.project.doc;
    d=Document::create(false,{530,47},12,"Clouds",14);
    auto lower=paint(d,"Cloud",{230,3,35,32},Qt::yellow,4,11);
    auto above=paint(d,"Sky",{253,5,15,21},QColor(0,30,100,154),1,6);
    above.opacity=.8;
    above.drawings.append(paint(d,"Last",{4,9,9,19},Qt::red,12,16).drawings.first());
    d.layers={above,lower};
    s.select({0,5,0});
    const auto initial=d;
    CHECK(bakeWarning(s,false,true).isEmpty());
    CHECK(bake(s,false,true).isEmpty());
    sameShot(d,initial);
    CHECK(d.image(15)==initial.image(15));
    CHECK(d.layers.size()==1 && s.target.frame==5 && s.target.row==0);
    CHECK(s.row().name==lower.name && s.row().id==lower.id);
    CHECK(s.row().drawings.size()==4 && !s.row().at(0) && !s.row().at(11));
    CHECK(s.row().at(1)->end==4 && s.row().at(4)->end==6 && s.row().at(6)->end==11);
    CHECK(s.row().at(1)->artwork.first().pixels.tiles.size()==2);
    CHECK(!bakeWarning(s,false,true).isEmpty());
    CHECK(s.before.size()==1 && s.history(true) && d.layers.size()==2 && !s.dirty());
    CHECK(s.history(false) && d.layers.size()==1 && s.dirty());
    sameShot(d,initial);
    QTemporaryDir dir;
    QString error;
    auto project=s.project;
    CHECK(dir.isValid() && save(dir.path(),project,error));
    const auto reopened=load(dir.path(),error);
    CHECK(reopened.has_value());
    sameShot(reopened->doc,initial);
}

void rasterizeLineBoil() {
    Session s;
    auto &d=s.project.doc;
    d=Document::create(false,{128,96},24,"Held drawing",12);
    d.layers={paint(d,"Ink",{15,19,83,50},Qt::black,0,d.length)};
    d.layers[0].effects={makeEffect(Fx::LineBoil)};
    s.select({0,5,0});
    const auto original=d;
    CHECK(d.image(1)!=d.image(2) && d.image(0)==d.image(6));
    CHECK(bake(s,false,false).isEmpty());
    CHECK(s.row().effects.isEmpty() && s.row().drawings.size()==6);
    sameShot(d,original);
    CHECK(s.history(true) && s.row().effects==original.layers[0].effects);
    CHECK(s.row().drawings.size()==1);
}

void rasterizeGroup() {
    Session s;
    auto &d=s.project.doc;
    d=Document::create(false,{136,93},12,"Cycle",12);
    d.frameRect=QRect(20,12,92,60);
    Layer parent{d.nextId++,"Stage",true,false,{}};
    parent.stack.group=true;
    parent.motion.tracks[PositionY].base=6;
    Layer group{d.nextId++,"Actor",true,false,{}};
    group.stack.group=true;
    group.stack.collapsed=true;
    group.stack.blend=Blend::PassThrough;
    group.stack.depth=1;
    group.opacity=.6;
    group.playback=GroupPlayback{0,3,0,Playback::PingPong};
    group.effects={makeEffect(Fx::Adjustments)};
    group.effects.first().params[0].base=110;
    Layer path{d.nextId++,"Shape",true,false,{}};
    path.stack.depth=2;
    VectorShape shape;
    shape.path.addRect(3,18,23,17);
    shape.fill=Qt::red;
    shape.stroke=Qt::transparent;
    path.vectorArt=VectorArt{{shape}};
    path.motion.tracks[PositionX].keys={{0,{0}},{2,{44}}};
    auto ink=paint(d,"Ink",{44,28,14,21},Qt::blue,1,3);
    ink.stack.depth=2;
    d.layers={parent,group,path,ink};
    s.select({1,6,0});
    CHECK(d.valid() && d.image(0)!=d.image(2));
    const auto original=d;
    CHECK(bake(s,false,false).isEmpty());
    CHECK(d.layers.size()==2 && !s.row().stack.group && s.row().stack.depth==1);
    CHECK(!s.row().playback && s.row().effects.isEmpty() && s.row().opacity==.6);
    CHECK(s.row().at(2)->artwork.first().pixels.size==d.size);
    sameShot(d,original);
    for (int f=0;f<d.length;++f) CHECK(d.image(f)==original.image(f));
    CHECK(s.history(true) && d.layers.size()==4 && s.row().stack.group);
    d.layers[1].effects={makeEffect(Fx::Blur)};
    const auto blur=d;
    CHECK(bake(s,false,false).isEmpty());
    sameShot(d,blur);
}

void artwork() {
    Session s;
    auto &d=s.project.doc;
    d=Document::create(false,{40,40},12,"Ink",4);
    auto &row=d.layers[0];
    CHECK(row.split(2,d.nextId++));
    auto &items=row.drawings.first().artwork;
    Artwork group;
    group.pixels.size=d.size;
    group.stack.group=true;
    group.stack.blend=Blend::PassThrough;
    group.name="Pair";
    group.opacity=.5;
    auto fill=paint(d,"Fill",{13,13,23,23},Qt::blue,0,2).drawings.first().artwork.first();
    auto subject=paint(d,"Top",{4,4,25,25},Qt::green,0,2).drawings.first().artwork.first();
    subject.stack={1,false,false,true};
    fill.stack.depth=1;
    fill.stack.mask=Mask::Hide;
    items={group,subject,fill};
    s.select({0,1,1});
    const auto original=d;
    CHECK(bake(s,true,true).isEmpty());
    CHECK(s.target.art==1 && s.artwork()->stack.depth==1 && s.drawing()->artwork.size()==2);
    CHECK(s.row().drawings.last().artwork.size()==1);
    sameShot(d,original);
    s.select({0,0,0});
    CHECK(bake(s,true,false).isEmpty());
    CHECK(s.drawing()->artwork.size()==1 && s.artwork()->stack==Stack{} && s.artwork()->name=="Pair");
    sameShot(d,original);
    CHECK(s.history(true) && s.history(true));
    CHECK(s.target.art==1 && s.drawing()->artwork.size()==3);
    CHECK(!bakeWarning(s,true,false).isEmpty());
}

void symbolAndLongHold() {
    Session s;
    auto &d=s.project.doc;
    d=Document::create(false,{64,64},12,"Library",9);
    auto sym=Document::create(false,d.size,d.fps,"Face",3);
    sym.layers={paint(sym,"Opening",{13,3,22,27},Qt::yellow,0,2),
                paint(sym,"Closing",{12,1,15,11},Qt::blue,2,3)};
    d.symbols.append({"source",sym,d.size,d.fps});
    auto &row=d.layers[0];
    row.drawings.clear();
    row.instance={"source",1,0,Playback::Loop};
    s.select({0,2,0});
    const auto original=d;
    CHECK(bake(s,false,false).isEmpty());
    CHECK(d.symbols.size()==1 && !s.row().special() && !s.row().at(0));
    CHECK(s.row().at(1)->end==3 && s.row().at(3)->end==4);
    sameShot(d,original);

    d=Document::create(false,{6,7},24,"Long",MaxFrames);
    d.layers.prepend(paint(d,"Background",{0,0,6,7},Qt::green,0,MaxFrames));
    s.select({0,8,0});
    CHECK(bake(s,false,true).isEmpty());
    CHECK(s.row().drawings.size()==1 && s.row().at(0)->end==MaxFrames);
}

void guards() {
    Session s;
    auto &d=s.project.doc;
    d=Document::create(false,{40,50});
    d.layers.prepend(paint(d,"Merge",{5,5,20,22},Qt::blue,0,d.length));
    s.select({});
    d.layers.last().locked=true;
    CHECK(!bake(s,false,true).isEmpty());
    d.layers.last().locked=false;
    d.layers.last().drawings.first().artwork.first().locked=true;
    CHECK(!bake(s,false,true).isEmpty());
    d.layers.last().drawings.first().artwork.first().locked=false;
    d.layers.append(paint(d,"Base",{0,0,30,31},Qt::red,0,d.length));
    d.layers.last().parentId=d.layers.first().id;
    CHECK(!bake(s,false,true).isEmpty());
    d.layers.last().parentId=0;
    d.layers[1].stack.clipped=true;
    CHECK(!bake(s,false,true).isEmpty());
    d.layers[1].stack.clipped=false;
    d.layers.first().stack.blend=Blend::Multiply;
    CHECK(!bake(s,false,true).isEmpty());
    d.layers.first().stack.blend=Blend::Normal;
    CHECK(!bake(s,false,false).isEmpty());
    CHECK(s.before.isEmpty() && !s.dirty() && d.valid() && d.layers.size()==3);
}

void audibleSymbols() {
    Session s;
    auto &d=s.project.doc;
    d=Document::create(false,{40,50});
    auto part=Document::create(false,d.size);
    part.audio.append({"Line",QByteArray(4,'a'),0,0,2});
    d.symbols.append({"talk",part,d.size,d.fps});
    Layer speak{d.nextId++,"Speech",true,false,{}};
    speak.instance.source="talk";
    d.layers.prepend(speak);
    s.select({});
    CHECK(d.valid() && d.hasSound());
    CHECK(!bakeWarning(s,false,false).isEmpty() && !bake(s,false,true).isEmpty());
    CHECK(!s.dirty() && d.hasSound());
    d.layers.first().audioMuted=true;
    d.audio.append({"Bed",QByteArray(6,'c'),0,0,3});
    const auto audio=d.mix(d.fps);
    CHECK(bake(s,false,false).isEmpty());
    CHECK(d.symbols.first().scene.audio.size()==1 && d.audio.size()==1 && d.mix(d.fps)==audio);
}

void cancellation() {
    Session s;
    auto &d=s.project.doc;
    d=Document::create(false,{40,50});
    d.layers={paint(d,"Transform",{5,5,20,22},Qt::blue,0,d.length)};
    d.layers.first().parentOffset=QTransform::fromTranslate(2,3);
    s.select({});
    CHECK(bakeWarning(s,false,false).isEmpty());
    d.layers.first().motion.tracks[PositionX].keys={{0,{0}},{7,{2}}};
    const auto original=d;
    int calls=0;
    CHECK(!bake(s,false,false,[&](int done,int total){
        ++calls;
        CHECK(total==d.length);
        return done<3;
    }).isEmpty());
    CHECK(calls==4 && !s.dirty() && s.before.isEmpty());
    sameShot(d,original);
    CHECK(bake(s,false,false).isEmpty());
    CHECK(s.row().motion.empty() && s.row().parentOffset.isIdentity());
    sameShot(d,original);
}
}

int main(int argc,char **argv) {
    QGuiApplication app(argc,argv);
    try {
        mergeExposureRanges();
        rasterizeGroup();
        rasterizeLineBoil();
        artwork();
        symbolAndLongHold();
        guards();
        audibleSymbols();
        cancellation();
    } catch (const std::exception &ex) {
        std::cerr<<ex.what()<<'\n';
        return 1;
    }
    std::cout<<"Merge down, animated layer rasterization, artwork groups, undo and guards passed\n";
}
