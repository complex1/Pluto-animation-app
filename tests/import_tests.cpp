#include "sequence_import.h"
#include "store.h"
#include <QColorSpace>
#include <QCoreApplication>
#include <QFile>
#include <QTemporaryDir>
#include <iostream>
#include <stdexcept>

using namespace cel;

namespace {
void check(bool ok, const char *reason) {
    if (!ok) throw std::runtime_error(reason);
}

void importTests(const QTemporaryDir &dir) {
    const auto first = dir.filePath("take2_001.png");
    const auto second = dir.filePath("take2_2.PNG");
    const auto third = dir.filePath("take2_10.png");
    const auto fourth = dir.filePath("Take10_1.png");
    const auto broken = dir.filePath("take2_99.png");
    QImage wide(512, 256, QImage::Format_ARGB32_Premultiplied);
    wide.setColorSpace(QColorSpace::SRgb);
    wide.fill(QColor(255, 0, 0, 128));
    wide.setPixelColor(255, 127, Qt::cyan);
    wide.setPixelColor(256, 128, Qt::blue);
    QImage tall(32, 64, QImage::Format_ARGB32_Premultiplied);
    tall.fill(Qt::green);
    QImage linear(1, 1, QImage::Format_RGBA8888);
    linear.setColorSpace(QColorSpace::SRgbLinear);
    linear.fill(QColor(128, 128, 128));
    QImage blank(128, 128, QImage::Format_ARGB32_Premultiplied);
    blank.fill(Qt::transparent);
    check(wide.save(first) && tall.save(second) && linear.save(third) && blank.save(fourth),
          "Cannot create temporary PNGs");
    check(tall.save(broken, "BMP"), "Cannot create an impostor PNG");
    const QStringList paths{fourth, third, first, second};
    auto doc = Document::create(false, {512, 512});
    doc.length = 5;
    const auto originalId = doc.nextId;
    const auto originalRow = doc.layers.first().id;
    const auto unchanged = [&] {
        return doc.valid() && doc.nextId == originalId && doc.length == 5 && doc.layers.size() == 1 &&
               doc.layers.first().id == originalRow && doc.layers.first().drawings.size() == 1;
    };
    QString error;
    check(!readPngSequence(doc, -1, paths, error) && !error.isEmpty() && unchanged(), "Negative start accepted");
    check(!readPngSequence(doc, MaxFrames - 3, paths, error) && !error.isEmpty() && unchanged(),
          "Overfull import modified the timeline");
    check(!readPngSequence(doc, 3, {first, broken}, error) && error.contains("take2_99") && unchanged(),
          "Bad image left a partially imported row");
    int progress = 0;
    check(!readPngSequence(doc, 3, paths, error, [&](int frame) { progress = frame; return frame < 2; }) &&
          progress == 2 && error.isEmpty() && unchanged(), "Cancellation committed a partial sequence");
    auto full = doc;
    while (full.layers.size() < MaxLayers) full.layers.append({full.nextId++, "Full", true, false, {}});
    const auto lastId = full.nextId;
    check(!readPngSequence(full, 3, paths, error) && full.nextId == lastId && full.layers.size() == MaxLayers,
          "Import exceeded layer capacity");

    auto longShot = Document::create(false, {32, 64}, MaxFps);
    const QStringList many(48, second);
    check(readPngSequence(longShot, Frames - 3, many, error) && longShot.length == Frames + 45 &&
          longShot.layers.first().drawings.size() == many.size() && longShot.valid() &&
          longShot.image(longShot.length - 1).pixelColor(0, 0) == Qt::green,
          "Import did not grow past the default scene duration");
    const auto &drawings = longShot.layers.first().drawings;
    check(drawings.first().artwork.first().pixels.tiles.first().cacheKey() ==
          drawings.last().artwork.first().pixels.tiles.first().cacheKey(), "Repeated frames did not share pixels");
    check(readPngSequence(longShot, MaxFrames - 1, {second}, error) && longShot.length == MaxFrames &&
          longShot.image(MaxFrames - 1).pixelColor(0, 0) == Qt::green,
          "Late sequence import stopped short of the end of the scene");

    check(readPngSequence(doc, 3, paths, error) && error.isEmpty() && doc.valid(), "Cannot import valid files");
    check(doc.layers.size() == 2 && doc.layers[1].id == originalRow && doc.length == 7,
          "New row order or scene out frame changed");
    const auto &row = doc.layers.first();
    const QStringList names{"take2_001.png", "take2_2.PNG", "take2_10.png", "Take10_1.png"};
    check(!row.locked && row.visible && !row.at(2) && !row.at(7) && row.drawings.size() == names.size(),
          "Imported layer is locked or holds extend beyond the sequence");
    for (int i = 0; i < names.size(); ++i) {
        const auto *drawing = row.at(3 + i);
        check(drawing && drawing->begin == 3 + i && drawing->end == 4 + i &&
              drawing->artwork.size() == 1 && drawing->artwork[0].name == names[i],
              "Unexpected sort order or exposure duration");
    }
    const auto a = doc.image(3);
    check(a.copy(0, 128, 512, 256) == wide && !a.pixelColor(256, 127).alpha() &&
          !a.pixelColor(256, 384).alpha(), "Landscape PNG changed pixels, alpha or placement across tiles");
    const auto b = doc.image(4);
    check(b.pixelColor(128, 0) == Qt::green && b.pixelColor(383, 511) == Qt::green &&
          !b.pixelColor(127, 0).alpha() && !b.pixelColor(384, 511).alpha(),
          "Portrait image was stretched or placed off center");
    check(std::abs(doc.image(5).pixelColor(10, 10).red() - 188) <= 1, "Linear input lost its profile");
    check(row.at(6)->artwork[0].pixels.tiles.isEmpty(), "Transparent frame allocated opaque tiles");
    for (const auto &path : paths) check(QFile::remove(path), "Cannot remove a temporary input");
    Project project{doc, {}, 0, false};
    const auto saved = dir.filePath("sequence.celproj");
    check(save(saved, project, error), "Cannot persist imported sequence");
    const auto reopened = load(saved, error);
    check(reopened && reopened->doc.image(3) == a && reopened->doc.image(4) == b && reopened->doc.length == 7,
          "Reopening lost the embedded PNG pixels or out frame");
}
}

int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    try {
        QTemporaryDir files;
        check(files.isValid(), "Cannot create temporary import folder");
        importTests(files);
        std::cout << "Ordered PNG import, alpha, fit, cancellation and persistence passed.\n";
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
