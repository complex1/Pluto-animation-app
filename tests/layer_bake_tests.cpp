#include "layer_bake.h"
#include "frame_rate.h"
#include "transform.h"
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

void rasterizeEffectsInPlace() {
    Session s;
    auto &d=s.project.doc;
    d=Document::create(false,{320,96},24,"Ink",14);
    d.frameRect=QRect(40,16,240,64);
    auto ink=paint(d,"Jacket",{253,22,36,23},Qt::red,1,6);
    ink.drawings[0].artwork.append(paint(d,"Cuff",{58,15,20,30},Qt::blue,1,6).drawings[0].artwork[0]);
    ink.drawings.append(paint(d,"Next",{49,23,20,26},Qt::green,9,16).drawings[0]);
    ink.drawings.last().artwork.first().name="Sleeve";
    ink.opacity=.65;
    ink.stack.blend=Blend::Multiply;
    ink.motion.tracks[Opacity].keys={{0,{70}},{8,{95}}};
    ink.effects={makeEffect(Fx::Stroke),makeEffect(Fx::LineBoil),makeEffect(Fx::Shadow)};
    ink.effects[0].params[0].keys={{3,{6}},{7,{6}}};
    ink.effects[0].colorKeys={{0,{Qt::blue}},{10,{Qt::blue}}};
    ink.effects[2].params[2].keys={{4,{9}}};
    ink.effects[1].enabled=false;
    auto child=paint(d,"Buttons",{33,25,22,12},Qt::yellow,3,11);
    child.parentId=ink.id;
    d.layers={child,ink,paint(d,"Paper",{0,0,320,96},QColor(230,220,210),0,16)};
    s.select({1,4,1});
    const auto original=d;
    CHECK(d.valid() && rasterizeEffectsWarning(s).isEmpty());
    // Keeping the row's transform also keeps dependent layers safe.
    CHECK(!bakeWarning(s,false,false).isEmpty());
    int renders=0;
    CHECK(rasterizeEffects(s,[&](int i,int total) {
        CHECK(total==2);
        renders+=i<total;
        return true;
    }).isEmpty());
    CHECK(renders==2 && d.layers.size()==3 && d.nextId==original.nextId);
    CHECK(s.target.row==1 && s.target.art==0 && s.target.frame==4 && s.blocked().isEmpty());
    CHECK(s.row().id==ink.id && s.row().name==ink.name && s.row().motion==ink.motion);
    CHECK(s.row().stack==ink.stack && s.row().opacity==ink.opacity && s.row().drawings.size()==2);
    CHECK(s.row().effects==Effects{ink.effects[1]} && !rasterizeEffectsWarning(s).isEmpty());
    for (int i=0;i<2;++i) {
        const auto &a=s.row().drawings[i],&b=ink.drawings[i];
        CHECK(a.id==b.id && a.begin==b.begin && a.end==b.end && a.artwork.size()==1);
    }
    CHECK(s.row().drawings[1].artwork[0].name=="Sleeve");
    CHECK(s.pixels().tiles.size()==2 && !s.row().at(6));
    const auto lift=PixelLift::fromSurface(s.pixels(),{});
    CHECK(lift && lift->clip.bounds.left()<58 && lift->clip.bounds.right()>288);
    sameShot(d,original);
    CHECK(d.stageImage(15)==original.stageImage(15));
    CHECK(s.before.size()==1 && s.history(true) && s.target.art==1 && s.row().effects==ink.effects);
    CHECK(s.history(false));
    sameShot(d,original);
    QTemporaryDir dir;
    QString error;
    auto project=s.project;
    CHECK(dir.isValid() && save(dir.path(),project,error));
    const auto reopened=load(dir.path(),error);
    CHECK(reopened.has_value());
    sameShot(reopened->doc,original);
}

void rasterizeGraphicEffects() {
    for (bool text:{true,false}) {
        Session s;
        auto &d=s.project.doc;
        d=Document::create(false,{192,96},24,"Caption",8);
        Layer graphic{d.nextId++,"Caption",true,false,{}};
        if (text) {
            auto &title=graphic.title.emplace();
            title.text="Pluto";
            title.size=30;
            title.box={16,12,160,72};
        } else {
            VectorShape shape;
            shape.path.addEllipse(35,30,62,30);
            shape.fill=Qt::green;
            graphic.vectorArt=VectorArt{{shape}};
        }
        graphic.reveal.start=2;
        graphic.effects={makeEffect(Fx::Stroke)};
        d.layers={graphic};
        s.select({0,4});
        const auto original=d;
        CHECK(d.valid() && rasterizeEffects(s).isEmpty());
        CHECK(!s.row().special() && s.drawing() && s.drawing()->begin==2 && s.drawing()->end==8);
        CHECK(!s.row().at(1) && !s.pixels().tiles.isEmpty() && s.row().effects.isEmpty());
        sameShot(d,original);
        CHECK(s.history(true) && s.row().graphic());
        d.layers.first().reveal.duration=5;
        CHECK(!rasterizeEffects(s).isEmpty() && s.row().graphic());
    }
}

void rasterizeEffectsGuards() {
    Session s;
    auto &d=s.project.doc;
    d=Document::create(false,{80,64},24,"Holds",MaxFrames);
    d.layers={paint(d,"Ink",{20,14,21,16},Qt::red,0,MaxFrames)};
    s.select({});
    auto &row=d.layers[0];
    CHECK(!rasterizeEffects(s).isEmpty());
    for (auto type:{Fx::LineBoil,Fx::Turbulence,Fx::Spin,Fx::Parallax,Fx::Noise,Fx::Orient}) {
        row.effects={makeEffect(type)};
        CHECK(!rasterizeEffects(s).isEmpty());
    }
    row.effects[0]=makeEffect(Fx::Stroke);
    row.effects[0].params[0].keys={{0,{3}},{8,{4}}};
    CHECK(!rasterizeEffects(s).isEmpty());
    row.effects[0].params[0].keys.clear();
    row.effects[0].colorKeys={{0,{Qt::black}},{8,{Qt::white}}};
    CHECK(!rasterizeEffects(s).isEmpty());
    row.effects[0].colorKeys.clear();
    row.locked=true;
    CHECK(!rasterizeEffects(s).isEmpty());
    row.locked=false;
    row.drawings[0].artwork[0].visible=false;
    CHECK(!rasterizeEffects(s).isEmpty());
    row.drawings[0].artwork[0].visible=true;
    row.effects={makeEffect(Fx::Turbulence)};
    row.effects[0].params[9].base=0; // Animation off.
    row.motion.tracks[PositionX].keys={{0,{0}},{7,{4}}};
    const auto original=d;
    CHECK(rasterizeEffectsWarning(s).isEmpty());
    CHECK(!rasterizeEffects(s,[](int i,int total){return i<total;}).isEmpty());
    CHECK(s.before.isEmpty() && !s.dirty() && s.row().effects==original.layers[0].effects);
    CHECK(rasterizeEffects(s).isEmpty());
    CHECK(s.row().motion==original.layers[0].motion && s.row().effects.isEmpty());
    CHECK(s.row().drawings.size()==1 && s.drawing()->end==MaxFrames);
    CHECK(d.stageImage(0)==original.stageImage(0));
}

void rasterizePuppet() {
    Session s;
    auto &d=s.project.doc;
    d=Document::create(false,{112,96},24,"Keyed drawing",10);
    d.layers={paint(d,"Sleeve",{12,20,44,32},Qt::blue,0,d.length)};
    auto &puppet=d.layers[0].drawings[0].artwork[0].puppet.emplace();
    PuppetPinTrack pin;
    pin.rest={32,32};
    pin.x.base=pin.y.base=32;
    pin.x.keys={{0,{32}},{4,{52}}};
    puppet.pins.append(pin);
    s.select({0,3,0});
    const auto original=d;
    CHECK(original.image(0)!=original.image(2));
    CHECK(bake(s,false,false).isEmpty());
    CHECK(s.row().drawings.size()==5 && !s.artwork()->puppet);
    sameShot(d,original);
    CHECK(s.history(true) && s.artwork()->puppet && s.row().drawings.size()==1);
    sameShot(d,original);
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

void independentArtwork() {
    Session s;
    auto &d=s.project.doc;
    d=Document::create(false,{96,64},12,"Actor",12);
    auto arm=paint(d,"Arm",{8,8,10,10},Qt::red,0,12);
    auto face=paint(d,"Face",{60,8,10,10},Qt::green,0,12);
    arm.drawings[0].artwork.append(face.drawings.first().artwork.first());
    d.layers={arm};
    s.select({0,0,0});
    s.artworkScope=true;
    CHECK(s.childTarget() && !s.targetLocked());
    auto next=d;
    s.propertyMotion(next).tracks[PositionX].keys={{0,{0}},{6,{30}}};
    CHECK(s.commit(std::move(next),s.target));
    CHECK(!s.row().motion.keyed() && s.artwork()->motion.keyed());
    CHECK(d.stageImage(0).pixelColor(10,10)==Qt::red);
    CHECK(d.stageImage(6).pixelColor(40,10)==Qt::red);
    CHECK(d.stageImage(6).pixelColor(62,10)==Qt::green);
    CHECK(s.history(true) && !s.artwork()->motion.keyed());
    CHECK(s.history(false) && s.artwork()->motion.keyed());
    s.select({0,6,1});
    next=d;
    auto blur=makeEffect(Fx::Blur);
    blur.params[0].keys={{0,{0}},{6,{6}}};
    s.propertyEffects(next).append(blur);
    CHECK(s.commit(std::move(next),s.target) && s.row().effects.isEmpty());
    CHECK(d.stageImage(6).pixelColor(40,10)==Qt::red);
    CHECK(d.stageImage(6).pixelColor(62,10)!=Qt::green);
    QTemporaryDir dir;
    auto project=s.project;
    QString error;
    CHECK(dir.isValid() && save(dir.path(),project,error));
    const auto reopened=load(dir.path(),error);
    CHECK(reopened.has_value());
    sameShot(reopened->doc,d);
    const auto faster=changeFrameRate(d,24,true,error);
    CHECK(faster && faster->length==24);
    const auto &parts=faster->layers.at(0).drawings.at(0).artwork;
    CHECK(parts.at(0).motion.tracks[PositionX].keys.contains(12));
    CHECK(parts.at(1).effects.first().params.at(0).keys.contains(12));
    CHECK(faster->stageImage(12)==d.stageImage(6));

    s.artworkScope=false;
    d.layers.append(paint(d,"Set",{5,5,8,8},Qt::blue,0,12));
    const auto initial=d;
    CHECK(!rasterizeCopy(s,{0,1},[](int,int){return false;}).isEmpty());
    sameShot(initial,d);
    CHECK(rasterizeCopy(s,{0,1}).isEmpty());
    CHECK(d.layers.size()==3 && d.layers[0].visible && !d.layers[1].visible && !d.layers[2].visible);
    sameShot(initial,d);
    CHECK(s.history(true) && d.layers.size()==2);
    sameShot(initial,d);
}

void childEffects() {
    for (bool animated:{false,true}) {
        Session s;
        auto &d=s.project.doc;
        d=Document::create(false,{128,80},12,"Character",12);
        auto row=paint(d,"Actor",{10,10,16,14},Qt::red,2,9);
        auto &hold=row.drawings.first();
        const int originalId=hold.id;
        auto &arm=hold.artwork.first();
        arm.name="Arm";
        arm.locked=true;
        arm.motion.tracks[PositionX].keys={{2,{0}},{7,{18}}};
        auto face=paint(d,"Head",{62,25,20,16},Qt::blue,2,9).drawings.first().artwork.first();
        face.name="Face";
        face.opacity=.8;
        face.alphaLocked=true;
        face.motion.tracks[PositionX].base=2;
        face.effects={makeEffect(Fx::Blur),makeEffect(Fx::LineBoil)};
        face.effects.last().enabled=false;
        if (animated) face.effects[0].params[0].keys={{2,{0}},{5,{6}}};
        hold.artwork.append(face);
        row.drawings.prepend(d.blankDrawing(0,2));
        row.drawings.append(d.blankDrawing(9,12));
        row.motion.tracks[PositionY].keys={{0,{0}},{9,{8}}};
        d.layers={row};
        s.select({0,4,1});
        s.artworkScope=true;
        const auto original=d;
        CHECK(d.valid() && s.childTarget() && rasterizeEffectsWarning(s).isEmpty());
        CHECK(!rasterizeEffectsWarning(s,false).isEmpty());
        CHECK(!rasterizeEffects(s,[](int i,int total){return i<total;}).isEmpty());
        CHECK(s.before.empty() && s.row().drawings.size()==3 && d.nextId==original.nextId);
        sameShot(d,original);
        CHECK(rasterizeEffects(s).isEmpty());
        CHECK(s.childTarget() && s.target.art==1 && s.drawing()->id==originalId && s.target.frame==4);
        CHECK(s.row().motion==row.motion && s.row().drawings.first().id==row.drawings.first().id &&
              s.row().drawings.last().id==row.drawings.last().id);
        CHECK(animated ? s.row().drawings.size()>3 && s.row().drawings.size()<=6 : s.row().drawings.size()==3);
        for (int f=2;f<9;++f) {
            const auto *pose=s.row().at(f);
            CHECK(pose && pose->artwork.size()==2);
            const auto &sibling=pose->artwork.first();
            CHECK(sibling.name=="Arm" && sibling.locked && sibling.motion==row.drawings[1].artwork[0].motion);
            const auto &baked=pose->artwork.last();
            CHECK(baked.effects==Effects{face.effects.last()} && baked.name=="Face" &&
                  baked.motion==face.motion && baked.alphaLocked && baked.opacity==face.opacity);
        }
        CHECK(!rasterizeEffectsWarning(s).isEmpty());
        sameShot(d,original);
        CHECK(s.before.size()==1 && s.history(true) && s.row().drawings.size()==3 &&
              s.artwork()->effects==face.effects);
        CHECK(s.history(false));
        sameShot(d,original);
        QTemporaryDir dir;
        QString error;
        auto project=s.project;
        CHECK(dir.isValid() && save(dir.path(),project,error));
        const auto reopened=load(dir.path(),error);
        CHECK(reopened.has_value());
        sameShot(reopened->doc,original);
    }
}

void childGraphic() {
    Session s;
    auto &d=s.project.doc;
    d=Document::create(false,{192,96},12,"Title",6);
    auto &children=d.layers.first().drawings.first().artwork;
    children.append(children.first());
    auto &title=children.last().title.emplace();
    title.text="Pluto";
    title.size=30;
    title.box={16,12,160,72};
    s.select({0,2,1});
    s.artworkScope=true;
    const auto original=d;
    CHECK(d.valid() && !rasterizeEffectsWarning(s).isEmpty());
    CHECK(bake(s,true,false).isEmpty());
    CHECK(s.drawing()->artwork.size()==2 && !s.artwork()->special() && !s.pixels().tiles.isEmpty());
    sameShot(d,original);
    CHECK(s.history(true) && s.artwork()->special());
    d.layers.first().drawings.first().artwork.last().locked=true;
    CHECK(!bake(s,true,false).isEmpty());
}

void animatedChildGroup() {
    Session s;
    auto &d=s.project.doc;
    d=Document::create(false,{128,80},12,"Title",7);
    auto &children=d.layers.first().drawings.first().artwork;
    children.append(children.first());
    auto &group=children.first();
    group.stack.group=true;
    group.motion.tracks[PositionX].keys={{0,{0}},{6,{18}}};
    auto &caption=children.last();
    caption.stack.depth=1;
    caption.title.emplace().text="Ink";
    caption.title->size=18;
    caption.title->box={12,8,80,60};
    caption.effects={makeEffect(Fx::Blur)};
    s.select({0,2,1});
    s.artworkScope=true;
    const auto original=d;
    CHECK(d.valid() && !rasterizeEffectsWarning(s).isEmpty());
    s.select({0,2,0});
    CHECK(!bakeWarning(s,true,false).isEmpty());
    s.artworkScope=false;
    CHECK(bake(s,false,false).isEmpty());
    CHECK(s.row().drawings.size()>1 && s.drawing()->artwork.size()==1);
    sameShot(d,original);
    CHECK(s.history(true) && s.drawing()->artwork.size()==2);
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
    const auto original=d;
    auto mix=[](const Document &doc) {return mixSceneRange(doc,doc.symbols,doc.fps,0,128,false,2);};
    CHECK(bakeWarning(s,false,false).isEmpty() && bake(s,false,true).isEmpty());
    CHECK(d.layers.size()==3 && d.layers[1].opacity==0 && d.hasSound());
    CHECK(mix(d)==mix(original) && s.history(true));
    CHECK(!s.dirty() && d.hasSound());
    d.symbols.first().scene.audio.first().channels=2;
    d.symbols.first().scene.audio.first().pcm=QByteArray::fromHex("0100020003000400");
    const auto audible=mix(d);
    CHECK(audible.left(8)==QByteArray::fromHex("0100020003000400"));
    CHECK(rasterizeCopy(s,{0}).isEmpty());
    CHECK(d.layers.at(1).opacity==0 && d.hasSound() && mix(d)==audible);
    CHECK(s.history(true) && mix(d)==audible);
    CHECK(bake(s,false,false).isEmpty() && d.layers.at(1).opacity==0 && mix(d)==audible);
    CHECK(s.history(true));
    d.layers.removeFirst();
    d.layers.first().drawings.first().artwork.first().instance.source="talk";
    s.select({});
    CHECK(d.valid() && mix(d)==audible);
    CHECK(bake(s,true,false).isEmpty());
    CHECK(s.drawing()->artwork.size()==2 && s.drawing()->artwork.last().opacity==0 && mix(d)==audible);
    CHECK(s.history(true));
    d.layers.first().drawings.first().artwork.first().instance={};
    d.layers.prepend(speak);
    d.layers.first().audioMuted=true;
    d.audio.append({"Bed",QByteArray(6,'c'),0,0,3});
    const auto audio=d.mix(d.fps);
    CHECK(bake(s,false,false).isEmpty());
    CHECK(d.symbols.first().scene.audio.size()==1 && d.audio.size()==1 && d.mix(d.fps)==audio);
}

void separateCopies() {
    Session s;
    auto &d=s.project.doc;
    d=Document::create(false,{128,96},24,"Copy",4);
    d.layers={paint(d,"Ink",{10,20,58,35},Qt::red,0,4),
              paint(d,"Between",{35,23,74,48},Qt::green,0,4),
              paint(d,"Sky",{0,0,110,83},Qt::blue,0,4)};
    d.layers[0].motion.tracks[PositionX].keys={{0,{0}},{3,{16}}};
    const auto before=d;
    s.select({});
    CHECK(!rasterizeCopy(s,{2,0},[](int done,int){return done<1500;}).isEmpty());
    CHECK(s.before.isEmpty() && d.layers.size()==3);
    CHECK(rasterizeCopy(s,{2,0}).isEmpty() && d.layers.size()==5);
    CHECK(d.layers[2].name=="Between" && !d.layers[1].visible && !d.layers[4].visible);
    sameShot(before,d);
    CHECK(s.history(true) && s.history(false));
    sameShot(before,d);
    CHECK(s.history(true));
    d.layers[0].stack.clipped=d.layers[1].stack.clipped=true;
    for (auto mask:{Mask::Show,Mask::Hide,Mask::Invert}) {
        d.layers[2].stack.mask=mask;
        const auto clipped=d;
        for (const auto &selection:QVector<QVector<int>>{{0},{1},{2},{0,2},{1,2},{0,1,2}}) {
            CHECK(rasterizeCopy(s,selection).isEmpty());
            sameShot(d,clipped);
            CHECK(s.history(true));
        }
        CHECK(bake(s,false,true).isEmpty() && s.row().stack.clipped && d.layers.size()==2);
        sameShot(d,clipped);
        CHECK(s.history(true));
    }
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
        rasterizeEffectsInPlace();
        rasterizeGraphicEffects();
        rasterizeEffectsGuards();
        rasterizePuppet();
        independentArtwork();
        childEffects();
        childGraphic();
        animatedChildGroup();
        artwork();
        symbolAndLongHold();
        guards();
        audibleSymbols(); separateCopies();
        cancellation();
    } catch (const std::exception &ex) {
        std::cerr<<ex.what()<<'\n';
        return 1;
    }
    std::cout<<"Merge down, animated layer rasterization, artwork groups, undo and guards passed\n";
}
