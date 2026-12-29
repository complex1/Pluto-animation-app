#include "canvas.h"
#include "composite.h"
#include "image_sequence.h"
#include <QDir>
#include <QTemporaryDir>
#include <QApplication>
#include <QMouseEvent>
#include <QPaintEngine>
#include <array>
#include <iostream>
#include <stdexcept>

using namespace cel;
namespace {
#define CHECK(expr) do { if (!(expr)) throw std::runtime_error("Line " + std::to_string(__LINE__) + " " #expr); } while (false)

struct Shot {
    Session s{Project{Document::create(false,{480,300},24,"Walk",24),{},0},{0,7,0},{},{},{},{}};
    Document &doc=s.project.doc;
    Canvas c{s};

    Shot() {
        doc.background=Qt::white;
        doc.layers[0].drawings.clear();
        for (auto [first,end,x]:{std::array{0,2,50},{2,6,110},{6,10,180},
                                  {10,15,240},{15,20,304},{22,24,370}}) {
            auto drawing=doc.blankDrawing(first,end);
            QImage mark(doc.size,QImage::Format_ARGB32_Premultiplied);
            mark.fill(Qt::transparent);
            QPainter(&mark).fillRect(QRect(x-9,110,18,20),Qt::red);
            drawing.artwork[0].pixels.importImage(mark);
            doc.layers[0].drawings.append(drawing);
        }
        CHECK(doc.valid());
        c.resize(528,344);
        c.prepare=c.changed=c.monitor=[]{};
        c.previous={Qt::blue,2,1.};
        c.next={Qt::green,3,1.};
    }
    QImage render() {
        QImage image(c.size(),QImage::Format_ARGB32_Premultiplied);
        c.render(&image);
        return image;
    }
    QColor at(int x,int y=120) {
        return render().pixelColor(c.sceneTransform().map(QPoint(x,y)));
    }
    void click(int x,int y=120) {
        const auto p=c.sceneTransform().map(QPointF(x,y));
        for (auto type:{QEvent::MouseButtonPress,QEvent::MouseButtonRelease}) {
            QMouseEvent e(type,p,p,p,Qt::LeftButton,type==QEvent::MouseButtonPress ?
                          Qt::LeftButton : Qt::NoButton, Qt::NoModifier);
            QApplication::sendEvent(&c,&e);
        }
    }
};

void samples() {
    Shot f;
    // Reference navigation remains usable with the overlay switched off.
    CHECK(!f.c.onion && f.c.onionRow()==0);
    CHECK(f.c.onionFrames(-1)==QVector<int>({5,1}));
    CHECK(f.c.onionFrames(1)==QVector<int>({10,15,22}));
    f.c.frameMode=true;
    CHECK(f.c.onionFrames(-1)==QVector<int>({6,5}));
    CHECK(f.c.onionFrames(1)==QVector<int>({8,9,10}));
    f.s.select({0,19});
    CHECK(f.c.onionFrames(1)==QVector<int>({22})); // Two blank frame slots.
    f.c.next.count=2;
    CHECK(f.c.onionFrames(1).isEmpty());
    f.s.select({0,7});
    f.c.frameMode=false;
    f.c.onions.before.pinned=2;
    f.c.onions.after.pinned=15;
    CHECK(f.c.onionFrames(-1)==QVector<int>({2,1}));
    CHECK(f.c.onionFrames(1)==QVector<int>({15,22}));
    f.c.onions.before.pinned=6; // Inside the current drawing's hold.
    CHECK(f.c.onionFrames(-1)==QVector<int>({6,5}));
    f.c.onions.before.pinned=9; // Wrong side of the playhead.
    CHECK(f.c.onionFrames(-1)==QVector<int>({5,1}));
    f.c.next.count=0;
    CHECK(f.c.onionFrames(1).isEmpty());
    f.c.frameMode=true;
    f.c.previous.count=100;
    f.s.select({0,18});
    CHECK(f.c.onionFrames(-1).size()==8);
}

void wrapAndPlacement() {
    Shot f;
    f.c.onion=true;
    f.c.onions.wrap=true;
    f.c.onions.first=6;
    f.c.onions.last=18;
    f.s.select({0,6});
    CHECK(f.c.onionFrames(-1)==QVector<int>({18,14}));
    f.c.frameMode=true;
    f.c.onions.last=7;
    CHECK(f.c.onionFrames(-1)==QVector<int>({7}));
    CHECK(f.at(180)==Qt::green);
    f.c.onions.behind=true;
    CHECK(f.at(180)==Qt::red);
    f.c.frameMode=false;
    f.c.onions.wrap=false;
    const int id=f.doc.layers.first().id;
    f.doc.layers.prepend({f.doc.nextId++,"Empty",true,false,{f.doc.blankDrawing(0,24)}});
    CHECK(f.at(110)==Qt::white);
    f.c.onions.extraLayers.insert(id);
    CHECK(f.at(110)==Qt::blue);
    f.doc.layers[1].visible=false;
    CHECK(f.at(110)==Qt::white);
}

void rendering() {
    Shot f;
    f.c.onion=true;
    const auto clean=f.doc.image(7);
    CHECK(f.at(110)==Qt::blue && f.at(240)==Qt::green);
    const auto faded=f.at(50);
    CHECK(faded.blue()==255 && qAbs(faded.red()-127)<=1);
    f.c.onions.fade=false;
    CHECK(f.at(50)==Qt::blue && f.at(370)==Qt::green);
    f.c.onions.original=true;
    CHECK(f.at(110)==Qt::red && f.at(240)==Qt::red);
    f.c.onions.original=false;
    f.c.onions.before.registration.translate(0,45);
    f.c.onions.after.registration.translate(0,-45);
    CHECK(f.at(110)==Qt::white && f.at(110,165)==Qt::blue);
    CHECK(f.at(240)==Qt::white && f.at(240,75)==Qt::green);
    CHECK(f.at(50)==Qt::blue && f.at(304)==Qt::green); // Only the nearest move.
    f.c.onions.after.pinned=15;
    CHECK(f.at(304,75)==Qt::green && f.at(240,75)==Qt::white);
    CHECK(f.doc.image(7)==clean && f.s.before.isEmpty());
    f.c.tool=Tool::Picker;
    f.click(110,165);
    CHECK(f.c.color==Qt::white); // Pick the underlying paint through the guide.
    f.c.playing=true;
    CHECK(f.at(110,165)==Qt::white);
}

void sourceAndFlip() {
    Shot f;
    const int id=f.doc.layers[0].id;
    Layer ink{f.doc.nextId++,"Ink",true,false,{f.doc.blankDrawing(0,24)}};
    f.doc.layers.prepend(ink);
    f.c.onion=true;
    CHECK(f.c.onionFrames(-1).isEmpty());
    f.c.onions.layerId=id;
    CHECK(f.c.onionRow()==1 && f.at(110)==Qt::blue);
    f.doc.layers.swapItemsAt(0,1);
    f.s.select({1,7});
    CHECK(f.c.onionRow()==0 && f.at(110)==Qt::blue);
    f.doc.layers[0].visible=false;
    CHECK(f.c.onionRow()==-1 && f.at(110)==Qt::white);
    f.doc.layers[0].visible=true;
    f.c.onions.before.registration.translate(0,40);
    f.c.onions.flipFrame=5;
    f.doc.spacing.paths.append({0,23,{{90,120},{360,120}},{{5,0,SpacingKind::Key}}});
    CHECK(f.at(110)==Qt::red && f.at(180)==Qt::white && f.at(240)==Qt::white);
    f.click(320);
    CHECK(!f.s.dirty() && f.s.target.frame==7);
    f.c.onions.flipFrame=-1;
    CHECK(f.at(110,160)==Qt::blue);
    f.doc.layers.removeFirst();
    f.s.select({0,7});
    CHECK(f.c.onionRow()==-1 && f.c.onionFrames(-1).isEmpty());
}

void registrationAndZoom() {
    Shot f;
    f.c.onion=true;
    f.c.previous.count=1;
    f.c.next.count=0;
    f.doc.layers[0].motion.tracks[PositionX].base=40;
    const auto original=f.doc.image(5);
    auto &view=f.c.onions.before.registration;
    view.translate(330,165);
    view.rotate(90);
    view.scale(2,2);
    view.translate(-150,-120);
    // Registration transforms the evaluated position, after layer motion.
    CHECK(f.at(150)==Qt::white && f.at(330,165)==Qt::blue);
    CHECK(f.at(346,165)==Qt::blue && f.at(355,165)==Qt::white);
    f.c.zoomBy(1.5,f.c.sceneTransform().map(QPointF(330,165)));
    f.c.flip(true);
    CHECK(f.at(330,165)==Qt::blue);
    CHECK(f.doc.image(5)==original && !f.s.dirty());
}

void strokeDamage() {
    Shot f;
    int local=0,full=0;
    f.c.changed=[&]{++full;};
    f.c.pixelsChanged=[&]{++local;};
    f.c.onion=true;
    f.click(250);
    CHECK(local==2 && full==0);
    // A registration can project a held copy of the same drawing elsewhere.
    f.c.onions.before.pinned=6;
    f.c.onions.before.registration.translate(12,24);
    f.click(260);
    CHECK(local==2 && full==2);
    f.c.onions={};
    f.doc.layers.first().effects.append(makeEffect(Fx::Shadow));
    f.click(270);
    CHECK(local==2 && full==4);
    f.doc.layers.first().effects.clear();
    f.s.select({0,20});
    CHECK(!f.s.drawing());
    f.click(280);
    CHECK(f.s.drawing() && full==5 && local==3);
}

void dirtyRepaint() {
    // A small physical update inside a zoomed-out HD stage must stay
    // local even when the widget's logical clip covers the whole paper.
    const QSize stage(1920,1080);
    QImage backing(1024,768,QImage::Format_ARGB32_Premultiplied);
    backing.setDevicePixelRatio(2);
    QPainter p(&backing);
    p.translate(20,16);
    p.scale(.25,.25);
    p.setClipRect(QRect({},stage));
    p.paintEngine()->setSystemClip(QRect(280,220,12,8));
    const auto damage=compositorBounds(p,stage);
    CHECK(damage.contains(QRect(480,376,24,16)));
    CHECK(damage.width()<=28 && damage.height()<=20);
    p.paintEngine()->setSystemClip(QRect(0,0,8,8));
    CHECK(compositorBounds(p,stage).isEmpty());
    p.paintEngine()->setSystemClip({});
    p.end();

    // Shift both references over the x=256 tile seam, then repaint a
    // narrow strip through their edges in a rotated, mirrored view.
    Shot f;
    f.c.onion=true;
    f.c.previous.count=f.c.next.count=1;
    f.c.onions.before.registration.translate(145,8);
    f.c.onions.after.registration.translate(22,8);
    f.c.rotate(90);
    f.c.flip(true);
    f.c.setViewScale(1.5);
    const auto center=f.c.sceneTransform().map(QPoint(255,128));
    const QRect dirty(center-QPoint(6,18),QSize(13,42));
    for (const bool blur:{false,true}) {
        if (blur) f.doc.layers[0].effects.append(makeEffect(Fx::Blur));
        for (const int ratio:{1,2}) {
            QImage full(f.c.size()*ratio,QImage::Format_ARGB32_Premultiplied);
            full.setDevicePixelRatio(ratio);
            f.c.render(&full);
            QImage patch(full.size(),full.format());
            patch.setDevicePixelRatio(ratio);
            patch.fill(Qt::transparent);
            f.c.render(&patch,dirty.topLeft(),QRegion(dirty));
            const QRect pixels(dirty.topLeft()*ratio,dirty.size()*ratio);
            CHECK(full.pixelColor(center*ratio)!=Qt::white);
            // With a blur, Qt's smooth raster blend rounds a few edge pixels
            // differently in narrow spans even with a full-sized source.
            // Unfiltered marks must match exactly at both device scales.
            const int tolerance=blur ? 1 : 0;
            for (int y=pixels.top();y<=pixels.bottom();++y)
                for (int x=pixels.left();x<=pixels.right();++x) {
                    const auto a=patch.pixelColor(x,y),b=full.pixelColor(x,y);
                    CHECK(a.alpha()==b.alpha());
                    CHECK(std::abs(a.red()-b.red())<=tolerance);
                    CHECK(std::abs(a.green()-b.green())<=tolerance);
                    CHECK(std::abs(a.blue()-b.blue())<=tolerance);
                }
            CHECK(patch.pixelColor(pixels.topLeft()-QPoint(1,0))==Qt::transparent);
        }
    }
}

void exportIsolation() {
    Shot f;
    QTemporaryDir folder;
    CHECK(folder.isValid());
    const auto baseline=f.doc;
    f.c.onion=true;
    f.c.onions.before.pinned=2;
    f.c.onions.before.registration.translate(66,42);
    f.c.onions.after.registration.translate(-30,-12);
    CHECK(f.at(176,162)==Qt::blue && f.at(210,108)==Qt::green);
    ImageOptions opt;
    opt.directory=folder.path();opt.prefix="Clean";
    opt.first=1;opt.last=f.doc.length;opt.size=f.doc.outputSize();
    CHECK(writeImageSequence(f.doc,opt).status==SequenceStatus::Completed);
    const QDir output(folder.filePath(opt.prefix));
    const auto files=output.entryList({"*.png"},QDir::Files,QDir::Name);
    CHECK(files.size()==baseline.length);
    for (int i=0;i<files.size();++i) {
        const auto png=QImage(output.filePath(files[i]));
        CHECK(png.convertToFormat(QImage::Format_RGBA8888)==baseline.image(i).convertToFormat(QImage::Format_RGBA8888));
    }
    std::cout<<"All 24 exported PNGs matched the original frames pixel for pixel with both onion skins shifted.\n";
}

void groups() {
    Shot f;
    Layer group{f.doc.nextId++,"Repeat",true,false,{}};
    group.stack.group=true;
    group.playback=GroupPlayback{2,10,18,Playback::Loop};
    group.motion.tracks[PositionX].base=20;
    f.doc.layers[0].stack.depth=1;
    f.doc.layers.prepend(group);
    CHECK(f.doc.valid());
    f.s.select({1,11});
    CHECK(f.c.onionFrames(-1)==QVector<int>({9,5}));
    CHECK(f.c.onionFrames(1)==QVector<int>({14}));
    f.c.onion=true;
    f.c.onions.before.registration.translate(200,0);
    CHECK(f.at(400)==Qt::blue);
    f.s.select({1,21});
    CHECK(f.c.onionFrames(-1)==QVector<int>({17,13}));
    f.s.select({1,0});
    CHECK(f.c.onionFrames(1)==QVector<int>({2,6,10}));
}
}

int main(int argc,char **argv) {
    QApplication app(argc,argv);
    try {
        samples();wrapAndPlacement();rendering();sourceAndFlip();registrationAndZoom();strokeDamage();dirtyRepaint();groups();exportIsolation();
        std::cout<<"Onion reference lookup, projection, registration, quick flip and isolation passed.\n";
    } catch (const std::exception &error) {
        std::cerr<<error.what()<<'\n';return 1;
    }
}
