#include "preview_cache.h"
#include "psd_document.h"
#include "puppet_render.h"
#include <QColorSpace>
#include <iostream>
#include <stdexcept>

using namespace cel;
namespace {
#define CHECK(expr) do { if (!(expr)) throw std::runtime_error("Line "+std::to_string(__LINE__)+" " #expr); } while (false)
Artwork &art(Document &doc) {return doc.layers[0].drawings[0].artwork[0];}
Document shot() {
    auto doc=Document::create(false,{480,168},24,"Puppet playback",24);
    QImage texture(doc.size,QImage::Format_ARGB32_Premultiplied);
    texture.fill(0);
    QPainter paint(&texture);
    paint.fillRect(54,66,62,20,Qt::green);
    paint.fillRect(102,72,8,8,Qt::red);
    paint.end();
    auto &source=art(doc);
    source.pixels.importImage(texture);
    auto &puppet=source.puppet.emplace();
    PuppetPinTrack pin;
    pin.rest={70,76};
    pin.x.base=70;
    pin.y.base=76;
    pin.x.keys={{0,{70}},{8,{342}}};
    pin.rotation.keys={{8,{0}},{16,{90}}};
    puppet.pins.append(pin);
    CHECK(doc.valid());
    return doc;
}

QImage playback(PreviewCache &cache,const Document &doc,int frame,int revision=1,int stroke=-1) {
    QImage image(doc.size,QImage::Format_ARGB32_Premultiplied);
    image.setColorSpace(QColorSpace::SRgb);
    image.fill(0);
    QPainter painter(&image);
    cache.render(painter,doc,frame,revision,false,true,stroke<0,stroke);
    painter.end();
    return image;
}

void heldDrawing() {
    auto doc=shot();
    const auto original=art(doc).pixels.tiles;
    const auto first=doc.image(0);
    CHECK(first.pixelColor(106,76)==Qt::red);
    CHECK(doc.image(4).pixelColor(242,76)==Qt::red);
    CHECK(doc.image(8).pixelColor(378,76)==Qt::red);
    const auto rotated=doc.image(16);
    CHECK(rotated.pixelColor(342,112)==Qt::red && !rotated.pixel(378,76));
    CHECK(doc.image(23)==rotated && doc.image(0)==first && art(doc).pixels.tiles==original);
    const auto psd=psdFrame(doc,16);
    CHECK(psd.composite==rotated && psd.layers.size()==1);
    const auto &ink=psd.layers.first();
    CHECK(ink.image.pixelColor(QPoint(342,112)-ink.offset)==Qt::red);

    PreviewCache cache;
    for (int f:{0,4,8,12,16,12,4,0}) CHECK(playback(cache,doc,f)==doc.image(f));
    CHECK(cache.pages()==5);
    auto &key=art(doc).puppet->pins[0].x.keys[0];
    key.ease=Ease::Custom;
    key.curve={.15,.8,.3,1.};
    const auto eased=playback(cache,doc,4,2);
    CHECK(eased==doc.image(4) && !eased.pixel(242,76));
    CHECK(eased.pixelColor(qRound(106+272*key.curve.value(.5)),76)==Qt::red);
    CHECK(art(doc).pixels.tiles==original);

    // A new raster revision shares the same pin positions. The lift must
    // reflect the new texture; a second render of the old copy stays red.
    auto changed=doc;
    QPainter(&art(changed).pixels.tiles[0]).fillRect(102,72,8,8,Qt::blue);
    CHECK(changed.image(8).pixelColor(378,76)==Qt::blue);
    CHECK(doc.image(8).pixelColor(378,76)==Qt::red);
}

void selection() {
    auto doc=shot();
    auto &puppet=*art(doc).puppet;
    puppet.grid=PuppetGrid::Rectangles;
    puppet.mask=QImage(doc.size,QImage::Format_Alpha8);
    puppet.mask.fill(0);
    QPainter(&puppet.mask).fillRect(64,60,60,36,Qt::white);
    const auto moved=doc.image(8);
    CHECK(moved.pixelColor(56,70)==Qt::green && !moved.pixel(70,70));
    CHECK(moved.pixelColor(378,76)==Qt::red);
    // Moving the selected ink completely offscreen must never bring the
    // original pixels back. The portion outside the mask stays on the stage.
    puppet.pins[0].x.keys[8].value=800;
    const auto gone=doc.image(8);
    CHECK(gone.pixelColor(56,70)==Qt::green && !gone.pixel(106,76) && !gone.pixel(378,76));
    CHECK(doc.image(0).pixelColor(106,76)==Qt::red);
    puppet.pins[0].x.keys[8].value=342;
    puppet.mask.fill(255);
    CHECK(!doc.image(8).pixel(56,70));
}

void nestedPlayback() {
    const auto original=shot();
    auto grouped=original;
    Layer group{grouped.nextId++,"Loop",true,false,{}};
    group.stack.group=true;
    group.playback=GroupPlayback{0,9,0,Playback::Loop};
    grouped.layers[0].stack.depth=1;
    grouped.layers.prepend(group);
    CHECK(grouped.valid() && grouped.image(13)==original.image(4));
    grouped.symbols.append({"arm",original,original.size,original.fps});
    auto &child=grouped.layers[1];
    child.drawings.clear();
    child.instance.source="arm";
    child.instance.mode=Playback::Once;
    CHECK(grouped.valid());
    for (int f:{0,4,8,9,10,13,21}) CHECK(grouped.image(f)==original.image(f%9));

    // Only the active drawing is warped. An adjacent hold can share exactly
    // the same source tiles and use no pins at all.
    auto split=original;
    CHECK(split.layers[0].split(10,split.nextId++));
    split.layers[0].drawings[1].artwork[0].puppet.reset();
    CHECK(split.image(9)==original.image(9) && split.image(10)==original.image(0));
}

void repaintedSource() {
    auto doc=shot();
    const auto &rig=*art(doc).puppet;
    auto &pixels=art(doc).pixels;
    // Trim past the original anchor, leaving its track and the tip of
    // the sleeve intact. A regular alpha mesh no longer contains the pin.
    QPainter painter(&pixels.tiles[0]);
    painter.setCompositionMode(QPainter::CompositionMode_Clear);
    painter.fillRect(0,0,76,168,Qt::white);
    painter.end();
    const auto lift=PixelLift::fromSurface(pixels,{});
    CHECK(lift);
    const auto &clip=lift->clip;
    const auto origin=clip.bounds.topLeft()-QPoint(1,1);
    const auto pins=puppetPose(rig,8);
    CHECK(solvePuppet(clip.pixels,origin,rig.grid,rig.density,rig.expansion,pins).mesh.triangles.isEmpty());
    const auto mesh=solveAnimatedPuppet(clip.pixels,origin,rig.grid,rig.density,rig.expansion,pins);
    CHECK(mesh.anchors.size()==1 && mesh.posed.at(mesh.anchors[0])==pins[0].position);
    const auto pose=doc.image(8);
    CHECK(pose.pixelColor(378,76)==Qt::red && !pose.pixel(342,76) && !pose.pixel(106,76));
    CHECK(!doc.image(0).pixel(70,76));
}

void compositing() {
    auto doc=shot();
    const auto posed=doc.image(16);
    auto baked=doc;
    art(baked).puppet.reset();
    art(baked).pixels.importImage(posed);
    // Motion, mesh rig texture capture and filters must sample the posed
    // layer exactly once, including the previously empty second tile.
    for (auto *d:{&doc,&baked}) d->layers[0].motion.tracks[PositionX].base=21;
    CHECK(doc.image(16)==baked.image(16) && doc.image(16).pixelColor(363,112)==Qt::red);
    for (auto *d:{&doc,&baked}) d->layers[0].mesh=gridMesh(QRectF({},d->size),4,3);
    CHECK(doc.image(16)==baked.image(16) && doc.image(16).pixelColor(363,112)==Qt::red);
    for (auto *d:{&doc,&baked}) {
        d->layers[0].mesh.reset();
        d->layers[0].motion={};
        d->layers[0].effects.append(makeEffect(Fx::Blur));
        d->layers.prepend(Layer{d->nextId++,"Foreground",true,false,{d->blankDrawing(0,24)}});
    }
    PreviewCache cache;
    const auto start=playback(cache,doc,0,1,0);
    CHECK(cache.filters()==1);
    cache.seekBackdrop(doc,16,1,0);
    CHECK(cache.filters()==0);
    const auto blurred=playback(cache,doc,16,1,0);
    CHECK(blurred!=start && blurred==baked.image(16) && blurred==doc.stageImage(16));
}
}

int main() {
    try {
        heldDrawing();
        selection();
        nestedPlayback();
        repaintedSource();
        compositing();
        std::cout<<"Puppet playback, selection, compositor and cache checks passed\n";
    } catch (const std::exception &error) {
        std::cerr<<error.what()<<'\n';
        return 1;
    }
}
