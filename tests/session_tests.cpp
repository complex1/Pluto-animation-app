#include "export.h"
#include "session.h"
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <iostream>
#include <stdexcept>

using namespace cel;

namespace {
void check(bool ok, const char *reason) {
    if (!ok) throw std::runtime_error(reason);
}

void ink(Session &session, int x, QColor color) {
    check(session.startStroke(), "Stroke blocked");
    Stroke stroke;
    stroke.width = 24;
    stroke.color = color;
    stroke.points = {{0, {double(x), 560}, 1, 0, 0, {}},
                     {16, {double(x + 120), 520}, .4, 0, 0, {}}};
    session.pixels().replay(stroke);
}

void toolHistory() {
    Session s;
    auto change=[&](QString name) {
        auto next=s.project.doc;
        next.name=name;
        check(s.commit(std::move(next),s.target),"Edit refused");
    };
    change("Previous");
    change("Future");
    check(s.history(true),"Cannot set up redo branch");
    s.saved=s.version;
    s.beginToolHistory();
    check(!s.history(true) && !s.history(false),"Crossed tool boundary");
    change("Draft");
    check(s.history(true) && !s.history(true),"Leaked project Undo");
    s.endToolHistory();
    check(!s.dirty() && s.history(false) && s.project.doc.name=="Future" &&
          s.history(true),"Returning to entry destroyed project Redo");
    s.beginToolHistory();
    for (int i=0;i<70;++i) change(QString::number(i));
    check(s.history(true) && s.project.doc.name=="68","Local Undo after history limit");
    s.endToolHistory();
    check(!s.history(false) && s.history(true) && s.project.doc.name=="Previous" && !s.dirty(),
          "Local history overflow lost project entry");
    check(s.history(true) && s.history(false) && s.history(false) &&
          s.project.doc.name=="68" && !s.history(false),"Project history did not resume");
}

void entranceShot(QDir root) {
    Session session;
    auto &doc = session.project.doc;
    doc = Document::create(false, {1920, 1080}, 12, "Entrance");
    session.select({0, 0});
    const auto source = root.filePath("plate.png");
    const QColor backdrop("#152b40");
    QImage plate(doc.size, QImage::Format_ARGB32_Premultiplied);
    plate.fill(backdrop);
    plate.setPixelColor(25, 13, Qt::cyan);
    check(plate.save(source), "Cannot create the background fixture");
    check(session.addRow("Backdrop", QImage(source)), "Cannot import the background");
    check(QFile::remove(source), "Cannot remove the original fixture");
    session.select({1, 12});
    const auto version = session.version;
    check(session.row().locked && !session.startStroke(), "Imported background accepted drawing");
    check(!session.edit(ExposureEdit::Split) && !session.edit(ExposureEdit::Delete) &&
          session.version == version, "Locked edits modified history");

    // Leave the first six frames empty and draw directly into the gap.
    session.select({0, 0});
    check(session.edit(ExposureEdit::Delete), "Cannot remove default exposure");
    session.select({0, 6});
    ink(session, 220, Qt::red);
    check(session.drawing()->begin == 6 && session.drawing()->end == 7, "Wrong gap duration");
    check(session.history(true) && !session.drawing(), "Undo left an empty cel in the gap");
    check(session.history(false) && doc.image(6).pixelColor(220, 560) == Qt::red,
          "Redo failed to restore ink");
    session.select({0, 11});
    check(session.edit(ExposureEdit::Extend), "Cannot extend a hold into a gap");
    session.select({0, 9});
    check(session.edit(ExposureEdit::Split) && doc.image(8) == doc.image(9), "Split changed artwork");
    check(session.edit(ExposureEdit::Clear) && session.drawing() &&
          doc.image(9).pixelColor(220, 560) == backdrop, "Clear removed timing or left ink");
    check(session.history(true), "Cannot undo clear");
    ink(session, 520, Qt::green);
    check(!session.history(false), "New stroke retained stale redo history");
    check(doc.image(8).pixelColor(520, 560) == backdrop && doc.image(9).pixelColor(520, 560) == Qt::green,
          "Split halves shared subsequent edits");

    session.select({0, 15});
    check(session.edit(ExposureEdit::Add) && session.row().at(14) && session.row().at(14)->end == 15 &&
          session.artwork()->pixels.tiles.isEmpty(), "Gap add failed to hold the preceding drawing");
    ink(session, 820, Qt::yellow);
    check(session.edit(ExposureEdit::Extend) && session.drawing()->end == 17, "One-frame extension failed");
    session.select({0, 24});
    check(session.edit(ExposureEdit::Duplicate) && doc.image(15) == doc.image(24),
          "Duplicate from preceding exposure changed pixels");
    ink(session, 1120, Qt::magenta);
    check(doc.image(15).pixelColor(1120, 560) == backdrop, "Editing the duplicate changed its source");
    session.select({0, 35});
    check(session.edit(ExposureEdit::Extend) && session.drawing()->end == Frames, "Final hold ended early");
    check(session.adjacent(-1) == 15 && session.adjacent(1) == 6, "Drawing navigation traversed holds");

    // Apply a timeline drag as one document commit, then undo and redo it.
    session.select({0, 15});
    check(session.addRow("Motion") && session.edit(ExposureEdit::Delete), "Cannot prepare a second row");
    auto moved = doc;
    auto &from = moved.layers[1];
    auto &to = moved.layers[0];
    const int index = from.indexAt(15);
    check(index >= 0 && !from.resize(index, 14, 20), "Accepted an overlapping retime");
    check(from.resize(index, 17, 24), "Cannot move and stretch pose");
    check(to.insert(from.drawings.takeAt(index)), "Cross-row insertion failed");
    check(session.commit(std::move(moved), {0, 17}), "Cross-row commit failed");
    check(session.history(true) && doc.layers.at(1).at(15) && !doc.layers.at(0).at(17),
          "Drag required multiple undo steps");
    check(session.history(false) && session.target.frame == 17 && session.drawing()->end == 24,
          "Redo lost moved exposure or selection");

    QString message;
    const auto path = root.filePath("Entrance.celproj");
    check(save(path, session.project, message), "Cannot save the shot");
    session.saved = session.version;
    check(session.edit(ExposureEdit::Delete) && session.dirty() && session.history(true) && !session.dirty(),
          "Undo to saved revision retained dirty state");
    const auto reopened = load(path, message);
    check(reopened && !reopened->recovered && reopened->doc.name == doc.name && reopened->doc.fps == 12,
          "Cannot reload confirmed revision");
    check(reopened->doc.image(0).pixelColor(25, 13) == Qt::cyan, "Lost embedded background");
    const SequenceOptions settings{root.path(), "entrance", 1, Frames, doc.size};
    check(writePngSequence(reopened->doc, settings).status == SequenceStatus::Completed,
          "Cannot render reopened shot");
    QDir output(root.filePath(settings.prefix));
    check(output.entryList(QDir::Files).size() == Frames, "Unexpected number of exported frames");
    for (int i = 0; i < Frames; ++i) {
        const auto name = QString("entrance-%1.png").arg(i + 1, 4, 10, QChar('0'));
        QImage frame(output.filePath(name));
        check(frame.convertToFormat(QImage::Format_RGBA8888) == doc.image(i).convertToFormat(QImage::Format_RGBA8888),
              "PNG differs from the original shot");
        check(frame.pixelColor(220, 560) == (i >= 6 && i < 15 ? QColor(Qt::red) : backdrop),
              "First pose on the wrong frame");
        check(frame.pixelColor(820, 560) == (i >= 17 ? QColor(Qt::yellow) : backdrop),
              "Retimed pose on the wrong frame");
        check(frame.pixelColor(1120, 560) == (i >= 24 ? QColor(Qt::magenta) : backdrop),
              "Final pose on the wrong frame");
    }
}
} // namespace

int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    try {
        QTemporaryDir root;
        check(root.isValid(), "Cannot create test folder");
        toolHistory();
        entranceShot(QDir(root.path()));
        std::cout << "36-frame entrance shot passed\n";
        return 0;
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
