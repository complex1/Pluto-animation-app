#include "session.h"
#include "composite.h"
#include "sampling.h"
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QPaintEngine>
#include <QTemporaryDir>
#include <cmath>
#include <iostream>
#include <stdexcept>

using namespace cel;
namespace {
#define CHECK(ok) do { if (!(ok)) throw std::runtime_error("Line " + std::to_string(__LINE__) + " " #ok); } while (false)
Artwork art(QSize size, QColor color, int depth = 0) {
    Artwork result;
    result.stack.depth = depth;
    result.pixels.size = size;
    if (color.isValid()) {
        QImage img(size, QImage::Format_ARGB32_Premultiplied);
        img.fill(color);
        result.pixels.importImage(img);
    }
    return result;
}
Layer row(Document &doc, QColor color, int depth = 0) {
    Layer layer{doc.nextId++, "Layer", true, false, {doc.blankDrawing(0,Frames)}};
    layer.stack.depth = depth;
    layer.drawings[0].artwork = {art(doc.size,color)};
    return layer;
}
Layer folder(Document &doc, int depth = 0) {
    Layer group{doc.nextId++, "Folder", true, false, {}};
    group.stack = {depth, true, false, false, Blend::PassThrough};
    return group;
}

void blends() {
    for (bool rows : {false,true}) for (auto mode : {Blend::Multiply, Blend::Screen}) {
        for (bool opaque : {true,false}) {
            auto doc = Document::create(false, {4,4});
            QColor src(100,200,60,opaque ? 255 : 128), dst(40,150,240,opaque ? 255 : 102);
            if (rows) {
                doc.layers = {row(doc,src),row(doc,dst)};
                doc.layers[0].stack.blend = mode;
            } else {
                auto &arts = doc.layers[0].drawings[0].artwork;
                arts = {art(doc.size,src),art(doc.size,dst)};
                arts[0].stack.blend = mode;
            }
            CHECK(doc.valid());
            const auto expected = doc.image(0);
            const auto pixel = expected.pixel(0,0);
            const double a = src.alphaF(), b = dst.alphaF();
            auto channel = [&](double x, double y) {
                const double mixed = mode == Blend::Multiply ? x*y : x+y-x*y;
                return qRound(255*((1-b)*a*x + (1-a)*b*y + a*b*mixed));
            };
            CHECK(std::abs(qRed(pixel)-channel(src.redF(),dst.redF()))<=2);
            CHECK(std::abs(qBlue(pixel)-channel(src.blueF(),dst.blueF()))<=2);
            CHECK(std::abs(qGreen(pixel)-channel(src.greenF(),dst.greenF()))<=2);
            CHECK(std::abs(qAlpha(pixel)-qRound(255*(a+b-a*b)))<=1);

            if (rows) {
                doc.layers[0].stack.depth = 1;
                doc.layers.prepend(folder(doc));
            } else {
                auto &arts = doc.layers[0].drawings[0].artwork;
                auto group = art(doc.size,{});
                group.stack = {0,true,false,false,Blend::PassThrough};
                arts[0].stack.depth = 1;
                arts.prepend(group);
            }
            CHECK(doc.valid() && doc.image(0) == expected);
            auto &header = rows ? doc.layers[0].stack : doc.layers[0].drawings[0].artwork[0].stack;
            header.collapsed = true;
            CHECK(doc.image(0) == expected);
            header.blend = Blend::Normal;
            CHECK(doc.image(0) != expected);
        }
    }
    // Overlap must fade once, whether isolated or passed through.
    auto doc = Document::create(false,{5,4});
    doc.layers = {folder(doc),row(doc,Qt::red,1),row(doc,Qt::green,1)};
    doc.layers[0].opacity = .5;
    for (auto blend : {Blend::Normal, Blend::PassThrough}) {
        doc.layers[0].stack.blend = blend;
        const auto c = doc.image(0).pixel(0,0);
        CHECK(qGreen(c)==0 && std::abs(qRed(c)-128)<=1 && qRed(c)==qAlpha(c));
    }
}
void masks() {
    auto doc = Document::create(false, {271,6});
    doc.layers = {folder(doc),row(doc,Qt::red,1),row(doc,Qt::blue),folder(doc),row(doc,{},1)};
    auto &rows = doc.layers;
    rows[0].stack.clipped = rows[2].stack.clipped = true;
    rows[3].stack.mask = Mask::Hide;
    QImage matte(doc.size,QImage::Format_ARGB32_Premultiplied);
    matte.fill(Qt::transparent);
    matte.setPixelColor(255,0,QColor(0,255,0,128));
    matte.setPixelColor(256,0,Qt::green);
    rows[4].drawings[0].artwork[0].pixels.importImage(matte);
    CHECK(rows[4].split(2,doc.nextId++));
    rows[4].drawings[1].artwork[0].pixels.tiles.clear();
    CHECK(doc.valid());
    auto image = doc.image(0);
    CHECK(image.pixel(255,0)==qRgba(128,0,0,128) && image.pixelColor(256,0)==Qt::red);
    CHECK(!image.pixel(0,0) && !doc.image(2).pixel(256,0));
    rows[0].visible = false;
    CHECK(doc.image(1).pixelColor(256,0)==Qt::blue);
    rows[2].visible = false;
    CHECK(!doc.image(1).pixel(256,0));
    rows[3].stack.mask = Mask::Show;
    CHECK(doc.image(1).pixelColor(256,0)==Qt::green);
    rows[2].visible = true;
    CHECK(doc.image(0).pixel(255,0)==qRgba(0,0,128,128));
    rows[3].stack.mask = Mask::Invert;
    CHECK(!doc.image(0).pixel(256,0) && doc.image(2).pixelColor(256,0)==Qt::blue);
    CHECK(doc.image(0).pixel(255,0)==qRgba(0,0,127,127));
    rows[3].visible = false;
    CHECK(!doc.image(2).pixel(0,0) && !doc.image(0).pixel(255,0));

    auto &arts = rows[2].drawings[0].artwork;
    rows[2].stack.clipped = false;
    arts.append(art(doc.size,{}));
    arts[0].stack.clipped = true;
    arts[1].stack.mask = Mask::Hide;
    arts[1].pixels.importImage(matte);
    CHECK(doc.valid() && doc.image(0).pixel(255,0)==qRgba(0,0,128,128));
    CHECK(doc.addScene("Alternate",true));
    doc.layers[2].drawings[0].artwork[1].stack.mask = Mask::Invert;
    CHECK(doc.image(0).pixel(255,0)==qRgba(0,0,127,127));
    QTemporaryDir out;
    CHECK(out.isValid());
    Project p{doc,{},0};
    QString error;
    CHECK(save(out.path(),p,error));
    auto loaded = load(out.path(),error);
    CHECK(loaded && !loaded->legacy && loaded->doc.image(0)==doc.image(0));
    CHECK(loaded->doc.switchScene(0) && loaded->doc.image(0).pixel(255,0)==qRgba(0,0,128,128));
    CHECK(loaded->doc.layers[3].stack.mask==Mask::Invert && loaded->doc.layers[0].stack.clipped);
    auto bad = doc;
    bad.layers[0].stack.depth = 1;
    CHECK(!bad.valid());
    bad = doc;
    bad.layers[1].stack.blend = Blend::PassThrough;
    CHECK(!bad.valid());
    bad = doc;
    bad.layers[1].stack.group = true;
    CHECK(!bad.valid());
    bad = doc;
    bad.layers[2].drawings[0].artwork[1].stack.depth = 1;
    CHECK(!bad.valid());
    bad = doc;
    bad.layers[2].stack.mask = Mask(5);
    CHECK(!bad.valid());
}

void clippedTiles() {
    // A physical damage region in a high-DPI backing store should reduce
    // the amount of work even when the painter clip is the entire paper.
    QImage backing(1200,900,QImage::Format_ARGB32_Premultiplied);
    backing.setDevicePixelRatio(1.5);
    QPainter p(&backing);
    p.translate(50,30);
    p.scale(2,2);
    p.setClipRect(QRect(0,0,2048,2048));
    p.paintEngine()->setSystemClip(QRect(375,345,30,15));
    const auto bounds=compositorBounds(p,{2048,2048});
    CHECK(bounds.contains(QRect(100,100,10,5)));
    CHECK(bounds.width()<=14 && bounds.height()<=9);
    p.paintEngine()->setSystemClip({});
    p.end();

    // Compare with drawing every precomposited tile. Exercise both the
    // sparse drawing path and the masked layer stack across tile seams.
    auto doc=Document::create(false,{785,523});
    doc.layers={row(doc,QColor(19,81,155,183)),row(doc,QColor(90,158,24,232))};
    doc.layers[0].stack.clipped=true;
    auto &surface=doc.layers[0].drawings[0].artwork[0].pixels;
    surface.tiles.remove(1);
    surface.tiles[6].fill(QColor(208,32,47,145));
    const auto full=doc.image(0);
    for (const auto ratio:{1.,1.5,2.}) for (const auto flip:{false,true}) {
        for (const auto stack:{false,true}) {
            auto paint=[&](bool allTiles) {
                QImage image(310,243,QImage::Format_ARGB32_Premultiplied);
                image.fill(Qt::transparent);
                image.setDevicePixelRatio(ratio);
                QPainter brush(&image);
                brush.setRenderHint(QPainter::SmoothPixmapTransform);
                brush.translate(110,94);
                brush.rotate(flip ? 37 : 0);
                brush.scale(flip ? -1.625 : 1.625,1.625);
                brush.translate(-512,-256);
                brush.setClipRect(QRect({},doc.size));
                if (allTiles) {
                    for (int i=0;i<surface.tileCount();++i) {
                        const auto rect=surface.tileRect(i);
                        brush.drawImage(rect.topLeft(),stack ? full.copy(rect) : surface.tiles.value(i));
                    }
                } else if (stack) doc.renderStage(brush,0);
                else surface.composite(brush);
                brush.end();
                return image;
            };
            CHECK(paint(true)==paint(false));
        }
    }
}

void fractionalPans() {
    // A one-line request follows the general sampler. Its result must
    // match the contiguous translation span, including transparent edges.
    for (const auto format:{QImage::Format_Alpha8,QImage::Format_ARGB32_Premultiplied}) {
        QImage source(257,11,format);
        for (int y=0;y<source.height();++y)
            for (int x=0;x<source.width();++x)
                source.setPixelColor(x,y,QColor(x%256,y*19,255-x%256,(x+y*37)%256));
        const QPoint origin(511,-19);
        const QRect target(origin-QPoint(8,4),QSize(288,22));
        for (double dx:{-10.33,-.5,std::nextafter(1./512.,0.),.25,2.75,47.1}) {
            const auto matrix=QTransform::fromTranslate(dx,-1.625);
            const auto full=mappedImage(source,origin,target,matrix,true);
            for (int y=0;y<target.height();++y) {
                const QRect line(target.x(),target.y()+y,target.width(),1);
                CHECK(full.copy(0,y,target.width(),1)==mappedImage(source,origin,line,matrix,true));
            }
        }
    }
}

void locks() {
    Session s;
    auto &doc = s.project.doc;
    doc = Document::create(false,{100,50});
    doc.layers = {folder(doc),folder(doc,1),row(doc,Qt::red,2)};
    auto &layers = doc.layers;
    auto &items = layers[2].drawings[0].artwork;
    items[0].stack.depth = 1;
    auto group = art(doc.size, {});
    group.stack.group = true;
    items.prepend(group);
    CHECK(doc.valid());
    s.select({2,5,1});
    layers[0].locked = true;
    CHECK(!s.startStroke() && !s.edit(ExposureEdit::Split) && !s.addRow("Test"));
    layers[0].locked = false;
    layers[1].visible = false;
    CHECK(!s.startStroke() && evaluate(doc,5).isEmpty());
    layers[1].visible = true;
    items[0].locked = true;
    CHECK(!s.startStroke() && !s.edit(ExposureEdit::Clear));
    items[0].locked = false;
    CHECK(!s.dirty() && s.blocked().isEmpty());
    layers[1].stack.collapsed = true;
    s.select(s.target);
    CHECK(s.target.row==1 && !s.startStroke() && !s.edit(ExposureEdit::Add));
    s.select({0,0,0});
    CHECK(s.addRow("New row") && s.target.row==1 && s.row().stack.depth==1);
    CHECK(s.history(true) && s.project.doc.layers.size()==3);
}
}
int main(int argc, char **argv) {
    QCoreApplication app(argc,argv);
    try {
        blends();
        masks();
        clippedTiles();
        fractionalPans();
        locks();
        std::cout << "Stack rendering, clips, migration and locks passed\n";
        return 0;
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
