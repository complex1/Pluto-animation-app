#include "store.h"
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QRandomGenerator>
#include <QTemporaryDir>
#include <iostream>
#include <limits>
#include <stdexcept>

using namespace cel;
namespace {
#define CHECK(expr) do { if (!(expr)) throw std::runtime_error("Line "+std::to_string(__LINE__)+" " #expr); } while(false)

QByteArray read(const QString &path) {
    QFile file(path);
    CHECK(file.open(QIODevice::ReadOnly));
    return file.readAll();
}
void write(const QString &path,const QByteArray &bytes) {
    QFile file(path);
    CHECK(file.open(QIODevice::WriteOnly|QIODevice::Truncate));
    CHECK(file.write(bytes)==bytes.size());
}
QJsonObject manifest(const QString &dir) {
    return QJsonDocument::fromJson(read(dir+"/manifest.json")).object();
}
ReferenceImage picture() {
    ReferenceImage image;
    image.name="Study";
    image.pixels=QImage(40,30,QImage::Format_ARGB32_Premultiplied);
    image.pixels.fill(QColor(120,20,40,155));
    image.center={.12,.95};
    image.size=.97;
    image.angle=-37.25;
    image.opacity=56;
    image.zoom=6.25;
    image.focus={0,1};
    image.gray=image.mirror=image.locked=true;
    return image;
}

void portable(const QString &dir) {
    Project project{Document::create(false,{160,96}),{},0};
    auto &doc=project.doc;
    const auto frame=doc.image(0);
    const auto stage=doc.stageImage(0,true);
    auto photo=picture();
    const auto source=dir+"-source.png";
    // High entropy so the PNG exceeds the small artwork tile byte limit.
    QImage input(640,480,QImage::Format_RGB32);
    QRandomGenerator random(781);
    for (int y=0;y<input.height();++y)
        for (int x=0;x<input.width();++x) input.setPixel(x,y,random.generate()|0xff000000);
    input.setText("Source",source);
    CHECK(input.save(source));
    photo.pixels=QImage(source).convertToFormat(QImage::Format_ARGB32_Premultiplied);
    CHECK(photo.pixels.text("Source")==source);
    auto copy=photo;
    copy.pixels=photo.pixels.copy();
    copy.visible=false;
    copy.name="Second angle";
    doc.references.boards={{"Empty",{}},{"Turnaround",{photo,copy}}};
    doc.references.active=1;
    CHECK(doc.valid() && doc.image(0)==frame && doc.stageImage(0,true)==stage);
    QString why;
    CHECK(fitsStorage(doc,why) && save(dir,project,why));
    const auto data=manifest(dir);
    CHECK(data["schema"].toInt()==20 && data["drawingTools"].isObject());
    CHECK(data["scenes"].toArray().first().toObject()["spacing"].isObject());
    CHECK(!read(dir+"/manifest.json").contains(source.toUtf8()));
    const auto objects=QDir(dir+"/objects").entryList({"*.png"},QDir::Files);
    CHECK(objects.size()==1);
    const auto bytes=read(dir+"/objects/"+objects.first());
    CHECK(bytes.size()>512*1024);
    CHECK(QCryptographicHash::hash(bytes,QCryptographicHash::Sha256).toHex()+".png"==objects.first().toLatin1());
    CHECK(QImage::fromData(bytes).text("Source").isEmpty());
    input.fill(Qt::red);
    CHECK(input.save(source));
    auto opened=load(dir,why);
    CHECK(opened && opened->doc.references==doc.references);
    CHECK(QFile::remove(source));
    opened=load(dir,why);
    CHECK(opened && opened->doc.references==doc.references && opened->doc.image(0)==frame);
    CHECK(opened->doc.addScene("New") && opened->doc.references==doc.references);
    CHECK(opened->doc.switchScene(0) && opened->doc.references==doc.references);
    doc.references.visible=false;
    doc.references.active=0;
    doc.guide.visible=true;
    doc.spacing.paths={{0,12,{{2,3},{32,24}},{{0,0,SpacingKind::Key}}}};
    CHECK(save(dir,project,why));
    opened=load(dir,why);
    CHECK(opened && opened->doc.references==doc.references && opened->doc.spacing==doc.spacing);
    CHECK(opened->doc.guide==doc.guide && !opened->recovered);
    doc.references.boards.removeLast();
    CHECK(save(dir,project,why) && manifest(dir)["schema"].toInt()==20);
    opened=load(dir,why);
    CHECK(opened && opened->doc.references==doc.references);
    doc.references={};
    CHECK(save(dir,project,why) && manifest(dir)["schema"].toInt()==19);
    doc.spacing={};
    CHECK(save(dir,project,why) && manifest(dir)["schema"].toInt()==18);
    static_cast<DrawingTools &>(doc)={};
    doc.frameRect={0,0,120,80};
    CHECK(save(dir,project,why) && manifest(dir)["schema"].toInt()==17);
    doc.frameRect={};
    CHECK(save(dir,project,why) && manifest(dir)["schema"].toInt()==16);
    CHECK(!manifest(dir).contains("references"));
}

void limits() {
    auto doc=Document::create(false,{160,96});
    auto &refs=doc.references;
    refs.boards={{"Sketch",{picture()}}};
    CHECK(doc.valid());
    auto reject=[&](auto change) {
        auto bad=doc;
        auto &board=bad.references.boards[0];
        change(bad.references,board,board.images[0]);
        QString why;
        CHECK(!bad.valid() && !fitsStorage(bad,why) && !why.isEmpty());
    };
    reject([](auto &r,auto &,auto &){r.active=1;});
    reject([](auto &,auto &b,auto &){b.name=" Study";});
    reject([](auto &,auto &,auto &i){i.name=QString(81,'x');});
    reject([](auto &,auto &,auto &i){i.center.setX(-.01);});
    reject([](auto &,auto &,auto &i){i.focus.setY(1.1);});
    reject([](auto &,auto &,auto &i){i.size=.079;});
    reject([](auto &,auto &,auto &i){i.angle=std::numeric_limits<double>::quiet_NaN();});
    reject([](auto &,auto &,auto &i){i.opacity=-1;});
    reject([](auto &,auto &,auto &i){i.zoom=12.01;});
    reject([](auto &,auto &,auto &i){i.pixels={};});
    reject([](auto &,auto &,auto &i){i.pixels=QImage(MaxReferenceSide+1,1,QImage::Format_RGB32);});
    reject([](auto &,auto &b,auto &){b.images.fill(picture(),MaxBoardImages+1);});
    reject([](auto &r,auto &,auto &){r.boards.fill({"Empty",{}},MaxReferenceBoards+1);});
    auto &images=refs.boards[0].images;
    images[0].pixels=QImage(MaxReferenceSide,MaxReferenceSide,QImage::Format_ARGB32_Premultiplied);
    images.append(images.first());
    CHECK(doc.valid());
    images.append(picture());
    CHECK(!doc.valid());
    refs.boards.fill({"Full",QVector<ReferenceImage>(MaxBoardImages,picture())},MaxReferenceImages/MaxBoardImages);
    CHECK(doc.valid());
    refs.boards.append({"Overflow",{picture()}});
    CHECK(!doc.valid());
}

void objectBudget() {
    auto doc=Document::create(false,{2,2},24,"Budget",MaxObjects);
    auto &drawings=doc.layers[0].drawings;
    drawings.clear();
    for (int f=0;f<MaxObjects;++f) {
        auto drawing=doc.blankDrawing(f,f+1);
        QImage tile(doc.size,QImage::Format_ARGB32_Premultiplied);
        tile.fill(qRgb(f>>8,f&255,0));
        drawing.artwork.first().pixels.tiles[0]=tile;
        drawings.append(drawing);
    }
    QString why;
    doc.references.boards={{"Board",{picture()}}};
    CHECK(doc.valid() && !fitsStorage(doc,why) && !why.isEmpty());
    doc.references.boards[0].images[0].pixels=drawings[0].artwork[0].pixels.tiles[0].copy();
    CHECK(fitsStorage(doc,why));
}

void damaged(const QString &dir) {
    Project project{Document::create(false,{160,96}),{},0};
    project.doc.references.boards={{"A",{picture()}}};
    QString why;
    CHECK(save(dir,project,why));
    const auto original=manifest(dir);
    auto reject=[&](auto change) {
        auto data=original;
        auto refs=data["references"].toObject();
        auto boards=refs["boards"].toArray();
        auto board=boards[0].toObject();
        auto image=board["images"].toArray().first().toObject();
        change(data,refs,image);
        board["images"]=QJsonArray{image};
        boards[0]=board;
        refs["boards"]=boards;
        data["references"]=refs;
        write(dir+"/manifest.json",QJsonDocument(data).toJson());
        CHECK(!load(dir,why));
    };
    reject([](auto &d,auto &,auto &){d["schema"]=19;});
    reject([](auto &d,auto &,auto &){d.remove("drawingTools");});
    reject([](auto &,auto &r,auto &){r["visible"]=1;});
    reject([](auto &,auto &,auto &i){i["width"]=10;});
    reject([](auto &,auto &,auto &i){i["height"]=MaxReferenceSide+1;});
    reject([](auto &,auto &,auto &i){i["source"]="../source";});
    reject([](auto &,auto &,auto &i){i["center"]=QJsonArray{.5,"?"};});
    reject([](auto &,auto &,auto &i){i["opacity"]=99.5;});
    reject([](auto &,auto &,auto &i){i.remove("angle");});
    reject([](auto &,auto &,auto &i){i.remove("locked");});
    write(dir+"/manifest.json",QJsonDocument(original).toJson());
    const auto first=project.doc.references;
    project.doc.references.boards[0].images[0].pixels.fill(Qt::green);
    CHECK(!save(dir,project,why,Fault::DuringObject));
    auto opened=load(dir,why);
    CHECK(opened && opened->doc.references==first && !opened->recovered);
    CHECK(save(dir,project,why));
    const auto board=manifest(dir)["references"].toObject()["boards"].toArray().first().toObject();
    const auto key=board["images"].toArray().first().toObject()["source"].toString();
    const auto path=dir+"/objects/"+key+".png";
    write(path,"corrupt");
    opened=load(dir,why);
    CHECK(opened && opened->recovered && opened->revision==1 && opened->doc.references==first);
    CHECK(!save(dir,*opened,why));
    CHECK(QFile::remove(path));
    opened=load(dir,why);
    CHECK(opened && opened->recovered && opened->doc.references==first);
}
}

int main(int argc,char **argv) {
    QCoreApplication app(argc,argv);
    try {
        QTemporaryDir folder;
        CHECK(folder.isValid());
        portable(folder.filePath("Portable.celproj"));
        limits();
        objectBudget();
        damaged(folder.filePath("Damaged.celproj"));
        std::cout<<"Reference portability, clean output, schema compatibility, limits and recovery passed.\n";
    } catch (const std::exception &e) {std::cerr<<e.what()<<'\n';return 1;}
}
