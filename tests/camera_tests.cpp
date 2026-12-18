#include "export.h"
#include "paint.h"
#include <QCoreApplication>
#include <QTemporaryDir>
#include <iostream>
#include <stdexcept>

using namespace cel;
namespace {
#define CHECK(expr) do { if (!(expr)) throw std::runtime_error("Line " + std::to_string(__LINE__) + " " #expr); } while(false)

Document chart() {
    auto doc=Document::create(false,{512,320},MaxFps);
    QImage image(doc.size,QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    QPainter p(&image);
    p.fillRect(300,150,20,20,Qt::red);
    p.fillRect(250,105,12,12,Qt::blue);
    p.fillRect(0,20,512,10,Qt::green);
    p.end();
    doc.layers.first().drawings.first().artwork.first().pixels.importImage(image);
    Layer camera{doc.nextId++,"Camera",true,false,{}};
    camera.camera=true;
    doc.layers.prepend(camera);
    return doc;
}
void framing() {
    auto doc=chart();
    CHECK(doc.valid() && doc.cameraRow()==0);
    const auto stage=doc.stageImage(0);
    CHECK(doc.image(0)==stage);
    auto &camera=doc.layers[0];
    auto &m=camera.motion;
    m.tracks[PositionX].keys={{0,{0}},{10,{54}}};
    const auto panned=doc.image(10);
    CHECK(panned.pixelColor(256,160)==Qt::red && panned.pixelColor(310,160)==Qt::transparent);
    CHECK(doc.stageImage(10)==stage && !panned.isNull());
    camera.visible=false;
    CHECK(doc.image(10)==panned);
    m.tracks[ScaleX].base=m.tracks[ScaleY].base=50;
    const auto zoomed=doc.image(10);
    CHECK(zoomed.pixelColor(239,160)==Qt::red && zoomed.pixelColor(273,160)==Qt::red);
    CHECK(zoomed.pixelColor(234,160)==Qt::transparent && zoomed.pixelColor(278,160)==Qt::transparent);
    CHECK(zoomed.pixelColor(256,62)==Qt::transparent && zoomed.pixelColor(148,62)==Qt::blue);
    m.tracks[Rotation].base=90;
    CHECK(doc.image(10).pixelColor(158,268)==Qt::blue);
    CHECK(doc.cameraFrame(10).map(QPointF(256,160))==QPointF(310,160));
    CHECK(doc.stageImage(10)==stage);
    m.tracks[PositionX].keys.clear();
    m.tracks[Rotation].base=0;
    m.tracks[ScaleX].base=m.tracks[ScaleY].base=100;
    m.tracks[PositionX].keys={{0,{0}},{30,{0}}};
    CHECK(m.setPath(0,true));
    CHECK(m.setPathHandle(0,false,{72,0}) && m.setPathHandle(0,true,{72,0}));
    CHECK(doc.image(15)==panned);
    Session s{Project{doc,{},0},{1,15,0},{},{},{},{}};
    FillOptions options;
    options.reference=FillOptions::Reference::Visible;
    CHECK(fillReference(s,options)==stage);
    s.select({0,15,0});
    CHECK(!s.blocked().isEmpty() && !s.startStroke() && !s.edit(ExposureEdit::Add));

    QTemporaryDir temp;
    CHECK(temp.isValid());
    const SequenceOptions output{temp.path(),"camera",1,Frames,doc.size};
    CHECK(writePngSequence(doc,output).status==SequenceStatus::Completed);
    for (int f=0; f<Frames; ++f) {
        const QImage png(temp.filePath(QString("camera/camera-%1.png").arg(f+1,4,10,QChar('0'))));
        CHECK(png.convertToFormat(QImage::Format_ARGB32_Premultiplied)==doc.image(f));
    }
}
void guards() {
    auto doc=chart();
    auto bad=doc;
    auto second=doc.layers.first();
    second.id=bad.nextId++;
    bad.layers.append(second);
    CHECK(!bad.valid());
    bad=doc;
    bad.layers[0].motion.tracks[ScaleX].base=0;
    CHECK(!bad.valid());
    bad=doc;
    bad.layers[0].motion.tracks[Opacity].keys.insert(12,Key{0});
    CHECK(!bad.valid());
    bad=doc;
    bad.layers[0].drawings.append(bad.blankDrawing(0,1));
    CHECK(!bad.valid());
    CHECK(!doc.layers[0].insert(doc.blankDrawing(0,1)));
    doc.layers[0].motion.tracks[ScaleX].keys={{0,{100,Ease::Back}},{20,{1}}};
    CHECK(doc.valid());
    for (int i=0;i<Frames;++i) CHECK(doc.cameraFrame(i).isInvertible());
    CHECK(doc.addScene("Another") && doc.cameraRow()<0);
    CHECK(doc.switchScene(0) && doc.cameraRow()==0 && doc.addScene("Copy",true));
    doc.layers[0].motion.tracks[PositionX].base=30;
    CHECK(doc.switchScene(0) && doc.cameraFrame(0).dx()==0);
}
}
int main(int argc,char **argv) {
    QCoreApplication app(argc,argv);
    try { framing(); guards(); }
    catch (const std::exception &error) { std::cerr<<error.what()<<'\n'; return 1; }
}
