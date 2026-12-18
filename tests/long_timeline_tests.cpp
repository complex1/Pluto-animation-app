#include "session.h"
#include <QCoreApplication>
#include <QFile>
#include <QJsonDocument>
#include <QTemporaryDir>
#include <iostream>
#include <stdexcept>

using namespace cel;
namespace {
#define CHECK(expr) do { if (!(expr)) throw std::runtime_error("Line " + std::to_string(__LINE__) + " " #expr); } while (false)

void edits() {
    Session s;
    auto &doc=s.project.doc;
    doc=Document::create(false,{64,64},36);
    CHECK(doc.valid() && doc.length==36 && MaxFps==36);
    s.select({0,35});
    CHECK(s.edit(ExposureEdit::Split));
    CHECK(s.edit(ExposureEdit::Add) && doc.length==37 && s.target.frame==36);
    CHECK(s.edit(ExposureEdit::Duplicate) && doc.length==38 && s.target.frame==37);
    CHECK(s.edit(ExposureEdit::Extend) && doc.length==39 && s.target.frame==38);
    CHECK(s.history(true) && doc.length==38 && s.target.frame==37);
    CHECK(s.history(false) && doc.length==39 && s.target.frame==38);
    CHECK(s.addRow("Background"));
    doc.layers.first().locked=true;
    CHECK(s.setLength(3600,true,2999));
    CHECK(doc.layers[0].at(3599) && doc.layers[1].at(3599) && s.target.frame==2999);
    s.select({1,2999});
    CHECK(s.edit(ExposureEdit::Split));
    const int id=s.drawing()->id;
    doc.layers[1].motion.tracks[Rotation].keys[4999]={45};
    CHECK(s.setLength(12,false) && doc.length==12 && doc.extent()==5000);
    CHECK(s.target.frame==11 && doc.layers[1].at(3500)->id==id);
    s.select({1,4999});
    CHECK(s.target.frame==4999 && s.row().motion.value(Rotation,4999)==45);
    CHECK(s.history(true) && doc.length==3600 && s.target.frame==2999);
    CHECK(s.history(false) && doc.length==12 && s.target.frame==4999);
    CHECK(s.setLength(6000,false,5999) && !s.drawing() && !doc.layers[0].at(5999));
    CHECK(s.startStroke() && s.drawing()->begin==5999 && s.drawing()->end==6000);
    CHECK(!s.setLength(0,true) && !s.setLength(MaxFrames+1,true));
    CHECK(s.setLength(MaxFrames,true,MaxFrames-1) && s.drawing());
    CHECK(!s.edit(ExposureEdit::Extend) && doc.length==MaxFrames);
    CHECK(s.edit(ExposureEdit::Split) && !s.edit(ExposureEdit::Add));
    CHECK(s.drawing()->begin==MaxFrames-1 && doc.valid());
    doc=Document::create(false,{40,40},24,"One",1);
    s.select({0,0});
    CHECK(s.edit(ExposureEdit::Add) && doc.length==2 && s.target.frame==1);
}

void persistence(const QString &path) {
    const QSize size(16,16);
    auto doc=Document::create(false,size,1,"Late cue",MaxFrames);
    CHECK(doc.valid() && doc.layers.first().drawings.size()==1);
    CHECK(!Document::create(false,size,37,"Invalid fps",360).valid());
    CHECK(!Document::create(false,size,36,"Invalid duration",MaxFrames+1).valid());
    // Three thousand individually editable cels with recurring artwork.
    auto &row=doc.layers.first();
    row.drawings.clear();
    QImage ink(size,QImage::Format_ARGB32_Premultiplied);
    for (int i=0; i<3000; ++i) {
        auto cel=doc.blankDrawing(i,i+1);
        ink.fill(QColor(i%256,127,99));
        cel.artwork.first().pixels.importImage(ink);
        row.drawings.append(std::move(cel));
    }
    row.motion.tracks[PositionX].keys={{2999,{0}},{MaxFrames-1,{3}}};
    auto source=Document::create(false,size,36,"Cycle",MaxFrames);
    ink.fill(Qt::blue);
    source.layers[0].drawings[0].artwork[0].pixels.importImage(ink);
    doc.symbols.append({"cycle",source,size,36});
    Layer instance{doc.nextId++,"Final pose",true,false,{}};
    instance.instance={"cycle",MaxFrames-1,MaxFrames-1,Playback::Freeze};
    doc.layers.append(instance);
    const auto cue=frameSample(MaxFrames-2,1);
    CHECK(cue>2147483647);
    doc.audio.append({"Click",QByteArray::fromHex("ff7f0100"),cue,0,2});
    CHECK(doc.valid() && doc.addScene("Short") && doc.length==36);
    QString error;
    Project project{doc,{},0};
    CHECK(fitsStorage(doc,error) && save(path,project,error));
    auto reopened=load(path,error);
    CHECK(reopened && !reopened->legacy && !reopened->recovered);
    auto &copy=reopened->doc;
    CHECK(copy.length==36 && copy.switchScene(0) && copy.length==MaxFrames);
    CHECK(copy.layers[0].drawings.size()==3000 && copy.layers[0].at(2999)->begin==2999);
    CHECK(copy.image(2999).pixelColor(0,0)==QColor(2999%256,127,99));
    CHECK(copy.layers[0].motion.value(PositionX,MaxFrames-1)==3);
    CHECK(copy.image(MaxFrames-2).pixelColor(4,4).alpha()==0);
    CHECK(copy.image(MaxFrames-1).pixelColor(4,4)==Qt::blue);
    CHECK(copy.audio.first().start==cue && copy.mixRange(1,cue,2)==copy.audio.first().pcm);
    QFile file(path+"/manifest.json");
    CHECK(file.open(QIODevice::ReadOnly));
    auto header=QJsonDocument::fromJson(file.readAll()).object();
    file.close();
    CHECK(header["schema"].toInt()==16 && header["frames"].toInt()==MaxFrames);
    for (int bad : {36, MaxFrames+1}) {
        header["frames"]=bad;
        CHECK(file.open(QIODevice::WriteOnly));
        CHECK(file.write(QJsonDocument(header).toJson(QJsonDocument::Compact))>0);
        file.close();
        CHECK(!load(path,error));
    }
}
}

int main(int argc,char **argv) {
    QCoreApplication app(argc,argv);
    try {
        QTemporaryDir temp;
        CHECK(temp.isValid());
        edits();
        persistence(temp.path());
        std::cout << "Long timeline edits, sparse storage, late cues and symbols passed.\n";
        return 0;
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
