#include "graphic_tools.h"
#include <QtWidgets>
#include <iostream>
#include <stdexcept>

using namespace cel;
namespace {
#define CHECK(expr) do { if (!(expr)) throw std::runtime_error("Line "+std::to_string(__LINE__)+" " #expr); } while (false)

VectorArt fixture() {
    QPainterPath rectangle;
    rectangle.addRoundedRect({21,13,274,161},24,24);
    rectangle.addEllipse({60,64,16,16});
    VectorShape bg{rectangle,Qt::red,Qt::transparent,0};
    bg.gradient=Gradient{false,{20,0},{285,0},QColor("#d84024"),QColor("#f6da5d")};
    QPainterPath curve({17,127});
    curve.cubicTo({112,35},{191,191},{301,30});
    VectorShape line{curve,Qt::transparent,Qt::black,3.5};
    return {{bg,line}};
}
Document makeDoc() {
    auto doc=Document::create(false,{320,180},24,"Graphics",72);
    Layer art{doc.nextId++,"Vector",true,false,{}};
    art.vectorArt=fixture();
    doc.layers.prepend(art);
    return doc;
}
void geometry() {
    auto doc=makeDoc();
    CHECK(doc.valid());
    const auto art=*doc.layers.first().vectorArt;
    CHECK(validVector(art) && decodeVector(encodeVector(art))==art);
    CHECK(doc.image(0).pixelColor(68,72).alpha()==0);
    CHECK(doc.image(0).pixelColor(110,50).red()>200);
    CHECK(doc.image(0).pixelColor(254,90).green()>doc.image(0).pixelColor(75,90).green());
    auto invalid=encodeVector(art);
    auto object=invalid["shapes"].toArray().last().toObject();
    object["path"]=QJsonArray{QJsonArray{2,1,2,3,4,5,6}};
    invalid["shapes"]=QJsonArray{object};
    CHECK(!decodeVector(invalid));
    object=encodeVector(art)["shapes"].toArray().last().toObject();
    object["width"]=MaxBrushSize+1;
    invalid["shapes"]=QJsonArray{object};
    CHECK(!decodeVector(invalid));
    auto sharp=doc.imageAtSize(0,{1280,720});
    CHECK(sharp!=doc.image(0).scaled(sharp.size(),Qt::IgnoreAspectRatio,Qt::SmoothTransformation));
    QImage expected(sharp.size(),QImage::Format_ARGB32_Premultiplied);
    expected.fill(Qt::transparent);
    QPainter p(&expected);p.scale(4,4);drawVector(p,art);p.end();
    int bad=0;
    for (int y=0;y<sharp.height();++y) for (int x=0;x<sharp.width();++x) {
        auto a=sharp.pixel(x,y),b=expected.pixel(x,y);
        bad+=std::abs(qAlpha(a)-qAlpha(b))>12 || std::abs(qBlue(a)-qBlue(b))>12;
    }
    CHECK(bad<100);
    auto &row=doc.layers[0];
    row.reveal={4,13,false,false};
    CHECK(row.reveal.at(3)==0 && row.reveal.at(4)==0 && row.reveal.at(10)==.5 && row.reveal.at(16)==1);
    CHECK(doc.image(4).pixelColor(90,40).alpha()==0);
    CHECK(std::abs(doc.image(10).pixelColor(90,40).alpha()-128)<=1);
    CHECK(doc.image(16).pixelColor(90,40).alpha()==255);
    row.reveal.reverse=true;
    CHECK(row.reveal.at(2)==1 && row.reveal.at(4)==1 && row.reveal.at(16)==0);
    row.reveal.duration=MaxFrames;
    CHECK(!doc.valid());
    row.reveal={};
    row.title=Title{};
    CHECK(!doc.valid());
}
void gradients() {
    VectorShape shape;
    shape.path.addRect(0,0,200,120);
    shape.stroke=Qt::transparent;
    shape.gradient=Gradient{false,{0,60},{50,60},Qt::red,Qt::blue};
    VectorArt art{{shape}};
    auto &g=*art.shapes[0].gradient;
    // The seven-field two-color encoding remains readable for P4 documents.
    auto entry=encodeVector(art)["shapes"].toArray().first().toObject();
    CHECK(entry["gradient"].toArray().size()==7 && decodeVector(encodeVector(art))==art);
    auto render=[&]{
        QImage image(200,120,QImage::Format_ARGB32_Premultiplied);
        image.fill(Qt::transparent);
        QPainter p(&image);
        drawVector(p,art);
        p.end();
        return image;
    };
    g.stops={{.25,QColor(255,255,0,128)},{.5,Qt::green},{.75,Qt::cyan}};
    CHECK(decodeVector(encodeVector(art))==art);
    const auto pad=render();
    CHECK(std::abs(pad.pixelColor(12,60).alpha()-128)<5);
    CHECK(pad.pixelColor(25,60).green()>240 && pad.pixelColor(70,60)==Qt::blue);
    g.spread=QGradient::ReflectSpread;
    CHECK(render().pixelColor(52,60).blue()>240);
    g.spread=QGradient::RepeatSpread;
    CHECK(render().pixelColor(52,60).red()>240);
    g.radial=true;
    CHECK(render().pixelColor(0,85).green()>240);
    CHECK(decodeVector(encodeVector(art))==art);
    g.conical=true;
    CHECK(!validVector(art));
    g.radial=false;
    CHECK(!validVector(art));
    g.spread=QGradient::PadSpread;
    g.start={100,60};g.end={180,60};
    CHECK(render().pixelColor(20,60).green()>240);
    CHECK(decodeVector(encodeVector(art))==art);
    entry=encodeVector(art)["shapes"].toArray().first().toObject();
    auto checkBad=[&](int i,const QJsonValue &bad) {
        auto broken=entry;
        auto data=entry["gradient"].toArray();
        data[i]=bad;
        broken["gradient"]=data;
        CHECK(!decodeVector({{"shapes",QJsonArray{broken}}}));
    };
    checkBad(8,-1);checkBad(8,9);checkBad(9,1);checkBad(7,true);checkBad(0,true);
    const QJsonArray color{0,0,0,65535};
    checkBad(7,QJsonArray{QJsonArray{.1,color},QJsonArray{.1,color}});
    checkBad(7,QJsonArray{QJsonArray{.8,color},QJsonArray{.2,color}});
    checkBad(7,QJsonArray{QJsonArray{.5,QJsonArray{0,-1,0,65535}}});
    for (double t : {-1.,0.,1.,2.}) checkBad(7,QJsonArray{QJsonArray{t,color}});
    g.stops.clear();
    for (int i=1;i<MaxGradientStops-1;++i) g.stops.append({double(i)/MaxGradientStops,Qt::red});
    CHECK(validVector(art) && decodeVector(encodeVector(art))==art);
    g.stops.append({.999,Qt::black});
    CHECK(!validVector(art) && !decodeVector(encodeVector(art)));
}
void layers() {
    auto doc=makeDoc();
    doc.layers[0].reveal={2,15,false,true};
    doc.layers[0].opacity=.67;
    doc.layers[0].motion.tracks[PositionX].keys={{0,Key{-13}},{28,Key{2}}};
    Session s{Project{doc,{},0},{0,11,0},{},{},{},{}};
    QString why;
    CHECK(separatePaths(s,why) && s.row().stack.group && s.project.doc.layers.size()==4);
    CHECK(s.project.doc.layers[1].vectorArt->shapes.first()==doc.layers[0].vectorArt->shapes.last());
    for (int f : {0,5,14,27,42}) CHECK(s.project.doc.image(f)==doc.image(f));
    s.project.doc.layers[1].motion.tracks[Rotation].keys.insert(0,Key{20});
    CHECK(!compactPaths(s,why) && !why.isEmpty());
    s.project.doc.layers[1].motion={};
    CHECK(compactPaths(s,why) && s.row().vectorArt==doc.layers[0].vectorArt && s.project.doc.image(18)==doc.image(18));
    CHECK(s.history(true) && s.row().stack.group && s.history(true) && s.row().vectorArt);
    auto update=s.row();
    update.vectorArt->shapes.last().width=18;
    CHECK(putGraphic(s,update,true,why) && s.before.size()==1);
    CHECK(s.history(true) && s.project.doc.image(13)==doc.image(13));
    auto change=[&](bool accept) {
        QTimer::singleShot(0,[&]{
            auto *dialog=qobject_cast<QDialog *>(QApplication::activeModalWidget());
            if (!dialog) return;
            dialog->findChild<QSpinBox *>("revealStart")->setValue(6);
            dialog->findChild<QSpinBox *>("revealEnd")->setValue(22);
            if (accept) dialog->accept();else dialog->reject();
        });
        return revealDialog(nullptr,s,why);
    };
    CHECK(!change(false) && s.row().reveal.start==2);
    CHECK(change(true) && s.row().reveal.start==5 && s.row().reveal.duration==17);
}
void store() {
    Project p{makeDoc(),{},0};
    p.doc.layers[0].reveal={0,12,false,true};
    auto &g=*p.doc.layers[0].vectorArt->shapes[0].gradient;
    g.stops={{.18,QColor(240,90,40,51)},{.9,Qt::cyan}};
    g.spread=QGradient::ReflectSpread;
    Layer row{p.doc.nextId++,"Caption",true,false,{}};
    Title title;
    title.text="First light"; title.family="Avenir Next";title.size=30;
    title.box={25,30,270,78};
    row.title=title;row.reveal={3,19,false,false};
    p.doc.layers.prepend(row);
    QString error;
    QTemporaryDir dir;
    CHECK(dir.isValid() && save(dir.path(),p,error));
    auto copy=load(dir.path(),error);
    CHECK(copy && !copy->legacy && copy->doc.layers[0].title==row.title);
    CHECK(copy->doc.layers[1].vectorArt==p.doc.layers[1].vectorArt);
    for (int f : {0,3,6,15,25}) CHECK(copy->doc.image(f)==p.doc.image(f));
    auto child=makeDoc();
    Symbol source{"mark",child,child.size,child.fps};
    auto stage=Document::create(false,child.size,child.fps,"Symbols",24);
    stage.symbols.append(source);
    Layer place{stage.nextId++,"Instance",true,false,{}};
    place.instance.source="mark";
    stage.layers.prepend(place);
    CHECK(stage.valid() && stage.image(0)==child.image(0));
    QImage zoom({640,360},QImage::Format_ARGB32_Premultiplied);
    zoom.fill(Qt::transparent);
    zoom.setColorSpace(QColorSpace::SRgb);
    QPainter zoomPainter(&zoom);zoomPainter.scale(2,2);child.render(zoomPainter,0);zoomPainter.end();
    CHECK(zoom==child.imageAtSize(0,{640,360}));
    CHECK(stage.imageAtSize(0,{640,360})==child.imageAtSize(0,{640,360}));
    stage.symbols.append({"wrapped",stage,stage.size,stage.fps});
    stage.layers.first().instance.source="wrapped";
    CHECK(stage.valid() && stage.imageAtSize(0,{640,360})==child.imageAtSize(0,{640,360}));
    QFile manifest(dir.filePath("manifest.json"));
    CHECK(manifest.open(QIODevice::ReadOnly));
    auto bytes=manifest.readAll();manifest.close();
    CHECK(bytes.contains("[3,19,false,false]"));
    bytes.replace("[3,19,false,false]","[-1,19,false,false]");
    CHECK(manifest.open(QIODevice::WriteOnly) && manifest.write(bytes)==bytes.size());
    manifest.close();
    CHECK(!load(dir.path(),error));
}
}
int main(int argc,char **argv) {
    QApplication app(argc,argv);
    try {geometry();gradients();layers();store();}
    catch (const std::exception &e) { std::cerr<<e.what()<<'\n';return 1; }
    std::cout<<"Geometry, reveal timing, editable groups, high-resolution output and project round-trip passed.\n";
}
