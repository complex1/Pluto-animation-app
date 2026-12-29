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
    check(h.press(view.map(bounds.topLeft())+QPointF(11,0),view,{}) && !h.moving(),
          "Near miss on the corner moved the artwork");
    h.cancel();
    h.lockY=true;
    h.snap=true;
    h.pose.offset.setY(2.25);
    pull({240,90},{252.6,122});
    check(h.pose.offset==QPointF(13,2.25),"Snapping disturbed a locked fractional coordinate");
    h.lockY=h.snap=false;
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

void penNudge() {
    Workspace w;
    w.f.select();
    const auto original=w.f.image(),mask=w.f.c.selectionMask();
    w.open();
    w.button("LockX")->click();
    check(!w.field("X")->isEnabled() && !w.button("NudgeLeft")->isEnabled(),"X lock left axis controls active");
    w.button("NudgeRight")->click();
    w.button("NudgeUp")->click();
    check(w.field("X")->value()==0 && w.field("Y")->value()==-1 && w.draft,"Axis nudge missed a pixel");
    w.panel.history(true);
    check(!w.draft && !w.panel.canUndo() && w.panel.canRedo(),"Nudge leaked outside local history");
    w.button("LockX")->click();
    w.button("LockY")->click();
    w.button("NudgeDown")->click();
    w.button("NudgeLeft")->click();
    check(w.field("X")->value()==-1 && w.field("Y")->value()==0,"Y lock failed");
    w.button("Cancel")->click();
    check(!w.f.s.dirty() && w.f.image()==original && w.f.c.selectionMask()==mask,"Cancelled nudge altered pixels");
}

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
    w.panel.history(true);
    check(w.panel.active() && !w.draft && w.panel.canRedo() && !s.dirty(),
          "Group transform Undo changed the document");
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

void framedGroupPerspective() {
    Workspace w;
    auto &s=w.f.s;
    auto &doc=s.project.doc;
    doc.layers[0].stack.depth=1;
    Layer group{doc.nextId++,"Framed",true,false,{}};
    group.stack.group=true;
    group.stack.blend=Blend::PassThrough;
    doc.layers.prepend(group);
    // The source is outside the left edge of the aperture. A transform
    // applied to the cropped image cannot recover the green mark.
    doc.frameRect=QRect(315,26,210,196);
    s.select({0,3});
    auto source=GroupTransform::from(s);
    check(doc.valid() && source,"Invalid expanded group fixture");
    PixelPose pose;
    pose.warp=QTransform(1,0,.0002,0,1,0,146,0,1);
    auto expanded=source->preview(s,pose,true,false);
    check(expanded && expanded->valid() && expanded->image(3)==expanded->stageImage(3).copy(doc.frameRect) &&
          expanded->image(3)!=doc.image(3),"Expanded group was warped after the aperture crop");
    Layer camera{doc.nextId++,"Camera",true,false,{}};
    camera.camera=true;
    camera.motion.tracks[PositionX].keys={{3,{7}},{9,{16}}};
    camera.motion.tracks[PositionY].base=4;
    doc.layers.append(camera);
    w.open();
    check(w.button("Perspective")->isEnabled(),"Camera disabled group perspective");
    w.button("Cancel")->click();
    auto cameraDraft=source->preview(s,pose,true,false);
    check(cameraDraft && cameraDraft->valid() && cameraDraft->layers[0].effects.first().stageSpace,
          "Group perspective did not retain stage coordinates");
    for (int frame:{3,9}) {
        const auto crop=doc.frameRect.translated(frame==3 ? 7 : 16,4);
        check(cameraDraft->image(frame)==cameraDraft->stageImage(frame).copy(crop) &&
              cameraDraft->image(frame)!=doc.image(frame),"Camera did not track the projected stage");
    }
    const auto &effects=cameraDraft->layers[0].effects;
    check(!decodeEffects(encodeEffects(effects),23),"Legacy decoder silently ignored stage-space metadata");
    Project project{*cameraDraft,{},0};
    QTemporaryDir dir;
    QString error;
    check(dir.isValid() && save(dir.path(),project,error),"Failed to save perspective group");
    auto loaded=load(dir.path(),error);
    check(loaded && loaded->doc.layers[0].effects==effects && loaded->doc.image(9)==cameraDraft->image(9),
          "Saving lost the camera group's stage coordinates");
    w.f.c.bypassEffects=true;
    w.open();
    check(!w.button("Perspective")->isEnabled() && !source->preview(s,pose,true,true),
          "Bypassing effects allowed an invisible group edit");
    w.f.c.bypassEffects=false;
    w.panel.sync();
    check(w.button("Perspective")->isEnabled(),"Restoring effects left Perspective disabled");
    w.button("Cancel")->click();
    auto fx=makeEffect(Fx::Blur);
    fx.enabled=false;
    doc.layers[0].effects.fill(fx,MaxEffects);
    w.open();
    check(!w.button("Perspective")->isEnabled() && !source->preview(s,pose,true,false),
          "Full group stack accepted another perspective");
    w.field("X")->setValue(6);
    check(w.draft && w.draft->valid() && w.draft->layers[0].effects.size()==MaxEffects &&
          w.draft->stageImage(3)!=doc.stageImage(3),"Effect limit disabled ordinary group transforms");
}

void mixedGroupTransform() {
    Workspace w;
    auto &s=w.f.s;
    auto &doc=s.project.doc;
    const auto parts=[&]() -> QVector<Artwork> & {return doc.layers[0].drawings[0].artwork;};
    parts()[0].stack.depth=1;
    Artwork vector;
    vector.pixels.size=doc.size;
    vector.stack.depth=1;
    VectorShape shape;
    shape.path.addRect(62,65,30,22);
    shape.fill=QColor(Qt::blue);
    shape.stroke=Qt::transparent;
    vector.vectorArt=VectorArt{{shape}};
    vector.motion.tracks[PositionY].keys={{0,{0}},{3,{8}}};
    parts().append(vector);
    Artwork group;
    group.pixels.size=doc.size;
    group.stack.group=true;
    parts().prepend(group);
    s.select({0,3,0});
    const auto ink=parts()[1].pixels.tiles;
    const auto before=doc.image(3);
    check(doc.valid() && before.pixelColor(65,77)==Qt::blue,"Invalid mixed group fixture");
    w.open();
    w.field("X")->setValue(35);
    check(w.panel.apply() && doc.image(3).pixelColor(100,77)==Qt::blue &&
          doc.image(3).pixelColor(269,83)==Qt::green && parts()[1].pixels.tiles==ink &&
          parts()[2].vectorArt==vector.vectorArt && parts()[2].motion==vector.motion,
          "Mixed transform omitted an editable child or changed its source");
    check(s.history(true) && doc.image(3)==before,"Mixed transform could not undo");
    parts()[0].motion.tracks[PositionX].keys={{0,{0}},{3,{6}}};
    const auto motion=parts()[0].motion;
    auto source=GroupTransform::from(s);
    check(source && source->editable,"Animated artwork group lost editable transform");
    PixelPose pose;
    pose.warp=QTransform(1,0,.0002,0,1,0,0,0,1);
    auto draft=source->preview(s,pose,true,false);
    check(draft && draft->valid() && draft->image(3)!=doc.image(3),"Animated artwork warp missing");
    const auto &art=draft->layers[0].drawings[0].artwork;
    check(art[0].motion==motion && art[0].effects.size()==1 && art[0].effects[0].type==Fx::Perspective &&
          art[1].pixels.tiles==ink && art[2].vectorArt==vector.vectorArt && art[2].motion==vector.motion &&
          !source->preview(s,pose,true,true),"Warping a mixed group flattened child animation");
}

void artworkEffectCoordinates() {
    Fixture f;
    auto &doc=f.s.project.doc;
    auto &layer=doc.layers[0];
    layer.motion.tracks[Rotation].base=12;
    layer.motion.tracks[ScaleX].base=72;
    layer.motion.tracks[ScaleY].base=68;
    auto &parts=layer.drawings[0].artwork;
    parts[0].stack.depth=1;
    Artwork group;
    group.pixels.size=doc.size;
    group.stack.group=true;
    group.motion.tracks[PositionX].base=42;
    parts.prepend(group);
    doc.frameRect=QRect(35,21,420,200);
    f.s.artworkScope=true;
    f.c.fx.active=true;
    f.c.fx.index=0;
    for (int part:{0,1}) {
        f.s.select({0,3,part});
        parts[part].effects={makeEffect(part ? Fx::Warp : Fx::Perspective)};
        for (bool camera:{false,true}) {
            f.c.cameraPreview=camera;
            auto map=worldTransform(doc,doc.size,0,3);
            if (camera) map*=doc.cameraFrame(3).inverted();
            map*=f.c.sceneTransform();
            QPointF result;
            f.c.effectMoved=[&](int handle,QPointF position,bool final,int,QPointF) {
                if (handle==0 && final) result=position;
            };
            drag(f.c,map.map(QPointF{}),map.map(QPointF(54.4,15)));
            check(QLineF(result,{10,5}).length()<.001,"Effect handles lost drawing or camera coordinates");
        }
        parts[part].effects.clear();
    }
}

void renderedAlignment() {
    Fixture f;
    auto &doc=f.s.project.doc;
    Layer neighbor{doc.nextId++,"Neighbor",true,false,{doc.blankDrawing(0,doc.length)}};
    auto stripe=[&](QRect box) {
        QImage image(f.size,QImage::Format_ARGB32_Premultiplied);
        image.fill(0);
        QPainter p(&image);
        p.fillRect(box,Qt::blue);
        p.end();
        return image;
    };
    const QRect raw(345,50,20,60);
    neighbor.drawings[0].artwork[0].pixels.importImage(stripe(raw));
    doc.layers.append(neighbor);
    const auto checkRendered=[&](const char *message) {
        auto isolated=doc;
        isolated.layers[0].visible=false;
        isolated.background=QColor{};
        const auto image=isolated.stageImage(3);
        QRect ink;
        for (int y=0;y<image.height();++y)
            for (int x=0;x<image.width();++x)
                if (qAlpha(image.pixel(x,y))) ink|=QRect(x,y,1,1);
        const auto targets=f.c.alignmentTargets();
        check(doc.valid() && !ink.isEmpty() && ink!=raw && targets.size()==2 && targets.last()==QRectF(ink),message);
    };
    doc.layers[1].effects={makeEffect(Fx::Stroke)};
    checkRendered("Magnet ignored stroke filter alpha");
    f.c.bypassEffects=true;
    check(f.c.alignmentTargets().last()==QRectF(raw),"Bypass retained filtered targets");
    f.c.bypassEffects=false;
    doc.layers[1].effects.clear();
    auto &puppet=doc.layers[1].drawings[0].artwork[0].puppet.emplace();
    PuppetPinTrack pin;
    pin.rest={351,75};
    pin.x.base=351;
    pin.y.base=75;
    pin.x.keys={{0,{351}},{3,{426}}};
    puppet.pins.append(pin);
    checkRendered("Magnet missed a keyed Puppet displacement");
    doc.layers[1].drawings[0].artwork[0].puppet.reset();
    auto mesh=gridMesh(QRectF(325,32,62,95),1,1);
    for (int i=0;i<mesh.vertices.size();++i) mesh.offsets[i][3]=PointKey{{-53,37}};
    doc.layers[1].mesh=mesh;
    checkRendered("Magnet missed a deformed mesh");
    doc.layers[1].mesh.reset();
    doc.layers[1].stack.clipped=true;
    Layer mask{doc.nextId++,"Clip",true,false,{doc.blankDrawing(0,doc.length)}};
    mask.stack.mask=Mask::Hide;
    mask.drawings[0].artwork[0].pixels.importImage(stripe({354,42,42,36}));
    doc.layers.append(mask);
    checkRendered("Magnet included hidden mask pixels or clipped ink");
    doc.layers[1].stack.depth=doc.layers[2].stack.depth=1;
    Layer group{doc.nextId++,"Warped",true,false,{}};
    group.stack.group=true;
    auto warp=makeEffect(Fx::Warp);
    for (int i=0;i<warp.params.size();i+=2) warp.params[i].base=-10;
    group.effects={warp};
    doc.layers.insert(1,group);
    checkRendered("Magnet retained raw children beneath a warped group");
    doc.layers[3].visible=false;
    check(f.c.alignmentTargets().size()==1,"Invisible clips created a phantom target");
}

void alignmentAndGroupAccess() {
    Workspace w;
    auto &f=w.f;
    auto &doc=f.s.project.doc;
    Layer neighbor{doc.nextId++,"Neighbor",true,false,{doc.blankDrawing(0,doc.length)}};
    QImage stripe(f.size,QImage::Format_ARGB32_Premultiplied);
    stripe.fill(0);
    {
        QPainter p(&stripe);
        p.fillRect(345,50,20,60,Qt::blue);
    }
    neighbor.drawings.first().artwork.first().pixels.importImage(stripe);
    neighbor.motion.tracks[PositionX].base=15;
    doc.layers.append(neighbor);
    f.select();
    f.c.rotate(12);
    f.c.flip(true);
    w.open();
    const auto view=f.c.artworkTransform();
    auto translate=[&](double x,double y) {
        const QPointF at(240,90);
        drag(f.c,view.map(at),view.map(at+QPointF(x,y)));
    };
    translate(57,-67);
    check(w.field("X")->value()==57 && w.field("Y")->value()==-67,"Snap enabled without magnet");
    w.button("Reset")->click();
    w.button("Snap")->click();
    translate(57,-67);
    check(w.field("X")->value()==60 && w.field("Y")->value()==-70,
          "Magnet missed the transformed sibling edge or canvas edge");
    w.button("Reset")->click();
    translate(10,48);
    check(w.field("X")->value()==12 && w.field("Y")->value()==50,"Magnet missed the stage center");
    w.button("Cancel")->click();
    check(!f.s.dirty(),"Magnet altered source pixels");

    for (auto &layer:doc.layers) layer.stack.depth=1;
    Layer group{doc.nextId++,"Stack",true,false,{}};
    group.stack.group=group.stack.collapsed=true;
    group.stack.blend=Blend::PassThrough;
    doc.layers.prepend(group);
    f.s.select({0,3});
    f.c.setMotionMode(true);
    auto doubleClick=[&](QPointF at) {
        const auto pos=f.c.sceneTransform().map(at);
        QMouseEvent event(QEvent::MouseButtonDblClick,pos,pos,pos,Qt::LeftButton,Qt::LeftButton,Qt::NoModifier);
        QApplication::sendEvent(&f.c,&event);
    };
    doubleClick({165,89});
    check(f.s.target.row==0 && !f.s.dirty(),"Transparent area selected a group child");
    doubleClick({370,85});
    check(f.s.target.row==2 && f.s.target.frame==3 && !doc.layers[0].stack.collapsed,
          "Double-click missed the transformed child behind a transparent foreground");
    f.s.select({0,3});
    doc.layers[2].visible=false;
    doubleClick({370,85});
    check(f.s.target.row==0,"Hidden child became a selection target");
    doubleClick({245,85});
    check(f.s.target.row==1 && f.c.motionMode(),"Double-click failed to retain Motion mode");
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

void liveHistory() {
    Workspace w;
    auto &f = w.f;
    check(f.s.edit(ExposureEdit::Split) && f.s.edit(ExposureEdit::Clear) && f.s.history(true),
          "Could not seed document history");
    f.select();
    const auto source = f.image(), mask = f.c.selectionMask();
    const auto version = f.s.version;
    bool undo = false, redo = false;
    auto &panel = w.panel;
    panel.historyChanged = [&] { undo = panel.canUndo(); redo = panel.canRedo(); };
    w.open();
    panel.history(true);
    panel.history(false);
    check(!undo && !redo && panel.active(), "New transform inherited history");
    const auto view = f.c.artworkTransform();
    const auto start = view.map(QPointF(235, 85));
    check(panel.press(start, {}, {}), "Could not start transform history gesture");
    for (int i = 1; i < 5; ++i) panel.move(start + QPointF(5 * i, 0), {}, {}, false);
    check(!undo && w.draft, "Each drag preview became an Undo step");
    panel.move(start + QPointF(20, 0), {}, {}, true);
    check(undo && !redo && w.draft, "Completed drag did not enable Undo");
    const auto moved = w.draft->image(3);
    w.field("Angle")->setValue(35);
    panel.history(true);
    check(undo && redo && w.draft && w.draft->image(3) == moved && w.field("Angle")->value() == 0,
          "Undo of a field edit lost the earlier drag");
    panel.history(true);
    check(!undo && redo && !w.draft && panel.active() && !w.button("Apply")->isEnabled(),
          "Undo to identity closed Transform or left a preview");
    w.button("Reset")->click();
    panel.history(false);
    check(undo && redo && w.draft && w.draft->image(3) == moved, "No-op Reset discarded redo");
    w.key(Qt::Key_Down);
    check(undo && !redo && w.field("Y")->value() == 1, "Nudge kept the old redo branch");
    auto *filter = w.get<QComboBox>("Sampling");
    filter->setCurrentIndex(1);
    panel.history(true);
    check(filter->currentIndex() == 0 && redo, "Undo did not restore sampling");
    w.key(Qt::Key_Escape);
    check(!panel.active() && !undo && !redo && !w.draft && f.image() == source &&
          f.c.selectionMask() == mask && f.s.version == version && f.s.before.size() == 1 &&
          f.s.after.size() == 1, "Cancel changed document history, pixels or selection");
    w.open();
    check(!panel.canUndo() && !panel.canRedo(), "Reopened transform inherited a prior session");
    w.field("X")->setValue(12);
    w.button("FlipX")->click();
    panel.history(true);
    check(!w.button("FlipX")->isChecked() && panel.apply() && !undo && !redo &&
          f.s.before.size() == 2 && f.s.after.isEmpty() && f.c.history(true) &&
          f.image() == source && f.c.selectionMask() == mask,
          "Apply did not produce a single reversible document edit");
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

void pastePreview() {
    Workspace w;
    auto &f=w.f;
    auto &s=f.s;
    check(f.c.copyPixels(), "Could not prime the pixel clipboard");
    const auto previous=f.c.copiedPixels()->pixels.cacheKey();
    auto view=f.c.viewState();
    view.selection=rectangle(f.size,f.region,4);
    f.c.restoreView(view);
    const auto source=f.image(),mask=f.c.selectionMask();
    const int coverage=mask.constScanLine(100)[220];
    f.c.setInspector(&w.panel);
    check(w.panel.openDuplicate() && w.draft && w.button("Apply")->isEnabled() &&
          s.drawing()->artwork.size()==1 && w.draft->layers[0].at(3)->artwork.size()==2 &&
          !s.dirty() && !w.panel.canUndo(), "Duplicate inserted a provisional child into the project");
    w.field("X")->setValue(100);
    const auto moved=w.draft->image(3);
    w.field("Y")->setValue(70);
    w.panel.history(true);
    check(w.draft->image(3)==moved && s.before.isEmpty(), "Paste pose Undo escaped into the document");
    const auto anchor=f.c.artworkTransform().map(QPointF(340,95));
    check(w.panel.press(anchor,{},{}),"Duplicate drag rejected");
    w.panel.move(anchor+QPointF(9,5),{},{},false);
    w.key(Qt::Key_Escape);
    check(w.panel.active() && w.draft && w.draft->image(3)==moved,"Escape discarded more than the current drag");
    w.key(Qt::Key_Escape);
    check(!w.panel.active() && !w.draft && s.before.isEmpty() && f.image()==source &&
          f.c.selectionMask()==mask && f.c.copiedPixels()->pixels.cacheKey()==previous,
          "Cancel retained a provisional copy or changed the clipboard");
    f.c.setInspector(&w.panel);
    check(w.panel.openDuplicate(),"Could not restart Duplicate");
    w.field("X")->setValue(100);
    check(w.panel.apply() && f.image()==moved && s.before.size()==1 && s.drawing()->artwork.size()==2 &&
          f.image().pixelColor(220,100).alpha()==255 && f.image().pixelColor(320,100).alpha()==coverage &&
          f.c.selectionMask().constScanLine(100)[320]==coverage &&
          f.c.copiedPixels()->pixels.cacheKey()==previous && f.c.history(true) &&
          f.image()==source && f.c.selectionMask()==mask && s.drawing()->artwork.size()==1,
          "Duplicate did not preserve fractional coverage and one-step Undo");
    QImage external(30,20,QImage::Format_RGBA8888);
    external.fill(Qt::transparent);
    check(!PixelClip::fromImage(external),"Blank clipboard input accepted");
    external.fill(Qt::yellow);
    external.setDevicePixelRatio(2.);
    const auto clip=PixelClip::fromImage(external);
    check(clip && clip->pixels.size()==QSize(32,22) && !qAlpha(clip->pixels.pixel(0,0)),
          "Clipboard input lacks a transparent sampling border");
    for (bool merge:{true,false}) {
        f.c.setInspector(&w.panel);
        check(w.panel.openPaste(*clip,merge) && w.draft && w.draft->image(3).pixelColor(271,149)==Qt::yellow &&
              f.image()==source && s.before.isEmpty(),"Paste did not preview at the canvas center");
        const auto result=w.draft->image(3);
        check(w.panel.apply() && f.image()==result && s.drawing()->artwork.size()==(merge?1:2) &&
              s.before.size()==1 && f.c.history(true) && f.image()==source && f.c.selectionMask()==mask,
              "Paste commit diverged from preview, target or Undo");
    }
    s.project.doc.layers[0].locked=true;
    f.c.setInspector(&w.panel);
    check(!w.panel.openPaste(*clip,true) && !w.panel.openDuplicate() && !s.dirty(),"Paste bypassed target lock");
    s.project.doc.layers[0].locked=false;
    check(s.edit(ExposureEdit::Delete) && !s.drawing() && w.panel.openPaste(*clip,false) &&
          !s.drawing() && w.panel.apply() && s.drawing()->begin==3 && s.drawing()->end==4 &&
          f.c.history(true) && !s.drawing(), "Paste into an empty frame did not preserve timing");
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
    check(initial.hit(initial.mode.center())==TransformActions::Mode &&
          w.panel.cursorAt(initial.mode.center(),{})==Qt::PointingHandCursor,
          "On-canvas mode selector is inaccessible");
    for (const auto mode:{"Free","Perspective","Normal"}) {
        drag(f.c,initial.mode.center(),initial.mode.center());
        auto *menu=qobject_cast<QMenu *>(QApplication::activePopupWidget());
        check(menu && menu->objectName()=="transformModeMenu","Mode selector did not open");
        for (auto *action:menu->actions()) if (action->text()==mode) action->trigger();
        menu->close();
        check(w.button(mode)->isChecked() && !w.draft && !f.s.dirty(),"On-canvas mode switch changed the draft");
    }
    w.field("X")->setValue(-240);
    pose.pose.offset={-240,0};
    const auto trim=pose.actions(f.c.artworkTransform(),f.c.rect(),true);
    check(w.draft && !trim.warning.isEmpty() && w.get<QLabel>("Status")->text().contains("trimmed") &&
          w.panel.cursorAt(trim.apply.center(),{})==Qt::PointingHandCursor,"Missing clipping warning by Apply");
    QImage overlay(f.c.size(),QImage::Format_ARGB32_Premultiplied);
    overlay.fill(0);
    QPainter p(&overlay);
    p.setClipRect(f.c.artworkTransform().mapRect(QRectF({},f.size)));
    w.panel.overlay(p,{});
    p.end();
    int hatches=0;
    for (int x=10;x<20;++x) for (int y=110;y<130;++y) hatches+=qAlpha(overlay.pixel(x,y))>0;
    check(hatches>0 && hatches<200,"Off-page hatch missing or opaque");
    w.button("Reset")->click();
    pose.pose.offset={};
    check(w.get<QLabel>("Status")->text().isEmpty(),"Clipping warning persisted on a clean pose");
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
    w.panel.history(true);
    check(w.draft && w.draft->image(3) == skewed, "Undo of a perspective move lost the skew");
    w.panel.history(false);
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

void transformOnions() {
    // Keep both neighbors visible before, during and after each pen gesture.
    enum Mode { Selection, Whole, Motion };
    for (Mode mode:{Selection,Whole,Motion}) {
        Workspace w;
        auto &f=w.f;
        auto &canvas=f.c;
        auto &doc=f.s.project.doc;
        doc.background=Qt::white;
        auto &row=doc.layers[0];
        check(row.split(2,doc.nextId++) && row.split(6,doc.nextId++),"Split onion drawings");
        for (int i=0;i<3;++i) {
            QImage ink(f.size,QImage::Format_ARGB32_Premultiplied);
            ink.fill(Qt::transparent);
            QPainter painter(&ink);
            if (i==0) {
                painter.fillRect(50,90,20,20,Qt::red);
                painter.fillRect(250,104,20,20,Qt::red);
            } else if (i==1) painter.fillRect(f.region,Qt::red);
            else painter.fillRect(420,90,20,20,Qt::red);
            painter.end();
            row.drawings[i].artwork[0].pixels.importImage(ink);
        }
        canvas.onion=true;
        canvas.previous={Qt::blue,1,1.};
        canvas.next={Qt::green,1,1.};
        canvas.onions.before.registration.translate(12,0);
        const auto clean=f.image();
        if (mode==Motion) {
            canvas.autoKey=false;
            canvas.setMotionMode(true);
        } else {
            if (mode==Selection) f.select();
            w.open();
        }
        const auto view=canvas.sceneTransform();
        auto visible=[&](int x,int y) {
            QImage image(canvas.size(),QImage::Format_ARGB32_Premultiplied);
            canvas.render(&image);
            return image.pixelColor(view.map(QPoint(x,y)));
        };
        auto neighbors=[&]{return visible(72,100)==Qt::blue && visible(430,100)==Qt::green;};
        check(neighbors(),"Missing onion skins before the drag");
        QPointingDevice pen{"Test stylus",155,QInputDevice::DeviceType::Stylus,QPointingDevice::PointerType::Pen,
            QInputDevice::Capability::Position|QInputDevice::Capability::Pressure,1,1};
        auto send=[&](QEvent::Type type,QPointF point) {
            auto pos=view.map(point);
            const bool up=type==QEvent::TabletRelease;
            QTabletEvent event(type,&pen,pos,pos,up?0.:.6,0,0,0,0,0,Qt::NoModifier,
                               Qt::LeftButton,up?Qt::NoButton:Qt::LeftButton);
            QApplication::sendEvent(&canvas,&event);
        };
        const auto start=mode==Whole?QPointF(300,130):QPointF(240,90);
        const auto end=mode==Whole?QPointF(340,160):QPointF(270,90);
        send(QEvent::TabletPress,start);
        send(QEvent::TabletMove,end);
        check(visible(312,114)==Qt::red && f.image()==clean && !f.s.dirty(),"Pose did not preview independently");
        check(neighbors() && visible(272,114)==Qt::blue,"Front onion skins disappeared or moved during transform");
        canvas.onions.behind=true;
        check(neighbors() && visible(272,114)==Qt::red,"Behind onion skins disappeared or covered the draft");
        canvas.onion=false;
        check(visible(72,100)==Qt::white,"Disabled onion rendered during drag");
        canvas.onion=true;
        if (mode==Motion) {
            w.key(Qt::Key_Escape);
        } else {
            send(QEvent::TabletRelease,end);
            check(w.draft && neighbors() && !f.s.dirty(),"Onions disappeared before Apply");
            w.button("Cancel")->click();
        }
        if (mode==Selection) canvas.clearSelection(); // Remove the dimming outside a restored selection.
        check(neighbors() && f.image()==clean && !f.s.dirty(),"Cancel changed the original pose or references");
    }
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
        framedGroupPerspective();
        mixedGroupTransform();
        artworkEffectCoordinates();
        renderedAlignment();
        alignmentAndGroupAccess();
        liveGestures();
        liveHistory();
        liveControls();
        pastePreview();
        inlineActions();
        groupTransforms();
        penNudge();
        liveWarp();
        transformOnions();
        tabletDrag();
        liveGuards();
        std::cout << "Normal, Free, Skew, Perspective, soft masks, pivot, clipboard, locks, undo and preview passed.\n";
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
