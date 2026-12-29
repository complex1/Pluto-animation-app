#include "canvas.h"
#include <QtWidgets>
#include <iostream>
#include <stdexcept>

using namespace cel;

namespace {
void check(bool ok, const char *reason) {
    if (!ok) throw std::runtime_error(reason);
}

struct Fixture {
    Session session;
    Canvas canvas{session};

    explicit Fixture(QSize size = {541, 521}) {
        session.project.doc = Document::create(false, size);
        session.select({0, 0});
        canvas.prepare = canvas.changed = canvas.monitor = [] {};
        canvas.resize(size.width() + 48, size.height() + 44);
        canvas.color = Qt::red;
        canvas.tool = Tool::Fill;
    }

    void send(QEvent::Type type, QPointF point, Qt::KeyboardModifiers modifiers = {}) {
        const auto pos = canvas.sceneTransform().map(point);
        const auto button = type == QEvent::MouseMove ? Qt::NoButton : Qt::LeftButton;
        const auto buttons = type == QEvent::MouseButtonRelease ? Qt::NoButton : Qt::LeftButton;
        QMouseEvent event(type, pos, pos, pos, button, buttons, modifiers, Qt::MouseEventNotSynthesized);
        QApplication::sendEvent(&canvas, &event);
    }

    void drag(QPointF a, QPointF b, Qt::KeyboardModifiers modifiers = {}) {
        send(QEvent::MouseButtonPress, a, modifiers);
        send(QEvent::MouseMove, (a + b) / 2., modifiers);
        send(QEvent::MouseButtonRelease, b, modifiers);
    }

    void click(QPointF p) { drag(p, p); }
    QImage frame() const { return session.project.doc.image(session.target.frame); }
};

void settingsAndSoftEdges() {
    Fixture f;
    auto &c = f.canvas;
    QTimer::singleShot(0, [&] {
        auto *dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget());
        if (!dialog) return;
        const auto menus = dialog->findChildren<QComboBox *>();
        const auto values = dialog->findChildren<QSpinBox *>();
        if (menus.size() != 2 || values.size() != 4) { dialog->reject(); return; }
        menus[0]->setCurrentIndex(menus[0]->count() - 1);
        menus[1]->setCurrentIndex(1);
        values[0]->setValue(27);
        values[1]->setValue(2);
        values[2]->setValue(1);
        values[3]->setValue(3);
        dialog->accept();
    });
    const auto &fill = c.fillOptions;
    check(c.configureFill() && fill.reference == FillOptions::Reference::Artwork &&
          fill.artName == "Ink" && fill.rowId == f.session.row().id && fill.threshold == 27 &&
          fill.closeGap == 2 && fill.expand == 1 && fill.feather == 3 && fill.mode == FillOptions::Mode::Behind,
          "Fill settings did not reach canvas");
    QTimer::singleShot(0, [&] {
        auto *dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget());
        if (!dialog) return;
        const auto menus = dialog->findChildren<QComboBox *>();
        auto *feather = dialog->findChild<QSpinBox *>();
        if (menus.size() != 2 || !feather) { dialog->reject(); return; }
        menus[0]->setCurrentIndex(1);
        menus[1]->setCurrentIndex(1);
        feather->setValue(3);
        dialog->accept();
    });
    check(c.configureSelection() && c.selectionOptions.shape == SelectionOptions::Shape::Ellipse &&
          c.selectionOptions.operation == SelectionOptions::Operation::Add && c.selectionOptions.feather == 3,
          "Selection settings did not reach canvas");
    c.tool = Tool::Select;
    f.drag({80, 80}, {180, 180});
    c.tool = Tool::Fill;
    f.click({130, 130});
    const auto alpha = f.frame().pixelColor(80, 130).alpha();
    check(alpha > 0 && alpha < 255 && f.frame().pixelColor(130, 130) == Qt::red,
          "Feathered boundaries lost partial coverage");
    check(f.session.history(true), "Cannot undo feathered fill");
    c.invertSelection();
    c.fillOptions = {};
    f.click({30, 30});
    check(f.frame().pixelColor(80, 130).alpha() + alpha == 255, "Inversion changed soft edge coverage");
}

void tabletOnEmptyFrame() {
    Fixture f;
    auto &s = f.session;
    check(s.edit(ExposureEdit::Delete) && !s.drawing(), "Cannot prepare an empty frame");
    const auto version = s.version;
    using Caps = QInputDevice::Capability;
    QPointingDevice pen("Test stylus", 123, QInputDevice::DeviceType::Stylus, QPointingDevice::PointerType::Pen,
                        Caps::Position | Caps::Pressure, 1, 1);
    auto send = [&](QEvent::Type type, QPointF point) {
        const auto pos = f.canvas.sceneTransform().map(point);
        const bool stop = type == QEvent::TabletRelease;
        QTabletEvent e(type, &pen, pos, pos, stop ? 0. : .5, 0, 0, 0, 0, 0, Qt::NoModifier,
                       Qt::LeftButton, stop ? Qt::NoButton : Qt::LeftButton);
        QApplication::sendEvent(&f.canvas, &e);
    };
    f.canvas.tool = Tool::Select;
    send(QEvent::TabletPress, {220, 220});
    send(QEvent::TabletRelease, {310, 310});
    f.canvas.tool = Tool::Fill;
    send(QEvent::TabletPress, {260, 260});
    check(!s.drawing() && s.version == version, "Preview inserted a cel in a gap");
    send(QEvent::TabletRelease, {260, 260});
    check(s.drawing() && s.drawing()->end == 1 && f.frame().pixelColor(256, 256) == Qt::red &&
          f.frame().pixelColor(320, 256).alpha() == 0, "Tablet fill lost the selection or timing");
    check(s.history(true) && s.version == version && !s.drawing(), "Undo left an empty cel behind");
}

void automaticAndSmartFill() {
    Fixture f({96,96});
    auto &s=f.session;
    auto &options=f.canvas.fillOptions;
    options.mode=PaintMode::Automatic;
    options.smartRecolor=true;
    QImage plate(s.project.doc.size,QImage::Format_ARGB32_Premultiplied);
    plate.fill(0);
    QPainter p(&plate);
    p.fillRect(30,0,66,96,QColor(0,0,255,115));p.end();
    s.pixels().importImage(plate);
    options.expand=1;
    f.click({10,12});
    check(s.pixels().tiles.value(0).pixelColor(10,12)==Qt::red,"Smart recolor must allow a transparent fill");
    check(s.pixels().tiles.value(0).pixelColor(30,12).blue()==115,"Automatic must expand behind a boundary");
    check(s.history(true),"Cannot undo automatic fill");
    f.click({52,31});
    const auto recolored=s.pixels().tiles.value(0).pixelColor(52,31);
    check(recolored.alpha()==115 && recolored.red()==255,"Smart recolor must preserve destination alpha");
    check(s.history(true),"Cannot undo smart recolor");
    options.mode=PaintMode::Behind;
    f.click({52,31});
    check(s.pixels().tiles.value(0).pixelColor(52,31).alpha()==255,"Behind must ignore smart recolor");
    check(s.history(true),"Cannot undo behind fill");
    options.mode=PaintMode::Automatic;
    options.smartRecolor=false;
    options.threshold=255;
    f.click({10,12});
    check(s.pixels().tiles.value(0).pixelColor(52,31)==Qt::red,
          "Automatic must inspect the whole connected target region");
}
void floodGestures() {
    Fixture f;
    auto &s = f.session;
    auto &c = f.canvas;
    QImage plate(s.project.doc.size, QImage::Format_ARGB32_Premultiplied);
    plate.fill(QColor(90, 90, 90));
    QPainter painter(&plate);
    painter.fillRect(260, 0, 1, plate.height(), QColor(110, 110, 110));
    painter.end();
    s.pixels().importImage(plate);
    const auto original = s.pixels().tiles;
    c.fillOptions.threshold = 5;
    f.click({80, 80});
    check(f.frame().pixelColor(259, 1) == Qt::red && f.frame().pixelColor(261, 1) == QColor(90, 90, 90),
          "Low threshold crossed a different shade");
    check(s.history(true) && s.pixels().tiles == original, "Undo changed source bytes");
    f.send(QEvent::MouseButtonPress, {80, 80});
    f.send(QEvent::MouseMove, {112, 80});
    check(!s.dirty() && s.pixels().tiles == original, "Preview modified the document");
    const auto preview = c.grab().toImage();
    const auto farPoint = c.sceneTransform().map(QPointF(522, 500)) * preview.devicePixelRatio();
    check(preview.pixelColor(farPoint.toPoint()) == Qt::red, "Preview did not update with threshold");
    c.finish();
    f.send(QEvent::MouseButtonRelease, {112, 80});
    check(!s.dirty() && c.fillOptions.threshold == 5 && s.after.size() == 1, "Cancelled fill changed history");
    f.drag({80, 80}, {112, 80});
    check(c.fillOptions.threshold == 37 && s.before.size() == 1 && s.after.isEmpty(), "Fill split history");
    const auto filled = s.pixels().tiles;
    check(filled.size() == 9 && f.frame().pixelColor(540, 520) == Qt::red, "Fill missed an edge tile");
    f.click({5, 5});
    check(s.before.size() == 1, "Identical fill created an edit");
    check(s.history(true) && s.pixels().tiles == original && s.history(false) && s.pixels().tiles == filled,
          "Multi-tile fill did not round trip");
    c.fillOptions.mode = FillOptions::Mode::Behind;
    c.color = Qt::blue;
    f.click({50, 50});
    check(s.pixels().tiles == filled, "Paint behind covered an opaque layer");
    c.fillOptions.mode = FillOptions::Mode::Erase;
    f.click({50, 50});
    check(f.frame().pixelColor(540, 520).alpha() == 0, "Erase fill missed an edge tile");
}

void referencesAndGaps() {
    Fixture f;
    auto &s = f.session;
    auto &options = f.canvas.fillOptions;
    auto &doc = s.project.doc;
    QImage ink(doc.size, QImage::Format_ARGB32_Premultiplied);
    ink.fill(Qt::transparent);
    for (int y = 0; y < ink.height(); ++y) if (y != 260) ink.setPixelColor(256, y, Qt::black);
    s.pixels().importImage(ink);
    const auto lines = s.pixels().tiles;
    auto paint = doc.blankDrawing(0, Frames).artwork.first();
    paint.name = "Flats";
    doc.layers[0].drawings[0].artwork.append(paint);
    s.select({0, 0, 1});
    options.reference = FillOptions::Reference::Artwork;
    options.rowId = s.row().id;
    options.artName = "Ink";
    options.closeGap = 1;
    options.expand = 1;
    f.click({10, 200});
    check(f.frame().pixelColor(257, 260).alpha() == 0 && f.frame().pixelColor(255, 260) == Qt::red,
          "One-pixel opening leaked or clipped fill");
    check(s.pixels().tiles[1].pixelColor(0, 10) == Qt::red && f.frame().pixelColor(256, 10) == Qt::black,
          "Expansion failed to tuck paint underneath ink");
    check(s.drawing()->artwork[0].pixels.tiles == lines, "Reference artwork was modified");
    check(s.history(true) && s.pixels().tiles.isEmpty(), "Reference fill undo lost an artwork layer");
    for (int y = 257; y <= 263; ++y) ink.setPixelColor(256, y, Qt::transparent);
    doc.layers[0].drawings[0].artwork[0].pixels.importImage(ink);
    f.click({10, 200});
    check(f.frame().pixelColor(400, 280) == Qt::red, "A wide opening was incorrectly bridged");
    check(s.history(true), "Cannot undo wide opening fixture");

    for (int y = 257; y <= 263; ++y) ink.setPixelColor(256, y, Qt::black);
    doc.layers[0].drawings[0].artwork[0].pixels.importImage(ink);
    check(doc.layers[0].split(6, doc.nextId++), "Cannot prepare a second pose");
    ink.fill(Qt::transparent);
    for (int y = 0; y < ink.height(); ++y) ink.setPixelColor(400, y, Qt::black);
    doc.layers[0].drawings[1].artwork[0].pixels.importImage(ink);
    check(s.addRow("Paint"), "Cannot create separate paint row");
    options.reference = FillOptions::Reference::Row;
    options.expand = options.closeGap = 0;
    f.click({1, 1});
    check(f.frame().pixelColor(300, 5).alpha() == 0, "Row ignored its current composite");
    check(s.history(true), "Cannot undo row reference fill");
    s.select({0, 6});
    f.click({1, 1});
    check(f.frame().pixelColor(300, 5) == Qt::red && f.frame().pixelColor(401, 5).alpha() == 0,
          "Scrubbing retained the wrong reference pose");
    check(s.history(true), "Cannot undo second pose fill");
    options.reference = FillOptions::Reference::Visible;
    f.click({1, 1});
    check(f.frame().pixelColor(401, 5).alpha() == 0, "Visible composite ignored boundaries");
    check(s.history(true), "Cannot undo visible fill");
    options.reference = FillOptions::Reference::Row;
    options.rowId = 9876;
    const auto version = s.version;
    f.click({1, 1});
    check(s.version == version, "Missing reference caused an unbounded fill");
}

void selections() {
    Fixture f;
    auto &s = f.session;
    auto &c = f.canvas;
    c.tool = Tool::Select;
    c.rotate(15);
    c.flip(true);
    f.drag({160, 160}, {360, 360});
    c.selectionOptions.shape = SelectionOptions::Shape::Ellipse;
    f.drag({200, 200}, {320, 320}, Qt::AltModifier);
    check(c.hasSelection() && !s.dirty(), "Selection changed document history");
    c.tool = Tool::Pen;
    f.drag({25, 20}, {90, 20});
    check(s.before.isEmpty() && s.pixels().tiles.isEmpty(), "Excluded stroke created a tile or checkpoint");
    f.drag({60, 260}, {420, 260});
    auto image = f.frame();
    check(image.pixelColor(170, 260) == Qt::red && image.pixelColor(340, 260) == Qt::red &&
          image.pixelColor(260, 260).alpha() == 0 && image.pixelColor(400, 260).alpha() == 0,
          "Brush escaped the ring selection");
    check(s.before.size() == 1 && s.history(true) && s.pixels().tiles.isEmpty(), "Clipped stroke undo failed");
    c.tool = Tool::Fill;
    c.fillOptions.expand = 6;
    f.click({180, 260});
    image = f.frame();
    check(image.pixelColor(170, 260) == Qt::red && image.pixelColor(259, 260).alpha() == 0 &&
          image.pixelColor(159, 260).alpha() == 0, "Expansion leaked beyond selection");
    c.invertSelection();
    c.color = Qt::blue;
    f.click({260, 260});
    check(f.frame().pixelColor(260, 260) == Qt::blue && f.frame().pixelColor(30, 30).alpha() == 0,
          "Disconnected selection areas leaked into one another");
    c.tool = Tool::Eraser;
    f.drag({20, 260}, {470, 260});
    check(f.frame().pixelColor(170, 260) == Qt::red && f.frame().pixelColor(260, 260).alpha() == 0,
          "Eraser escaped the inverted selection");
    c.clearSelection();
    check(!c.hasSelection(), "Selection did not clear");
    c.tool = Tool::Select;
    c.selectionOptions.shape = SelectionOptions::Shape::Rectangle;
    f.drag({5, 5}, {50, 40});
    c.selectionOptions.shape = SelectionOptions::Shape::Freehand;
    f.send(QEvent::MouseButtonPress, {50, 5}, Qt::ShiftModifier);
    f.send(QEvent::MouseMove, {90, 5});
    f.send(QEvent::MouseButtonRelease, {50, 40});
    c.tool = Tool::Fill;
    f.click({8, 10});
    check(f.frame().pixelColor(60, 10) == Qt::blue && f.frame().pixelColor(88, 35).alpha() == 0,
          "Freehand auto-close or selection union failed");
}

void locks() {
    Fixture f;
    auto &s = f.session;
    auto &c = f.canvas;
    QImage patch(s.project.doc.size, QImage::Format_ARGB32_Premultiplied);
    patch.fill(Qt::transparent);
    QPainter painter(&patch);
    painter.fillRect(210, 230, 100, 60, QColor(0, 0, 255, 128));
    painter.end();
    s.pixels().importImage(patch);
    const auto original = s.pixels().tiles;
    auto &doc = s.project.doc;
    doc.layers[0].drawings[0].artwork[0].alphaLocked = true;
    c.fillOptions.threshold = 255;
    f.click({250, 260});
    check(f.frame().pixelColor(256, 260) == QColor(255, 0, 0, 128) &&
          f.frame().pixelColor(209, 260).alpha() == 0, "Artwork lock changed silhouette or alpha");
    check(s.history(true) && s.pixels().tiles == original, "Partial-alpha fill undo failed");
    doc.layers[0].drawings[0].artwork[0].alphaLocked = false;
    doc.layers[0].alphaLocked = true;
    c.tool = Tool::Pen;
    c.linearBlend = true;
    c.strength = 50;
    f.drag({140, 260}, {390, 260});
    const auto mixed = f.frame().pixelColor(256, 260);
    check(mixed.alpha() == 128 && std::abs(mixed.red() - 188) <= 2 && std::abs(mixed.blue() - 188) <= 2 &&
          f.frame().pixelColor(311, 260).alpha() == 0, "Linear-light painting lost row alpha");
    c.tool = Tool::Eraser;
    f.click({256, 260});
    check(!f.frame().pixelColor(256, 260).alpha(), "Transparency lock incorrectly blocked erasing");
    check(s.history(true), "Cannot undo erase");
    doc.layers[0].locked = true;
    const auto before = s.pixels().tiles;
    f.click({256, 260});
    c.tool = Tool::Fill;
    f.click({256, 260});
    check(s.pixels().tiles == before && s.after.size() == 1, "Full lock allowed erase or fill");
}
}

int main(int argc, char **argv) {
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QApplication app(argc, argv);
    try {
        automaticAndSmartFill();
        floodGestures();
        referencesAndGaps();
        selections();
        locks();
        settingsAndSoftEdges();
        tabletOnEmptyFrame();
        std::cout << "Fill previews, references, selection masks, transparency and undo passed.\n";
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
