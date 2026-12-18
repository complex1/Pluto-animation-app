#include "paint.h"

#include <QCoreApplication>
#include <cmath>
#include <iostream>
#include <limits>
#include <stdexcept>

using namespace cel;

namespace {
#define CHECK(ok) do { if (!(ok)) throw std::runtime_error("Line " + std::to_string(__LINE__) + " " #ok); } while (false)

Layer group(Document &doc, int depth = 0) {
    Layer layer{doc.nextId++, "Group", true, false, {}};
    layer.stack = {depth, true};
    return layer;
}

Layer ink(Document &doc, QRect rect, QColor color, int depth = 0) {
    Layer layer{doc.nextId++, "Ink", true, false, {doc.blankDrawing(0,Frames)}};
    layer.stack.depth = depth;
    QImage page(doc.size,QImage::Format_ARGB32_Premultiplied);
    page.fill(Qt::transparent);
    QPainter p(&page);
    p.fillRect(rect,color);
    p.end();
    layer.drawings[0].artwork[0].pixels.importImage(page);
    return layer;
}

void authoring() {
    Motion m;
    CHECK(m.empty() && !m.keyed() && m.valid());
    CHECK(m.pivot({101,51},10)==QPointF(50.5,25.5));
    CHECK(m.matrix({101,51},10).isIdentity());
    for (int i=0; i<ChannelCount; ++i) {
        CHECK(!channelName(i).isEmpty());
        CHECK(m.value(i,20)==(i==ScaleX || i==ScaleY || i==Opacity ? 100 : 0));
    }

    // A plain edit changes the base. The first auto key can preserve this
    // value at frame zero or create a single key at the playhead.
    CHECK(m.setValue(PositionX,5,6,false,true) && !m.keyed() && !m.empty());
    CHECK(m.setValue(PositionX,10,26,true,true));
    const auto &x = m.tracks[PositionX].keys;
    CHECK(x.size()==2 && x.contains(0) && x.contains(10));
    CHECK(m.value(PositionX,0)==6 && m.value(PositionX,5)==16);
    CHECK(m.setValue(PositionY,10,-30,true,false));
    CHECK(m.tracks[PositionY].keys.size()==1 && m.value(PositionY,0)==-30);
    CHECK(m.setValue(Rotation,0,45,true,true) && m.tracks[Rotation].keys.size()==1);

    // Auto off updates a lone key, but an animated track stays animated.
    CHECK(m.setValue(PositionY,14,-20,false,true));
    CHECK(m.tracks[PositionY].keys.size()==1 && m.tracks[PositionY].keys.firstKey()==10);
    CHECK(m.deleteKey(PositionY,10) && m.value(PositionY,3)==-20);
    CHECK(!m.setValue(PositionX,5,16,false,false));
    CHECK(m.setValue(PositionX,5,20,false,false));
    CHECK(x.size()==3 && x[5].value==20 && x[10].value==26 && x[0].value==6);
    CHECK(m.setValue(PositionX,5,-8,false,false) && x.size()==3 && x[5].value==-8);
    CHECK(!m.setKey(PositionX,5) && !m.setKey(PositionX,MaxFrames));
    CHECK(!m.setValue(-1,0,0,true,false) && !m.deleteKey(ChannelCount,1));
    CHECK(!m.setValue(Opacity,1,101,true,true));
    CHECK(!m.setValue(PivotY,1,std::numeric_limits<double>::quiet_NaN(),true,true) && m.valid());
    auto bad = m;
    bad.tracks[ScaleX].keys[0].step = 0;
    CHECK(!bad.valid());
    bad = m;
    bad.tracks[PositionY].keys[0].ease = Ease::Count;
    CHECK(!bad.valid());
    bad = m;
    bad.tracks[Rotation].keys[MaxFrames] = {10};
    CHECK(!bad.valid());
}

void interpolation() {
    Motion m;
    auto &keys = m.tracks[PositionX].keys;
    keys = {{3,{10,Ease::EaseIn,2}},{13,{110,Ease::Hold}},{19,{-5}}};
    CHECK(m.value(PositionX,0)==10 && m.value(PositionX,3)==10);
    CHECK(qFuzzyCompare(m.value(PositionX,7),26.) && m.value(PositionX,7)==m.value(PositionX,8));
    CHECK(m.value(PositionX,13)==110 && m.value(PositionX,18)==110);
    CHECK(m.value(PositionX,19)==-5 && m.value(PositionX,Frames-1)==-5);
    CHECK(m.setKey(PositionX,8));
    CHECK(qFuzzyCompare(keys[8].value,26.) && keys[8].ease==Ease::EaseIn && keys[8].step==2);
    keys = {{2,{10,Ease::Linear,4}},{9,{80}}};
    CHECK(m.value(PositionX,5)==10 && m.value(PositionX,6)==50);
    CHECK(m.value(PositionX,8)==50 && m.value(PositionX,9)==80);
    for (int e=0; e<int(Ease::Count); ++e) {
        CHECK(!easeName(Ease(e)).isEmpty());
        m.tracks[Opacity].keys = {{2,{0,Ease(e)}},{30,{100}}};
        CHECK(m.value(Opacity,2)==0 && m.value(Opacity,30)==100);
        for (int frame=3; frame<30; ++frame) {
            const auto value = m.value(Opacity,frame);
            CHECK(std::isfinite(value) && value>=0 && value<=100);
        }
    }
    m.tracks[Rotation].keys = {{0,{0}},{8,{720}}};
    CHECK(m.value(Rotation,6)==540); // preserve two turns instead of shortest path
}

void transforms() {
    auto doc = Document::create(false,{64,48});
    doc.layers = {ink(doc,{14,10,1,1},Qt::red)};
    auto &m = doc.layers[0].motion;
    m.tracks[PivotX].keys = {{0,{0}},{4,{-20}}};
    m.tracks[PivotY].base = -14;
    m.tracks[ScaleX].base = -100;
    m.tracks[Rotation].keys = {{0,{0}},{4,{90}}};
    CHECK(doc.valid() && m.pivot(doc.size,4)==QPointF(12,10));
    CHECK(m.matrix(doc.size,4).map(QPointF(14.5,10.5))==QPointF(11.5,7.5));
    CHECK(doc.image(4).pixelColor(11,7)==Qt::red);
    m.tracks[ScaleY].base = 0;
    CHECK(!doc.image(4).pixel(11,7));

    doc.layers = {group(doc),group(doc,1),ink(doc,{26,20,1,1},Qt::blue,2)};
    doc.layers[0].motion.tracks[PositionX].keys = {{0,{0}},{8,{8}}};
    doc.layers[1].motion.tracks[Rotation].keys = {{0,{0}},{8,{90}}};
    doc.layers[2].motion.tracks[PositionX].base = 4;
    CHECK(doc.valid() && doc.image(0).pixelColor(30,20)==Qt::blue);
    const auto world = worldTransform(doc,doc.size,2,8);
    CHECK(world.map(QPointF(26.5,20.5))==QPointF(43.5,22.5));
    CHECK(doc.image(8).pixelColor(43,22)==Qt::blue && !doc.image(8).pixel(30,20));
}

void groupOpacity() {
    auto doc = Document::create(false,{10,10});
    doc.layers = {group(doc),ink(doc,{0,0,6,6},Qt::red,1),ink(doc,{2,2,6,6},Qt::green,1)};
    auto &parent = doc.layers[0];
    parent.opacity = .5;
    parent.motion.tracks[Opacity].keys = {{2,{100}},{10,{0}}};
    for (const auto blend : {Blend::Normal, Blend::PassThrough}) {
        parent.stack.blend = blend;
        CHECK(doc.valid() && std::abs(qAlpha(doc.image(2).pixel(2,2))-128)<=1);
        const auto image = doc.image(6);
        CHECK(std::abs(qAlpha(image.pixel(0,0))-64)<=1);
        CHECK(image.pixel(0,0)==image.pixel(3,3)); // Fade overlap exactly once.
        CHECK(!doc.image(10).pixel(3,3) && parent.opacity==.5);
    }
}

void movingMask() {
    auto doc = Document::create(false,{36,10});
    doc.layers = {ink(doc,{1,1,12,5},Qt::red),ink(doc,{3,2,4,3},Qt::blue)};
    doc.layers[0].stack.clipped = true;
    doc.layers[0].motion.tracks[PositionX].keys = {{0,{0}},{10,{12}}};
    auto &matte = doc.layers[1];
    matte.stack.mask = Mask::Hide;
    matte.motion.tracks[PositionX].keys = {{0,{0}},{10,{10}}};
    matte.motion.tracks[Opacity].keys = {{0,{100}},{10,{50}}};
    CHECK(doc.valid() && doc.image(0).pixelColor(3,2)==Qt::red);
    auto image = doc.image(10);
    CHECK(!image.pixel(3,2) && !image.pixel(17,2));
    CHECK(image.pixel(13,2)==qRgba(128,0,0,128));
    matte.stack.mask = Mask::Invert;
    image = doc.image(10);
    CHECK(image.pixel(13,2)==qRgba(127,0,0,127) && image.pixelColor(17,2)==Qt::red);
    CHECK(!image.pixel(3,2));
}

void tileBoundaries() {
    auto doc = Document::create(false,{512,512});
    doc.layers = {ink(doc,{240,240,32,32},Qt::red)};
    const auto source = doc.image(0);
    auto &layer = doc.layers[0];
    const auto &tiles = layer.drawings[0].artwork[0].pixels.tiles;
    CHECK(tiles.size()==4);
    const auto sourceTiles = tiles;
    layer.motion.tracks[PositionX].keys = {{0,{0}},{1,{.5}},{2,{0}}};
    layer.motion.tracks[Rotation].keys = {{2,{0}},{3,{37}}};
    CHECK(doc.valid());
    auto shifted = doc.image(1);
    CHECK(shifted.pixel(240,255)==qRgba(128,0,0,128));
    CHECK(shifted.pixel(272,256)==qRgba(128,0,0,128));
    const auto rotated = doc.image(3);
    for (int y=246; y<266; ++y) for (int x=246; x<266; ++x) {
        CHECK(shifted.pixelColor(x,y)==Qt::red);
        CHECK(rotated.pixelColor(x,y)==Qt::red);
    }
    CHECK(!rotated.pixel(240,240) && rotated.pixelColor(256,237)==Qt::red);
    CHECK(doc.image(0)==source && tiles==sourceTiles);
    for (int tile=0; tile<4; ++tile) CHECK(tiles[tile].cacheKey()==sourceTiles[tile].cacheKey());
}

void fillAndSplit() {
    Session s;
    auto &doc = s.project.doc;
    doc = Document::create(false,{48,24});
    doc.layers = {group(doc),ink(doc,{3,3,1,1},Qt::green,1),ink(doc,{8,6,4,4},Qt::red)};
    doc.layers[0].motion.tracks[PositionX].keys = {{0,{0}},{6,{4}}};
    doc.layers[1].motion.tracks[PositionY].base = 2;
    doc.layers[2].motion.tracks[PositionX].keys = {{0,{0}},{6,{10}}};
    CHECK(doc.valid());
    s.select({1,6});
    FillOptions opt;
    CHECK(fillReference(s,opt).pixelColor(3,3)==Qt::green);
    opt.rowId = doc.layers[2].id;
    opt.artName = doc.layers[2].drawings[0].artwork[0].name;
    for (auto ref : {FillOptions::Reference::Row, FillOptions::Reference::Artwork, FillOptions::Reference::Visible}) {
        opt.reference = ref;
        auto local = fillReference(s,opt);
        // Reference x=8 becomes scene x=18. The moving target layer's source
        // therefore sees the same reference at x=14 and y=6-2.
        CHECK(local.pixelColor(14,4)==Qt::red && !local.pixel(18,4));
        auto filled = previewFill(s,local,{14,4},opt,Qt::blue,{},false);
        CHECK(filled && filled->image(6).pixelColor(18,6)==Qt::blue);
        CHECK(doc.image(6).pixelColor(18,6)==Qt::red);
    }
    const auto before = doc.image(6);
    const auto child = doc.layers[1].motion, parent = doc.layers[0].motion;
    CHECK(s.edit(ExposureEdit::Split));
    CHECK(doc.layers[1].drawings.size()==2 && doc.image(6)==before);
    CHECK(doc.layers[1].motion==child && doc.layers[0].motion==parent);
    CHECK(doc.image(3).pixelColor(5,5)==Qt::green);
    CHECK(s.history(true) && doc.layers[1].drawings.size()==1 && doc.image(6)==before);
    doc.layers[0].motion.tracks[ScaleX].base = 0;
    CHECK(fillReference(s,opt).isNull());
}
}

int main(int argc, char **argv) {
    QCoreApplication app(argc,argv);
    try {
        authoring();
        interpolation();
        transforms();
        groupOpacity();
        movingMask();
        tileBoundaries();
        fillAndSplit();
        std::cout << "Motion authoring, interpolation, transforms, compositing and reference fill passed\n";
        return 0;
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
