#include "expand_canvas.h"
#include "session.h"
#include <QCoreApplication>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QTemporaryDir>
#include <iostream>
#include <limits>
#include <stdexcept>

using namespace cel;
namespace {
#define CHECK(expr) do { if (!(expr)) throw std::runtime_error("Line "+std::to_string(__LINE__)+" " #expr); } while(false)

SpacingGuide plan() {
    SpacingGuide guide;
    guide.color=QColor(211,184,60,224);
    guide.opacity=63;
    guide.labels=false;
    // A reversed direction late in the arc, a free point, a hold, and a second
    // path with its geometry ready but no spacing points placed yet.
    guide.paths={
        {3,63,{{-3.25,14},{89,45},{215,3.5}},
         {{3,0,SpacingKind::Key},{7,.9,SpacingKind::Breakdown,{1.5,-.75}},
          {12,.68,SpacingKind::Inbetween},{32,1,SpacingKind::Key}}},
        {5,5,{{-2,-7},{2,9}},{}}
    };
    return guide;
}

QJsonObject read(const QString &fileName) {
    QFile file(fileName);
    CHECK(file.open(QIODevice::ReadOnly));
    const auto obj=QJsonDocument::fromJson(file.readAll()).object();
    CHECK(!obj.isEmpty());
    return obj;
}

void write(const QString &fileName,const QJsonObject &obj) {
    QFile file(fileName);
    CHECK(file.open(QIODevice::WriteOnly|QIODevice::Truncate));
    const auto bytes=QJsonDocument(obj).toJson(QJsonDocument::Compact);
    CHECK(file.write(bytes)==bytes.size());
}

void sharedFrames(const QString &dir) {
    Project project{Document::create(false,{220,128},24,"Shared marks",24),{}};
    project.doc.spacing=plan();
    auto &path=project.doc.spacing.paths[0];
    path.points[2].frame=7;
    path.step=2;
    path.ease=SpacingEase::Custom;
    path.curve={.2,.6,.8,.8};
    CHECK(project.doc.valid());
    QString error;
    CHECK(save(dir,project,error));
    const auto header=read(dir+"/manifest.json");
    CHECK(header["schema"].toInt()==27 && header["baseSchema"].toInt()==19);
    const auto opened=load(dir,error);
    CHECK(opened && opened->doc.spacing==project.doc.spacing);
}

void historyAndRendering(const QString &dir) {
    Session session{Project{Document::create(false,{220,128},24,"Timing",24),{},0},{0,7,0},{},{},{},{}};
    auto &doc=session.project.doc;
    QImage ink(doc.size,QImage::Format_ARGB32_Premultiplied);
    ink.fill(Qt::transparent);
    {QPainter p(&ink);p.fillRect(70,5,60,80,QColor("#275486"));}
    session.pixels().importImage(ink);
    const auto original=doc.image(7);
    CHECK(!doc.storesSpacing() && doc.extent()==Frames && original.pixelColor(75,10)==QColor("#275486"));
    auto edited=doc;
    edited.spacing=plan();
    CHECK(session.commit(edited,session.target) && session.dirty() && session.before.size()==1);
    CHECK(doc.storesSpacing() && doc.length==24 && doc.extent()==64);
    CHECK(doc.layers.size()==1 && doc.image(7)==original && doc.stageImage(7,true)==original);
    CHECK(session.history(true) && !doc.storesSpacing() && !session.dirty() && doc.extent()==Frames);
    CHECK(session.history(false) && doc.spacing==plan() && session.target.frame==7);
    CHECK(session.setLength(6,false) && doc.extent()==64 && doc.spacing==plan());
    session.select({0,63,0});
    CHECK(session.target.frame==63 && doc.length==6);
    QString error;
    CHECK(save(dir,session.project,error));
    auto opened=load(dir,error);
    CHECK(opened && !opened->recovered && !opened->legacy && opened->doc.spacing==plan());
    CHECK(opened->doc.length==6 && opened->doc.extent()==64 && opened->doc.image(5)==original);
    doc.spacing.paths[0].points[1].offset={-9,13};
    CHECK(save(dir,session.project,error));
    opened=load(dir,error);
    CHECK(opened && opened->revision==2 && opened->doc.spacing==doc.spacing);
    auto bad=read(dir+"/manifest.json");
    auto scenes=bad["scenes"].toArray();
    auto scene=scenes.first().toObject();
    scene.remove("spacing");
    scenes[0]=scene;
    bad["scenes"]=scenes;
    write(dir+"/manifest.json",bad);
    opened=load(dir,error);
    CHECK(opened && opened->recovered && opened->revision==1 && opened->doc.spacing==plan());
}

void scenesAndSymbols(const QString &dir) {
    Project project{Document::create(false,{220,128},24),{},0};
    auto &doc=project.doc;
    doc.spacing=plan();
    CHECK(doc.addScene("Second") && doc.spacing==SpacingGuide{} && doc.storesSpacing());
    QString error;
    const auto file=dir+"/manifest.json";
    CHECK(save(dir,project,error) && read(file)["schema"].toInt()==19);
    auto opened=load(dir,error);
    CHECK(opened && opened->doc.activeScene==1 && opened->doc.sceneAt(0).spacing==plan());
    CHECK(opened->doc.spacing==SpacingGuide{} && opened->doc.switchScene(0) && opened->doc.spacing==plan());

    doc.spacing=plan();
    doc.spacing.visible=false;
    doc.spacing.locked=true;
    doc.spacing.paths[0].last=MaxFrames-1;
    doc.spacing.paths[0].points.last().frame=MaxFrames-1;
    CHECK(doc.extent()==MaxFrames);
    doc.guide.visible=true;
    const auto original=doc;
    auto source=Document::create(false,{96,72},12,"Wing",20);
    source.spacing=plan();
    source.spacing.opacity=42;
    doc.symbols.append(Symbol{"wing",source,source.size,source.fps});
    CHECK(expandCanvas(doc,{31,19,0,5},error));
    CHECK(doc.outputSize()==original.size && doc.aperture().topLeft()==QPoint(31,19));
    for (int i=0;i<doc.sceneCount();++i) {
        auto shifted=original.sceneAt(i).spacing;
        for (auto &path:shifted.paths)
            for (auto &vertex:path.line) vertex+=QPointF(31,19);
        CHECK(doc.sceneAt(i).spacing==shifted);
    }
    CHECK(doc.symbols.first().scene.spacing==source.spacing);
    CHECK(save(dir,project,error) && read(file)["schema"].toInt()==19);
    opened=load(dir,error);
    CHECK(opened && !opened->recovered && opened->doc.aperture()==doc.aperture() && opened->doc.guide==doc.guide);
    CHECK(opened->doc.extent()==MaxFrames && opened->doc.spacing==doc.spacing);
    CHECK(opened->doc.sceneAt(0).spacing==doc.sceneAt(0).spacing);
    CHECK(opened->doc.symbol("wing") && symbolDocument(*opened->doc.symbol("wing")).spacing==source.spacing);
    doc.spacing={};
    doc.otherScenes.first().spacing={};
    CHECK(doc.storesSpacing() && save(dir,project,error) && read(file)["schema"].toInt()==19);
    doc.symbols.first().scene.spacing={};
    CHECK(!doc.storesSpacing() && save(dir,project,error) && read(file)["schema"].toInt()==18);
    static_cast<DrawingTools &>(doc)={};
    CHECK(save(dir,project,error) && read(file)["schema"].toInt()==17);
}

void bounds() {
    CHECK(validSpacing(plan()));
    auto reject=[](auto change) {
        auto guide=plan();
        change(guide);
        CHECK(!validSpacing(guide));
    };
    reject([](auto &g){g.opacity=101;});
    reject([](auto &g){g.color=QColor();});
    reject([](auto &g){g.paths.resize(MaxSpacingPaths+1);});
    reject([](auto &g){g.paths[0].line.resize(MaxSpacingVertices+1);});
    reject([](auto &g){g.paths[0].points.resize(MaxSpacingPoints+1);});
    reject([](auto &g){g.paths[0].first=4;});
    reject([](auto &g){g.paths[0].last=MaxFrames;});
    reject([](auto &g){g.paths[0].line={{2,3},{2,3}};});
    reject([](auto &g){g.paths[0].line[1].setX(std::numeric_limits<double>::infinity());});
    reject([](auto &g){g.paths[0].points[2].distance=std::numeric_limits<double>::quiet_NaN();});
    reject([](auto &g){g.paths[0].step=0;});
    reject([](auto &g){g.paths[0].ease=SpacingEase(-1);});
    reject([](auto &g){g.paths[0].curve.overshoot=true;});
    reject([](auto &g){g.paths[0].points[2].frame=6;});
    reject([](auto &g){g.paths[0].points[2].offset.setY(1.e9);});
    reject([](auto &g){g.paths[0].points[2].kind=SpacingKind(-1);});
    auto doc=Document::create(false,{96,72});
    SpacingPath path{0,MaxSpacingPoints-1,{{0,0},{.00011,0}},{}};
    for (int i=0;i<MaxSpacingPoints;++i)
        path.points.append({i,i/double(MaxSpacingPoints-1),SpacingKind::Key,{2.51234567891,-2.51234567891}});
    doc.spacing.paths.append(path);
    QString error;
    CHECK(doc.valid() && fitsStorage(doc,error));
    doc.spacing.paths.fill(path,MaxSpacingPaths);
    CHECK(doc.valid() && !fitsStorage(doc,error) && !error.isEmpty());
}

void malformed(const QString &dir) {
    Project project{Document::create(false,{220,128}),{},0};
    const auto file=dir+"/manifest.json";
    QString error;
    CHECK(save(dir,project,error));
    CHECK(read(file)["schema"].toInt()==16);
    auto plain=load(dir,error);
    CHECK(plain && !plain->doc.storesSpacing());
    project.doc.spacing=plan();
    const auto next=dir+"-plan";
    const auto manifest=next+"/manifest.json";
    project.id={};
    project.revision=0;
    CHECK(save(next,project,error));
    const auto header=read(manifest);
    auto reject=[&](auto change,int schema=19) {
        auto data=header;
        auto scenes=data["scenes"].toArray();
        auto scene=scenes.first().toObject();
        auto guide=scene["spacing"].toObject();
        auto paths=guide["paths"].toArray();
        auto path=paths.first().toObject();
        change(guide,path);
        paths[0]=path;
        guide["paths"]=paths;
        scene["spacing"]=guide;
        scenes[0]=scene;
        data["scenes"]=scenes;
        data["schema"]=schema;
        write(manifest,data);
        CHECK(!load(next,error));
    };
    reject([](auto &,auto &){},18);
    reject([](auto &g,auto &){g["color"]="#zz881100";});
    reject([](auto &g,auto &){g["labels"]=1;});
    reject([](auto &g,auto &){g["opacity"]=.5;});
    reject([](auto &,auto &p){p["line"]=QJsonArray{QJsonArray{"x",0},QJsonArray{10,25}};});
    reject([](auto &,auto &p){p["points"]=QJsonArray{QJsonArray{4,.4,0,0,QJsonValue::Null}};});
    reject([](auto &,auto &p){p["points"]=QJsonArray{QJsonArray{4,.4,9,0,0}};});
    reject([](auto &,auto &p){p["points"]=QJsonArray{QJsonArray{4,1.1,0,0,0}};});
    reject([](auto &,auto &p){p["points"]=QJsonArray{QJsonArray{4,.4,1,0,0},QJsonArray{4,.6,0,0,0}};});
    reject([](auto &,auto &p){p.remove("points");});
}
}

int main(int argc,char **argv) {
    QCoreApplication app(argc,argv);
    try {
        QTemporaryDir folder;
        CHECK(folder.isValid());
        sharedFrames(folder.filePath("Shared.celproj"));
        historyAndRendering(folder.filePath("History.celproj"));
        scenesAndSymbols(folder.filePath("Scenes.celproj"));
        malformed(folder.filePath("Plain.celproj"));
        bounds();
        std::cout<<"Timing guide round trip, scene isolation, clean output, expansion, limits and recovery passed.\n";
    } catch (const std::exception &e) {std::cerr<<e.what()<<'\n';return 1;}
}
