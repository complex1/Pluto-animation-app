#include "timeline.h"
#include "frame_rate.h"
#include <QBuffer>
#include <QContextMenuEvent>
#include <QTemporaryDir>
#include "ui_theme.h"
#include <QApplication>
#include <QMenu>
#include <QMouseEvent>
#include <QScrollArea>
#include <iostream>
#include <stdexcept>

using namespace cel;
using E = TimingEdit;
namespace {
void check(bool ok, const char *message) {
    if (!ok) throw std::runtime_error(message);
}

Document blank(int rows = 1) {
    auto doc = Document::create(false, {18, 12});
    doc.layers.clear();
    for (int i = 0; i < rows; ++i)
        doc.layers.append({doc.nextId++, QString("Row %1").arg(i + 1), true, false, {}});
    return doc;
}

int add(Document &doc, int row, int first, int end, QColor color = Qt::red) {
    auto pose = doc.blankDrawing(first, end);
    QImage pixels(doc.size, QImage::Format_ARGB32_Premultiplied);
    pixels.fill(color);
    pose.artwork.first().pixels.importImage(pixels);
    check(doc.layers[row].insert(pose), "Cannot create pose fixture");
    return pose.id;
}

bool at(const Document &doc, int row, int frame, int id) {
    const auto *pose = doc.layers[row].at(frame);
    return pose && pose->id == id;
}

void multiple() {
    auto doc = blank(3);
    const int a = add(doc, 0, 2, 6);
    const int b = add(doc, 1, 5, 8, Qt::green);
    const int stop = add(doc, 2, 11, 13);
    const QSet<int> ids{a,b};
    auto blocked = retime(doc, ids, {E::Move, 4, 1});
    check(!blocked.next && !blocked.error.isEmpty() &&
          at(doc,0,2,a) && at(doc,1,5,b) && at(doc,2,11,stop), "Collision leaked changes");
    auto moved = retime(doc, ids, {E::Move, 3, 1});
    check(moved.next && moved.ids == ids && at(*moved.next,1,5,a) && at(*moved.next,2,8,b),
          "Staggered move failed over vacated poses");
    auto mirrored = retime(doc, ids, {E::Reverse});
    check(mirrored.next && at(*mirrored.next,0,4,a) && at(*mirrored.next,1,2,b) &&
          mirrored.next->layers[1].at(2)->end == 5, "Reverse lost duration or relative offset");
    auto stretched = retime(doc, ids, {E::RightEdge, 6});
    check(stretched.next && at(*stretched.next,0,9,a) && at(*stretched.next,1,8,b) &&
          stretched.next->layers[1].at(8)->end == 14, "Stretch lost proportional timing");
    check(!retime(doc, ids, {E::RightEdge, -6}).next &&
          !retime(doc, ids, {E::Move, -3}).next &&
          !retime(doc, ids, {E::Move, 0, 2}).next, "Invalid range accepted");
    auto clone = retime(doc, ids, {E::Duplicate});
    check(clone.next && clone.ids.size() == 2 && !clone.ids.intersects(ids) &&
          clone.next->layers[0].at(8) && clone.next->layers[1].at(11), "Duplicate reused IDs or lost offsets");
    auto copy = DrawingBlock::capture(doc, ids);
    auto pasted = retime(doc, {}, {E::Paste, 14, 1}, copy);
    check(pasted.next && pasted.next->layers[1].at(14) && pasted.next->layers[2].at(17) &&
          pasted.next->image(17).pixelColor(1, 1) == Qt::red, "Paste lost row or time spacing");
    auto cleared = retime(*pasted.next, pasted.ids, {E::Clear});
    check(cleared.next && cleared.next->layers[1].at(14) && !cleared.next->image(17).pixelColor(1,1).alpha() &&
          cleared.next->image(2).pixelColor(1,1) == Qt::red, "Clear removed timing or source pixels");
    auto erased = retime(*pasted.next, pasted.ids, {E::Delete});
    check(erased.next && !erased.next->layers[1].at(14) && !erased.next->layers[2].at(17), "Delete failed");
    doc.layers[1].locked = true;
    check(!retime(doc, ids, {E::Clear}).next && !retime(doc, {}, {E::Paste, 20, 0}, copy).next,
          "Lock not respected on later source or destination");
    doc.layers[1].locked = false;
    doc.layers[1].drawings[0].artwork[0].locked = true;
    check(!retime(doc, ids, {E::Clear}).next && !retime(doc, ids, {E::Delete}).next,
          "Protected artwork removed");
    copy.size = {28,16};
    check(!retime(doc, {}, {E::Paste, 14, 0}, copy).next, "Incompatible paste accepted");
}

void longScene() {
    auto doc = blank(2);
    doc.length = MaxFrames;
    const int atEnd = MaxFrames-8;
    const int a = add(doc,0,atEnd,atEnd+2);
    const int b = add(doc,0,atEnd+2,atEnd+4);
    const QSet<int> pair{a,b};
    const auto block = DrawingBlock::capture(doc,pair);
    check(block.first==atEnd && block.span()==4,"Late drawing selection included earlier frames");
    auto pasted = retime(doc,{}, {E::Paste,atEnd+4,1},block);
    check(pasted.next && pasted.next->layers[1].at(MaxFrames-1) &&
          !retime(doc,{}, {E::Paste,atEnd+5,1},block).next,"Late paste crossed the scene end");
    auto stretch = retime(doc,pair,{E::RightEdge,4});
    check(stretch.next && at(*stretch.next,0,atEnd+3,a) && at(*stretch.next,0,atEnd+7,b),
          "Stretch near the end lost timing");
    auto reverse = retime(doc,pair,{E::Reverse});
    check(reverse.next && at(*reverse.next,0,atEnd,b) && at(*reverse.next,0,atEnd+3,a),
          "Late reverse missed the selected frames");
    auto ripple = retime(doc,{}, {E::Insert,atEnd,0,true});
    check(ripple.next && at(*ripple.next,0,atEnd+1,a) && at(*ripple.next,0,atEnd+4,b) &&
          !retime(*stretch.next,{}, {E::Insert,atEnd,0,true}).next,
          "Magnetic edit ignored the scene extent");
    doc.length = 12;
    auto earlier = retime(doc,pair,{E::Move,-atEnd,1});
    check(earlier.next && at(*earlier.next,1,0,a) && at(*earlier.next,1,3,b) &&
          earlier.next->extent()==Frames,"Trim stranded or deleted late drawings");
}

void longWidget() {
    auto doc = blank(2);
    doc.length = MaxFrames;
    const int end = MaxFrames;
    const int a = add(doc,0,end-8,end-6);
    const int b = add(doc,0,end-5,end-4);
    const int hold = add(doc,1,0,end-5);
    auto paste = retime(doc,{}, {E::Paste,end-8,1,true},DrawingBlock::capture(doc,{a,b}));
    check(paste.next && at(*paste.next,1,end-9,hold) && paste.next->layers[1].drawings.size()==5 &&
          paste.next->layers[1].at(end-6) && paste.next->layers[1].at(end-3) &&
          !paste.next->layers[1].at(end-2),"Magnetic paste lost sections of a split long hold");

    QScrollArea area;
    auto *timeline = new Timeline(doc);
    area.resize(560,170);
    area.setWidgetResizable(true);
    area.setWidget(timeline);
    timeline->select = [&](int row, int frame) { timeline->sync(row,frame); };
    timeline->commit = [&](Document next, int row, int frame) {
        doc = std::move(next);
        timeline->sync(row,frame);
    };
    timeline->sync(0,end-1);
    area.show();
    QApplication::processEvents();
    timeline->setZoom(200);
    QApplication::processEvents();
    auto x = [&](int frame) { return 156 + (frame+.5)*(timeline->width()-168)/double(end); };
    check(timeline->x()+x(end-8)>156 && timeline->x()+x(end-1)<area.viewport()->width(),
          "Opening a long scene hid the selected frame");
    const auto image = area.viewport()->grab().toImage();
    const double ratio = image.devicePixelRatio();
    check(image.pixelColor(qRound((timeline->x()+x(end-8))*ratio),qRound(66*ratio))==QColor(ui::celFill),
          "Hold spanning the viewport was not rendered");
    auto send = [&](QEvent::Type type, int frame) {
        const QPointF point(x(frame),43);
        QMouseEvent event(type,point,point,point,type==QEvent::MouseMove ? Qt::NoButton : Qt::LeftButton,
                          type==QEvent::MouseButtonRelease ? Qt::NoButton : Qt::LeftButton,Qt::NoModifier);
        QApplication::sendEvent(timeline,&event);
    };
    send(QEvent::MouseButtonPress,end-5);
    send(QEvent::MouseMove,end-1);
    send(QEvent::MouseButtonRelease,end-1);
    check(at(doc,0,end-1,b) && !doc.layers[0].at(end-5),"Drawing drag missed the final frame");
}

void magnetic() {
    auto doc = blank(2);
    const int first = add(doc,0,3,8);
    const int next = add(doc,0,8,12,Qt::green);
    const int last = add(doc,0,13,15,Qt::blue);
    const int overlay = add(doc,1,1,4,Qt::cyan);
    auto insert = retime(doc, {}, {E::Insert, 5, 0, true});
    check(insert.next && at(*insert.next,0,4,first) && !insert.next->image(5).pixelColor(0,0).alpha() &&
          insert.next->image(6).pixelColor(0,0) == Qt::red && at(*insert.next,0,9,next) &&
          at(*insert.next,0,13,last), "Middle insertion failed to split and absorb the gap");
    auto move = retime(doc, {overlay}, {E::Move, 4, -1, true});
    check(move.next && at(*move.next,0,5,overlay) && at(*move.next,0,11,next) &&
          at(*move.next,0,15,last) && move.next->layers[1].drawings.isEmpty(),
          "Insertion failed to ripple neighbors");
    auto shorter = retime(doc, {first}, {E::RightEdge, -2, 0, true});
    check(shorter.next && at(*shorter.next,0,6,next) && at(*shorter.next,0,13,last),
          "Right edge detached the connected run");
    auto longer = retime(doc, {next}, {E::LeftEdge, -2, 0, true});
    check(longer.next && at(*longer.next,0,1,first) && at(*longer.next,0,6,next),
          "Left edge failed to push previous exposure");
    auto remove = retime(doc, {first}, {E::Delete, 0, 0, true});
    check(remove.next && at(*remove.next,0,3,next) && at(*remove.next,0,13,last),
          "Delete failed to close only adjacent gaps");
    add(doc,0,15,Frames);
    check(!retime(doc, {overlay}, {E::Move, 4, -1, true}).next &&
          !retime(doc, {next}, {E::LeftEdge, -4, 0, true}).next, "Ripple truncated a neighbor");
    check(!retime(doc, {first}, {E::RightEdge, 1}).next, "Ordinary timing pushed through a collision");
}

void animatedTiming() {
    auto doc=blank(3);
    const int a=add(doc,0,1,6);
    const int b=add(doc,0,6,11,Qt::green);
    auto &motion=doc.layers[0].motion;
    Key start{4,Ease::Custom,2};
    start.curve={.23,-.3,.7,1.2,true};
    start.outgoing=12;
    motion.tracks[PositionX].keys={{1,start},{5,{9}},{6,{10}},{10,{14}},{26,{25}}};
    motion.tracks[PositionX].keys[5].incoming=-7;
    motion.tracks[Opacity].keys={{6,{70}},{10,{30}}};
    check(motion.setLoop(Opacity,10,1),"Cannot add timing fixture loop");
    const auto original=motion;
    const auto unchanged=retime(doc,{a},{E::Move,12,1});
    check(unchanged.next && unchanged.next->layers[0].motion==original &&
          unchanged.next->layers[1].motion.empty(),"Default drawing move affected scene keys");
    auto moved=retime(doc,{a},{E::Move,12,1,false,true});
    check(moved.next && moved.next->layers[0].motion.tracks[PositionX].keys.keys()==QList<int>{6,10,26} &&
          moved.next->layers[1].motion.tracks[PositionX].keys.value(13)==start &&
          moved.next->layers[1].motion.tracks[PositionX].keys.value(17).incoming==-7 &&
          moved.next->layers[0].motion.tracks[Opacity]==original.tracks[Opacity],
          "Cross-track move lost custom timing, spatial handles or a boundary key");
    const auto reverse=retime(doc,{a,b},{E::Reverse,0,0,false,true});
    check(reverse.next && at(*reverse.next,0,1,b) && at(*reverse.next,0,6,a) &&
          reverse.next->layers[0].motion.tracks[PositionX].keys.value(6)==start &&
          reverse.next->layers[0].motion.tracks[Opacity].loopStart(5)==1,
          "Reverse did not exchange each drawing with its own keys");
    const auto resized=retime(doc,{a,b},{E::RightEdge,4,0,false,true});
    check(resized.next && resized.next->layers[0].motion.tracks[Opacity].loopStart(12)==8 &&
          resized.next->layers[0].motion.tracks[PositionX].keys.value(5).value==9,
          "Resizing ignored changed drawing starts or stretched local offsets");
    const auto compressed=retime(doc,{a,b},{E::Stretch,-4,0,false,true});
    check(compressed.next && compressed.next->layers[0].motion.tracks[Opacity].loopStart(6)==4 &&
          compressed.next->layers[0].motion.tracks[PositionX].keys.keys()==QList<int>{1,3,4,6,26},
          "Explicit retime did not scale keys inside each new exposure");
    check(!retime(doc,{a,b},{E::Stretch,-8,0,false,true}).next,
          "Compressing two keys onto a single frame overwrote one");
    check(!retime(doc,{a},{E::RightEdge,-1,0,false,true}).next &&
          !retime(doc,{a},{E::LeftEdge,1,0,false,true}).next,
          "Trimming silently reassigned a key to the next drawing");
    const auto earlier=retime(doc,{a},{E::LeftEdge,-1,0,false,true});
    check(earlier.next && earlier.next->layers[0].motion.tracks[PositionX].keys.value(0)==start,
          "Left edge did not move local keys");
    const auto cloned=retime(doc,{b},{E::Duplicate,0,0,false,true});
    check(cloned.next && cloned.next->layers[0].motion.tracks[Opacity].loopStart(15)==11 &&
          cloned.next->layers[0].motion.tracks[Opacity].loopStart(10)==6,
          "Duplicated loop lost its local key range");
    const auto saved=DrawingBlock::capture(doc,{a,b});
    motion.tracks[PositionX].keys[1].value=99;
    auto other=blank(2);
    const auto pasted=retime(other,{},{E::Paste,9,1,false,true},saved);
    check(pasted.next && pasted.next->layers[1].motion.tracks[PositionX].keys.value(9)==start &&
          pasted.next->layers[1].motion.tracks[Opacity].loopStart(18)==14 &&
          !pasted.next->layers[1].motion.tracks[PositionX].keys.contains(34),
          "Cross-scene paste read updated keys or copied an unselected key");
    doc.layers[1].motion.tracks[PositionX].keys[17]={42};
    const auto blocked=retime(doc,{a,b},{E::Move,12,1,false,true});
    check(!blocked.next && !blocked.error.isEmpty() && doc.layers[0].motion.tracks[PositionX].keys.size()==5 &&
          doc.layers[1].motion.tracks[PositionX].keys.value(17).value==42,
          "A collision overwrote an unrelated property key");
}

void animatedRipple() {
    auto doc=blank(2);
    const auto hold=add(doc,0,2,12);
    add(doc,0,12,15);
    add(doc,0,21,25);
    const auto a=add(doc,1,2,4), b=add(doc,1,6,8);
    const auto &first=doc.layers[0].drawings.first();
    auto &track=doc.layers[0].motion.tracks[Rotation];
    for (int f : {1,2,4,5,6,7,9,11,12,13,21,22}) track.keys[f]={double(f)};
    doc.layers[1].motion.tracks[Rotation].keys={{2,{32}},{7,{47}}};
    const auto pasted=retime(doc,{},{E::Paste,5,0,true,true},DrawingBlock::capture(doc,{a,b}));
    check(pasted.next && at(*pasted.next,0,4,hold) && first.end==12,
          "An insertion damaged the original hold");
    const auto &result=pasted.next->layers[0].motion.tracks[Rotation];
    check(result.keys.keys()==QList<int>{1,2,4,5,7,8,10,11,13,15,16,17,21,22} &&
          result.keys.value(5).value==32 && result.keys.value(7).value==5 &&
          result.keys.value(10).value==47 && result.keys.value(11).value==7 &&
          result.keys.value(21).value==21,"Repeated splits applied the wrong displacement to keys");
    auto late=blank();
    late.length=MaxFrames;
    const int id=add(late,0,MaxFrames-10,MaxFrames-5);
    late.layers[0].motion.tracks[Rotation].keys[MaxFrames-6]={24};
    auto last=retime(late,{id},{E::Move,5,0,false,true});
    check(last.next && last.next->layers[0].motion.tracks[Rotation].keys.value(MaxFrames-1).value==24,
          "Late timing edit missed the final frame");

    Session session;
    session.project.doc=blank();
    auto &scene=session.project.doc;
    add(scene,0,0,24);
    scene.layers[0].motion.tracks[PositionX].keys={{0,{0}},{23,{10}}};
    const auto before=scene;
    session.select({0,12});
    check(session.edit(ExposureEdit::Split) && scene.layers[0].motion==before.layers[0].motion,
          "A split retimed the source motion");
    for (int f=11; f<=13; ++f) check(scene.image(f)==before.image(f),"A split disturbed the linear move");
}

void puppetTiming() {
    auto doc=blank(2);
    const int id=add(doc,0,2,8);
    PuppetPinTrack pin{{8,6},{8,{}},{6,{}},{}};
    pin.rotation.keys={{2,{0,Ease::EaseIn}},{5,{30}},{7,{50}}};
    auto &drawing=doc.layers[0].drawings[0];
    drawing.artwork[0].puppet.emplace().pins.append(pin);
    doc.layers[0].motion.tracks[Opacity].keys[2]={48};
    const auto baseline=doc.layers[0].motion;
    auto frames=[](const Document &scene,int row,int frame) {
        const auto *d=scene.layers[row].at(frame);
        return d && d->artwork[0].puppet ? puppetFrames(*d->artwork[0].puppet) : QVector<int>{};
    };
    const auto copy=retime(doc,{id},{E::Duplicate});
    check(copy.next && frames(*copy.next,0,2)==QVector<int>{2,5,7} &&
          frames(*copy.next,0,8)==QVector<int>{8,11,13} && copy.next->layers[0].motion==baseline,
          "Drawing copy moved the original Puppet or the layer's independent motion");
    const auto paste=retime(doc,{},{E::Paste,10,1},DrawingBlock::capture(doc,{id}));
    check(paste.next && frames(*paste.next,1,10)==QVector<int>{10,13,15} &&
          paste.next->layers[1].at(10)->artwork[0].puppet->pins[0].rotation.keys.value(10).ease==Ease::EaseIn,
          "Pasted pins lost their relative times or easing");
    const auto stretch=retime(doc,{id},{E::Stretch,5});
    check(stretch.next && frames(*stretch.next,0,2)==QVector<int>{2,8,12} &&
          !retime(doc,{id},{E::Stretch,-5}).next,"Puppet stretch lost endpoints or overwrote keys");
    const auto ripple=retime(doc,{},{E::Insert,5,0,true});
    check(ripple.next && frames(*ripple.next,0,2)==QVector<int>{2,5,7} &&
          frames(*ripple.next,0,6)==QVector<int>{3,6,8},"Magnetic split shifted the wrong pins");
    Session session;
    session.project.doc=doc;
    session.select({0,2});
    check(session.edit(ExposureEdit::Clear) && !session.artwork()->puppet &&
          session.history(true) && session.artwork()->puppet,"Clear or Undo lost Puppet state");
}

void mixedTiming() {
    auto doc=blank();
    auto source=Document::create(false,doc.size,doc.fps,"Blink",6);
    doc.symbols.append({"face",source,doc.size,doc.fps});
    auto pose=doc.blankDrawing(2,8);
    const int id=pose.id;
    pose.artwork.resize(3);
    for (auto &part:pose.artwork) part.pixels.size=doc.size;
    auto &group=pose.artwork[0];
    group.stack.group=true;
    group.motion.tracks[PositionX].keys={{2,{0}},{7,{4}}};
    auto &label=pose.artwork[1];
    label.stack.depth=1;
    label.title.emplace().text="A";
    label.title->size=7;
    label.title->box={1,1,12,10};
    label.title->trimStart.keys={{3,{0}},{7,{20}}};
    label.reveal={2,6};
    auto &clip=pose.artwork[2].instance;
    clip.source="face";
    clip.start=2;
    check(placeTime(clip,{"Blink",0,3,false},3,doc.fps,doc.fps),"Symbol action fixture");
    doc.layers.first().drawings={pose};
    check(doc.valid(),"Mixed timing fixture");
    const auto copy=retime(doc,{id},{E::Duplicate});
    check(copy.next.has_value(),"Cannot duplicate mixed drawing");
    const auto &parts=copy.next->layers.first().drawings.last().artwork;
    check(parts[0].motion.tracks[PositionX].keys.contains(13) && parts[1].title->trimStart.keys.contains(9) &&
          parts[1].reveal.start==8 && parts[2].instance.start==8 && parts[2].instance.time.value(11).endpoint,
          "Mixed drawing keys did not follow the copy");
    const auto stretch=retime(doc,{id},{E::Stretch,5});
    check(stretch.next.has_value(),"Cannot stretch mixed drawing");
    const auto &extended=stretch.next->layers.first().drawings.first().artwork;
    check(extended[1].reveal.duration==11 && extended[2].instance.time.value(8).endpoint,
          "Mixed drawing lost reveal or symbol timing");
    const auto separated=retime(doc,{id},{E::Separate});
    check(separated.next && separated.next->layers[1].motion==group.motion &&
          separated.next->layers[2].at(2)->artwork[0].title==label.title &&
          separated.next->layers[3].at(2)->artwork[0].instance==clip &&
          !separated.next->layers[3].at(8),"Separate lost typed content, exposure boundaries or group motion");
    const auto cleared=retime(doc,{id},{E::Clear});
    check(cleared.next && !cleared.next->layers.first().at(2)->artwork[1].special() &&
          !cleared.next->layers.first().at(2)->artwork[2].special(),"Clear left typed sources");
    Session session;
    session.project.doc=doc;
    session.select({0,2,1});
    check(session.edit(ExposureEdit::Clear) && !session.artwork()->special() &&
          session.history(true) && session.artwork()->title.has_value(),"Single child clear or Undo failed");
}

void groups() {
    auto doc = blank(2);
    const int pose = add(doc, 0, 1, 6, Qt::green);
    const int later = add(doc, 0, 7, 9, Qt::blue);
    add(doc,1,0,Frames,Qt::yellow);
    auto &row = doc.layers[0];
    row.opacity = .75;
    auto &art = row.drawings[0].artwork;
    Artwork mask = art.first();
    mask.name = "Base";
    mask.stack.mask = Mask::Hide;
    mask.pixels.tiles[0].setPixelColor(0,0,Qt::transparent);
    art[0].stack.clipped = true;
    art.append(mask);
    Artwork group;
    group.name = "Paint";
    group.stack.group = true;
    group.pixels.size = doc.size;
    for (auto &piece : art) piece.stack.depth = 1;
    art.prepend(group);
    auto split = retime(doc, {pose}, {E::Separate});
    check(split.next && split.next->layers.size() == 6 && split.next->layers[0].stack.group &&
          split.next->layers[1].stack.group && split.next->layers[2].stack.clipped &&
          split.next->layers[3].stack.mask == Mask::Hide && at(*split.next,4,7,later),
          "Separate did not keep grouping, clips and remaining drawings");
    for (int f = 0; f < Frames; ++f) check(doc.image(f) == split.next->image(f), "Separation changed rendering");
    auto &scene = *split.next;
    scene.layers[0].locked = true;
    check(!retime(scene,{later},{E::Move, 2, 0}).next, "Locked ancestor allowed retiming");
    scene.layers[0].locked = false;
    scene.layers[0].stack.collapsed = true;
    check(drawingTracks(scene) == QVector<int>{5} && !retime(scene,{later},{E::Move, 2, 0}).next,
          "Collapsed descendants stayed editable");
}

void textClips() {
    Session session;
    auto &doc=session.project.doc;
    doc=blank();
    doc.size={96,48};
    auto &layer=doc.layers.first();
    auto &title=layer.title.emplace();
    title.text="Pluto";
    title.size=18;
    title.fill=Qt::red;
    title.box={2,2,92,42};
    layer.reveal.start=2;
    layer.motion.tracks[Opacity].keys={{2,{70}},{9,{100}}};
    check(doc.valid(),"Invalid title fixture");
    const auto visible=doc.stageImage(4),blankFrame=doc.stageImage(0);
    check(visible!=blankFrame,"Title did not render");
    Timeline panel(doc);
    panel.resize(156+Frames*20+12,160);
    panel.select=[&](int row,int frame) {
        session.select({row,frame});
        panel.sync(row,frame);
    };
    panel.commit=[&](Document next,int row,int frame) {
        check(session.commit(std::move(next),{row,frame}),"Invalid title gesture");
        panel.sync(row,frame);
    };
    panel.select(0,0);
    auto mouse=[&](QEvent::Type type,int x) {
        const QPointF p(156+x,43);
        QMouseEvent event(type,p,p,p,type==QEvent::MouseMove ? Qt::NoButton : Qt::LeftButton,
                          type==QEvent::MouseButtonRelease ? Qt::NoButton : Qt::LeftButton,Qt::NoModifier);
        QApplication::sendEvent(&panel,&event);
    };
    auto gesture=[&](int x,int delta) {
        mouse(QEvent::MouseButtonPress,x);
        mouse(QEvent::MouseMove,x+20*delta);
        check(!panel.grab().isNull(),"Clip preview failed");
        mouse(QEvent::MouseButtonRelease,x+20*delta);
    };
    gesture(Frames*20-4,10-Frames);
    check(doc.layers.first().clip==ClipSpan{2,10} && session.before.size()==1 &&
        doc.stageImage(9)!=blankFrame && doc.stageImage(10)==blankFrame,"Right trim did not hide the title");
    gesture(2*20+4,-1);
    check(doc.layers.first().clip==ClipSpan{1,10} && doc.stageImage(1)!=blankFrame,"Left trim did not extend the title");
    gesture(4*20+10,3);
    check(doc.layers.first().clip==ClipSpan{4,13} && doc.stageImage(7)==visible &&
        doc.layers.first().motion.tracks[Opacity].keys.contains(5),"Title drag lost opacity timing");
    panel.select(0,8);
    // The context menu keeps the playhead in place while offering an
    // independent split at the pointer. End trims include the shown frame.
    const QPoint here(166+20*9,43);
    QContextMenuEvent menuEvent(QContextMenuEvent::Mouse,here,here);
    QApplication::sendEvent(&panel,&menuEvent);
    auto *menu=qobject_cast<QMenu *>(QApplication::activePopupWidget());
    check(menu && session.target.frame==8,"Right-click moved the playhead");
    auto command=[&](QString name) -> QAction * {
        for (auto *action:menu->actions()) if (action->text()==name) return action;
        return nullptr;
    };
    check(command("Split at frame 10") && command("Trim end to playhead") &&
        command("Set duration…"),"Title menu lacks clip controls");
    command("Trim end to playhead")->trigger();
    menu->close();
    check(doc.layers[0].clip==ClipSpan{4,9},"Context end trim excluded the current frame");
    check(session.history(true),"Could not undo context trim");
    panel.select(0,8);
    panel.splitClip();
    check(doc.layers.size()==2 && doc.layers[0].clip==ClipSpan{4,8} && doc.layers[1].clip==ClipSpan{8,13} &&
        doc.layers[0].id!=doc.layers[1].id && doc.layers[0].title==doc.layers[1].title &&
        doc.stageImage(7)==visible && doc.stageImage(8)!=blankFrame && doc.stageImage(13)==blankFrame,
        "Split title lost content or visibility");
    check(session.history(true) && doc.layers.size()==1 && doc.layers.first().clip==ClipSpan{4,13} &&
        session.history(false) && doc.layers.size()==2,"Text split undo/redo");
    panel.select(1,8);
    check(!clipSplitWarning(doc,1,8).isEmpty() && clipSplitWarning(doc,1,9).isEmpty(),"Split warning");
    panel.requestNumber=[](QString,int value,int,int,auto accept){accept(value-1);};
    panel.setClipField(true);
    check(doc.layers[1].clip==ClipSpan{8,12} && session.history(true),"Exact duration failed");
    doc.layers[1].locked=true;
    check(!retimeClip(doc,1,ClipEdit::Move,13).next,"Moved a locked title");
    QString message;
    auto faster=changeFrameRate(doc,doc.fps*2,true,message);
    check(faster && faster->layers.at(1).clip==ClipSpan{16,26},"Rate change did not preserve title duration");
    QTemporaryDir tmp;
    check(tmp.isValid() && save(tmp.path(),session.project,message),"Could not save clip visibility");
    auto restored=load(tmp.path(),message);
    check(restored && restored->doc.layers.at(1).clip==ClipSpan{8,13} &&
        restored->doc.stageImage(13)==blankFrame,"Restored text lost its out point");
}

void videoClips() {
    auto source=blank();
    source.length=8;
    source.fps=10;
    auto &video=source.layers[0].video.emplace();
    video.size=source.size;
    for (int i=0;i<source.length;++i) {
        QImage image(source.size,QImage::Format_ARGB32_Premultiplied);
        image.fill(QColor(i*30,255-i*20,100));
        QByteArray data;
        QBuffer buffer(&data);
        check(buffer.open(QIODevice::WriteOnly) && image.save(&buffer,"PNG"),"Could not encode video fixture");
        video.frames.append(data);
    }
    auto raw=retimeClip(source,0,ClipEdit::LeftEdge,3);
    check(raw.next && raw.next->valid() && raw.next->image(4)==source.image(4) &&
         raw.next->image(2)!=source.image(2),"Raw video trimmed destructively");
    auto moved=retimeClip(*raw.next,0,ClipEdit::Move,0);
    check(moved.next && moved.next->image(0)==source.image(3) &&
        !retimeClip(*moved.next,0,ClipEdit::RightEdge,6).next,"Raw clip ignored source offset or limits");
    auto doc=blank();
    doc.fps=24;
    const int n=int(frameSample(source.length,source.fps));
    QByteArray pcm(n*2,0);
    for (int i=0;i<n;++i) pcm[2*i]=char(i%119+1);
    source.audio.append({"Sound",pcm,0,0,n});
    doc.symbols.append({"movie",source,source.size,source.fps});
    doc.symbols.first().video=true;
    doc.layers.first().instance={"movie",3,0,Playback::Once};
    check(doc.valid() && timelineClip(doc,0)->span==ClipSpan{3,23},"Invalid mixed-rate movie fixture");
    Session session;
    session.project.doc=doc;
    Timeline panel(session.project.doc);
    panel.resize(156+Frames*20+12,180);
    panel.select=[&](int row,int frame) {
        session.select({row,frame});
        panel.sync(row,frame);
    };
    panel.commit=[&](Document next,int row,int frame) {
        check(session.commit(std::move(next),{row,frame}),"Video drag was invalid");
        panel.sync(row,frame);
    };
    panel.select(0,4);
    // The linked soundtrack has its own display lane above the placement.
    auto drag=[&](int first,int last) {
        const auto send=[&](QEvent::Type type,int x) {
            const QPointF p(156+x,43+36);
            QMouseEvent event(type,p,p,p,type==QEvent::MouseMove ? Qt::NoButton : Qt::LeftButton,
                              type==QEvent::MouseButtonRelease ? Qt::NoButton : Qt::LeftButton,Qt::NoModifier);
            QApplication::sendEvent(&panel,&event);
        };
        send(QEvent::MouseButtonPress,first);
        send(QEvent::MouseMove,last);
        send(QEvent::MouseButtonRelease,last);
    };
    drag(23*20-3,17*20-3);
    drag(3*20+3,5*20+3);
    drag(8*20+10,10*20+10);
    check(session.before.size()==3 && timelineClip(session.project.doc,0)->span==ClipSpan{7,19,2} &&
        session.project.doc.image(7)==doc.image(5) && session.project.doc.image(19)!=doc.image(17),
        "Linked video was routed to Time cues instead of clip gestures");
    drag(-44,-44);
    auto *menu=qobject_cast<QMenu *>(QApplication::activePopupWidget());
    check(menu && menu->objectName()=="timelineClipActions","Selected video has no pen menu");
    for (auto *action:menu->actions()) if (action->text()=="Restore source length") action->trigger();
    menu->close();
    check(session.before.size()==4 && timelineClip(session.project.doc,0)->span==ClipSpan{5,25} &&
          session.project.doc.image(7)==doc.image(5),"Restoring video changed its source phase or split Undo");
    auto cut=retimeClip(doc,0,ClipEdit::Split,8);
    check(cut.next && cut.next->valid() && cut.next->mix(doc.fps)==doc.mix(doc.fps),"Split reset audio phase");
    for (int frame=0;frame<24;++frame)
        check(cut.next->stageImage(frame)==doc.stageImage(frame),"Split changed a picture");
    auto trim=retimeClip(doc,0,ClipEdit::LeftEdge,8);
    check(trim.next && trim.next->image(7)!=doc.image(7) && trim.next->image(8)==doc.image(8),
        "Left trim restarted movie");
    auto clip=retimeClip(*trim.next,0,ClipEdit::Move,0);
    check(clip.next && clip.next->valid() && clip.next->mixRange(doc.fps,0,100)==
        doc.mixRange(doc.fps,frameSample(8,doc.fps),100),"Dragging past source zero shifted movie audio");
    for (int f=0;f<15;++f) check(clip.next->image(f)==doc.image(f+8),"Movie drag lost fractional phase");
    Project project{*clip.next,{},0};
    QTemporaryDir tmp;
    QString message;
    check(tmp.isValid() && save(tmp.path(),project,message),"Could not save a trimmed mixed-rate video");
    auto restored=load(tmp.path(),message);
    check(restored && restored->doc.mix(doc.fps)==clip.next->mix(doc.fps) &&
        restored->doc.layers.first().instance==clip.next->layers.first().instance,"Mixed-rate placement drift after save");
}

void holdShortcuts() {
    Session s;
    auto &doc=s.project.doc;
    doc=blank();
    const int pose=add(doc,0,1,2),next=add(doc,0,4,5);
    Timeline timeline(doc);
    timeline.sync(0,1);
    QString message;
    timeline.notice=[&](const QString &text){message=text;};
    timeline.commit=[&](Document changed,int row,int frame){
        check(s.commit(std::move(changed),{row,frame}),"Hold commit failed");
        timeline.sync(row,frame);
    };
    timeline.setHold(2);
    check(at(doc,0,2,pose) && s.before.size()==1 && s.history(true) && !at(doc,0,2,pose),"Hold undo failed");
    timeline.sync(0,1);
    timeline.requestNumber=[](QString,int,int,int,auto accept){accept(4);};
    timeline.setHold();
    check(!message.isEmpty() && at(doc,0,4,next) && s.before.isEmpty(),"Occupied hold changed the next pose");
}

void widget() {
    Session s;
    auto &doc = s.project.doc;
    doc = blank(3);
    const int a = add(doc,0,1,4), b = add(doc,1,2,5), obstacle = add(doc,1,10,12);
    Timeline timeline(doc);
    timeline.resize(156 + Frames * 20 + 12, 160);
    QString message;
    timeline.notice = [&](const QString &text) { message = text; };
    timeline.select = [&](int row, int frame) {
        s.select({row, frame});
        timeline.sync(row, frame);
    };
    timeline.commit = [&](Document next, int row, int frame) {
        check(s.commit(std::move(next), {row, frame}), "UI committed invalid edit");
        timeline.sync(row, frame);
    };
    timeline.select(0,0);
    auto send = [&](QEvent::Type type, QPointF pt, Qt::KeyboardModifiers modifiers = Qt::NoModifier) {
        QMouseEvent e(type, pt, pt, pt, type == QEvent::MouseMove ? Qt::NoButton : Qt::LeftButton,
                      type == QEvent::MouseButtonRelease ? Qt::NoButton : Qt::LeftButton, modifiers);
        QApplication::sendEvent(&timeline, &e);
    };
    auto cell = [](int row, int frame) { return QPointF(166 + 20*frame, 43 + 30*row); };
    // Cels share a neutral fill regardless of row. Only selected drawings turn blue.
    auto celColor = [&](int row, int frame) {
        const auto image = timeline.grab().toImage();
        const auto point = cell(row,frame) - QPointF(0,8);
        return image.pixelColor((point*image.devicePixelRatio()).toPoint());
    };
    const QColor thumb=celColor(0,2);
    timeline.setThumbnails(false);
    check(thumb!=celColor(0,2),"Thumbnail toggle did not change the exposure preview");
    check(celColor(0,2)==QColor(ui::celFill) && celColor(1,3)==QColor(ui::celFill),
          "Unselected cels do not share the timeline fill");
    auto drag = [&](QPointF from, QPointF to, Qt::KeyboardModifiers modifiers = Qt::NoModifier) {
        send(QEvent::MouseButtonPress, from, modifiers);
        send(QEvent::MouseMove, to, modifiers);
        send(QEvent::MouseButtonRelease, to, modifiers);
    };
    timeline.setPenSelect(true);
    drag(cell(0,1),cell(0,1));
    drag(cell(1,10),cell(1,10));
    check(timeline.selectedDrawings()==QSet<int>{a,obstacle},"Disjoint pen picks lost a drawing");
    drag(cell(1,10),cell(1,10));
    drag(cell(0,1),cell(0,1));
    check(timeline.selectedDrawings().isEmpty(),"Last pen pick fell back to playhead");
    drag(cell(0,1),cell(1,4));
    check(timeline.selectedDrawings()==QSet<int>{a,b} && s.before.isEmpty(),"Sweep retimed occupied cells");
    send(QEvent::MouseButtonPress,cell(1,10));
    timeline.cancelInteraction();
    send(QEvent::MouseButtonRelease,cell(1,10));
    timeline.setPenSelect(false);
    check(timeline.selectedDrawings()==QSet<int>{a,b},"Cancelled sweep or Done lost the picked drawings");
    timeline.resetSelection();
    timeline.select(0,0);
    drag(cell(0,1),cell(1,4),Qt::ShiftModifier);
    check(celColor(0,2)==QColor(ui::selected) && celColor(1,3)==QColor(ui::selected),
          "Cross-row selection did not highlight both cels");
    timeline.setThumbnails(true);
    drag(cell(0,2),cell(0,8));
    check(!message.isEmpty() && s.before.isEmpty() && at(doc,1,10,obstacle), "Blocked drag changed history");
    drag(cell(0,2),cell(0,6));
    check(s.before.size() == 1 && at(doc,0,5,a) && at(doc,1,6,b), "Box drag failed or had multiple commits");
    auto *menu = timeline.editMenu();
    auto action = [&](const QString &label) -> QAction * {
        for (auto *a : menu->actions()) if (a->text() == label) return a;
        throw std::runtime_error("Missing timing action");
    };
    action("Copy drawings")->trigger();
    drag(cell(0,18),cell(0,18));
    check(s.target.row == 0 && s.target.frame == 18 && !s.drawing(), "Empty-cell click lost playhead");
    action("Paste at playhead")->trigger();
    check(s.before.size() == 2 && doc.layers[0].at(18) && doc.layers[1].at(19), "Menu failed to paste block");
    check(timeline.editSelected(ExposureEdit::Delete) && !doc.layers[0].at(18) && !doc.layers[1].at(19),
          "Keyboard deletion did not apply to selected block");
    timeline.resetSelection();
    check(s.history(true) && doc.layers[0].at(18) && doc.layers[1].at(19), "Block undo failed");
    timeline.sync(s.target.row, s.target.frame);
    drag({101,12},{101,12});
    check(action("Magnetic timing")->isChecked(), "Header and menu disagree about magnetic mode");
    send(QEvent::MouseButtonPress,cell(0,6));
    send(QEvent::MouseMove,cell(1,7));
    check(!timeline.grab().isNull() && at(doc,0,5,a) && at(doc,1,6,b), "Preview mutated the document");
    timeline.cancelDrag();
    send(QEvent::MouseButtonRelease,cell(1,7));
    check(at(doc,0,5,a) && at(doc,1,6,b), "Cancelled drag still committed");
    drag(cell(0,6),cell(1,7));
    check(at(doc,1,7,a) && at(doc,1,12,obstacle), "Magnetic drag failed");
    check(s.history(true) && at(doc,0,5,a) && at(doc,1,10,obstacle), "Ripple failed to undo in one step");
    timeline.resetSelection();
    timeline.sync(s.target.row, s.target.frame);
    // 8 px is less than half a cell. The other track starts a frame later.
    drag(cell(0,6),cell(0,6) + QPointF(8,0));
    check(!doc.layers[0].at(5) && at(doc,0,6,a), "Zoomed-out track edge did not snap");
    drag(cell(1,7),cell(1,7),Qt::ControlModifier);
    check(timeline.editSelected(ExposureEdit::Clear) && !doc.image(6).pixelColor(0,0).alpha(),
          "Modifier selection did not clear both poses");
    drag(cell(0,7),cell(0,7));
    check(!timeline.editSelected(ExposureEdit::Clear), "Single click did not release the batch");
    check(timeline.editSelected(ExposureEdit::Add) && doc.layers[0].at(7)->id != a &&
          at(doc,0,6,a) && doc.layers[0].at(8)->begin == 8, "Magnetic Add did not insert at the playhead");

    timeline.resetSelection();
    doc=blank(2);
    const int held=add(doc,0,0,5);
    doc.layers[0].motion.tracks[Rotation].keys={{0,{3}},{4,{12}}};
    timeline.select(0,0);
    auto *follow=action("Move keys with drawings");
    check(!follow->isChecked() && timeline.selectedDrawings()==QSet<int>{held},
          "Moving keys should start disabled");
    drag({31,12},{31,12});
    check(follow->isChecked(),"Key-follow header did not update the menu");
    drag(cell(0,2),cell(1,10));
    check(doc.layers[1].motion.tracks[Rotation].keys.keys()==QList<int>{8,12} &&
          !doc.layers[0].motion.keyed() && !timeline.grab().isNull(),"Drag dropped the attached keys");
    check(s.history(true) && doc.layers[0].motion.keyed() && !doc.layers[1].motion.keyed(),
          "Keys and drawings were not restored in one undo");
    timeline.sync(s.target.row,s.target.frame);
    follow->trigger();

    timeline.resetSelection();
    doc = blank(3);
    doc.layers[0].stack.group = true;
    doc.layers[0].playback=GroupPlayback{0,3,30,Playback::PingPong};
    doc.layers[1].stack.depth = 1;
    add(doc,1,0,3);
    const int ground = add(doc,2,0,3);
    timeline.select(1,1);
    int playbackEdits=0;
    timeline.editGroupPlayback=[&]{++playbackEdits;};
    send(QEvent::MouseButtonDblClick,cell(0,11));
    check(playbackEdits==1 && s.target.row==0 && s.target.frame==11,
          "Double-click missed the group playback band");
    const auto band=timeline.grab().toImage();
    const double ratio=band.devicePixelRatio();
    auto marker=[&](int frame) {
        return band.pixelColor(qRound((156+20*frame)*ratio),qRound(53*ratio)).blue();
    };
    check(marker(20)>marker(21)+40 && marker(24)>marker(22)+40 && marker(32)<marker(28),
          "Ping-pong band missed a turnaround or continued past the custom end");
    menu->aboutToShow();
    action("Group playback…")->trigger();
    check(playbackEdits==2,"The group playback menu is disconnected");
    timeline.select(1,11);
    menu->aboutToShow();
    auto *original=timeline.findChild<QAction *>("groupOriginal");
    check(original && original->isVisible() && original->text().contains("F2"),"Reverse repeat did not identify its source");
    original->trigger();
    check(s.target.row==1 && s.target.frame==1,"Edit original moved to the wrong cell");
    // The repeat is a preview of the original. Edits in a later pass
    // would otherwise create invisible keys or independent drawings.
    timeline.select(1,8);
    const auto history=s.before.size();
    check(timeline.editSelected(ExposureEdit::Add) && s.before.size()==history &&
          message==frameEditWarning(doc,1,8),"Magnetic insertion created a drawing in a repeat");
    check(!retime(doc,{},{E::Paste,8,1,false,true},DrawingBlock::capture(doc,{ground})).next,
          "Paste created a drawing in a repeat");
    timeline.setMotionMode(true);
    auto lane=[](int frame) { return QPointF(166+20*frame,64); };
    message.clear();
    send(QEvent::MouseButtonDblClick,lane(8));
    check(!doc.layers[1].motion.keyed() && message==frameEditWarning(doc,1,8),
          "Double-click created a key in a repeat");
    send(QEvent::MouseButtonDblClick,lane(1));
    check(doc.layers[1].motion.keyed() && s.before.size()==history+1,"Source key insertion was blocked");
    const auto sourceKeys=doc.layers[1].motion;
    drag(lane(1),lane(8));
    timeline.copySelectedKeys();
    timeline.select(1,8);
    timeline.pasteKeys();
    check(s.before.size()==history+1 && doc.layers[1].motion==sourceKeys,
          "A drag or paste landed a property key in a repeated frame");
    timeline.setMotionMode(false);
    const auto source=Document::create(false,doc.size,doc.fps,"Face",6);
    doc.symbols.append({"face",source,doc.size,doc.fps});
    doc.layers[1].drawings.clear();
    auto &clip=doc.layers[1].instance;
    clip.source="face";
    check(placeTime(clip,{"Blink",0,2,false},0,doc.fps,doc.fps) && doc.valid(),"Group Time fixture failed");
    timeline.select(1,0);
    int opened=0;
    timeline.showPoses=[&]{++opened;};
    send(QEvent::MouseButtonDblClick,cell(1,8));
    check(!opened,"Double-click opened source pose editing at a repeated frame");
    drag(cell(1,0),cell(1,2));
    check(s.before.size()==history+1 && doc.layers[1].instance.time.contains(0),
          "A Time drag placed its second endpoint in a repeat");
    drag({39,43},{39,43});
    check(doc.layers[0].stack.collapsed, "Group disclosure failed");
    drag(cell(1,1),cell(1,1));
    check(s.target.row == 2 && s.drawing()->id == ground, "Collapsed rows broke hit testing");
}

} // namespace
int main(int argc, char **argv) {
    QApplication app(argc, argv);
    try {
        multiple();
        magnetic();
        animatedTiming();
        animatedRipple();
        puppetTiming();
        mixedTiming();
        longScene();
        longWidget();
        groups();
        textClips();
        videoClips();
        holdShortcuts();
        widget();
        std::cout << "Timeline batch, ripple, track separation and widget checks passed\n";
        return 0;
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
