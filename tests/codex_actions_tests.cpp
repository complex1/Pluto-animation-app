#include "codex_actions.h"
#include "store.h"
#include <QBuffer>
#include <QCoreApplication>
#include <QTemporaryDir>
#include <iostream>
#include <stdexcept>

using namespace cel;
namespace {
#define CHECK(expr) do { if (!(expr)) throw std::runtime_error("Line "+std::to_string(__LINE__)+" " #expr); } while (false)
using Object=QJsonObject;
using Array=QJsonArray;

QString encoded(QColor color,QSize size={8,8},const char *format="PNG") {
    QImage image(size,QImage::Format_ARGB32_Premultiplied);
    image.fill(color);
    QByteArray data;
    QBuffer buffer(&data);
    CHECK(buffer.open(QIODevice::WriteOnly) && image.save(&buffer,format));
    return QString::fromLatin1(data.toBase64());
}
Object artwork(QString name="Arm") {
    return {{"op","import_image"},{"name",name},{"image",encoded(QColor(220,30,20,120))},{"x",16},{"y",12}};
}
Object expressions() {
    Array poses{Object{{"name","Open"},{"image",encoded(Qt::green)}},
                Object{{"name","Blink"},{"image",encoded(Qt::blue)}}};
    return {{"op","create_expressions"},{"name","Eyes"},{"poses",poses}};
}
Object rig() {
    Array bones{Object{{"id",1},{"name","Body"},{"head",Array{20,30}},{"tail",Array{20,15}}},
                Object{{"id",2},{"parent",1},{"name","Upper"},{"head",Array{20,15}},{"tail",Array{30,15}}},
                Object{{"id",3},{"parent",2},{"name","Forearm"},{"head",Array{30,15}},{"tail",Array{40,15}}}};
    Array parts{Object{{"layer","Arm"},{"bone",3}},Object{{"layer","Eyes"},{"bone",1}}};
    Array chains{Object{{"tip",3},{"target",Array{40,15}}}};
    return {{"op","create_rig"},{"name","Character"},{"bones",bones},{"parts",parts},{"ik",chains}};
}
void apply(Document &doc,const Array &actions) {
    QString error;
    if (!applyCodexActions(doc,actions,error)) throw std::runtime_error(error.toStdString());
    CHECK(error.isEmpty() && doc.valid());
}
void reject(Document &doc,const Array &actions) {
    const auto before=codexSceneInfo(doc);
    const auto next=doc.nextId;
    const auto first=doc.image(0);
    QString error;
    CHECK(!applyCodexActions(doc,actions,error) && !error.isEmpty());
    CHECK(codexSceneInfo(doc)==before && doc.nextId==next && doc.image(0)==first);
}

void imageAndMotion() {
    auto doc=Document::create(false,{64,48},24,"Test",12);
    apply(doc,{artwork()});
    CHECK(doc.layers.size()==2 && doc.layers.first().name=="Arm");
    CHECK(doc.image(0).pixelColor(16,12).alpha()==120);
    CHECK(doc.image(0).pixelColor(32,24).alpha()==0);
    const int id=doc.layers.first().id;
    const Object motion{{"op","key_layer"},{"frame",9},{"layer",id},{"x",12},{"y",8},
                        {"scaleX",80},{"scaleY",90},{"rotation",40},{"opacity",50},{"ease","in_out"}};
    apply(doc,{motion});
    const auto &m=doc.layers.first().motion;
    CHECK(m.value(PositionX,0)==-16 && m.value(PositionY,0)==-12);
    CHECK(m.value(PositionX,8)==12 && m.value(PositionY,8)==8);
    CHECK(m.value(Rotation,8)==40 && m.value(ScaleX,8)==80 && m.value(ScaleY,8)==90);
    CHECK(m.tracks[Opacity].keys[8].ease==Ease::EaseInOut && m.value(Opacity,8)==50);
    CHECK(doc.image(8).pixelColor(44,32).alpha()==60);
    // A wider JPEG is fitted and centered without covering the whole stage.
    apply(doc,{Object{{"op","import_image"},{"name","Background"},{"image",encoded(Qt::red,{128,32},"JPEG")}}});
    CHECK(doc.image(0).pixelColor(1,24).red()>245 && doc.image(0).pixelColor(1,5).alpha()==0);
    auto later=motion;
    later["frame"]=11;
    later["opacity"]=25;
    apply(doc,{later});
    CHECK(doc.layers[1].id==id && doc.layers[1].motion.value(Opacity,10)==25);
}

void nativeRigAndPoses() {
    auto doc=Document::create(false,{64,48},24,"Actor",12);
    const Object blink{{"op","set_pose"},{"layer","Eyes"},{"pose","Blink"},{"frame",4}};
    const Object bone{{"op","key_bone"},{"layer","Character"},{"bone",1},{"frame",9},{"rotation",10}};
    const Object ik{{"op","key_ik"},{"layer","Character"},{"tip",3},{"frame",9},
                    {"target",Array{30,25}},{"ease","hold"}};
    apply(doc,{artwork(),expressions(),rig(),blink,bone,ik});
    CHECK(doc.layers.size()==4 && doc.symbols.size()==1);
    CHECK(doc.layers[0].stack.group && doc.layers[1].stack.depth==1);
    CHECK(doc.layers[2].binding.mode==BindMode::Rigid && doc.layers[2].binding.bones==QVector<int>{3});
    const auto &skeleton=*doc.layers.first().skeleton;
    CHECK(skeleton.bones[0].rotation.keys.size()==2 && skeleton.bones[0].rotation.value(0)==0);
    CHECK(skeleton.bones[0].rotation.value(8)==10 && skeleton.chains[0].keys[8].ease==Ease::Hold);
    CHECK(QLineF(solve(skeleton,8).last().tail,{30,25}).length()<.01);
    CHECK(symbolFrame(doc.symbols[0],doc.layers[1].instance,2,24)==0);
    CHECK(symbolFrame(doc.symbols[0],doc.layers[1].instance,3,24)==1);
    CHECK(doc.image(0).pixelColor(32,24)==QColor(Qt::green));
    CHECK(doc.image(3).pixelColor(32,24)==QColor(Qt::blue));
    const auto info=codexSceneInfo(doc);
    const auto group=info["layers"].toArray().first().toObject();
    CHECK(group["bones"].toArray().size()==3 && group["ik"].toArray().size()==1);
    const auto symbol=info["symbols"].toArray().first().toObject();
    CHECK(symbol["poses"].toArray().last().toObject()["first"].toInt()==2);

    QTemporaryDir dir;
    CHECK(dir.isValid());
    const auto path=dir.filePath("Actor.celproj");
    Project project{doc,{},0};
    QString error;
    CHECK(save(path,project,error));
    const auto copy=load(path,error);
    CHECK(copy && codexSceneInfo(copy->doc)==info);
    for (int frame=0;frame<doc.length;++frame) CHECK(copy->doc.image(frame)==doc.image(frame));

    auto driven=bone;
    driven["bone"]=3;
    reject(doc,{driven});
    auto unknown=ik;
    unknown["tip"]=2;
    reject(doc,{unknown});
    doc.layers[0].locked=true;
    reject(doc,{blink});
    reject(doc,{bone});
}

void nestedSymbols() {
    auto doc=Document::create(false,{64,48},24,"Stroll",12);
    auto head=Document::create(false,{24,24},24,"Head",12);
    doc.symbols.append({"head",head,head.size,head.fps});
    Layer actor{doc.nextId++,"June",true,false,{}};
    actor.instance={"head",0,0,Playback::Loop};
    doc.layers.prepend(actor);
    auto eyes=expressions();
    eyes["source"]="head";
    Object cue{{"op","set_pose"},{"layer","Eyes"},{"pose","Blink"},{"frame",3},{"source","head"}};
    apply(doc,{eyes,cue});
    CHECK(doc.symbols.size()==2 && doc.symbols.first().scene.layers.size()==2);
    CHECK(doc.image(1).pixelColor(32,24)==QColor(Qt::green));
    CHECK(doc.image(2).pixelColor(32,24)==QColor(Qt::blue));
    cue["pose"]="Missing";
    reject(doc,{cue});
    cue["source"]="unknown";
    reject(doc,{cue});
}

void reuseRig() {
    auto doc=Document::create(false,{64,48},24,"Cast",12);
    apply(doc,{artwork(),expressions(),rig()});
    const auto prior=doc.image(0);
    Object convert{{"op","make_symbol"},{"layer","Character"},{"name","Actor"}};
    Object place{{"op","place_symbol"},{"symbol","Actor"},{"name","Twin"},{"frame",3}};
    apply(doc,{convert,place,Object{{"op","key_layer"},{"layer","Twin"},{"frame",3},{"x",18}}});
    CHECK(doc.symbols.size()==2 && doc.symbols.last().scene.layers[0].skeleton);
    CHECK(doc.layers[0].instance.source==doc.layers[1].instance.source);
    CHECK(doc.image(0)==prior && doc.image(2)!=prior);
    place["source"]=doc.symbols.last().id;
    reject(doc,{place}); // a definition cannot contain itself
}

void validation() {
    auto doc=Document::create(false,{64,48},24,"Validation",12);
    reject(doc,{});
    Array many;
    for (int i=0;i<129;++i) many.append(Object{{"op","key_layer"},{"layer","Ink"},{"frame",1},{"x",0}});
    reject(doc,many);
    reject(doc,{artwork(),artwork()});
    reject(doc,{artwork(),Object{{"op","key_layer"},{"layer","Arm"},{"frame",0},{"x",9}}});
    reject(doc,{Object{{"op","key_layer"},{"layer","Ink"},{"frame",13},{"x",9}}});
    reject(doc,{Object{{"op","key_layer"},{"layer","Ink"},{"frame",1},{"opacity",101}}});
    reject(doc,{Object{{"op","key_layer"},{"layer","Ink"},{"frame",1},{"x",true}}});
    reject(doc,{Object{{"op","key_layer"},{"layer","Ink"},{"frame",1},{"rotation",0},{"ease","fast"}}});
    reject(doc,{Object{{"op","import_image"},{"name","Other"},{"path","/tmp/file.png"}}});
    auto bad=artwork();
    bad["image"]="!!!?";
    reject(doc,{bad});
    bad["image"]="UklGRg==";
    reject(doc,{bad});
    bad["image"]=encoded(Qt::red,{4097,1});
    reject(doc,{bad});
    auto face=expressions();
    face["poses"]=Array{Object{{"name","Open"},{"image",encoded(Qt::green)}},
                        Object{{"name","Blink"},{"image",encoded(Qt::blue,{10,8})}}};
    reject(doc,{face});
    reject(doc,{artwork(),artwork("Gap"),expressions(),rig()});
    auto cyclic=rig();
    auto bones=cyclic["bones"].toArray();
    auto body=bones[0].toObject();
    body["parent"]=3;
    bones[0]=body;
    cyclic["bones"]=bones;
    reject(doc,{artwork(),expressions(),cyclic});
    apply(doc,{artwork(),expressions()});
    doc.layers[1].locked=true;
    reject(doc,{rig()});
    doc.layers[1].locked=false;
    doc.layers[1].name="Eyes";
    reject(doc,{Object{{"op","key_layer"},{"layer","Eyes"},{"frame",1},{"x",8}}});
}
}
int main(int argc,char **argv) {
    QCoreApplication app(argc,argv);
    try {
        imageAndMotion();
        nativeRigAndPoses();
        nestedSymbols();
        reuseRig();
        validation();
        std::cout<<"Codex artwork, motion, rigging, IK, expressions, save/reopen and rollback passed.\n";
    } catch (const std::exception &error) {
        std::cerr<<error.what()<<'\n';
        return 1;
    }
}
