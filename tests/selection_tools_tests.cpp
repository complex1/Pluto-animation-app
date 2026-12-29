#include "canvas.h"
#include <QtWidgets>
#include <iostream>
#include <stdexcept>

using namespace cel;
namespace {
using Shape = SelectionOptions::Shape;
using Mods = Qt::KeyboardModifiers;
const QColor lake(10, 70, 180), nearLake(30, 70, 180);

void check(bool ok, const char *why) {
    if (!ok) throw std::runtime_error(why);
}

struct Fixture {
    Session s;
    Canvas c{s};
    QPointingDevice pen{"Test stylus", 154, QInputDevice::DeviceType::Stylus, QPointingDevice::PointerType::Pen,
        QInputDevice::Capability::Position | QInputDevice::Capability::Pressure, 1, 1};

    Fixture() {
        s.project.doc = Document::create(false, {480, 240});
        s.select({0, 0});
        c.resize(528, 284);
        c.prepare = c.changed = c.monitor = [] {};
        c.tool = Tool::Select;
    }

    void islands() {
        QImage image(s.project.doc.size, QImage::Format_ARGB32_Premultiplied);
        image.fill(Qt::transparent);
        QPainter p(&image);
        p.fillRect(72, 32, 208, 158, lake);
        p.fillRect(280, 32, 40, 158, nearLake);
        p.fillRect(214, 60, 16, 40, Qt::green);
        p.fillRect(365, 61, 47, 74, lake);
        p.end();
        s.pixels().importImage(image);
    }

    void mouse(QEvent::Type type, QPointF point, Mods mods = {}, bool hover = false) {
        const auto pos = c.sceneTransform().map(point);
        const auto button = type == QEvent::MouseMove ? Qt::NoButton : Qt::LeftButton;
        const auto held = type == QEvent::MouseButtonRelease || hover ? Qt::NoButton : Qt::LeftButton;
        QMouseEvent event(type, pos, pos, pos, button, held, mods, Qt::MouseEventNotSynthesized);
        QApplication::sendEvent(&c, &event);
    }
    void click(QPointF point, Mods mods = {}) {
        mouse(QEvent::MouseButtonPress, point, mods);
        mouse(QEvent::MouseButtonRelease, point, mods);
    }
    void drag(QPointF a, QPointF b, Mods mods = {}) {
        mouse(QEvent::MouseButtonPress, a, mods);
        mouse(QEvent::MouseMove, (a + b) / 2., mods);
        mouse(QEvent::MouseButtonRelease, b, mods);
    }
    void tap(QPointF point, Mods mods = {}) {
        const auto pos = c.sceneTransform().map(point);
        for (const auto type : {QEvent::TabletPress, QEvent::TabletRelease}) {
            const bool lift = type == QEvent::TabletRelease;
            QTabletEvent event(type, &pen, pos, pos, lift ? 0. : .6, 0, 0, 0, 0, 0, mods,
                               Qt::LeftButton, lift ? Qt::NoButton : Qt::LeftButton);
            QApplication::sendEvent(&c, &event);
        }
    }
    void key(Qt::Key value) {
        QKeyEvent event(QEvent::KeyPress, value, Qt::NoModifier);
        QApplication::sendEvent(&c, &event);
    }
    int weight(int x, int y) const {
        const auto &mask = c.selectionMask();
        check(mask.size() == s.project.doc.size && mask.format() == QImage::Format_Alpha8, "Missing canvas selection");
        return mask.constScanLine(y)[x];
    }
    QImage image() const { return s.project.doc.image(0); }
};

void combineShapes() {
    Fixture f;
    auto &c = f.c;
    c.selectionOptions.shape = Shape::Rectangle;
    f.drag({142, 140}, {20, 30});
    c.selectionOptions.shape = Shape::Ellipse;
    f.drag({100, 35}, {210, 145}, Qt::ShiftModifier);
    check(f.weight(40, 60) && f.weight(190, 90) && !f.weight(205, 40), "Ellipse union or reverse rectangle");
    c.selectionOptions.shape = Shape::Freehand;
    f.mouse(QEvent::MouseButtonPress, {32, 44}, Qt::AltModifier);
    f.mouse(QEvent::MouseMove, {92, 44});
    f.mouse(QEvent::MouseButtonRelease, {32, 116});
    check(!f.weight(60, 65) && f.weight(85, 106), "Freehand cutout lost its closing edge");
    c.selectionOptions.shape = Shape::Polygon;
    f.click({56, 58}, Qt::ShiftModifier | Qt::AltModifier);
    f.click({170, 58});
    f.click({170, 122});
    f.click({56, 122});
    f.key(Qt::Key_Enter);
    check(!f.weight(60, 65) && f.weight(90, 80) && f.weight(156, 82) && !f.weight(190, 82) &&
          !f.weight(43, 118), "Polygon failed to intersect the previous mask using first-click modifiers");
    check(!f.s.dirty() && f.s.before.isEmpty(), "Selection edited the drawing");
}

void polygonGestures() {
    Fixture f;
    auto &c = f.c;
    c.rotate(20);
    c.flip(true);
    c.selectionOptions.shape = Shape::Polygon;
    f.click({44, 35});
    for (const auto key : {Qt::Key_Backspace, Qt::Key_Delete, Qt::Key_Return, Qt::Key_Enter, Qt::Key_Escape}) {
        QKeyEvent event(QEvent::ShortcutOverride, key, Qt::NoModifier);
        event.ignore();
        QApplication::sendEvent(&c, &event);
        check(event.isAccepted(), "An editor shortcut could interrupt polygon editing");
    }
    c.zoomBy(1.08,c.sceneTransform().map(QPointF(44,35)));
    check(c.polygonCorners()==1,"Zoom lost the first polygon vertex");
    f.click({164, 35});
    f.click({164, 155});
    f.key(Qt::Key_Backspace);
    f.click({44, 155});
    f.mouse(QEvent::MouseMove, {210, 150}, {}, true);
    check(c.polygonActive() && !c.hasSelection(), "A polygon committed before it closed");
    f.key(Qt::Key_Return);
    check(!c.polygonActive() && f.weight(70, 60) && !f.weight(139, 130), "Backspace or Return misplaced a corner");
    const auto triangle = c.selectionMask();
    f.click({300, 50});
    f.click({400, 124});
    f.key(Qt::Key_Escape);
    check(!c.polygonActive() && c.selectionMask() == triangle, "Escape discarded the previous selection");
    f.click({300, 50});
    c.finish();
    check(!c.polygonActive() && c.selectionMask() == triangle, "Interrupted polygon leaked into the next gesture");

    // A real double click emits the first press and release before the double-click event.
    f.click({250, 50});
    f.click({378, 50});
    f.click({250, 170});
    f.mouse(QEvent::MouseButtonDblClick, {250, 170});
    f.mouse(QEvent::MouseButtonRelease, {250, 170});
    check(!c.polygonActive() && f.weight(285, 80) && !f.weight(70, 60), "Double click did not finish the polygon");

    for (auto p : {QPoint(50, 40), QPoint(190, 40), QPoint(190, 180), QPoint(136, 180),
                   QPoint(136, 82), QPoint(101, 82), QPoint(101, 180), QPoint(50, 180), QPoint(51, 41)})
        f.tap(p);
    check(!c.polygonActive() && f.weight(67, 130) && !f.weight(117, 130) && f.weight(170, 130),
          "Stylus taps failed to close a concave polygon at its first vertex");
    c.tool = Tool::Pen;
    c.color = Qt::red;
    f.drag({30, 130}, {230, 130});
    const auto frame = f.image();
    check(frame.pixelColor(67, 130) == Qt::red && !frame.pixelColor(117, 130).alpha() &&
          frame.pixelColor(170, 130) == Qt::red && !frame.pixelColor(220, 130).alpha(),
          "Paint escaped a concave selection under a rotated and flipped view");
    check(c.history(true) && f.s.pixels().tiles.isEmpty() && f.weight(67, 130), "Undo lost the polygon");
}

void wandGestures() {
    Fixture f;
    f.islands();
    const auto before = f.image();
    auto &c = f.c;
    c.selectionOptions.shape = Shape::Wand;
    c.wandOptions.visible = false;
    c.wandOptions.tolerance = 0;
    c.wandOptions.contiguous = true;
    f.click({170, 84});
    check(f.weight(267, 84) && !f.weight(220, 84) && !f.weight(290, 84) && !f.weight(382, 84),
          "Contiguous wand crossed a hole, shade boundary or gap");
    const auto exact = c.selectionMask();
    f.mouse(QEvent::MouseButtonPress, {170, 84});
    f.mouse(QEvent::MouseMove, {210, 84});
    check(f.image() == before && !f.s.dirty(), "Wand preview altered pixels");
    f.key(Qt::Key_Escape);
    f.mouse(QEvent::MouseButtonRelease, {210, 84});
    check(c.selectionMask() == exact && c.wandOptions.tolerance == 0, "Cancelled wand changed the mask or tolerance");
    f.drag({170, 84}, {210, 84});
    check(c.wandOptions.tolerance == 40 && f.weight(290, 84) && !f.weight(382, 84) && !f.weight(220, 84),
          "Wand drag did not commit the wider tolerance");
    f.tap({382, 84}, Qt::ShiftModifier);
    check(f.weight(382, 84) && f.weight(170, 84), "Pen wand failed to add an island");
    f.click({382, 84}, Qt::AltModifier);
    check(!f.weight(382, 84) && f.weight(170, 84), "Option sampled ink instead of subtracting a wand region");
    c.wandOptions.contiguous = false;
    c.wandOptions.tolerance = 0;
    f.tap({170, 84});
    check(f.weight(382, 84) && !f.weight(290, 84) && !f.s.dirty(), "Global wand missed a matching island");
    QKeyEvent protect(QEvent::ShortcutOverride, Qt::Key_Backspace, Qt::NoModifier);
    protect.ignore();
    QApplication::sendEvent(&c,&protect);
    check(protect.isAccepted(), "Delete drawing could override a live mask");
    f.key(Qt::Key_Backspace);
    check(!c.hasPixelClipboard() && !f.image().pixelColor(170,84).alpha() &&
          f.image().pixelColor(220,84)==Qt::green && f.s.row().drawings.size()==1,
          "Deleting a selection changed the clipboard or removed a drawing");
    check(c.history(true) && before==f.image() && c.hasSelection(), "Undo selected pixels");
    check(c.copyPixels(true), "Could not cut a wand selection");
    const auto cut = f.image();
    check(!cut.pixelColor(382, 84).alpha() && !cut.pixelColor(170, 84).alpha() &&
          cut.pixelColor(220, 84) == Qt::green && cut.pixelColor(290, 84) == nearLake, "Wand cut lost holes");
    check(c.history(true) && before == f.image(), "Undo did not restore the selected islands");

    auto selection = c.viewState().selection;
    check(transformPixels(f.s, selection, QTransform::fromTranslate(0, 32), false), "Wand mask could not move");
    check(!selection.mask.constScanLine(52)[170] && selection.mask.constScanLine(212)[170] &&
          !selection.mask.constScanLine(116)[220] && selection.mask.constScanLine(116)[382],
          "Transformed selection lost an island or filled a hole");
}

void layerReferences() {
    Fixture f;
    f.islands();
    f.s.project.doc.layers[0].motion.tracks[PositionX].base = 64;
    check(f.s.addRow("Foreground"), "Could not add reference layer");
    QImage overlay(f.s.project.doc.size, QImage::Format_ARGB32_Premultiplied);
    overlay.fill(Qt::transparent);
    QPainter p(&overlay);
    p.fillRect(185, 50, 44, 92, Qt::cyan);
    p.end();
    f.s.pixels().importImage(overlay);
    f.s.select({1, 0});
    const auto version = f.s.version;
    f.c.selectionOptions.shape = Shape::Wand;
    f.c.wandOptions.tolerance = 0;
    f.c.wandOptions.visible = true;
    f.click({208, 80});
    check(f.weight(144, 80) && !f.weight(208, 80) && !f.weight(100, 80),
          "Visible wand ignored the active layer's local coordinates");
    check(f.c.canRefineWand() && f.c.beginSelectionEdit(), "Wand did not remember a valid pick");
    f.c.findChild<QToolButton *>("refineSource")->click();
    f.key(Qt::Key_Return);
    check(!f.c.wandOptions.visible && f.weight(208, 80) && f.weight(100, 80) && !f.weight(220, 80),
          "Source switch did not reuse the original local pick");
    f.c.wandOptions.visible = false;
    f.click({208, 80});
    check(f.weight(144, 80) && f.weight(208, 80) && f.weight(100, 80) && !f.weight(220, 80) &&
          f.s.version == version, "Artwork wand sampled a foreground layer");
    const auto mask = f.c.selectionMask();
    f.c.tool = Tool::Picker;
    QColor primary, secondary;
    f.c.picked = [&](QColor color) { primary = color; };
    f.c.pickedSecondary = [&](QColor color) { secondary = color; };
    f.click({220, 80});
    f.c.pickerVisible = false;
    f.c.pickerSecondary = true;
    f.click({220, 80});
    check(primary == Qt::cyan && secondary == lake && f.c.selectionMask() == mask && f.s.version == version,
          "Picker sampled the wrong layer or changed the wand selection");
}

void contextualControls() {
    Fixture f;
    auto &c=f.c;
    f.islands();
    const auto clean=f.image();
    c.show();
    QApplication::processEvents();
    c.selectionOptions.shape=Shape::Polygon;
    for (auto point:QPolygonF{{50,35},{140,35},{140,140},{50,140}}) f.tap(point);
    auto *close=c.findChild<QToolButton *>("polygonClose");
    auto *undo=c.findChild<QToolButton *>("polygonUndoPoint");
    check(close && undo && close->isEnabled(),"Polygon strip not available");
    auto penOnControl=[&](QWidget *widget,QPoint at) {
        for (auto type:{QEvent::TabletPress,QEvent::TabletMove,QEvent::TabletRelease}) {
            const bool up=type==QEvent::TabletRelease;
            QTabletEvent event(type,&f.pen,at,widget->mapToGlobal(at),up?0:.7,0,0,0,0,0,Qt::NoModifier,
                type==QEvent::TabletMove?Qt::NoButton:Qt::LeftButton,up?Qt::NoButton:Qt::LeftButton);
            QApplication::sendEvent(widget,&event);
        }
    };
    penOnControl(undo,undo->rect().center());
    penOnControl(undo->parentWidget(),{2,2});
    check(c.polygonCorners()==4,"Toolbar pen added a polygon corner");
    undo->click();
    undo->click();
    check(c.polygonCorners()==2 && !close->isEnabled(),"Close remained active with only two vertices");
    penOnControl(close,close->rect().center());
    check(c.polygonCorners()==2,"Disabled control passed a pen tap to the polygon");
    f.tap({140,140});
    close->click();
    check(c.hasSelection() && !c.polygonActive() && f.weight(115,70),"Polygon strip did not close");
    const auto triangle=c.selectionMask();
    f.tap({40,30});
    c.findChild<QToolButton *>("polygonCancel")->click();
    check(!c.polygonActive() && c.selectionMask()==triangle,"Polygon cancel lost prior selection");

    c.selectionOptions.shape=Shape::Ellipse;
    c.selectionOptions.feather=4;
    f.drag({40,30},{160,110});
    const auto ellipse=c.selectionMask();
    check(c.canAdjustOutline() && c.beginSelectionEdit(),"Ellipse cannot adjust");
    c.findChild<QToolButton *>("selectionEqual")->click();
    f.drag({100,70},{220,70});
    f.key(Qt::Key_Escape);
    check(c.selectionMask()==ellipse && f.image()==clean && !c.editingSelection(),
          "Cancel moved the artwork or lost the original ellipse");
    QApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);
    check(c.beginSelectionEdit(),"Cancelled ellipse cannot be adjusted again");
    c.findChild<QToolButton *>("selectionEqual")->click();
    f.drag({140,110},{170,130});
    f.drag({100,70},{220,70});
    f.key(Qt::Key_Return);
    auto r=c.pixelSelection().outline.boundingRect();
    check(qAbs(r.width()-110)<.01 && qAbs(r.height()-110)<.01 && !f.weight(100,70) && f.weight(230,70),
          "Circle lock, corner resize or move failed");
    QApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);

    c.selectionOptions.shape=Shape::Rectangle;
    c.selectionOptions.feather=0;
    f.drag({40,20},{430,220});
    c.selectionOptions.shape=Shape::Wand;
    c.wandOptions={0,true,false};
    f.tap({170,84},Qt::AltModifier);
    check(c.beginSelectionEdit(),"Subtract wand cannot refine");
    auto *tolerance=c.findChild<QSlider *>("refineTolerance");
    tolerance->setValue(80);
    tolerance->setValue(0);
    c.findChild<QToolButton *>("refineContiguous")->click();
    c.findChild<QToolButton *>("selectionEditApply")->click();
    check(!f.weight(170,84) && !f.weight(382,84) && f.weight(290,84) && !f.weight(12,84),
          "Refinement accumulated stale picks or lost its subtract baseline");
    check(f.image()==clean && f.s.before.empty() && !f.s.dirty(),"Refinement changed artwork or document history");
    f.s.select({0,1,0});
    check(!c.canRefineWand(),"A different frame reused a stale wand pick");
}

void fillRetryAndSampling() {
    Fixture f;
    f.islands();
    f.s.project.doc.background=QColor{};
    const auto exportBefore=f.image();
    f.c.previewBackdrop=2;
    const auto black=f.c.grab().toImage();
    f.c.previewBackdrop=0;
    const auto checks=f.c.grab().toImage();
    check(black!=checks && exportBefore==f.image() && !f.s.dirty(),"View matte changed exported pixels");
    check(f.s.addRow("Paint"),"New paint row");
    auto &c=f.c;
    c.tool=Tool::Picker;
    c.pickerVisible=false;
    f.tap({110,80});
    auto *offer=c.findChild<QPushButton *>("pickerUseVisible");
    check(offer && !offer->isHidden(),"Empty artwork should offer visible sampling");
    offer->click();
    check(c.pickerVisible && c.color==lake && f.s.target.row==0,"Visible sampling changed target");
    const auto clean=f.image();
    const auto history=f.s.before.size();
    c.tool=Tool::Fill;
    c.color=Qt::red;
    c.fillOptions.reference=FillOptions::Reference::Row;
    c.fillOptions.rowId=f.s.project.doc.layers.at(1).id;
    c.fillOptions.threshold=0;
    f.tap({110,80});
    check(c.canRetryFill() && f.image().pixelColor(285,80)==nearLake,"Exact fill seed was lost");
    const auto original=f.image();
    auto options=c.fillOptions;
    options.threshold=60;
    check(c.previewFillRetry(options) && f.image()==original,"Fill preview changed saved pixels");
    check(c.cancelFillRetry() && f.image()==original,"Fill retry cancelled the first fill");
    check(c.previewFillRetry(options) && c.applyFillRetry(),"Apply fill retry");
    check(f.image().pixelColor(285,80)==Qt::red && f.s.before.size()==history+1,"Retry created an extra undo step");
    check(c.history(true) && f.image()==clean && !c.canRetryFill(),"Retry did not restore original paint layer");
}

void pickerGestures() {
    Fixture f;
    f.islands();
    f.c.rotate(25);
    f.c.flip(true);
    f.c.tool = Tool::Picker;
    QVector<QColor> primary, secondary;
    f.c.picked = [&](QColor value) { primary.append(value); };
    f.c.pickedSecondary = [&](QColor value) { secondary.append(value); };
    f.mouse(QEvent::MouseButtonPress, {170, 84});
    f.mouse(QEvent::MouseMove, {300, 84});
    check(primary.isEmpty(), "Sampler committed before release");
    f.mouse(QEvent::MouseButtonRelease, {300, 84});
    check(primary == QVector<QColor>{nearLake}, "Sampler used the press position");
    f.tap({220, 84}, Qt::ShiftModifier);
    check(secondary == QVector<QColor>{Qt::green} && primary.size() == 1, "Stylus did not sample secondary ink");
    f.mouse(QEvent::MouseButtonPress, {170, 84});
    f.key(Qt::Key_Escape);
    f.mouse(QEvent::MouseButtonRelease, {170, 84});
    check(primary.size() == 1, "Cancelled color pick committed a swatch");
    f.c.tool = Tool::Pen;
    f.click({170, 84}, Qt::AltModifier);
    check(primary.size() == 2 && primary.last() == lake && f.c.tool == Tool::Pen && !f.s.dirty(),
          "Temporary picker changed the drawing or active tool");
}
}

int main(int argc, char **argv) {
    QApplication app(argc, argv);
    try {
        combineShapes();
        polygonGestures();
        wandGestures();
        layerReferences();
        contextualControls();
        fillRetryAndSampling();
        pickerGestures();
        std::cout << "Selection gestures, pen input, wand references, clipping, transforms and color picking passed.\n";
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
