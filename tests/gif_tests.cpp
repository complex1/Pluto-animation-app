#include "gif.h"
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QImageReader>
#include <QTemporaryDir>
#include <iostream>
#include <stdexcept>

using namespace cel;
#define CHECK(expr) do { if (!(expr)) throw std::runtime_error("Line "+std::to_string(__LINE__)+" " #expr); } while (false)

namespace {
Document scene(QSize size,int length,int fps=24) {
    return Document::create(false,size,fps,"Test",length);
}
void frame(Document &doc,int i,QImage image) {
    auto &drawings=doc.layers[0].drawings;
    if (!i) drawings.clear();
    auto pose=doc.blankDrawing(i,i+1);
    pose.artwork[0].pixels.importImage(image);
    drawings.append(pose);
}
QImage solid(QSize size,QColor color) {
    QImage image(size,QImage::Format_ARGB32_Premultiplied);
    image.fill(color);
    return image;
}
GifOptions options(const Document &doc,const QString &path) {
    GifOptions o;
    o.path=path;
    o.size=doc.size;
    o.fps=doc.fps;
    o.last=doc.length;
    return o;
}

void verify(const GifOptions &o,int rate,const std::function<QImage(int)> &expected) {
    QFile input(o.path);
    CHECK(input.open(QIODevice::ReadOnly));
    auto bytes=input.readAll();
    CHECK(bytes.startsWith("GIF89a") && bytes.endsWith(';'));
    CHECK((bytes[10]&7)+1==o.depth);
    CHECK(bytes.contains("NETSCAPE2.0")==o.loop);

    QImageReader reader(o.path,"gif");
    CHECK(reader.canRead());
    CHECK(reader.imageCount()==gifFrames(o,rate));
    if (o.loop) CHECK(reader.loopCount()==-1);
    int total=0;
    for (int i=0;i<gifFrames(o,rate);++i) {
        const auto image=reader.read();
        CHECK(!image.isNull() && image.size()==o.size);
        const int duration=reader.nextImageDelay();
        CHECK(duration>=20 && duration%10==0);
        total+=duration;
        auto reference=expected(i);
        CHECK(image.convertToFormat(QImage::Format_ARGB32_Premultiplied)==
              reference.convertToFormat(QImage::Format_ARGB32_Premultiplied));
    }
    CHECK(total==gifCentiseconds(o,rate)*10);
}

void clockAndTransparency(QDir root) {
    auto doc=scene({33,17},24);
    const auto red=solid(doc.size,Qt::red);
    const auto clear=solid(doc.size,Qt::transparent);
    auto edge=clear;
    edge.setPixelColor(0,0,QColor(0,255,0,127));
    edge.setPixelColor(1,0,QColor(0,255,0,128));
    edge.setPixelColor(2,0,QColor(0,0,255,254));
    for (int i=0;i<doc.length;++i)
        frame(doc,i,i%3==0?red:i%3==1?edge:clear);
    auto o=options(doc,root.filePath("Overlay.gif"));
    CHECK(gifFrames(o,24)==24 && gifCentiseconds(o,24)==100);
    QVector<int> reports;
    const auto original=doc;
    auto result=writeGif(doc,o,[&](int done) {
        if (done==1) doc.layers.first().visible=false;
        CHECK(!QFile::exists(o.path));
        reports.append(done);
        return true;
    });
    CHECK(result.status==SequenceStatus::Completed);
    CHECK(reports.size()==25 && reports.first()==0 && reports.last()==24);
    auto hard=clear;
    hard.setPixelColor(1,0,Qt::green);
    hard.setPixelColor(2,0,Qt::blue);
    verify(o,24,[&](int i){return i%3==0?red:i%3==1?hard:clear;});
    CHECK(writeGif(original,o).status==SequenceStatus::Failed);
    o.cutoff=255;
    CHECK(gifPreview(edge,o)==clear.convertToFormat(QImage::Format_ARGB32));

    o.path=root.filePath("Opaque.gif");
    o.cutoff=0;
    o.matte=Qt::black;
    o.loop=false;
    o.first=2;
    o.last=3;
    o.fps=36;
    CHECK(gifFrames(o,24)==3 && gifCentiseconds(o,24)==8);
    CHECK(gifSourceFrame(o,24,0)==2 && gifSourceFrame(o,24,1)==2 && gifSourceFrame(o,24,2)==3);
    CHECK(writeGif(original,o).status==SequenceStatus::Completed);
    const auto opaque=gifPreview(edge,o);
    CHECK(opaque.pixelColor(1,0)==QColor(0,128,0));
    verify(o,24,[&](int i){return i==2?solid(o.size,Qt::black):opaque;});

    o.first=18;o.last=18;o.fps=1;
    CHECK(gifFrames(o,24)==1 && gifCentiseconds(o,24)==4 && gifSourceFrame(o,24,0)==18);
    o.last=MaxScenes*MaxFrames;o.first=1;o.fps=MaxFps;
    CHECK(gifCentiseconds(o,1)==100*o.last && gifFrames(o,1)==MaxFps*o.last);
    CHECK(gifSourceFrame(o,1,gifFrames(o,1)-1)==o.last);
}

void lineBoil(QDir root) {
    auto doc=scene({96,72},12);
    auto ink=solid(doc.size,Qt::transparent);
    QPainter p(&ink);
    p.setPen(QPen(Qt::black,4));
    p.drawEllipse(14,12,63,44);
    p.end();
    auto &row=doc.layers.first();
    row.drawings.first().artwork.first().pixels.importImage(ink);
    row.effects={makeEffect(Fx::LineBoil)};
    auto o=options(doc,root.filePath("Line Boil.gif"));
    o.first=2; // Start halfway through the first hold.
    CHECK(writeGif(doc,o).status==SequenceStatus::Completed);
    CHECK(gifPreview(doc.image(0),o)!=gifPreview(doc.image(2),o));
    verify(o,doc.fps,[&](int i){return gifPreview(doc.image((i+1)%6),o);});
}

void orderedScenes(QDir root) {
    auto doc=scene({8,5},5,12);
    doc.background=Qt::red;
    CHECK(doc.addScene("Blue"));
    doc.length=7;
    doc.layers.first().drawings.first().end=7;
    doc.background=Qt::blue;
    CHECK(doc.activeScene==1 && doc.valid());
    auto o=options(doc,root.filePath("Ordered.gif"));
    o.allScenes=true;
    o.first=4;
    o.last=9;
    o.fps=6;
    o.size={13,11};
    CHECK(gifFrames(o,12)==3 && gifCentiseconds(o,12)==50);
    CHECK(writeGif(doc,o).status==SequenceStatus::Completed);
    verify(o,12,[&](int i){return solid(o.size,i?Qt::blue:Qt::red);});
    o.omitBackground=true;
    o.path=root.filePath("No background.gif");
    CHECK(writeGif(doc,o).status==SequenceStatus::Completed);
    verify(o,12,[&](int){return solid(o.size,Qt::transparent);});
    CHECK(doc.activeScene==1 && doc.background==Qt::blue && doc.sceneAt(0).background==Qt::red);
}

void palettes(QDir root) {
    // Non-aligned rows and random colors force packet boundaries, all LZW
    // code widths, clear codes and palette changes between frames.
    auto doc=scene({191,113},2);
    QImage image(doc.size,QImage::Format_ARGB32);
    quint32 seed=159;
    for (int i=0;i<2;++i) {
        for (int y=0;y<image.height();++y) {
            auto *line=reinterpret_cast<QRgb *>(image.scanLine(y));
            for (int x=0;x<image.width();++x) {
                seed=1664525*seed+1013904223u;
                line[x]=0xff000000u|(seed>>8);
            }
        }
        frame(doc,i,image);
    }
    auto o=options(doc,{});
    for (int depth=2;depth<=8;++depth) {
        o.path=root.filePath(QString("Depth-%1.GIF").arg(depth));
        o.depth=depth;
        o.dither=depth%2!=0;
        o.quality=depth==8?100:depth==2?1:70;
        CHECK(writeGif(doc,o).status==SequenceStatus::Completed);
        verify(o,24,[&](int i){return gifPreview(doc.image(i),o);});
    }
    o.depth=3;
    const auto undithered=gifPreview(image,o);
    o.dither=true;
    CHECK(undithered!=gifPreview(image,o));
    o.quality=1;
    o.dither=false;
    CHECK(undithered!=gifPreview(image,o));
}

void safePublish(QDir root) {
    auto doc=scene({15,8},4);
    auto o=options(doc,root.filePath("Cancel.gif"));
    const auto before=root.entryList(QDir::AllEntries|QDir::Hidden);
    for (int stop:{0,2,4}) {
        CHECK(writeGif(doc,o,[=](int i){return i!=stop;}).status==SequenceStatus::Cancelled);
        CHECK(root.entryList(QDir::AllEntries|QDir::Hidden)==before);
    }
    CHECK(writeGif(doc,o,[&](int i){
        if (i==4) {
            QFile other(o.path);
            CHECK(other.open(QIODevice::WriteOnly|QIODevice::NewOnly) && other.write("safe")==4);
        }
        return true;
    }).status==SequenceStatus::Failed);
    QFile kept(o.path);
    CHECK(kept.open(QIODevice::ReadOnly) && kept.readAll()=="safe");
    o.path=root.filePath("Invalid.gif");
    auto bad=[&](GifOptions broken) {
        CHECK(writeGif(doc,broken).status==SequenceStatus::Failed && !QFile::exists(broken.path));
    };
    auto b=o;b.depth=1;bad(b);
    b=o;b.depth=9;bad(b);
    b=o;b.quality=0;bad(b);
    b=o;b.cutoff=256;bad(b);
    b=o;b.cutoff=0;b.matte=Qt::transparent;bad(b);
    b=o;b.size={MaxDimension+1,1};bad(b);
    b=o;b.fps=MaxFps+1;bad(b);
    b=o;b.first=0;bad(b);
    b=o;b.last=doc.length+1;bad(b);
    b=o;b.path=root.filePath("Invalid.png");bad(b);
}
}
int main(int argc,char **argv) {
    QCoreApplication app(argc,argv);
    try {
        QTemporaryDir folder;
        CHECK(folder.isValid());
        const QDir root(folder.path());
        clockAndTransparency(root);
        lineBoil(root);
        orderedScenes(root);
        palettes(root);
        safePublish(root);
        std::cout<<"Animated GIF timing, palette, transparency, scene and publication checks passed\n";
    } catch (const std::exception &e) {std::cerr<<e.what()<<'\n';return 1;}
}
