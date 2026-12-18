#include "canvas.h"
#include <QApplication>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QTabletEvent>
#include <iostream>
#include <stdexcept>

using namespace cel;

namespace {
void check(bool ok, const char *reason) {
    if (!ok) throw std::runtime_error(reason);
}

struct Fixture {
    Session s;
    Canvas c{s};
    int property = -1;

    Fixture() {
        s.project.doc = Document::create(false, {480, 300});
        s.select({0, 12});
        QImage mark(s.project.doc.size, QImage::Format_ARGB32_Premultiplied);
        mark.fill(Qt::transparent);
        QPainter(&mark).fillRect(QRect(190, 110, 100, 80), Qt::red);
        s.pixels().importImage(mark);
        c.resize(528, 344);
        c.prepare = c.changed = c.monitor = [] {};
        c.propertySelected = [&](int channel) { property = channel; };
        c.setMotionMode(true);
    }

    void send(QEvent::Type type, QPointF screen, Qt::KeyboardModifiers modifiers = {}) {
        const auto pos = c.sceneTransform().map(screen);
        const auto button = type == QEvent::MouseMove ? Qt::NoButton : Qt::LeftButton;
        const auto buttons = type == QEvent::MouseButtonRelease ? Qt::NoButton : Qt::LeftButton;
        QMouseEvent event(type, pos, pos, pos, button, buttons, modifiers, Qt::MouseEventNotSynthesized);
        QApplication::sendEvent(&c, &event);
    }
    void drag(QPointF start, QPointF end, Qt::KeyboardModifiers modifiers = {}) {
        send(QEvent::MouseButtonPress, start, modifiers);
        send(QEvent::MouseMove, (start + end) / 2., modifiers);
        send(QEvent::MouseButtonRelease, end, modifiers);
    }
    double value(int property) const { return s.row().motion.value(property, s.target.frame); }
    QColor visible(QPointF scene) {
        QImage image(c.size(), QImage::Format_ARGB32_Premultiplied);
        c.render(&image);
        return image.pixelColor(c.sceneTransform().map(scene).toPoint());
    }
    void group() {
        auto &doc = s.project.doc;
        Layer group{doc.nextId++, "Turn", true, false, {}};
        group.stack.group = true;
        group.motion.tracks[Rotation].base = 90;
        doc.layers[0].stack.depth = 1;
        doc.layers.prepend(group);
        check(doc.valid(), "Invalid group");
        s.select({1, 12});
    }
};

void previewAndUndo() {
    Fixture f;
    auto &s = f.s;
    const auto originalTile = s.pixels().tiles.first().cacheKey();
    f.send(QEvent::MouseButtonPress, {220, 150});
    f.send(QEvent::MouseMove, {280, 170});
    check(f.visible({327, 158}) == Qt::red && f.visible({210, 158}) == Qt::white,
          "Live preview failed to move pixels");
    check(s.before.isEmpty() && s.row().motion.empty(), "Live drag wrote to the project");
    QKeyEvent esc(QEvent::KeyPress, Qt::Key_Escape, Qt::NoModifier);
    QApplication::sendEvent(&f.c, &esc);
    f.send(QEvent::MouseButtonRelease, {280, 170});
    check(f.visible({210, 158}) == Qt::red && !s.dirty(), "Escape left changes");

    f.send(QEvent::MouseButtonPress, {220, 150});
    f.send(QEvent::MouseMove, {280, 170});
    s.select({0, 20});
    check(f.visible({210, 158}) == Qt::red, "Preview leaked across the playhead");
    f.send(QEvent::MouseButtonRelease, {280, 170});
    check(!s.dirty(), "Gesture committed after target changed");
    s.select({0, 12});
    f.drag({220, 150}, {280, 170});
    check(f.property == PositionX && f.value(PositionX) == 60 && f.value(PositionY) == 20,
          "Position gesture");
    check(s.row().motion.tracks[PositionX].keys.size() == 2 &&
          s.row().motion.value(PositionY, 6) == 10 && s.row().motion.value(PositionX, 0) == 0,
          "Anchor or in-between frame");
    check(s.pixels().tiles.first().cacheKey() == originalTile && s.trace.points.isEmpty(),
          "Motion changed the drawing");
    check(s.before.size() == 1 && s.history(true) && s.row().motion.empty() && s.history(false),
          "Single undo/redo");
    f.c.setMotionMode(false);
    f.c.onion = true;
    f.c.next.count = 0;
    f.c.previous = {Qt::blue, 1, 1.};
    check(f.visible({247, 152}) == Qt::blue, "Held cel's onion did not follow its prior transform");
    s.project.doc.layers[0].motion.tracks[PositionX].keys[12].value = 66;
    const auto edge = f.visible({250, 154});
    check(edge.blue() == 255 && qAbs(edge.red() - 127) <= 1, "Onion lost a half-pixel translation");
}

void longTimeline() {
    Fixture f;
    auto &doc=f.s.project.doc;
    doc.length=MaxFrames;
    doc.layers[0].drawings[0].end=MaxFrames;
    f.s.select({0,30000});
    f.drag({220,150},{280,170});
    check(f.s.row().motion.tracks[PositionX].keys.contains(30000) && f.visible({327,158})==Qt::red,
          "Late motion gesture or path preview");
    f.c.setMotionMode(false);
    f.c.onion=true;
    f.c.previous={Qt::blue,1,1.};
    f.c.next.count=0;
    auto &m=doc.layers[0].motion;
    m=Motion{};
    m.tracks[PositionX].keys={{0,{0,Ease::Hold}},{12000,{110}}};
    f.s.select({0,80000});
    check(f.visible({210,152})==Qt::blue,"Previous onion missed the far side of a hold");
    m=Motion{};
    auto &pose=doc.layers[0].drawings[0];
    pose.begin=65000;
    pose.end=65001;
    f.s.select({0,40000});
    f.c.next={Qt::green,1,1.};
    f.c.previous.count=0;
    check(f.visible({210,152})==Qt::green,"Next onion missed a drawing after a long gap");
    f.c.frameMode=true;
    check(f.visible({210,152})==Qt::white,"Frame mode skipped over a gap");
}

void parentedOnions() {
    Fixture f;
    f.group();
    f.c.setMotionMode(false);
    f.c.onion=true;
    f.c.previous={Qt::blue,1,1.};
    f.c.next.count=0;
    auto &doc=f.s.project.doc;
    doc.length=MaxFrames;
    doc.layers[1].drawings[0].end=MaxFrames;
    Layer control{doc.nextId++,"Offset",false,false,{}};
    control.transformOnly=true;
    doc.layers[1].parentId=control.id;
    doc.layers.append(control);
    auto &motion=doc.layers.last().motion;
    motion.tracks[PositionX].keys={{0,{120}}, {1,{0}}, {2,{0}}, {95000,{120}}};
    check(motion.loopTogether({PositionX,PositionY},2,1) && doc.valid(),"Invalid aligned loop");
    f.s.select({1,80000});
    check(f.visible({340,152})==Qt::blue,"Stationary parent loop hid earlier motion");
    f.c.previous.count=0;
    f.c.next={Qt::green,1,1.};
    check(f.visible({340,152})==Qt::green,"Stationary parent loop skipped its next authored key");

    // The drawing follows the control's translation and the group's opacity,
    // independently of the enclosing group's rotation.
    doc.layers[0].motion.tracks[Opacity].keys={{0,{100,Ease::Hold}},{80001,{50}}};
    const auto faded=f.visible({210,152});
    check(qAbs(faded.green()-127)<=1 && qAbs(faded.red()-127)<=1,"Skipped group opacity during a parent loop");
    doc.layers[0].motion.tracks[Opacity].keys.clear();
    motion.tracks[PositionX].keys[1].value=120;
    check(f.visible({340,152})==Qt::green,"Moving loop lost its wraparound frame");

    // Equal endpoints can still move between the keys along a spatial curve.
    auto &keys=motion.tracks[PositionX].keys;
    keys={{0,{0}},{2,{0}}};
    keys[0].outgoing=320;
    check(motion.setLoop(PositionX,2,1) && doc.valid(),"Invalid curved loop");
    f.s.select({1,80001});
    check(f.visible({340,152})==Qt::green,"Mistook an arcing loop for a constant hold");
}

void handles() {
    Fixture f;
    f.drag({190, 110}, {140, 70});
    check(f.property == ScaleX && f.value(ScaleX) == 200 && f.value(ScaleY) == 200,
          "Uniform scale");
    f.drag({340, 150}, {316, 150}, Qt::ShiftModifier);
    check(f.value(ScaleX) == 150 && f.value(ScaleY) == 200, "Axis scale or snap");
    f.drag({240, 53}, {337, 152}, Qt::ShiftModifier);
    check(f.property == Rotation && f.value(Rotation) == 90, "Rotation snap");
    auto &doc = f.s.project.doc;
    const auto before = doc.image(12);
    f.drag({240, 150}, {240, 180});
    check(f.property == PivotX && f.value(PivotX) == 20 && doc.image(12) == before,
          "Pivot shifted artwork");
    check(worldTransform(doc, doc.size, 0, 12).map(f.s.row().motion.pivot(doc.size, 12)) ==
          QPointF(240, 180), "Pivot did not follow pointer");
    check(f.s.before.size() == 4 && f.s.history(true) && f.value(PivotX) == 0, "Pivot undo");
    f.drag({220, 150}, {220, 150});
    check(f.s.before.size() == 3, "Click created a key");
}

void groupAndStylus() {
    Fixture f;
    f.group();
    f.c.rotate(90);
    f.c.flip(true);
    f.c.autoKey = false;
    f.drag({230, 140}, {236, 162}, Qt::ShiftModifier);
    check(qAbs(f.value(PositionX) - 22) < 1.e-6 && f.value(PositionY) == 0 && !f.s.row().motion.keyed(),
          "Parent space, view, static positioning or axis lock");
    f.s.select({0, 12});
    f.c.autoKey = true;
    f.c.anchorFirst = false;
    QPointingDevice pen("Pen", 101, QInputDevice::DeviceType::Stylus,
                        QPointingDevice::PointerType::Pen, QInputDevice::Capability::Position, 1, 1);
    auto stylus = [&](QEvent::Type type, QPointF pt) {
        const auto pos = f.c.sceneTransform().map(pt);
        QTabletEvent event(type, &pen, pos, pos, .5, 0, 0, 0, 0, 0, Qt::NoModifier, Qt::LeftButton,
                           type == QEvent::TabletRelease ? Qt::NoButton : Qt::LeftButton);
        QApplication::sendEvent(&f.c, &event);
    };
    stylus(QEvent::TabletPress, {220, 150});
    stylus(QEvent::TabletRelease, {240, 150});
    check(qAbs(f.value(PositionX) - 20) < 1.e-6 && f.s.row().motion.tracks[PositionX].keys.size() == 1 &&
          f.s.before.size() == 2 && f.s.trace.points.isEmpty(), "Stylus failed to animate a group");
    f.s.project.doc.layers[0].locked = true;
    f.s.select({1, 12});
    f.drag({230, 140}, {230, 160});
    check(f.s.before.size() == 2, "Parent lock bypass");
}

void sourcePixels() {
    Fixture f;
    f.group();
    f.s.project.doc.layers[1].motion.tracks[PositionX].base = 40;
    f.c.setMotionMode(false);
    f.c.tool = Tool::Select;
    f.drag({255, 236}, {225, 260});
    check(f.c.hasSelection() && f.c.selectionMask().constScanLine(150)[300] > 0 &&
          f.c.selectionMask().constScanLine(248)[240] == 0, "Selection missed source pixels");
    f.c.tool = Tool::Pen;
    f.c.color = Qt::green;
    f.drag({240, 250}, {240, 250});
    check(f.s.trace.points.first().position == QPointF(300, 150) &&
          f.s.project.doc.image(12).pixelColor(240, 250) == Qt::green, "Painting on a turned group");
    QColor sampled;
    f.c.picked = [&](QColor color) { sampled = color; };
    f.c.tool = Tool::Picker;
    f.drag({240, 250}, {240, 250});
    check(sampled == Qt::green, "Picker did not sample composed pixels");
    f.c.setMotionMode(true);
    check(!f.c.hasSelection(), "Pixel selection carried into Motion");
    f.c.setMotionMode(false);
    f.c.tool = Tool::Fill;
    f.c.fillOptions.reference = FillOptions::Reference::Visible;
    f.c.color = Qt::blue;
    f.drag({240, 210}, {240, 210});
    const auto result = f.s.project.doc.image(12);
    check(result.pixelColor(240, 210) == Qt::blue && result.pixelColor(273, 232) == Qt::blue &&
          !result.pixelColor(240, 120).alpha(),
          "Fill missed the transformed cel");
    f.c.tool = Tool::Eraser;
    f.s.project.doc.layers[0].motion.tracks[ScaleY].base = 0;
    const auto version = f.s.version;
    f.drag({240, 210}, {245, 210});
    check(f.s.version == version, "Singular transform allowed invisible edits");
    f.s.project.doc.layers[0].motion.tracks[ScaleY].base = 100;
    f.s.project.doc.layers[0].motion.tracks[Opacity].keys[12].value = 0;
    f.drag({240, 210}, {245, 210});
    check(f.s.version == version, "Zero opacity allowed invisible edits");
}
}

int main(int argc, char **argv) {
    QApplication app(argc, argv);
    try {
        previewAndUndo();
        longTimeline();
        parentedOnions();
        handles();
        groupAndStylus();
        sourcePixels();
        std::cout << "Motion handles, preview, undo, stylus, groups and transformed tools passed.\n";
        return 0;
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
