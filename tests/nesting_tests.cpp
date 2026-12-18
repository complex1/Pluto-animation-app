#include "symbols.h"
#include <QApplication>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QTemporaryDir>
#include <iostream>
#include <stdexcept>

using namespace cel;
using namespace cel::symbolops;

namespace {
#define CHECK(expr) do { if (!(expr)) throw std::runtime_error("Line " + std::to_string(__LINE__) + " " #expr); } while (false)

const QColor palette[]={Qt::red,Qt::green,Qt::blue,Qt::yellow};
void paint(Drawing &drawing,QColor color) {
    auto &pixels=drawing.artwork.first().pixels;
    QImage image(pixels.size,QImage::Format_ARGB32_Premultiplied);
    image.fill(color);
    pixels.importImage(image);
}
Layer &link(Scene &scene,const QString &id,int x=0,int offset=0) {
    Layer layer{scene.nextId++,id,true,false,{}};
    layer.instance.source=id;
    layer.instance.offset=offset;
    layer.motion.tracks[PositionX].base=x;
    scene.layers.append(std::move(layer));
    return scene.layers.last();
}
Symbol clip(QString name,QSize size,int frames=8,int fps=24) {
    Symbol result{name,{},size,fps,"Art"};
    result.scene.sceneName=name;
    result.scene.length=frames;
    return result;
}
Session session(Document doc) {
    return {Project{std::move(doc),{},0},{},{},{},{},{}};
}

// Two placements of a pair, each a diamond-shaped dependency graph.
// Shared nodes are sampled at different times on the same output frame.
Document shot() {
    auto doc=Document::create(false,{208,80},24,"Walk",16);
    doc.layers.clear();
    doc.assetFolders={"Art","Sounds"};
    doc.audioAssets.append({"cue","Cue","Sounds",QByteArray(16,'\1')});
    auto leaf=clip("Face",{18,14},4,12);
    auto paletteDoc=Document::create(false,leaf.size,12,"Face",4);
    auto &row=paletteDoc.layers.first();
    row.drawings.clear();
    for (int i=0;i<4;++i) {
        auto pose=paletteDoc.blankDrawing(i,i+1);
        paint(pose,palette[i]);
        row.drawings.append(std::move(pose));
    }
    leaf.scene=paletteDoc;
    leaf.scene.sceneName="Face";
    auto left=clip("Left",{32,24}),right=clip("Right",{32,24});
    link(left.scene,"Face");
    link(right.scene,"Face",0,2);
    auto pair=clip("Pair",{96,40});
    link(pair.scene,"Left",-24);
    link(pair.scene,"Right",24);
    auto unused=clip("Spare",{16,16});
    unused.scene.layers.append({unused.scene.nextId++,"Empty",true,false,{}});
    doc.symbols={pair,left,right,leaf,unused};
    link(doc,"Pair",-52);
    link(doc,"Pair",52,4);
    link(doc,"Face",0,3).visible=false;
    Scene extra;
    link(extra,"Face",0,3).instance.mode=Playback::Freeze;
    doc.otherScenes.append(extra);
    CHECK(doc.valid());
    return doc;
}

void renderAndEdit() {
    auto s=session(shot());
    const auto &doc=s.project.doc;
    CHECK(uses(doc,"Pair")==2 && uses(doc,"Face")==4 && uses(doc,"Left")==1);
    CHECK(!remove(s,"Face") && !remove(s,"Right"));
    CHECK(remove(s,"Spare") && s.history(true));
    for (int f : {0,1,3,15,7,10,4,2,0}) {
        auto image=doc.image(f);
        const auto a=palette[f/2%4],b=palette[(f/2+2)%4];
        CHECK(image.pixelColor(28,40)==a && image.pixelColor(76,40)==b);
        CHECK(image.pixelColor(132,40)==b && image.pixelColor(180,40)==a);
        CHECK(!image.pixelColor(100,40).alpha());
    }
    const auto original=doc;
    s.select({1,5,0});
    CHECK(split(s));
    for (int f=0;f<doc.length;++f) CHECK(doc.image(f)==original.image(f));
    CHECK(s.history(true));
    const auto distinct=independent(s);
    CHECK(distinct && distinct.id!="Pair" && uses(doc,"Pair")==1);
    CHECK(doc.symbol(distinct.id)->scene.layers.first().instance.source=="Left");
    CHECK(doc.image(7)==original.image(7) && s.history(true));

    // Preserve an independent library branch, including slots reserved by
    // all parents of Face even when only Left appears in the navigation path.
    auto pair=workspace(doc,*doc.symbol("Pair"));
    auto left=workspace(pair,*pair.symbol("Left"));
    auto face=session(workspace(left,*left.symbol("Face")));
    auto &draft=face.project.doc;
    CHECK(pair.valid() && left.valid() && draft.valid());
    CHECK(pair.symbols.size()==4 && left.symbols.size()==3 && draft.symbols.size()==1);
    CHECK(draft.symbol("Spare") && draft.excludedSources.size()==4);
    for (const auto *name : {"Pair","Left","Right","Face"}) {
        CHECK(!draft.symbol(name) && !place(face,name) && !create(face,name,{16,16},12,1));
    }
    CHECK(!rename(face,"Spare","pAiR") && !remove(face,"Spare"));
    CHECK(rename(face,"Spare","Decoration"));
    CHECK(face.setLength(2,false));
    paint(draft.layers.first().drawings.first(),Qt::magenta);
    const auto accessory=create(face,"Button",{8,8},12,1);
    CHECK(accessory && draft.valid());
    left=publish(std::move(left),"Face",draft);
    CHECK(left.valid() && left.symbol(accessory.id) && left.symbol(accessory.id)->scene.sceneName=="Button");
    CHECK(left.symbol("Right")->scene.layers.first().instance.offset==1);
    pair=publish(std::move(pair),"Left",left);
    CHECK(pair.valid());
    auto final=publish(doc,"Pair",pair);
    CHECK(final.valid() && final.excludedSources.isEmpty());
    CHECK(final.assetFolders==doc.assetFolders && final.audioAssets==doc.audioAssets);
    CHECK(final.symbol("Spare")->scene.sceneName=="Decoration");
    CHECK(final.symbol("Face")->scene.length==2 && final.symbol("Face")->folder=="Art");
    CHECK(final.layers[2].instance.offset==1 && final.otherScenes[0].layers[0].instance.offset==1);
    CHECK(final.symbol("Right")->scene.layers.first().instance.offset==1);
    CHECK(final.layers[1].instance.offset==4 && final.symbol("Left")->scene.layers.first().instance.offset==0);
    CHECK(final.symbols.size()==6 && uses(final,accessory.id)==1);
    CHECK(doc.symbol("Face")->scene.length==4 && doc.image(0).pixelColor(28,40)==Qt::red);
    CHECK(s.commit(std::move(final),s.target));
    CHECK(doc.image(0).pixelColor(28,40)==Qt::magenta);
    CHECK(doc.image(0).pixelColor(76,40)==Qt::green);
    CHECK(doc.image(0).pixelColor(132,40)==Qt::magenta);
    CHECK(s.history(true) && doc.image(0)==original.image(0) && doc.symbols.size()==5);
    CHECK(s.history(false) && doc.image(0).pixelColor(28,40)==Qt::magenta);
}

void convertNestedGroup() {
    auto d=shot();
    Layer group{d.nextId++,"Ensemble",true,false,{}};
    group.stack.group=true;
    group.motion.tracks[PositionX].keys={{0,{-3}},{6,{3}}};
    d.layers[0].stack.depth=d.layers[1].stack.depth=1;
    d.layers.prepend(group);
    CHECK(d.valid());
    auto s=session(d);
    auto &doc=s.project.doc;
    const auto result=convert(s,"Ensemble");
    CHECK(result && s.row().instance.source==result.id && s.row().motion==group.motion);
    const auto *source=doc.symbol(result.id);
    CHECK(source && source->scene.layers.size()==3 && source->scene.layers.first().stack.group);
    CHECK(source->scene.layers.first().motion.empty() && uses(doc,"Pair")==2 && !remove(s,"Pair"));
    for (int f=0;f<doc.length;++f) CHECK(doc.image(f)==d.image(f));
    CHECK(s.history(true) && s.row().stack.group && !doc.symbol(result.id));
    CHECK(s.history(false) && s.row().instance.source==result.id);
}

void graphs() {
    auto d=shot();
    for (const auto *id : {"Left","Pair","Missing","cue"}) {
        auto bad=d;
        bad.symbols[1].scene.layers[0].instance.source=id;
        CHECK(!bad.valid());
    }
    auto orphan=d;
    link(orphan.symbols[4].scene,"Spare");
    CHECK(!orphan.valid());
    auto bad=d;
    bad.symbols[1].scene.layers[0].instance.offset=4;
    CHECK(!bad.valid());
    bad=d;
    bad.symbols[1].scene.layers[0].instance.source="Right";
    CHECK(bad.valid());
    bad.symbols[2].scene.layers[0].instance.source="Left";
    CHECK(!bad.valid());

    // The limit applies to the entire library when editing a deep source.
    auto chain=Document::create(false,{18,14},12);
    chain.assetFolders={"Art"};
    chain.symbols.append(*d.symbol("Face"));
    while (chain.symbols.size()<MaxSymbols) {
        auto parent=clip(QString::number(chain.symbols.size()),chain.size,4,12);
        link(parent.scene,chain.symbols.last().id);
        chain.symbols.append(std::move(parent));
    }
    link(chain,chain.symbols.last().id);
    CHECK(chain.valid() && chain.image(2).pixelColor(9,7)==Qt::blue);
    auto leaf=session(workspace(chain,*chain.symbol("Face")));
    CHECK(leaf.project.doc.symbols.isEmpty() && leaf.project.doc.excludedSources.size()==MaxSymbols);
    CHECK(!create(leaf,"Overflow",{8,8},12,1) && !convert(leaf,"Overflow"));
}

void storage() {
    Project project{shot(),{},0};
    QTemporaryDir dir;
    QString error;
    CHECK(dir.isValid() && save(dir.path(),project,error));
    auto restored=load(dir.path(),error);
    CHECK(restored && !restored->legacy && !restored->recovered && restored->doc.valid());
    CHECK(uses(restored->doc,"Face")==4 && restored->doc.symbol("Right")->scene.layers[0].instance.offset==2);
    for (int f=0;f<project.doc.length;++f) CHECK(project.doc.image(f)==restored->doc.image(f));
    QFile manifest(dir.filePath("manifest.json"));
    CHECK(manifest.open(QIODevice::ReadOnly));
    const auto original=QJsonDocument::fromJson(manifest.readAll()).object();
    manifest.close();
    auto reject=[&](QString key,QJsonValue value) {
        auto root=original;
        auto symbols=root["symbols"].toArray();
        auto left=symbols[1].toObject();
        auto scene=left["scene"].toObject();
        auto layers=scene["layers"].toArray();
        auto layer=layers[0].toObject();
        auto instance=layer["instance"].toObject();
        CHECK(instance["source"].toString()=="Face");
        instance[key]=value;
        layer["instance"]=instance;
        layers[0]=layer;
        scene["layers"]=layers;
        left["scene"]=scene;
        symbols[1]=left;
        root["symbols"]=symbols;
        CHECK(manifest.open(QIODevice::WriteOnly) && manifest.write(QJsonDocument(root).toJson())>0);
        manifest.close();
        CHECK(!load(dir.path(),error));
    };
    reject("source","Pair");
    reject("source","Left");
    reject("source","Missing");
    reject("source",42);
    reject("offset",4);
}
}
int main(int argc,char **argv) {
    QApplication app(argc,argv);
    try {
        renderAndEdit();
        convertNestedGroup();
        graphs();
        storage();
    } catch (const std::exception &error) {
        std::cerr<<error.what()<<'\n';
        return 1;
    }
    return 0;
}
