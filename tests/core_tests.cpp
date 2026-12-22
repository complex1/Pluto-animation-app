#include "store.h"
#include <QBuffer>
#include <QColorSpace>
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QTemporaryDir>
#include <QJsonArray>
#include <QJsonDocument>
#include <QFile>
#include <QDir>
#include <iostream>
#include <random>
#include <stdexcept>
#include <algorithm>
#include <utility>
using namespace cel;
#define CHECK(condition) do{if(!(condition)) throw std::runtime_error(std::string(#condition)+" at line "+std::to_string(__LINE__));}while(0)
namespace {
using Slots=std::array<int,Frames>;
void checkSlots(const Layer &l,const Slots &values) {
    for(int i=0;i<Frames;++i) {
        auto *d=l.at(i);CHECK((d?d->id:0)==values[i]);
        if(d) {
            int start=i;
            while(start>0 && values[start-1]==values[i]) --start;
            CHECK(start==d->begin);
        }
    }
}
void timing() {
    auto scene=Document::create(true);
    CHECK(scene.valid());
    CHECK(scene.layers.size()>=2);
    const auto& plane=scene.layers[1];
    CHECK(!plane.at(-1) && !plane.at(5) && !plane.at(36));
    CHECK(plane.at(6)->end==10 && plane.at(10)->begin==10);
    QVector<QVector<TimelineHit>> expected;
    for(int i=0;i<Frames;++i) {
        QVector<TimelineHit> oracle;
        for(auto &l:scene.layers)
            for(auto &d:l.drawings) if(i>=d.begin && i<d.end) oracle.append({l.id,d.id,i-d.begin});
        expected.append(oracle);
        CHECK(evaluate(scene,i)==oracle);
    }
    for(int i=35;i>=0;--i) CHECK(evaluate(scene,i)==expected[i]);
    std::mt19937 rand(35);
    for(int i=0;i<10000;++i) {int n=int(rand()%Frames);CHECK(evaluate(scene,n)==expected[n]);}
    auto &ink=scene.layers[0];
    CHECK(ink.split(24,scene.nextId++));
    CHECK(!ink.split(24,scene.nextId) && !ink.resize(0,0,25));
    CHECK(ink.at(23)->id!=ink.at(24)->id && ink.at(24)->end==36);
    CHECK(!ink.insert({999,1,5}));
    CHECK(!ink.insert({999,-1,0}));
    Document doc=Document::create(false);
    doc.layers[0].drawings.clear();
    Slots values{};
    QVector<std::pair<Document,Slots>> undo;
    for(int i=0;i<10000;++i) {
        undo.append({doc,values});
        auto &l=doc.layers[0];
        int x=int(rand()%Frames),end=x+1+int(rand()%(Frames-x));
        int id=doc.nextId;
        if(values[x]==0) {
            bool empty=std::all_of(values.begin()+x,values.begin()+end,[](int v){return !v;});
            CHECK(l.insert({id,x,end})==empty);
            if(!empty) {end=x+1;CHECK(l.insert({id,x,end}));}
            std::fill(values.begin()+x,values.begin()+end,id);
            ++doc.nextId;
        } else {
            int old=values[x];
            int a=x,b=x+1;
            while(a>0 && values[a-1]==old) --a;
            while(b<Frames && values[b]==old) ++b;
            if((rand()%2) && x>a) {
                CHECK(l.split(x,id));++doc.nextId;
                std::fill(values.begin()+x,values.begin()+b,id);
            } else if((rand()%2) && b-a>1) {
                CHECK(l.resize(l.indexAt(x),a,b-1));values[b-1]=0;
            } else {
                l.drawings.removeAt(l.indexAt(x));
                std::fill(values.begin()+a,values.begin()+b,0);
            }
        }
        CHECK(doc.valid());checkSlots(l,values);
    }
    while(!undo.isEmpty()) {
        auto entry=undo.takeLast();
        doc=entry.first;
        CHECK(doc.valid());checkSlots(doc.layers[0],entry.second);
    }
    CHECK(doc.layers[0].drawings.isEmpty() && doc.nextId==3);
}
Stroke testPath() {
    return Stroke{{{0,{200,260},.25,-18,13,{}},{4,{270,260},.8,-9,15,35.0},
                    {8,{580,265},1,0,0,{}}},QColor("#3978d4"),20,false,"pen"};
}
void brushOptions() {
    Stroke dot{{{0,{256,16},.5,0,0,{}}},QColor(Qt::black),40,false,"pen"};
    const auto legacy=dot.toJson();
    CHECK(!legacy.contains("linearBlend") && !legacy.contains("pressureExponent"));
    const auto parsed=Stroke::parse(legacy);
    CHECK(parsed && !parsed->linearBlend && parsed->pressureExponent==1.);
    dot.linearBlend=true;
    dot.pressureExponent=2.;
    const auto settings=Stroke::parse(dot.toJson());
    CHECK(settings && settings->linearBlend && settings->pressureExponent==2.);
    CHECK(settings->points[0].pressure==.5);
    auto invalid=dot.toJson();
    invalid["linearBlend"]="yes";
    CHECK(!Stroke::parse(invalid));
    for (double exponent : {.24,4.01}) {
        invalid=dot.toJson();
        invalid["pressureExponent"]=exponent;
        CHECK(!Stroke::parse(invalid));
    }

    Surface curved;
    curved.replay(dot);
    CHECK(curved.tiles[1].pixelColor(8,16).alpha()==0);
    dot.device="mouse";
    Surface mouse;
    mouse.replay(dot);
    CHECK(mouse.tiles[1].pixelColor(8,16).alpha()==255);
    dot.device="eraser";
    dot.erase=true;
    auto defaultErase=mouse;
    mouse.replay(dot);
    dot.linearBlend=false;
    defaultErase.replay(dot);
    CHECK(mouse.tiles==defaultErase.tiles);
    CHECK(mouse.tiles[1].pixelColor(8,16).alpha()==255 && mouse.tiles[1].pixelColor(0,16).alpha()==0);

    Project project{Document::create(false,{264,32}),{},0,false};
    auto &pixels=project.doc.layers[0].drawings[0].artwork[0].pixels;
    pixels.replay(*parsed);
    auto conventional=pixels;
    Stroke white=*parsed;
    white.color=QColor(255,255,255,128);
    conventional.replay(white);
    CHECK(conventional.tiles[1].pixelColor(0,16).red()==128);
    white.linearBlend=true;
    pixels.replay(white);
    const auto result=project.doc.image(0);
    CHECK(result.pixelColor(255,16)==QColor(188,188,188));
    CHECK(result.pixelColor(256,16)==QColor(188,188,188));
    CHECK(result.pixelColor(245,16).alpha()>0 && result.pixelColor(245,16).alpha()<255);
    CHECK(result.pixelColor(0,0).alpha()==0);

    Stroke tint=white;
    tint.points[0].position=QPointF(70,16);
    tint.color=QColor(0,0,255,128);
    pixels.replay(tint);
    CHECK(project.doc.image(0).pixelColor(70,16)==tint.color);
    tint.color=QColor(255,0,0,128);
    pixels.replay(tint);
    const auto overlap=project.doc.image(0).pixelColor(70,16);
    CHECK(overlap.alpha()==192 && std::abs(overlap.red()-213)<=1 && std::abs(overlap.blue()-156)<=1);
    QTemporaryDir folder;
    QString error;
    CHECK(folder.isValid() && save(folder.path(),project,error));
    auto reopened=load(folder.path(),error);
    CHECK(reopened && reopened->doc.image(0)==project.doc.image(0));
    const auto path=folder.filePath("ink.png");
    CHECK(reopened->doc.image(0).save(path,"PNG"));
    const auto decoded=QImage(path);
    CHECK(decoded.colorSpace()==QColorSpace::SRgb);
    CHECK(decoded.convertToFormat(QImage::Format_ARGB32_Premultiplied)==project.doc.image(0));

    QImage tagged(2,2,QImage::Format_RGBA8888);
    tagged.fill(QColor(128,128,128));
    tagged.setColorSpace(QColorSpace::SRgbLinear);
    pixels.importImage(tagged);
    CHECK(pixels.tiles[0].colorSpace()==QColorSpace::SRgb);
    CHECK(std::abs(pixels.tiles[0].pixelColor(0,0).red()-188)<=1);
    CHECK(pixels.tiles[0].pixelColor(2,2).alpha()==0);
    CHECK(tagged.colorSpace()==QColorSpace::SRgbLinear);
}
void painting() {
    brushOptions();
    Stroke s=testPath();
    auto parsed=Stroke::parse(QJsonDocument::fromJson(QJsonDocument(s.toJson()).toJson()).object());
    CHECK(parsed && parsed->toJson()==s.toJson());
    auto bad=s;bad.points[2].timeMs=1;CHECK(!Stroke::parse(bad.toJson()));
    bad=s;bad.points[0].pressure=1.1;CHECK(!Stroke::parse(bad.toJson()));
    Document doc=Document::create(false);
    auto &l=doc.layers.first();
    l.drawings.first().artwork.first().pixels.replay(s);
    auto original=doc.image(0);
    CHECK(original.pixelColor(255,260).alpha()==255 && original.pixelColor(256,260).alpha()==255);
    CHECK(original.pixelColor(400,100).alpha()==0);
    CHECK(l.drawings.first().artwork.first().pixels.tiles.size()<12);
    CHECK(l.split(24,doc.nextId++));
    auto copy=doc;
    Stroke erase=s;erase.erase=true;erase.width=36;
    doc.layers[0].drawings[1].artwork[0].pixels.replay(erase);
    CHECK(doc.image(24).pixelColor(256,260).alpha()==0);
    CHECK(doc.image(23)==original && copy.image(24)==original);
    Surface again;again.replay(*parsed);CHECK(again.tiles==copy.layers[0].drawings[0].artwork[0].pixels.tiles);
    QImage raster(Width,Height,QImage::Format_ARGB32_Premultiplied);
    raster.setColorSpace(QColorSpace::SRgb);
    raster.fill(Qt::transparent);
    QPainter painter(&raster);copy.render(painter,0);painter.end();CHECK(raster==original);

    CHECK(Document::supports({1,1},1) && Document::supports({4096,4096},36));
    CHECK(!Document::create(false,{0,1},12).valid());
    CHECK(!Document::create(false,{1,4097},12).valid());
    CHECK(!Document::create(false,{100,100},0).valid());
    CHECK(!Document::create(false,{100,100},37).valid());
    auto large = Document::create(false,{4096,4096},24);
    auto &corner = large.layers[0].drawings[0].artwork[0].pixels;
    CHECK(corner.tileCount()==256 && corner.tileRect(256).isEmpty());
    Stroke across{{{0,{4095,4095},1,0,0,{}},{5,{4120,4120},1,0,0,{}}}};
    CHECK(Stroke::parse(across.toJson()));
    corner.replay(across);
    CHECK(corner.tiles.size()==1 && corner.tiles.contains(255));
    CHECK(corner.tiles[255].pixelColor(255,255).alpha()==255);

    auto custom = Document::create(false,{257,259},24);
    auto &row = custom.layers[0];
    auto &children = row.drawings[0].artwork;
    QImage red(257,259,QImage::Format_RGB32);
    red.fill(Qt::red);
    QImage blue(20,20,QImage::Format_RGB32);
    blue.fill(Qt::blue);
    children[0].pixels.importImage(blue);
    children.append(Artwork{"Flat",{TileEdge,{},custom.size}});
    children[1].pixels.importImage(red);
    CHECK(children[1].pixels.tileRect(3).size()==QSize(1,3));
    CHECK(custom.image(0).pixelColor(5,5)==QColor(Qt::blue));
    CHECK(custom.image(0).pixelColor(21,21)==QColor(Qt::red));
    CHECK(custom.image(0).pixelColor(256,258)==QColor(Qt::red));

    row.opacity=.5;
    children[0].opacity=.5;
    const auto overlap=custom.image(0).pixelColor(5,5);
    CHECK(std::abs(overlap.alpha()-128)<=1);
    CHECK(std::abs(overlap.red()-128)<=2 && std::abs(overlap.blue()-128)<=2);
    children[1].visible=false;
    CHECK(std::abs(custom.image(0).pixelColor(5,5).alpha()-64)<=1);
    CHECK(custom.image(0).pixelColor(21,21).alpha()==0);
    custom.background=Qt::yellow;
    CHECK(custom.image(0).pixelColor(21,21)==QColor(Qt::yellow));
    row.locked=true;
    CHECK(!row.resize(0,0,10) && !row.split(3,custom.nextId));
    row.locked=false;
    CHECK(row.split(3,custom.nextId++));
    row.drawings[1].artwork[0].pixels.tiles.clear();
    CHECK(custom.image(2).pixelColor(5,5)!=custom.image(3).pixelColor(5,5));
}
QByteArray bytes(const QString &path) {
    QFile file(path);CHECK(file.open(QIODevice::ReadOnly));return file.readAll();
}
void write(const QString &path,const QByteArray &data) {
    QFile file(path);CHECK(file.open(QIODevice::WriteOnly));CHECK(file.write(data)==data.size());
}
void legacyProject(const QString &folder) {
    QDir dir(folder);
    CHECK(dir.mkpath("objects"));
    QImage tile(128,56,QImage::Format_ARGB32_Premultiplied);
    tile.fill(QColor("#368c80"));
    QByteArray png;
    QBuffer buffer(&png);
    CHECK(buffer.open(QIODevice::WriteOnly) && tile.save(&buffer,"PNG"));
    const auto key=QCryptographicHash::hash(png,QCryptographicHash::Sha256).toHex();
    write(dir.filePath("objects/"+key+".png"),png);
    const auto manifest=dir.filePath("manifest.json");
    const QByteArray legacy=QByteArray(R"({
        "schema":1, "project":"4bc5645d-59fa-414e-b22a-1afc35b94305", "revision":4,
        "width":1920, "height":1080, "fps":12, "frames":36, "nextId":3, "tile":256,
        "layers":[{"id":1, "name":"Background", "visible":true, "locked":true,
          "drawings":[{"id":2,"begin":1,"end":36,"tiles":[[39,"HASH"]]}]}]
    })").replace("HASH",key);
    write(manifest,legacy);
    QString message;
    auto old=load(folder,message);
    CHECK(old && old->legacy && old->doc.name=="Old scene" && old->revision==4 && old->doc.layers[0].locked);
    CHECK(old->doc.image(0).pixelColor(1919,1079).alpha()==0);
    const auto expected=old->doc.image(1);
    CHECK(expected.pixelColor(1919,1079)==QColor("#368c80"));
    CHECK(expected.pixelColor(1791,1079).alpha()==0);
    CHECK(!save(folder,*old,message,Fault::DuringManifest));
    CHECK(bytes(manifest)==legacy && old->revision==4);
    CHECK(save(folder,*old,message));
    CHECK(QJsonDocument::fromJson(bytes(manifest))["schema"].toInt()==16);
    auto migrated=load(folder,message);
    CHECK(migrated && !migrated->legacy && !old->legacy && migrated->id==old->id && migrated->revision==5);
    CHECK(migrated->doc.image(1)==expected && migrated->doc.layers[0].locked);
    CHECK(bytes(dir.filePath("previous.json"))==legacy);
    write(manifest,"{");
    auto recovered=load(folder,message);
    CHECK(recovered && recovered->recovered && recovered->revision==4 && recovered->doc.image(1)==expected);
}

void layeredProject(const QString &folder) {
    Project original{Document::create(false,{259,301},24,"夜の空"),{},0,false};
    auto &doc=original.doc;
    doc.background=QColor("#e6d4b8");
    auto &row=doc.layers[0];
    row.opacity=.65;
    auto &children=row.drawings[0].artwork;
    children[0].pixels.replay(testPath());
    children[0].opacity=.4;
    children.append(Artwork{"Flat",{TileEdge,{},doc.size},false,true,.7});
    children[1].pixels.replay(testPath());
    CHECK(row.split(4,doc.nextId++));
    row.drawings[1].artwork[1].visible=true;
    row.locked=true;
    const auto path=folder+"/first.celproj";
    QString message;
    CHECK(save(path,original,message));
    auto reopened=load(path,message);
    CHECK(reopened && reopened->doc.fps==24 && reopened->doc.size==doc.size);
    CHECK(reopened->doc.name==doc.name && reopened->doc.background==doc.background);
    const auto &restored=reopened->doc.layers.first();
    CHECK(restored.opacity==.65 && restored.locked);
    const auto &flat=restored.drawings[0].artwork[1];
    CHECK(flat.name=="Flat" && !flat.visible && flat.locked && flat.opacity==.7);
    CHECK(restored.drawings[1].artwork[1].visible);
    for(int frame=0;frame<Frames;++frame) CHECK(reopened->doc.image(frame)==doc.image(frame));
    Project other{Document::create(false,{1,1},36,doc.name),{},0,false};
    CHECK(save(folder+"/second.celproj",other,message));
    const auto maxRate = load(folder+"/second.celproj",message);
    CHECK(maxRate && maxRate->doc.fps==36);
    CHECK(other.id!=original.id && other.doc.name==original.doc.name);
    auto malformed=*reopened;
    malformed.doc.layers[0].drawings[0].artwork[0].pixels.size={1,1};
    CHECK(!save(path,malformed,message));
    malformed=*reopened;
    malformed.doc.layers[0].opacity=-.5;
    CHECK(!save(path,malformed,message));
    malformed=*reopened;
    malformed.doc.layers[0].drawings[0].artwork[0].pixels.tiles[4]=QImage(1,1,QImage::Format_ARGB32);
    CHECK(!save(path,malformed,message));
    CHECK(load(path,message)->revision==1);
}
void divergingCopies(const QString &folder) {
    const QString manifest=folder+"/manifest.json";
    Project project{Document::create(false,{96,64},24,"Original"),{},0};
    QString message;
    CHECK(save(folder,project,message));
    auto opened=load(folder,message);
    CHECK(opened && !project.manifestHash.isEmpty() && opened->manifestHash==project.manifestHash);
    const auto original=bytes(manifest);
    // Two offline edits can arrive with the same project id and revision.
    auto remote=QJsonDocument::fromJson(original).object();
    remote["name"]="Remote";
    const auto changed=QJsonDocument(remote).toJson(QJsonDocument::Compact);
    write(manifest,changed);
    auto replacement=load(folder,message);
    CHECK(replacement && replacement->doc.name=="Remote" && replacement->id==project.id &&
        replacement->revision==project.revision);
    opened->doc.name="Local";
    CHECK(!save(folder,*opened,message) && !message.isEmpty());
    CHECK(!save(folder,project,message) && bytes(manifest)==changed && !QFile::exists(folder+"/previous.json"));
    CHECK(opened->revision==1 && opened->manifestHash==project.manifestHash);
    write(manifest,original);
    CHECK(save(folder,*opened,message) && opened->revision==2 &&
        opened->manifestHash!=project.manifestHash && matchesSavedManifest(folder,opened->manifestHash));
    CHECK(bytes(folder+"/previous.json")==original);
    CHECK(QDir().rename(folder,folder+"-moved"));
    CHECK(!save(folder,*opened,message) && !QFileInfo::exists(folder));
    CHECK(save(folder+"-moved",*opened,message) && opened->revision==3);
}
void denseTiles(const QString &path) {
    Project project{Document::create(false,{TileEdge*12+37,63}),{},0};
    auto &pixels=project.doc.layers.first().drawings.first().artwork.first().pixels;
    for (int key=0;key<pixels.tileCount();++key) {
        QImage image(pixels.tileRect(key).size(),QImage::Format_ARGB32_Premultiplied);
        image.fill(qRgb(key*15,100,90));
        pixels.tiles.insert(key,image);
    }
    pixels.tiles[1]=pixels.tiles[0]; // shared within the lookahead window
    pixels.tiles[11]=pixels.tiles[0].copy(); // repeated pixels in a new allocation
    QString message;
    CHECK(!save(path,project,message,Fault::DuringObject));
    CHECK(!QFile::exists(path+"/manifest.json"));
    CHECK(save(path,project,message));
    QDir objects(path+"/objects");
    CHECK(objects.entryList({"*.png"},QDir::Files).size()==pixels.tileCount()-2);
    for (const auto &tile:std::as_const(pixels.tiles)) {
        QByteArray png;
        QBuffer output(&png);
        CHECK(output.open(QIODevice::WriteOnly) && tile.save(&output,"PNG"));
        const auto hash=QCryptographicHash::hash(png,QCryptographicHash::Sha256).toHex();
        CHECK(bytes(objects.filePath(QString::fromLatin1(hash)+".png"))==png);
    }
    const auto old=project.doc.image(0);
    pixels.tiles[5].fill(Qt::blue);
    CHECK(!save(path,project,message,Fault::DuringObject));
    auto restored=load(path,message);
    CHECK(restored && !restored->recovered && restored->doc.image(0)==old);
    CHECK(save(path,project,message));
    restored=load(path,message);
    CHECK(restored && restored->doc.image(0)==project.doc.image(0));
}

void recovery() {
    QTemporaryDir folder;CHECK(folder.isValid());
    denseTiles(folder.filePath("Dense.celproj"));
    legacyProject(folder.filePath("Old scene.celproj"));
    layeredProject(folder.path());
    divergingCopies(folder.filePath("Branch.celproj"));
    auto path=folder.path(),manifest=path+"/manifest.json";
    QString message;
    Project a{Document::create(false),{},0,false};
    auto &pix=a.doc.layers[0].drawings[0].artwork[0].pixels;
    pix.replay(testPath());
    CHECK(!save(path,a,message,Fault::DuringObject));
    CHECK(!load(path,message) && !QFile::exists(manifest));
    CHECK(save(path,a,message) && a.revision==1);
    auto first=load(path,message);
    CHECK(first && first->doc.image(0)==a.doc.image(0));
    auto original=bytes(manifest);
    auto objectList=[&]{return QDir(path+"/objects").entryList({"*.png"},QDir::Files);};
    auto old=objectList();
    auto b=a;
    auto stroke=testPath();stroke.color=Qt::red;
    b.doc.layers[0].drawings[0].artwork[0].pixels.replay(stroke);
    CHECK(b.doc.image(0)!=a.doc.image(0));
    for(auto fault:{Fault::DuringObject,Fault::AfterObjects,Fault::AfterCheckpoint,Fault::DuringManifest}) {
        CHECK(!save(path,b,message,fault));CHECK(b.revision==1 && !message.isEmpty());
        auto after=load(path,message);
        CHECK(after && !after->recovered && after->doc.image(0)==a.doc.image(0));
        CHECK(bytes(manifest)==original);
    }
    CHECK(save(path,b,message) && b.revision==2);
    auto after=load(path,message);CHECK(after && after->doc.image(0)==b.doc.image(0));
    CHECK(!save(path,a,message));
    auto latest=bytes(manifest);
    auto metadata=QJsonDocument::fromJson(latest).object();
    metadata["fps"]=37;
    const auto highRate=QJsonDocument(metadata).toJson();
    write(manifest,highRate);
    CHECK(!load(path,message) && message.contains("37 fps") && message.contains("36 fps"));
    CHECK(bytes(manifest)==highRate);
    metadata["fps"]=a.doc.fps;
    metadata["schema"]=0;write(manifest,QJsonDocument(metadata).toJson());
    CHECK(!load(path,message) && message.contains("version"));
    CHECK(!save(path,b,message));
    write(manifest,"{");
    CHECK(load(path,message)->recovered);
    write(manifest,latest);
    auto added=objectList();
    for(const auto &v:old) added.removeAll(v);
    CHECK(!added.isEmpty());
    auto object=path+"/objects/"+added.first();
    write(object,"corrupt");
    auto fallback=load(path,message);
    CHECK(fallback && fallback->recovered && fallback->doc.image(0)==a.doc.image(0));
    CHECK(QFile::remove(object));
    fallback=load(path,message);
    CHECK(fallback && fallback->recovered && !save(path,*fallback,message));
    CHECK(bytes(manifest)==latest);
    auto copy=*fallback;copy.id.clear();copy.revision=0;
    CHECK(save(path+"/rescued.celproj",copy,message));
    CHECK(load(path+"/rescued.celproj",message)->doc.image(0)==a.doc.image(0));
    CHECK(QFile::remove(path+"/previous.json") && !load(path,message));
}
}
int main(int argc,char **argv) {
    QCoreApplication app(argc,argv);
    if(argc!=2) return 2;
    try {
        const auto test=QString::fromUtf8(argv[1]);
        if(test=="timing") timing();
        else if(test=="painting") painting();
        else if(test=="recovery") recovery();
        else return 2;
        std::cout<<argv[1]<<" passed\n";
        return 0;
    } catch(const std::exception &e) {std::cerr<<e.what()<<'\n';return 1;}
}
