#include "canvas.h"
#include "expand_canvas.h"
#include "export.h"
#include "projects.h"
#include "symbols.h"
#include <QApplication>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QScopeGuard>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QUuid>
#include <cmath>
#include <iostream>
#include <stdexcept>

using namespace cel;
namespace {
#define CHECK(expr) do { if (!(expr)) throw std::runtime_error("Line "+std::to_string(__LINE__)+" " #expr); } while(false)

DrawingTools setup(QSize size) {
    DrawingTools tools;
    auto &g=tools.guide;
    g.mode=GuideMode::Fisheye;
    g.visible=g.assist=true;
    g.origin={.54,.63};
    g.first={-.4,.13};g.second={1.25,.32};g.third={.7,-.1};
    g.angle=-21.5;g.radius=.625;g.spacing=.125;g.opacity=.68;
    g.color=QColor(48,169,221,165);g.secondColor=Qt::yellow;g.thirdColor=Qt::red;
    tools.symmetry={true,true,SymmetryMode::Kaleidoscope,{.32,.68},37.5,9};
    for (auto kind:{RulerKind::Straight,RulerKind::Curve,RulerKind::Ellipse,RulerKind::Parallel,RulerKind::Measure})
        tools.rulers.append(makeRuler(kind,size,int(tools.rulers.size())));
    tools.rulers[0].visible=false;
    tools.rulers[1].assist=false;
    tools.rulers[1].c={-12.5,17.75};
    CHECK(tools.validTools());
    return tools;
}

QJsonObject read(const QString &path) {
    QFile file(path+"/manifest.json");
    CHECK(file.open(QIODevice::ReadOnly));
    const auto obj=QJsonDocument::fromJson(file.readAll()).object();
    CHECK(!obj.isEmpty());
    return obj;
}

void write(const QString &path,const QJsonObject &obj) {
    QFile file(path+"/manifest.json");
    CHECK(file.open(QIODevice::WriteOnly|QIODevice::Truncate));
    const auto bytes=QJsonDocument(obj).toJson(QJsonDocument::Compact);
    CHECK(file.write(bytes)==bytes.size());
}

void historyAndExport(const QDir &root) {
    Session session{Project{Document::create(false,{320,180}),{},0},{0,11,0},{},{},{},{}};
    Canvas canvas(session);
    auto &doc=session.project.doc;
    QImage art(doc.size,QImage::Format_ARGB32_Premultiplied);
    art.fill(Qt::transparent);
    {QPainter p(&art);p.fillRect(34,56,82,76,QColor("#45b8b1"));}
    session.pixels().importImage(art);
    const auto before=doc.image(11);
    CHECK(before.pixelColor(44,76)==QColor("#45b8b1"));
    const auto setupA=setup(doc.size);
    auto setupB=setupA;
    setupB.guide.mode=GuideMode::TwoPoint;
    setupB.guide.visible=false;
    setupB.symmetry.visible=false;
    setupB.rulers.removeAt(0);
    CHECK(canvas.commitTools(setupA));
    CHECK(session.dirty() && session.target.frame==11 && session.before.size()==1);
    CHECK(!canvas.commitTools(setupA) && session.before.size()==1);
    CHECK(canvas.history(true) && !session.dirty() && !doc.configured());
    CHECK(canvas.history(false) && canvas.guide==setupA.guide && canvas.symmetry==setupA.symmetry);
    session.saved=session.version;
    CHECK(canvas.commitTools(setupB) && session.dirty() && doc==setupB);
    CHECK(canvas.history(true) && !session.dirty() && doc==setupA);
    CHECK(canvas.history(false) && doc==setupB && canvas.history(true));
    CHECK(doc==setupA && doc.image(11)==before && doc.stageImage(11)==before);
    const SequenceOptions options{root.path(),"Clean",1,1,doc.size};
    CHECK(writePngSequence(doc,options).status==SequenceStatus::Completed);
    const QImage exported(root.filePath("Clean/Clean-0001.png"));
    CHECK(exported.convertToFormat(QImage::Format_RGBA8888)==before.convertToFormat(QImage::Format_RGBA8888));

    QString error;
    const auto path=root.filePath("One.celproj");
    CHECK(save(path,session.project,error) && read(path)["schema"].toInt()==18);
    session=Session{Project{Document::create(false,{96,96}),{},0},{},{},{},{},{}};
    CHECK(!doc.storesTools() && canvas.guide==DrawingGuide{} && canvas.symmetry==Symmetry{});
    CHECK(canvas.commitTools(setupB));
    const auto another=root.filePath("Two.celproj");
    CHECK(save(another,session.project,error));
    for (const auto &file:{path,another,path}) {
        const auto saved=load(file,error);
        CHECK(saved && !saved->legacy && !saved->recovered);
        session.project=*saved;
        const auto &expected=file==path ? setupA : setupB;
        CHECK(doc==expected && canvas.guide==expected.guide && canvas.symmetry==expected.symmetry);
    }
}

void scenesAndSymbols(const QDir &root) {
    Session s{Project{Document::create(false,{320,200}),{},0},{},{},{},{},{}};
    auto &doc=s.project.doc;
    const auto source=symbolops::create(s,"Wing",{64,48},12,24);
    CHECK(source && doc.symbol(source.id));
    auto draft=symbolops::workspace(doc,*doc.symbol(source.id));
    CHECK(!draft.configured() && !doc.storesTools());
    const auto local=setup(draft.size);
    static_cast<DrawingTools &>(draft)=local;
    doc=symbolops::publish(doc,source.id,draft);
    CHECK(!doc.configured() && doc.storesTools() && doc.symbol(source.id)->tools==local);
    const auto path=root.filePath("Nested.celproj");
    QString error;
    CHECK(save(path,s.project,error) && read(path)["schema"].toInt()==18);
    const auto opened=load(path,error);
    CHECK(opened && !opened->doc.configured() && opened->doc.symbol(source.id));
    CHECK(symbolops::workspace(opened->doc,*opened->doc.symbol(source.id))==local);

    auto outer=setup(doc.size);
    outer.guide.mode=GuideMode::ThreePoint;
    outer.symmetry.mode=SymmetryMode::Mirror;
    static_cast<DrawingTools &>(doc)=outer;
    CHECK(doc.addScene("Next") && doc==outer && doc.switchScene(0) && doc==outer);
    const auto before=doc.size;
    const QMargins extra(93,37,4096,603);
    CHECK(expandCanvas(doc,extra,error));
    const QPointF shift(extra.left(),extra.top());
    auto moved=[&](QPointF old,QPointF current){
        const QPointF a(old.x()*before.width(),old.y()*before.height());
        const QPointF b(current.x()*doc.size.width(),current.y()*doc.size.height());
        CHECK(QLineF(a+shift,b).length()<1.e-7);
    };
    moved(outer.guide.origin,doc.guide.origin);
    moved(outer.guide.first,doc.guide.first);
    moved(outer.guide.second,doc.guide.second);
    moved(outer.guide.third,doc.guide.third);
    moved(outer.symmetry.center,doc.symmetry.center);
    CHECK(std::abs(doc.guide.spacing*doc.size.height()-outer.guide.spacing*before.height())<1.e-7);
    CHECK(std::abs(doc.guide.radius*doc.size.height()-outer.guide.radius*before.height())<1.e-7);
    for (int i=0;i<outer.rulers.size();++i) {
        CHECK(doc.rulers[i].a==outer.rulers[i].a+shift && doc.rulers[i].b==outer.rulers[i].b+shift);
        CHECK(doc.rulers[i].c==outer.rulers[i].c+shift);
    }
    CHECK(doc.symbol(source.id)->tools==local);
    CHECK(save(path,s.project,error));
    auto reloaded=load(path,error);
    CHECK(reloaded && !reloaded->recovered && reloaded->doc.aperture()==doc.aperture());
    CHECK(reloaded->doc.switchScene(1) && reloaded->doc==static_cast<const DrawingTools &>(doc));
    CHECK(reloaded->doc.symbol(source.id) && reloaded->doc.symbol(source.id)->tools==local);

    // A malformed symbol setup in the newest revision must recover the previous one.
    auto manifest=read(path);
    auto symbols=manifest["symbols"].toArray();
    auto symbol=symbols[0].toObject();
    symbol["drawingTools"]=false;
    symbols[0]=symbol;
    manifest["symbols"]=symbols;
    write(path,manifest);
    const auto fallback=load(path,error);
    CHECK(fallback && fallback->recovered && fallback->revision==1 && !fallback->doc.configured());
    CHECK(fallback->doc.symbol(source.id) && fallback->doc.symbol(source.id)->tools==local);
}

void ordinaryProjects(const QDir &root) {
    Project project{Document::create(false,{123,112}),{},0};
    QString error;
    const auto plain=root.filePath("Plain.celproj");
    CHECK(save(plain,project,error));
    auto manifest=read(plain);
    CHECK(manifest["schema"].toInt()==16 && !manifest.contains("drawingTools"));
    for (int schema:{15,16}) {
        manifest["schema"]=schema;
        write(plain,manifest);
        const auto opened=load(plain,error);
        CHECK(opened && opened->legacy==(schema==15) && !opened->doc.storesTools());
    }
    manifest["drawingTools"]=encodeTools(setup(project.doc.size));
    write(plain,manifest);
    CHECK(!load(plain,error));
    CHECK(expandCanvas(project.doc,{1,2,3,4},error));
    const auto wide=root.filePath("Expanded.celproj");
    Project expanded{project.doc,{},0};
    CHECK(save(wide,expanded,error) && read(wide)["schema"].toInt()==17);
    const auto reopened=load(wide,error);
    CHECK(reopened && !reopened->doc.configured() && reopened->doc.expanded());
}

void malformed(const QDir &root) {
    Project project{Document::create(false,{132,72}),{},0};
    auto &tools=static_cast<DrawingTools &>(project.doc);
    tools=setup(project.doc.size);
    QString error;
    const auto path=root.filePath("Malformed.celproj");
    CHECK(save(path,project,error));
    const auto header=read(path);
    const auto payload=header["drawingTools"].toObject();
    for (int i=0;i<=int(GuideMode::Fisheye);++i) for (int j=0;j<=int(SymmetryMode::Octagon);++j) {
        auto expected=tools;
        expected.guide.mode=GuideMode(i);
        expected.symmetry.mode=SymmetryMode(j);
        DrawingTools decoded;
        CHECK(decodeTools(encodeTools(expected),decoded) && decoded==expected);
    }
    auto reject=[&](QJsonValue invalid) {
        auto bad=header;
        bad["drawingTools"]=invalid;
        write(path,bad);
        CHECK(!load(path,error));
        DrawingTools destination=tools;
        CHECK(!decodeTools(invalid,destination) && destination==tools);
    };
    reject(QJsonValue::Undefined);
    auto corrupt=[&](QString section,QString key,QJsonValue value) {
        auto bad=payload;
        auto entry=bad[section].toObject();
        entry[key]=value;
        bad[section]=entry;
        reject(bad);
    };
    corrupt("guide","mode",int(GuideMode::Fisheye)+1);
    corrupt("guide","radius",0);
    corrupt("guide","spacing",-1);
    corrupt("guide","origin",QJsonArray{0,"zero"});
    corrupt("guide","color","#xyz");
    corrupt("guide","assist",1);
    corrupt("symmetry","center",QJsonArray{-.01,.4});
    corrupt("symmetry","sectors",13);
    corrupt("symmetry","angle",181);
    auto bad=payload;
    auto array=bad["rulers"].toArray();
    auto ruler=array[0].toObject();
    ruler["b"]=ruler["a"];
    auto invalid=array;
    invalid[0]=ruler;
    bad["rulers"]=invalid;
    reject(bad);
    while (array.size()<MaxRulers) array.append(array.first());
    bad["rulers"]=array;
    DrawingTools limit;
    CHECK(decodeTools(bad,limit) && limit.rulers.size()==MaxRulers);
    array.append(array.first());
    bad["rulers"]=array;
    reject(bad);
}

void recovery(const QDir &data) {
    ProjectLibrary library;
    QString error;
    auto doc=Document::create(false,{150,96});
    const auto first=setup(doc.size);
    static_cast<DrawingTools &>(doc)=first;
    CHECK(library.backup(doc,error));
    const QDir folder(data.filePath("Recovery"));
    const auto paths=folder.entryList({"*.celproj"},QDir::Dirs);
    CHECK(paths.size()==1);
    const auto path=folder.filePath(paths.first());
    auto copy=load(path,error);
    CHECK(library.isBackup(path) && copy && copy->doc==first);
    doc.rulers.removeLast();
    doc.guide.visible=false;
    doc.symmetry.enabled=false;
    CHECK(library.backup(doc,error));
    copy=load(path,error);
    CHECK(copy && !copy->recovered && copy->revision==2 && copy->doc==static_cast<const DrawingTools &>(doc));
    library.clearBackup();
    CHECK(!QFileInfo::exists(path));
}
}

int main(int argc,char **argv) {
    QApplication app(argc,argv);
    QStandardPaths::setTestModeEnabled(true);
    app.setApplicationName("CelStudio-tools-test-"+QUuid::createUuid().toString(QUuid::WithoutBraces));
    try {
        QTemporaryDir temp;
        CHECK(temp.isValid());
        const QDir root(temp.path());
        const QDir data(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation));
        CHECK(!data.exists() && data.dirName()==app.applicationName());
        const auto cleanup=qScopeGuard([&]{QDir(data).removeRecursively();});
        historyAndExport(root);
        scenesAndSymbols(root);
        ordinaryProjects(root);
        malformed(root);
        recovery(data);
        std::cout<<"Project drawing settings, clean exports, symbols, extension, history, recovery and schema checks passed.\n";
    } catch (const std::exception &e) { std::cerr<<e.what()<<'\n';return 1; }
}
