#include "canvas.h"
#include <QApplication>
#include <QFile>
#include <QJsonDocument>
#include <QMouseEvent>
#include <QTabletEvent>
#include <iostream>
#include <stdexcept>

using namespace cel;

namespace {
void check(bool ok, const char *what) {
    if (!ok) throw std::runtime_error(what);
}

// Route the saved hardware samples through the QWidget handlers. This checks
// input fidelity, independently of driver classification or presentation timing.
void replay(const QString &path, const QString &device) {
    QFile file(path);
    check(file.open(QIODevice::ReadOnly), "Cannot read hardware samples");
    const auto captured = Stroke::parse(QJsonDocument::fromJson(file.readAll()).object());
    check(captured && captured->device == device && captured->points.size() > 2,
          "Missing or invalid stroke");
    Session session;
    session.project.doc = Document::create(false);
    session.select({0, 0});
    Canvas canvas(session);
    canvas.prepare = canvas.changed = canvas.monitor = [] {};
    canvas.resize(Width + 48, Height + 44);
    canvas.color = captured->color;
    canvas.penSize = qRound(captured->width);
    using C = QInputDevice::Capability;
    QPointingDevice pen("Test stylus", 501, QInputDevice::DeviceType::Stylus,
                        QPointingDevice::PointerType::Pen, C::Position | C::Pressure | C::XTilt | C::YTilt, 1, 1);
    const auto transform = canvas.sceneTransform();
    for (qsizetype i = 0; i < captured->points.size(); ++i) {
        const auto &p = captured->points[i];
        const auto pos = transform.map(p.position);
        const bool start = i == 0, end = i + 1 == captured->points.size();
        const auto button = start || end ? Qt::LeftButton : Qt::NoButton;
        const auto buttons = end ? Qt::NoButton : Qt::LeftButton;
        if (device == "pen") {
            QTabletEvent event(start ? QEvent::TabletPress : end ? QEvent::TabletRelease : QEvent::TabletMove,
                               &pen, pos, pos, p.pressure, p.tiltX, p.tiltY, 0, 0, 0, Qt::NoModifier, button, buttons);
            event.setTimestamp(p.timeMs);
            QApplication::sendEvent(&canvas, &event);
        } else {
            QMouseEvent event(start ? QEvent::MouseButtonPress : end ? QEvent::MouseButtonRelease : QEvent::MouseMove,
                              pos, pos, pos, button, buttons, Qt::NoModifier, Qt::MouseEventNotSynthesized);
            event.setTimestamp(p.timeMs);
            QApplication::sendEvent(&canvas, &event);
        }
    }
    const auto &result = session.trace;
    check(!canvas.tracing && result.device == device && result.points.size() == captured->points.size(),
          "Stroke split, misclassified or truncated");
    for (qsizetype i = 0; i < result.points.size(); ++i) {
        const auto &a = result.points[i], &b = captured->points[i];
        check(a.timeMs == b.timeMs && QLineF(a.position, b.position).length() < 1.e-8 &&
              qAbs(a.pressure - b.pressure) < 1.e-6 && a.tiltX == b.tiltX &&
              a.tiltY == b.tiltY && a.rotation == b.rotation, "Sample changed during input routing");
    }
    Surface expected;
    expected.replay(*captured);
    check(!expected.tiles.isEmpty() && expected.tiles == session.pixels().tiles, "Input and replay pixels differ");
    check(session.before.size() == 1 && session.history(true) && session.pixels().tiles.isEmpty(),
          "Stroke did not undo in one step");
    check(session.history(false) && session.pixels().tiles == expected.tiles, "Redo lost stroke pixels");
    std::cout << device.toStdString() << " matched " << result.points.size() << " samples and all tiles\n";
}
}

int main(int argc, char **argv) {
    QApplication app(argc, argv);
    if (argc != 3) return 2;
    try {
        replay(app.arguments().at(1), "pen");
        replay(app.arguments().at(2), "mouse");
        return 0;
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
