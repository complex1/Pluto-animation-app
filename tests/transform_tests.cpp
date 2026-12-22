#include "canvas.h"
#include "live_transform.h"
#include <QtWidgets>
#include <algorithm>
#include <iostream>
#include <limits>
#include <stdexcept>

using namespace cel;
namespace {
void check(bool ok, const char *message) {
    if (!ok) throw std::runtime_error(message);
}

PixelSelection rectangle(QSize size, QRect bounds, int feather = 0) {
    PixelSelection selection;
    QPainterPath path;
    path.addRect(bounds);
    selection.apply(size, path, SelectionOptions::Operation::Replace, feather);
    return selection;
}

void drag(QWidget &w, QPointF start, QPointF end) {
    for (auto type : {QEvent::MouseButtonPress, QEvent::MouseMove, QEvent::MouseButtonRelease}) {
        const auto point = type == QEvent::MouseButtonPress ? start : end;
        const auto button = type == QEvent::MouseMove ? Qt::NoButton : Qt::LeftButton;
        const auto buttons = type == QEvent::MouseButtonRelease ? Qt::NoButton : Qt::LeftButton;
        QMouseEvent event(type, point, point, point, button, buttons, Qt::NoModifier, Qt::MouseEventNotSynthesized);
        QApplication::sendEvent(&w, &event);
    }
}

struct Fixture {
    Session s;
    Canvas c{s};
    QSize size{544, 300};
    QRect region{220, 70, 80, 60};
    Fixture() {
        s.project.doc = Document::create(false, size);
        s.select({0, 3});
        c.resize(592, 344);
        c.prepare = c.changed = c.monitor = [] {};
        QImage plate(size, QImage::Format_ARGB32_Premultiplied);
        plate.fill(0);
        QPainter p(&plate);
        p.fillRect(region, Qt::red);
        p.fillRect(231, 80, 9, 7, Qt::green);
        p.fillRect(514, 276, 7, 8, Qt::blue);
        p.end();
        s.pixels().importImage(plate);
    }
    QImage image() const { return s.project.doc.image(s.target.frame); }
    void select() {
        c.tool = Tool::Select;
        const auto map = c.sceneTransform();
        drag(c, map.map(QRectF(region).topLeft()), map.map(QRectF(region).bottomRight()));
        check(c.hasSelection(), "Could not select test area");
    }
};

void pixelsAcrossTiles() {
    Fixture f;
    auto &s = f.s;
    auto &doc = s.project.doc;
    check(doc.layers[0].split(7, doc.nextId++), "Split failed");
    doc.layers[0].alphaLocked = true;
    const auto source = f.image();
    const auto original = s.pixels().tiles;
    auto selection = rectangle(f.size, f.region);
    check(!transformPixels(s, selection, QTransform()) &&
          !transformPixels(s, selection, QTransform::fromScale(0, 1)) &&
          !transformPixels(s, selection, QTransform::fromTranslate(400, 0)) &&
          s.before.isEmpty() && s.pixels().tiles == original, "Rejected edits changed pixels or history");
    const auto move = QTransform::fromTranslate(142, 93);
    const auto lift = PixelLift::from(s, selection);
    check(bool(lift), "Lift failed");
    const auto preview = lift->preview(s, move, true);
    check(preview && f.image() == source && !s.dirty(), "Preview modified artwork");
    check(transformPixels(s, selection, move) && f.image() == preview->image(3), "Preview and commit differ");
    const auto image = f.image();
    check(image.pixelColor(375, 177) == Qt::green && image.pixelColor(516, 278) == Qt::blue &&
          !image.pixelColor(233, 84).alpha(), "Selection moved excluded pixels or copied instead of cutting");
    check(doc.image(0) == image && doc.image(7) == source, "Hold or split neighbor changed unexpectedly");
    check(selection.mask.constScanLine(177)[375] == 255 && !selection.mask.constScanLine(84)[233] &&
          selection.outline.contains({375, 177}), "Selection did not follow transformed pixels");
    check(s.pixels().tiles[5].cacheKey() == original[5].cacheKey(), "Unrelated tile was detached");
    check(s.before.size() == 1 && s.history(true, &selection) && s.pixels().tiles == original &&
          selection.outline.contains({233,84}) && selection.mask.constScanLine(84)[233] == 255 &&
          s.history(false, &selection) && f.image() == image && selection.outline.contains({375,177}), "Transform undo or redo lost pixels");
}

void pivotAndFiltering() {
    PixelPose pose{{77, 86}, {20, 50}, 35, -1.75, .8, {}};
    const auto old = pose.matrix();
    pose.repivot({-10, 125});
    for (QPointF point : {QPointF(0, 0), QPointF(128, 87), QPointF(14, 177)})
        check(QLineF(old.map(point), pose.matrix().map(point)).length() < 1e-8, "Pivot moved image");
    pose.rotation += 30;
    check(QLineF(pose.matrix().map(pose.pivot), {-10, 125}).length() < 1e-8, "Rotation moved pivot");

    Fixture f;
    auto &s = f.s;
    auto soft = rectangle(f.size, f.region, 4);
    const int alpha = soft.mask.constScanLine(100)[220];
    check(alpha > 0 && alpha < 255 && transformPixels(s, soft, QTransform::fromTranslate(0, 100)) &&
          f.image().pixelColor(220, 200).alpha() == alpha &&
          f.image().pixelColor(220, 100).alpha() == 255 - alpha &&
          soft.mask.constScanLine(200)[220] == alpha, "Feather coverage lost");
    check(s.history(true), "Feather undo");
    auto region = rectangle(f.size, f.region);
    auto lift = PixelLift::from(s, region);
    const auto shift = QTransform::fromTranslate(100.5, 0);
    const auto smooth = lift->preview(s, shift, true)->image(0).pixelColor(320, 82).alpha();
    const auto nearest = lift->preview(s, shift, false)->image(0).pixelColor(320, 82).alpha();
    check(smooth > 120 && smooth < 135 && (nearest == 0 || nearest == 255), "Sampling modes do not differ");
    pose = {{260, 100}, {}, 90, -1, .5, {}};
    check(transformPixels(s, region, pose.matrix(), false) && f.image().pixelColor(268, 126) == Qt::green &&
          f.image().pixelColor(285, 110).alpha() == 0, "Rotation, independent scale or flip failed");
    PixelSelection all;
    check(transformPixels(s, all, QTransform::fromTranslate(-20, 0)) && all.mask.isNull() &&
          f.image().pixelColor(496, 278) == Qt::blue, "Whole artwork transform failed");
}

void projectiveSampling() {
    Fixture f;
    auto selection = rectangle(f.size, f.region);
    const auto original = f.image(), originalMask = selection.mask;
    const auto lift = PixelLift::from(f.s, selection);
    check(bool(lift), "Projective lift failed");
    const auto local = QTransform::fromTranslate(-220, -70);
    const auto target = QTransform::fromTranslate(340.15, 120.2);
    // A pole through the selection or its sampling border cannot be accepted.
    for (double k : {-1. / 40., -1. / 80.5, std::numeric_limits<double>::quiet_NaN()}) {
        const auto invalid = local * QTransform(1, 0, k, 0, 1, 0, 0, 0, 1) * target;
        check(!lift->preview(f.s, invalid, true) && !transformPixels(f.s, selection, invalid) &&
              f.s.before.isEmpty() && f.image() == original && selection.mask == originalMask,
              "Unsafe perspective changed the artwork or selection");
    }
    // The denominator varies in both directions and is positive over the
    // clip even though the projected horizon cuts the unselected page.
    const auto warp = local * QTransform(1.7, 0, 1. / 160., 0, 2.1, 1. / 220., 0, 0, 1) * target;
    // Wand selections have no vector outline. The horizon can intersect the
    // page outside the selection, so compare the on-canvas edge before/after.
    auto edge = [&](const QImage &mask, const QTransform &mapping) {
        QImage result(f.size, QImage::Format_ARGB32_Premultiplied);
        result.fill(0);
        QPainter painter(&result);
        painter.setTransform(mapping);
        PixelSelection{{}, mask}.paintOverlay(painter, Qt::black, false);
        painter.end();
        return result;
    };
    const auto previewEdge = edge(originalMask, warp);
    QImage transparent(f.size, QImage::Format_ARGB32_Premultiplied);
    transparent.fill(0);
    check(previewEdge != transparent, "Perspective hid the wand selection edge");
    for (bool smooth : {false, true}) {
        const auto draft = lift->preview(f.s, warp, smooth);
        check(draft && f.image() == original && transformPixels(f.s, selection, warp, smooth),
              "Could not preview and apply perspective");
        const auto image = f.image();
        check(image == draft->image(3) && !image.pixelColor(234, 84).alpha() &&
              image.pixelColor(516, 278) == Qt::blue && selection.mask.size() == f.size &&
              selection.outline.contains(warp.map(QPointF(260, 100))),
              "Perspective altered excluded pixels, left a copy or differed from preview");
        if (!smooth)
            check(edge(selection.mask, {}) == previewEdge, "Perspective shifted the wand edge on Apply");
        auto coverage = [smooth](double p, double start, double end) {
            if (!smooth) return p >= start && p < end ? 1. : 0.;
            return std::clamp(.5 + std::min(p - start, end - p), 0., 1.);
        };
        // Solve the inverse analytically at each pixel center. Check the
        // opaque silhouette, the green patch within it and the mask.
        for (int y = 115; y < 230; ++y) for (int x = 335; x < 440; ++x) {
            const double u = (x + .5 - 340.15) / 1.7, v = (y + .5 - 120.2) / 2.1;
            const double w = 1. - u / 160. - v / 220., sx = u / w, sy = v / w;
            const auto expectedAlpha = qRound(255 * coverage(sx, 0, 80) * coverage(sy, 0, 60));
            const auto expectedGreen = qRound(255 * coverage(sx, 11, 20) * coverage(sy, 10, 17));
            const auto pixel = image.pixel(x, y);
            check(qAbs(qAlpha(pixel) - expectedAlpha) <= 2 && qAbs(qGreen(pixel) - expectedGreen) <= 2 &&
                  selection.mask.constScanLine(y)[x] == qAlpha(pixel),
                  "Perspective did not sample the correct source pixel or align the mask");
        }
        check(f.s.history(true, &selection) && f.image() == original && selection.mask == originalMask,
              "Perspective undo lost the original pixels or selection");
    }
}

void handleModes() {
    PixelHandles h;
    const QRectF bounds(220, 70, 80, 60);
    h.reset(bounds);
    QTransform view;
    view.translate(650, 120).rotate(-25).scale(-1.5, 1.5);
    auto pull = [&](QPointF start, QPointF end) {
        check(h.press(view.map(start), view, {}), "Handle not reachable");
        h.move(view.map(end), view, {}, true);
    };
    auto maps = [&](QPointF from, QPointF to) {
        return QLineF(h.pose.matrix().map(from), to).length() < 1.e-7;
    };
    pull({300, 130}, {320, 115});
    check(h.mode == TransformMode::Normal && h.pose.scaleX > 1 &&
          qFuzzyCompare(h.pose.scaleX, h.pose.scaleY), "Normal corner stretched the aspect ratio");
    h.reset(bounds);
    h.mode = TransformMode::Free;
    pull({300, 130}, {320, 115});
    check(maps({300, 130}, {320, 115}) && maps({220, 70}, {200, 85}),
          "Free corner failed to resize independently around the pivot");
    pull({320, 100}, {340, 110});
    check(maps({300, 130}, {340, 115}) && maps({220, 70}, {180, 85}),
          "Free edge changed the other dimension");
    h.mode = TransformMode::Normal;
    pull({340, 115}, {1800, 500});
    check(qFuzzyCompare(h.pose.scaleX, 10.) && qFuzzyCompare(h.pose.scaleY, 2.5),
          "Normal resize lost the free proportions at the scale limit");

    h.reset(bounds);
    h.mode = TransformMode::Skew;
    pull({260, 70}, {284, 85});
    check(h.pose.matrix().isAffine() && maps({220, 70}, {244, 70}) && maps({300, 70}, {324, 70}) &&
          maps({300, 130}, {300, 130}) && maps({220, 130}, {220, 130}),
          "Skew did not slide the selected edge parallel to its opposite");
    h.mode = TransformMode::Perspective;
    pull({324, 70}, {340, 88});
    check(!h.pose.matrix().isAffine() && maps({220, 70}, {244, 70}) && maps({300, 70}, {340, 88}) &&
          maps({300, 130}, {300, 130}) && maps({220, 130}, {220, 130}),
          "Perspective failed to pin three corners on the skewed rectangle");
    const auto warp = h.pose.matrix();
    pull({340, 88}, {213, 144});
    check(h.pose.matrix() == warp, "Perspective allowed the quadrilateral to fold over");
    const QPointF pivot(275, 112);
    const auto fixed = warp.inverted().map(pivot);
    h.pose.repivot(pivot);
    for (auto point : QPolygonF(bounds))
        check(maps(point, warp.map(point)), "Repivot moved a perspective corner");
    h.pose.rotation = 40;
    check(maps(fixed, pivot), "Rotation around a warped pivot moved the pivot");
}

void clipboard() {
    Fixture f;
    f.select();
    auto &s = f.s;
    const auto original = f.image();
    check(f.c.copyPixels() && f.c.hasPixelClipboard() && !s.dirty(), "Copy dirtied project");
    check(f.c.copyPixels(true) && !f.image().pixelColor(233, 84).alpha() &&
          f.image().pixelColor(516, 278) == Qt::blue, "Cut damaged source");
    check(f.c.pastePixels(true) && f.image() == original && s.drawing()->artwork.size() == 1,
          "Merge failed to restore opaque cutout");
    check(s.history(true) && s.history(true) && f.image() == original, "Clipboard undo failed");
    check(s.edit(ExposureEdit::Delete) && !s.drawing() && f.c.pastePixels() && s.drawing()->begin == 3 &&
          s.drawing()->end == 4 && f.image().pixelColor(233, 84) == Qt::green &&
          !f.image().pixelColor(516, 278).alpha(), "Paste into a gap lost timing or copied excluded pixels");
    check(s.history(true) && !s.drawing() && s.history(true), "Gap paste took multiple undo steps");

    auto &items = s.project.doc.layers[0].drawings[0].artwork;
    Artwork header, mask = items.at(0);
    header.pixels.size = f.size;
    header.stack.group = true;
    header.locked = true;
    items[0].stack.depth = 1;
    items[0].stack.clipped = true;
    mask.stack.depth = 1;
    mask.stack.mask = Mask::Hide;
    items.prepend(header);
    items.append(mask);
    s.select({0, 3, 2});
    check(s.project.doc.valid(), "Invalid grouped mask fixture");
    auto region = rectangle(f.size, f.region);
    check(!f.c.copyPixels(true) && !f.c.pastePixels() &&
          !transformPixels(s, region, QTransform::fromTranslate(5, 5)), "Parent lock bypassed");
    items[0].locked = false;
    check(f.c.pastePixels() && s.target.art == 1 && s.artwork()->stack.depth == 1 &&
          !s.artwork()->stack.clipped && s.drawing()->artwork[2].stack.clipped &&
          s.drawing()->artwork[3].stack.mask == Mask::Hide, "Paste detached a clipping chain");
    check(s.history(true) && s.drawing()->artwork.size() == 3, "Layer paste undo");
    s.project.doc = Document::create(false, {150, 150});
    s.select({});
    f.c.clearSelection();
    check(f.c.pastePixels() && f.image().pixelColor(75, 75) == Qt::red &&
          f.c.selectionMask().size() == QSize(150, 150), "Cross-canvas paste was not centered");
}

struct Workspace {
    QWidget host;
    Fixture f;
    std::optional<Document> draft;
    LiveTransform panel{f.s, f.c, &host};

    Workspace() {
        f.c.setParent(&host);
        panel.setGeometry(600, 0, 285, 600);
        host.resize(900, 600);
        panel.prepare = [] {};
        panel.preview = [this](const Document *doc) {
            if (doc) draft = *doc;
            else draft.reset();
            f.c.previewInspector(doc);
        };
        panel.closeRequested = [this] {
            f.c.setInspector(nullptr);
            panel.closeTool();
        };
        host.show();
        QApplication::processEvents();
    }
    ~Workspace() { f.c.setInspector(nullptr); }
    template<class T> T *get(const char *name) {
        auto *control = panel.findChild<T *>("transform" + QString::fromUtf8(name));
        check(control, name);
        return control;
    }
    QDoubleSpinBox *field(const char *name) { return get<QDoubleSpinBox>(name); }
    QPushButton *button(const char *name) { return get<QPushButton>(name); }
    void open() {
        f.c.setInspector(&panel);
        check(panel.open() && panel.active(), "Could not start the live transform");
        f.c.setFocus();
        QApplication::processEvents();
        check(panel.isVisible() && f.c.isVisible() && panel.window() == f.c.window() &&
              !QApplication::activeModalWidget(), "Transform left the main workspace");
        check(!button("Apply")->isEnabled(), "Identity transform should not be applied");
    }
    void key(Qt::Key code, Qt::KeyboardModifiers mods = {}) {
        QKeyEvent event(QEvent::KeyPress, code, mods);
        QApplication::sendEvent(&f.c, &event);
    }
};

void groupTransforms() {
    Workspace w;
    auto &s=w.f.s;
    auto &doc=s.project.doc;
    auto &rows=doc.layers;
    const auto original=w.f.image();
    const int ink=rows.first().id;
    rows[0].stack.depth=1;
    Layer group{doc.nextId++,"Actor",true,false,{}};
    group.stack.group=group.stack.collapsed=true;
    group.stack.blend=Blend::PassThrough;
    rows.prepend(group);
    s.select({0,3});
    check(doc.valid() && w.f.image()==original,"Invalid group fixture");
    w.open();
    w.field("X")->setValue(-12);
    check(w.draft && w.draft->image(3).pixelColor(222,81)==Qt::green &&
          w.f.image()==original && !s.dirty(),"Group transform did not preview on the canvas");
    w.key(Qt::Key_Escape);
    check(!s.dirty() && !w.draft && !w.panel.active(),"Cancelled group edited the document");
    w.open();
    w.field("X")->setValue(-12);
    check(w.panel.apply() && s.before.size()==1 && rows[0].stack.group && rows[1].id==ink &&
          rows[0].motion.value(PositionX,3)==-12 && doc.image(9).pixelColor(222,81)==Qt::green,
          "Applying a group transform lost its structure or only changed one frame");
    check(s.history(true) && w.f.image()==original,"Undo did not restore the group");

    auto &keys=rows[0].motion.tracks[PositionY].keys;
    keys.insert(0,Key{0});
    keys.insert(10,Key{-10});
    const auto motion=rows[0].motion;
    w.open();
    w.field("X")->setValue(6);
    check(w.panel.apply() && rows[0].motion==motion && doc.image(10).pixelColor(240,71)==Qt::green,
          "Group transform discarded motion keys or child animation");
    check(s.history(true),"Undo animated group");
    auto source=GroupTransform::from(s);
    check(bool(source),"Failed to start group warp");
    PixelPose pose;
    pose.warp.shear(.05,0.);
    auto skew=source->preview(s,pose,true,false);
    check(skew && skew->valid() && skew->layers[0].motion==motion &&
          skew->image(3)!=w.f.image(),"Skew lost group animation");
    pose.warp=QTransform(1,0,.0002,0,1,0,0,0,1);
    auto warp=source->preview(s,pose,true,false);
    check(warp && warp->valid() && warp->layers[0].effects.first().type==Fx::Perspective &&
          warp->image(3)!=w.f.image(),"Group perspective was not editable");
    rows[0].locked=true;
    check(!w.panel.open(),"Locked group accepted edits");

    Workspace art;
    auto &session=art.f.s;
    auto &drawing=session.project.doc.layers[0].drawings[0];
    drawing.artwork[0].stack.depth=1;
    Artwork folder;
    folder.name="Colors";
    folder.stack.group=true;
    folder.pixels.size=art.f.size;
    drawing.artwork.prepend(folder);
    session.select({0,3,0});
    check(session.project.doc.valid(),"Invalid artwork fixture");
    art.open();
    art.field("Y")->setValue(-5);
    check(art.panel.apply() && art.f.image().pixelColor(234,77)==Qt::green &&
          session.drawing()->artwork.size()==2 && session.artwork()->stack.group,
          "Artwork group transform failed to preserve layers");
    check(session.history(true) && art.f.image()==original,"Artwork group undo");
    session.project.doc.layers[0].drawings[0].artwork[1].locked=true;
    check(!art.panel.open(),"Group transform would overwrite locked pixels");
}

void liveGestures() {
    Workspace w;
    auto &f = w.f;
    f.select();
    const auto source = f.image(), mask = f.c.selectionMask();
    f.c.rotate(25);
    f.c.flip(true);
    f.c.zoomBy(1.5, QRectF(f.c.rect()).center());
    const auto view = f.c.artworkTransform();
    w.open();
    check(f.c.artworkTransform() == view, "Opening Transform reset the working view");
    const auto before = f.c.grab().toImage();
    drag(f.c, view.map(QPointF(240, 90)), view.map(QPointF(265, 110)));
    check(w.field("X")->value() == 25 && w.field("Y")->value() == 20 &&
          w.button("Apply")->isEnabled() && w.draft && w.draft->image(3).pixelColor(259, 104) == Qt::green,
          "Rotated and mirrored canvas drag did not use artwork coordinates");
    check(f.image() == source && !f.s.dirty() && f.c.selectionMask() == mask &&
          f.c.grab().toImage() != before, "Preview failed to stay on canvas and outside history");
    const auto held = w.draft->image(3);
    const auto stage = f.c.sceneTransform();
    check(w.panel.press(view.map(QPointF(265, 110)), stage, {}), "Could not start another drag");
    w.panel.move(view.map(QPointF(285, 130)), stage, {}, false);
    check(w.draft && w.draft->image(3) != held && f.c.cancelInspectorGesture() &&
          w.panel.active() && w.draft && w.draft->image(3) == held,
          "Interrupted drag did not restore the previous draft");
    check(w.panel.keyPress(Qt::Key_Escape, {}) && !w.panel.active() && !w.draft &&
          f.image() == source && f.c.selectionMask() == mask && f.s.before.isEmpty(),
          "Escape failed to discard the preview");
    f.c.resetView();
    w.open();
    w.key(Qt::Key_Right, Qt::ShiftModifier);
    w.key(Qt::Key_Down);
    check(w.field("X")->value() == 10 && w.field("Y")->value() == 1 &&
          w.draft && !f.s.dirty(), "Canvas arrow nudges did not update the draft");
    const auto expected = w.draft->image(3);
    w.key(Qt::Key_Return);
    const auto moved = f.c.selectionMask();
    check(!w.panel.active() && !w.draft && f.s.before.size() == 1 && f.image() == expected &&
          f.image().pixelColor(244, 85) == Qt::green && !f.image().pixelColor(224, 84).alpha() &&
          f.image().pixelColor(516, 278) == Qt::blue && !moved.isNull() &&
          !moved.constScanLine(84)[224] && moved.constScanLine(84)[304] == 255,
          "Return did not apply the preview and selection in a single edit");
    check(f.c.history(true) && f.image() == source && f.c.selectionMask() == mask &&
          f.c.history(false) && f.image() == expected && f.c.selectionMask() == moved,
          "Undo or redo lost the live selection");
}

void liveControls() {
    Workspace w;
    auto &f = w.f;
    f.select();
    w.open();
    const auto view = f.c.artworkTransform();
    drag(f.c, view.map(QPointF(300, 130)), view.map(QPointF(340, 160)));
    check(w.field("Width")->value() == 200 && w.field("Height")->value() == 200,
          "Corner did not scale the pixel bounds about the center");
    w.button("Reset")->click();
    const auto pivot = view.map(QPointF(270, 110));
    drag(f.c, view.map(QPointF(260, 100)), pivot);
    check(!w.button("Apply")->isEnabled(), "Moving only the pivot changed the artwork");
    const auto knob = view.map(QPointF(260, 70)) - QPointF(0, 16);
    const auto radius = knob - pivot;
    drag(f.c, knob, pivot + QPointF(-radius.y(), radius.x()));
    check(w.field("Angle")->value() == 90 && w.draft &&
          w.draft->image(3).pixelColor(295, 74) == Qt::green, "Rotation did not use the new pivot");
    w.button("Reset")->click();
    w.field("Width")->setValue(150);
    check(w.field("Height")->value() == 150, "Linked scale changed the proportions");
    w.button("Free")->click();
    w.field("Height")->setValue(80);
    check(w.field("Width")->value() == 150 && w.button("Free")->isChecked() &&
          !w.button("Normal")->isChecked(), "Free scale still links the two dimensions");
    w.button("Normal")->click();
    w.field("Height")->setValue(160);
    check(w.field("Width")->value() == 300, "Normal scale discarded the current aspect ratio");
    w.field("Width")->setValue(150);
    check(w.field("Height")->value() == 80, "Normal width did not resize proportionally");
    w.field("Angle")->setValue(30);
    w.button("FlipX")->click();
    check(w.field("Width")->value() == 150 && w.button("FlipX")->isChecked() &&
          w.draft && w.draft->image(3) != f.image(), "Independent scale, rotation or flip failed");
    w.button("Reset")->click();
    check(!w.button("Apply")->isEnabled() && !w.button("FlipX")->isChecked() &&
          w.field("Angle")->value() == 0 && w.field("Width")->value() == 100 &&
          w.field("Height")->value() == 100, "Reset did not restore the original pose");
    w.field("X")->setValue(100.5);
    check(w.draft && qAbs(w.draft->image(3).pixelColor(320, 82).alpha() - 128) <= 1,
          "Bilinear preview lost edge coverage");
    w.get<QComboBox>("Sampling")->setCurrentIndex(1);
    check(bool(w.draft), "Sampling change cleared the preview");
    const auto alpha = w.draft->image(3).pixelColor(320, 82).alpha();
    check(alpha == 0 || alpha == 255, "Nearest preview unexpectedly softened the edge");
    w.field("X")->setValue(800);
    check(!w.button("Apply")->isEnabled() && !w.panel.apply() && !f.s.dirty(),
          "Off-canvas transform erased the artwork");
    w.button("Cancel")->click();
    check(!w.panel.active() && !w.draft && f.s.before.isEmpty(), "Cancel created an edit");
    f.c.clearSelection();
    w.open();
    w.field("X")->setValue(-20);
    w.button("Apply")->click();
    check(!f.c.hasSelection() && f.image().pixelColor(496, 278) == Qt::blue &&
          f.image().pixelColor(214, 84) == Qt::green && f.s.before.size() == 1,
          "Whole artwork apply did not move every painted island");
}

void inlineActions() {
    Workspace w;
    auto &f = w.f;
    f.select();
    w.open();
    const auto source = f.image(), mask = f.c.selectionMask();
    PixelHandles pose;
    pose.reset(f.region);
    auto controls = [&] { return pose.actions(f.c.artworkTransform(), f.c.rect()); };
    const auto initial = controls();
    for (QRect area : {QRect(0,0,233,f.c.height()),QRect(336,0,256,f.c.height())}) {
        const auto visible=pose.actions(f.c.artworkTransform(),area);
        check(QRectF(area).contains(visible.panel),"Action controls hidden behind the drawer");
    }
    const auto bounds = f.c.artworkTransform().mapRect(QRectF(f.region));
    check(initial.panel.top() > bounds.bottom() &&
          std::abs(initial.panel.center().x() - bounds.center().x()) < 1.,
          "Action controls not centered below the selection");
    drag(f.c, initial.apply.center(), initial.apply.center() + QPointF(5, 3));
    check(w.panel.active() && !w.draft && !f.s.dirty(),
          "Disabled on-canvas Apply started a drag or committed an identity transform");
    w.key(Qt::Key_Right, Qt::ShiftModifier);
    pose.pose.offset = {10, 0};
    f.c.rotate(25);
    f.c.flip(true);
    f.c.zoomBy(1.2, QRectF(f.c.rect()).center());
    const auto bar = controls();
    check(bar.panel != initial.panel && bar.panel.size() == initial.panel.size() &&
          w.panel.cursorAt(bar.apply.center(), {}) == Qt::PointingHandCursor &&
          w.panel.cursorAt(bar.cancel.center(), {}) == Qt::PointingHandCursor,
          "Navigation changed the size or hit targets of the transform controls");
    drag(f.c, bar.apply.center(), bar.cancel.center());
    check(w.panel.active() && w.draft && w.field("X")->value() == 10 && !f.s.dirty(),
          "Dragging off Apply committed, cancelled or moved the selection");
    check(w.panel.press(bar.apply.center(), {}, {}) && f.c.cancelInspectorGesture() &&
          w.panel.active() && w.draft && !f.s.dirty(), "Interrupted Apply lost the draft");
    drag(f.c, bar.cancel.center(), bar.cancel.center());
    check(!w.panel.active() && !w.draft && f.image() == source && f.c.selectionMask() == mask &&
          f.s.before.isEmpty(), "On-canvas Cancel changed pixels, selection or history");

    f.c.resetView();
    w.open();
    w.field("Y")->setValue(160);
    w.button("Free")->click();
    pose.pose.offset = {0, 160};
    const auto nearEdge = controls();
    const auto handle = f.c.artworkTransform().map(QPointF(260, 290));
    check(QRectF(f.c.rect()).contains(nearEdge.panel) &&
          nearEdge.hit(handle) == TransformActions::None && w.panel.cursorAt(handle, {}) == Qt::SizeVerCursor,
          "Transform controls obscured a lower edge handle or left the visible canvas");
    const auto expected = w.draft->image(3);
    drag(f.c, nearEdge.apply.center(), nearEdge.apply.center());
    check(!w.panel.active() && !w.draft && f.image() == expected && f.s.before.size() == 1 &&
          f.c.history(true) && f.image() == source && f.c.selectionMask() == mask,
          "On-canvas Apply did not produce one reversible edit");
}

void liveWarp() {
    Workspace w;
    auto &f = w.f;
    f.select();
    const auto source = f.image(), mask = f.c.selectionMask();
    w.open();
    check(w.button("Normal")->isChecked(), "Transform did not start in Normal");
    const auto view = f.c.artworkTransform();
    auto pull = [&](QPointF from, QPointF to) { drag(f.c, view.map(from), view.map(to)); };
    w.button("Skew")->click();
    pull({260, 70}, {284, 70});
    check(w.draft && w.draft->image(3).pixelColor(252, 83) == Qt::green,
          "Skew failed to preview on the active drawing");
    const auto skewed = w.draft->image(3);
    w.button("Perspective")->click();
    check(w.draft && w.draft->image(3) == skewed && !w.button("Skew")->isChecked(),
          "Switching to Perspective changed the draft");
    check(w.panel.press(view.map(QPointF(244, 70)), f.c.sceneTransform(), {}), "Corner press failed");
    w.panel.move(view.map(QPointF(261, 90)), f.c.sceneTransform(), {}, false);
    check(w.draft && w.draft->image(3) != skewed && f.c.cancelInspectorGesture() &&
          w.draft && w.draft->image(3) == skewed, "Canceling a corner drag lost the earlier skew");
    pull({244, 70}, {261, 90});
    check(w.draft && w.draft->image(3) != skewed && f.image() == source && f.c.selectionMask() == mask &&
          f.s.before.isEmpty() && !QApplication::activeModalWidget(), "Corner preview leaked into the document");
    const auto expected = w.draft->image(3);
    w.button("Free")->click();
    w.button("Normal")->click();
    check(w.draft && w.draft->image(3) == expected && w.panel.apply() &&
          f.s.before.size() == 1 && f.image() == expected, "Switching modes changed the applied warp");
    const auto warpedMask = f.c.selectionMask();
    check(warpedMask != mask && f.c.history(true) && f.image() == source && f.c.selectionMask() == mask &&
          f.c.history(false) && f.image() == expected && f.c.selectionMask() == warpedMask,
          "Warp history lost pixels or the transformed selection");
    w.open();
    w.button("Perspective")->click();
    const auto lift = PixelLift::from(f.s, f.c.pixelSelection());
    check(bool(lift), "Could not lift an applied warp");
    const QRectF box = lift->clip.bounds;
    pull(box.topRight(), box.topRight() + QPointF(15, -5));
    check(bool(w.draft), "Could not edit an applied warp");
    w.button("Reset")->click();
    check(!w.draft && !w.button("Apply")->isEnabled() && f.image() == expected,
          "Reset did not clear perspective");
}

void tabletDrag() {
    Workspace w;
    w.f.select();
    w.open();
    auto &canvas=w.f.c;
    const auto view=canvas.artworkTransform();
    QPointingDevice pen{"Test stylus",154,QInputDevice::DeviceType::Stylus,QPointingDevice::PointerType::Pen,
        QInputDevice::Capability::Position|QInputDevice::Capability::Pressure,1,1};
    w.button("Snap")->click();
    for (auto type:{QEvent::TabletPress,QEvent::TabletMove,QEvent::TabletRelease}) {
        const auto pos=view.map(type==QEvent::TabletPress ? QPointF(235,85) : QPointF(261.2,97));
        const bool up=type==QEvent::TabletRelease;
        QTabletEvent event(type,&pen,pos,pos,up ? 0. : .6,0,0,0,0,0,Qt::ShiftModifier,
                           Qt::LeftButton,up ? Qt::NoButton : Qt::LeftButton);
        QApplication::sendEvent(&canvas,&event);
    }
    check(w.field("X")->value()==26 && w.field("Y")->value()==0 && w.draft && !w.f.s.dirty(),
          "Tablet drag ignored axis constraint or snapping");
    w.button("Zoom")->click();
    check(canvas.viewScale()>1. && w.panel.active() && w.field("X")->value()==26,
          "Zoom lost the active pose");
    w.button("Cancel")->click();
    check(!w.f.s.dirty() && !w.draft, "Stylus preview leaked into project");
}

void liveGuards() {
    for (int change = 0; change < 3; ++change) {
        Workspace w;
        auto &f = w.f;
        auto &doc = f.s.project.doc;
        check(doc.layers[0].split(7, doc.nextId++), "Could not split test drawing");
        f.select();
        const auto source = f.image();
        w.open();
        w.key(Qt::Key_Right);
        check(bool(w.draft), "Missing draft before changing the target");
        if (change == 0) f.s.select({0, 8});
        if (change == 1) f.c.clearSelection();
        if (change == 2) doc.layers[0].locked = true;
        w.panel.sync();
        check(!w.panel.apply() && !f.s.dirty() && doc.image(3) == source && doc.image(8) == source,
              "Stale transform edited a different drawing, mask or locked layer");
    }
}
}

int main(int argc, char **argv) {
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QApplication app(argc, argv);
    try {
        pixelsAcrossTiles();
        pivotAndFiltering();
        projectiveSampling();
        handleModes();
        clipboard();
        liveGestures();
        liveControls();
        inlineActions();
        groupTransforms();
        liveWarp();
        tabletDrag();
        liveGuards();
        std::cout << "Normal, Free, Skew, Perspective, soft masks, pivot, clipboard, locks, undo and preview passed.\n";
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
