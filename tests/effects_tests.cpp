#include "bake.h"
#include "artwork_space.h"
#include "effect_preview.h"
#include "layer_ops.h"
#include <QGuiApplication>
#include <QTemporaryDir>
#include <iostream>
#include <cmath>
using namespace cel;
namespace {
#define CHECK(expr) do { if (!(expr)) throw std::runtime_error("Line "+std::to_string(__LINE__)+" " #expr); } while (false)
Document fixture() {
    auto doc=Document::create(false,{512,160},24,"Halo",48);
    Layer shape{doc.nextId++,"Paper",true,false,{}};
    VectorShape patch;
    patch.path.addRect(236,60,40,40);
    patch.fill=QColor("#b24819");
    patch.stroke=Qt::transparent;
    shape.vectorArt=VectorArt{{patch}};
    doc.layers.prepend(shape);
    return doc;
}
void persistence() {
    auto doc=fixture();
    auto &fx=doc.layers[0].effects;
    for (int kind=0;kind<int(Fx::Count);++kind) {
        auto effect=makeEffect(Fx(kind));
        effect.enabled=kind%2;
        effect.params[0].keys.insert(17,Key{effect.params[0].base,Ease::Custom,2});
        effect.params[0].keys[17].curve={.12,.15,.56,.72,true};
        fx.append(effect);
    }
    CHECK(validEffects(fx) && doc.valid());
    const auto encoded=encodeEffects(fx);
    CHECK(decodeEffects(encoded)==fx);
    auto bad=encoded;
    bad.append(bad[0]);bad.append(bad[0]);
    CHECK(!decodeEffects(bad));
    auto row=encoded.first().toObject();
    for (auto key : {"name","type","params","enabled"}) {
        auto missing=row;
        missing.remove(key);
        CHECK(!decodeEffects(QJsonArray{missing}));
    }
    auto params=row["params"].toArray();
    auto track=params[0].toArray();
    track.append(track.last());
    params[0]=track;row["params"]=params;
    CHECK(!decodeEffects(QJsonArray{row}));
    row=encoded[3].toObject();row["color"]="#zz000000";
    CHECK(!decodeEffects(QJsonArray{row}));
    fx[0].params[0].keys.insert(MaxFrames-1,Key{0});
    CHECK(doc.valid() && doc.extent()==MaxFrames);
    QString error;
    QTemporaryDir dir;
    Project original{doc,{},0};
    CHECK(dir.isValid() && save(dir.path(),original,error));
    auto loaded=load(dir.path(),error);
    CHECK(loaded && !loaded->legacy && loaded->doc.layers[0].effects==fx);
    for (int f : {18,0,35,12}) CHECK(loaded->doc.image(f)==doc.image(f));
    fx.first().params.first().base=-1;
    CHECK(!doc.valid());
}
void passes() {
    auto doc=fixture();
    auto original=doc.image(0);
    auto blur=makeEffect(Fx::Blur);
    blur.params[0].keys={{0,Key{0}},{16,Key{10}}};
    auto grade=makeEffect(Fx::Adjustments);
    grade.params[0].base=110;
    auto shadow=makeEffect(Fx::Shadow);
    shadow.color=Qt::red;
    shadow.params[0].base=42;
    shadow.params[1].base=0;
    auto &fx=doc.layers[0].effects;
    fx={blur};
    CHECK(doc.image(0)==original);
    CHECK(doc.image(16)==filterImage(original,blur,16));
    CHECK(doc.image(16).pixelColor(255,57)==doc.image(16).pixelColor(256,57));
    CHECK(doc.imageAtSize(16,{1024,320}).pixelColor(512,115).alpha()>0);
    fx={grade,shadow};
    const auto graded=doc.image(0);
    CHECK(graded!=original);
    const auto preview=withoutEffects(doc);
    CHECK(preview.image(0)==original && doc.image(0)==graded);
    fx.swapItemsAt(0,1);
    CHECK(doc.image(0)!=graded);
    fx.first().enabled=false;
    CHECK(doc.image(0)==filterImage(original,grade,0));
    fx.first().enabled=true;
    auto host=Document::create(false,doc.size,doc.fps,"Nested",48);
    host.symbols.append({"light",doc,doc.size,doc.fps});
    Layer instance{host.nextId++,"Light",true,false,{}};
    instance.instance.source="light";
    instance.effects={blur};
    host.layers.prepend(instance);
    CHECK(host.valid() && host.image(16)!=doc.image(16));
    CHECK(withoutEffects(host).image(16)==doc.image(16));
    auto &rows=doc.layers;
    rows[0].effects.clear();
    rows[0].stack.depth=1;
    Layer group{doc.nextId++,"Glow",true,false,{}};
    group.stack.group=true;
    group.stack.blend=Blend::PassThrough;
    group.effects={grade,shadow};
    rows.prepend(group);
    CHECK(doc.valid() && doc.image(0)==graded);
    rows[0].effects.first().enabled=false;
    rows[0].effects.last().enabled=false;
    CHECK(doc.image(0)==original);
    rows[0].effects={grade,shadow};
    rows[1].effects={blur};
    rows[0].playback=GroupPlayback{0,17,0,Playback::Loop};
    CHECK(doc.image(33)==doc.image(16) && doc.image(17)==graded);
    CHECK(doc.image(16)==filterImage(filterImage(filterImage(original,blur,16),grade,16),shadow,16));
    // Mesh sampling must isolate the original artwork without applying FX twice.
    auto meshed=fixture();
    meshed.layers[0].mesh=gridMesh(QRectF({},doc.size),3,3);
    meshed.layers[0].effects={grade,shadow};
    CHECK(meshed.valid() && meshed.image(0)==graded);
}
void motion() {
    auto doc=fixture();
    Layer camera{doc.nextId++,"Camera",true,false,{}};
    camera.camera=true;
    camera.motion.tracks[PositionX].keys={{0,Key{0}},{12,Key{90}}};
    doc.layers.prepend(camera);
    auto &r=doc.layers[1];
    auto depth=makeEffect(Fx::Parallax);
    const auto begin=doc.image(0);
    CHECK(doc.valid() && begin!=doc.image(12));
    depth.params[0].base=100;
    r.effects={depth};
    CHECK(doc.image(12)==begin && worldTransform(doc,doc.size,1,12).dx()==90);
    r.effects[0].params[1].base=13;
    CHECK(worldTransform(doc,doc.size,1,12).isIdentity());
    r.effects[0].params[0].base=0;
    CHECK(doc.image(6)==withoutEffects(doc).image(6));
    r.effects={makeEffect(Fx::Spin)};
    const auto p=worldTransform(doc,doc.size,1,24).map(QPointF(276,80));
    CHECK(QLineF(p,{256,100}).length()<.001);
    auto noise=makeEffect(Fx::Noise);
    noise.params[0].base=Opacity;
    noise.params[1].base=1;
    noise.params[2].base=10;
    noise.params[3].base=65;
    r.effects={noise};
    CHECK(doc.image(0).pixelColor(256,80).alpha()<170);
    const auto random=doc.image(6);
    CHECK(random!=doc.image(2) && random==doc.image(6));
    r.motion.tracks[PositionY].keys={{0,Key{0}},{10,Key{20}}};
    auto orient=makeEffect(Fx::Orient);
    orient.params[0].base=15;
    CHECK(modifiedMotion(r.motion,{orient},3,24).value(Rotation,3)==105);
    CHECK(modifiedMotion(r.motion,{orient},17,24).value(Rotation,17)==0);
}
void artworkDepth() {
    auto doc=Document::create(false,{320,200},24,"Moving plane",48);
    Layer camera{doc.nextId++,"Camera",true,false,{}};
    camera.camera=true;
    camera.motion.tracks[PositionX].keys={{0,Key{0}},{12,Key{36}}};
    doc.layers.prepend(camera);
    auto &row=doc.layers[1];
    auto &drawing=row.drawings.first();
    auto &parts=drawing.artwork;
    Artwork group;
    group.pixels.size=doc.size;
    group.stack.group=true;
    group.motion.tracks[Rotation].base=90;
    auto depth=makeEffect(Fx::Parallax);
    depth.params[0].base=25;
    group.effects={depth};
    parts.prepend(group);
    parts[1].stack.depth=1;
    depth.params[0].base=75;
    parts[1].effects={depth};
    auto dot=[&](Artwork &part,int x,QColor c) {
        QImage paint(doc.size,QImage::Format_ARGB32_Premultiplied);
        paint.fill(Qt::transparent);
        QPainter p(&paint);
        p.fillRect(x-5,95,10,10,c);
        p.end();
        part.pixels.importImage(paint);
    };
    dot(parts[1],160,Qt::red);
    Artwork fixed;
    fixed.pixels.size=doc.size;
    dot(fixed,80,Qt::blue);
    parts.append(fixed);
    row.motion.tracks[ScaleX].base=50;
    CHECK(doc.valid());
    const auto stage=doc.stageImage(12);
    const auto output=doc.image(12);
    const auto world=worldTransform(doc,doc.size,1,12);
    CHECK(QLineF((artworkSpace(doc,1,drawing,1,12,12)*world).map(QPointF{160,100}),{196,100}).length()<.001);
    CHECK(stage.pixelColor(196,100)==Qt::red && stage.pixelColor(120,100)==Qt::blue);
    CHECK(output.pixelColor(160,100)==Qt::red && output.pixelColor(84,100)==Qt::blue);
    CHECK(withoutEffects(doc).stageImage(12).pixelColor(160,100)==Qt::red);
    row.mesh=gridMesh(QRectF({},doc.size),2,2);
    CHECK(doc.image(12).pixelColor(160,100)==Qt::red);
    row.mesh.reset();
    parts[1].effects[0].params[1].base=13;
    CHECK(doc.stageImage(12).pixelColor(169,100)==Qt::red);
    parts[1].effects[0].params[1].base=1;
    QTemporaryDir dir;
    QString why;
    Project project{doc,{},0};
    CHECK(save(dir.path(),project,why));
    auto reopened=load(dir.path(),why);
    CHECK(reopened && reopened->doc.image(12)==output);
    Layer repeat{doc.nextId++,"Repeat",true,false,{}};
    repeat.stack.group=true;
    repeat.playback=GroupPlayback{0,6,30,Playback::Loop};
    row.stack.depth=1;
    doc.layers.insert(1,repeat);
    CHECK(doc.valid() && layerFrame(doc,2,12)==0);
    CHECK(doc.image(12)==output);
}
void distortions() {
    const auto page=fixture().image(0);
    for (auto type : {Fx::Perspective,Fx::Warp}) {
        auto effect=makeEffect(type);
        CHECK(distortImage(page,effect,0)==page);
        for (int i=0;i<effect.params.size();i+=2) effect.params[i].base=12.5;
        const auto moved=distortImage(page,effect,0);
        CHECK(moved.pixelColor(320,80)==page.pixelColor(256,80));
        CHECK(moved.pixelColor(256,80).alpha()==0);
    }
    auto degenerate=makeEffect(Fx::Perspective);
    degenerate.params[0].base=100;
    CHECK(distortImage(page,degenerate,0)==page);
}
void bake() {
    auto doc=fixture();
    auto &rows=doc.layers;
    rows[0].stack.depth=1;
    Layer parent{doc.nextId++,"Sky",true,false,{}};
    parent.stack.group=true;
    parent.effects={makeEffect(Fx::Spin),makeEffect(Fx::Shadow)};
    parent.effects[0].params[0].base=90;
    rows.prepend(parent);
    const auto spin=worldTransform(doc,doc.size,0,12);
    CHECK(spin==parentSpace(doc,doc.size,1,12));
    auto sound=fixture();
    sound.audio.append({"Tone",QByteArray(2400,1),0,0,1200});
    doc.symbols.append({"sound",sound,doc.size,doc.fps});
    Layer media{doc.nextId++,"Paper",true,false,{}};
    media.stack.depth=1;
    media.instance.source="sound";
    media.motion.tracks[PositionX].base=45;
    rows.insert(1,media);
    media.id=doc.nextId++;
    media.motion.tracks[PositionX].base=-45;
    media.referenceOnly=true;
    rows.insert(1,media);
    CHECK(doc.valid());
    Session s{Project{doc,{},0},{0,12,0},{},{},{},{}};
    const auto original=doc.image(12);
    CHECK(original!=doc.image(12,true));
    QString error;
    CHECK(bakeEffects(s,error));
    CHECK(s.row().drawings.size()==1 && s.row().effects.isEmpty());
    CHECK(s.project.doc.mix(24)==doc.mix(24));
    CHECK(s.project.doc.image(12)==original);
    CHECK(s.history(true) && s.row().effects==parent.effects);
    s.project.doc.layers[1].effects={makeEffect(Fx::Shadow)};
    s.select({1,12,0});
    CHECK(!bakeEffects(s,error) && !error.isEmpty());
    s.project.doc=fixture();
    s.select({0,8,0});
    s.project.doc.layers[0].effects={makeEffect(Fx::Blur)};
    const auto still=s.project.doc.image(8);
    CHECK(bakeEffects(s,error) && s.project.doc.image(8)==still);
    CHECK(!s.project.doc.layers[1].visible && s.history(true) && s.row().visible);
}
void verifyShot(const QString &path) {
    QString why;
    auto source=load(path,why);
    CHECK(source && !source->legacy && source->doc.length==96);
    const auto &doc=source->doc;
    Session s{*source,{1,47,0},{},{},{},{}};
    CHECK(s.row().stack.group && s.row().effects.size()==2);
    const auto ref=doc.image(47);
    const auto preview=withoutEffects(doc);
    CHECK(preview.image(47)!=ref && s.project.doc.image(47)==ref);
    CHECK(bakeEffects(s,why));
    CHECK(s.project.doc.image(47)==ref);
    CHECK(s.project.doc.mix(24)==doc.mix(24));
    QTemporaryDir directory;
    Project copy{s.project.doc,{},0};
    CHECK(save(directory.path(),copy,why));
    auto saved=load(directory.path(),why);
    CHECK(saved && saved->doc.image(47)==ref);
    CHECK(s.history(true));
    for (int f : {0,30,47,84,95}) CHECK(s.project.doc.image(f)==doc.image(f));
    std::cout<<"Lanterns bake matched through clipping, camera, save, reload and undo. Soundtrack unchanged.\n";
}
void blending() {
    auto doc=fixture();
    auto &rows=doc.layers;
    auto blue=rows.first();
    blue.id=doc.nextId++;
    blue.vectorArt->shapes.first().fill=Qt::blue;
    rows.insert(1,blue);
    rows[0].stack.blend=Blend::Difference;
    CHECK(doc.valid() && doc.image(0).pixelColor(255,74)==QColor("#b248e6"));
    for (int i=0;i<int(Blend::Count);++i) {
        auto mode=Blend(i);
        CHECK(layerops::editBlend(layerops::blendEdit(mode))==mode);
        rows[0].stack.blend=mode;
        CHECK(doc.valid()==(mode!=Blend::PassThrough));
    }
    rows[0].stack.blend=Blend::Count;
    CHECK(!doc.valid());
    rows[0].stack.blend=Blend::Hue;
    rows[1].stack.blend=Blend::Luminosity;
    QTemporaryDir dir;
    QString why;
    Project p{doc,{},0};
    CHECK(save(dir.path(),p,why));
    auto loaded=load(dir.path(),why);
    CHECK(loaded && loaded->doc.layers[1].stack.blend==Blend::Luminosity && loaded->doc.image(8)==doc.image(8));
}
}
int main(int argc,char **argv) {
    QGuiApplication app(argc,argv);
    try {
        persistence();passes();motion();artworkDepth();distortions();bake();blending();
        if (app.arguments().size()==2) verifyShot(app.arguments().last());
        std::cout<<"Stacks, masks, seams, order, preview, motion, baking, blend routing and persistence passed\n";
    } catch(const std::exception &e) {std::cerr<<e.what()<<"\n";return 1;}
}
