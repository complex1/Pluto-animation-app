#include "export.h"
#include <QCoreApplication>
#include <QDir>
#include <QTemporaryDir>
#include <iostream>
#include <stdexcept>

using namespace cel;

namespace {
void check(bool condition, const char *message) {
    if (!condition) throw std::runtime_error(message);
}

Document fixture() {
    auto doc = Document::create(false, {320, 180});
    auto &row = doc.layers.first();
    check(row.resize(0, 6, 24), "Could not create the opening gap");
    Stroke line;
    line.color = QColor(40, 120, 180, 130);
    line.points = {{0, {10, 40}, .2, 0, 0, {}}, {16, {300, 115}, .8, 0, 0, {}}};
    row.drawings.first().artwork.first().pixels.replay(line);
    check(row.insert(doc.blankDrawing(24, Frames)), "Could not create the final pose");
    line.color = Qt::red;
    row.drawings.last().artwork.first().pixels.replay(line);
    return doc;
}

void fidelity(QDir root) {
    auto doc = fixture();
    const Document expected = doc;
    const SequenceOptions options{root.path(), "Étude", 1, Frames, doc.size};
    int count = 0;
    auto result = writePngSequence(doc, options, [&](int done) {
        check(!root.exists(options.prefix), "Exposed a partial sequence");
        if (done == 3) doc.layers.first().visible = false;
        count = done;
        return true;
    });
    check(result.status == SequenceStatus::Completed && count == Frames, "Export did not finish");
    QDir output(root.filePath(options.prefix));
    check(output.entryList(QDir::Files).size() == Frames, "Incorrect frame count");
    for (int i = 1; i <= Frames; ++i) {
        QImage file(output.filePath(QString("Étude-%1.png").arg(i, 4, 10, QChar('0'))));
        check(file.size() == expected.size, "Bad PNG name or size");
        check(file.convertToFormat(QImage::Format_RGBA8888) ==
              expected.image(i - 1).convertToFormat(QImage::Format_RGBA8888),
              "Decoded pixels differ from the frozen shot");
    }
    check(writePngSequence(doc, options).status == SequenceStatus::Failed, "Overwrote an existing folder");
    check(QImage(output.filePath("Étude-0025.png")).pixelColor(300, 115) == Qt::red,
          "Replaced an existing PNG");

    const SequenceOptions range{root.path(), "cut", 23, 25, {160, 90}};
    check(writePngSequence(expected, range).status == SequenceStatus::Completed, "Resized range failed");
    QDir cut(root.filePath(range.prefix));
    check(cut.entryList(QDir::Files, QDir::Name) ==
          QStringList{"cut-0023.png", "cut-0024.png", "cut-0025.png"}, "Unexpected range numbering");
    check(QImage(cut.filePath("cut-0023.png")).size() == range.size, "Incorrect export size");
}

void animated(QDir root) {
    auto doc = fixture();
    auto &motion = doc.layers.first().motion;
    motion.tracks[PositionX].keys = {{6,{-11.5,Ease::Sine}},{35,{16.5}}};
    motion.tracks[Opacity].keys = {{6,{100,Ease::Linear,2}},{35,{20}}};
    const auto frozen = doc;
    const SequenceOptions options{root.path(),"motion",1,Frames,doc.size};
    auto result = writePngSequence(doc,options,[&](int done) {
        if (done==2) doc.layers.first().motion = Motion();
        return true;
    });
    check(result.status==SequenceStatus::Completed,"Animated PNG export failed");
    check(frozen.image(15)!=doc.image(15),"No movement in animated fixture");
    for (int f=0; f<Frames; ++f) {
        QImage png(root.filePath(QString("motion/motion-%1.png").arg(f+1,4,10,QChar('0'))));
        check(png.convertToFormat(QImage::Format_ARGB32_Premultiplied)==frozen.image(f),
              "Animated pixels changed during export");
    }
}

void longRange(QDir root) {
    const auto doc = Document::create(false, {32, 24}, MaxFps, {}, 10001);
    const SequenceOptions options{root.path(), "late", 9998, 10001, doc.size};
    check(writePngSequence(doc, options).status == SequenceStatus::Completed, "Late PNG range failed");
    const QDir output(root.filePath(options.prefix));
    check(output.entryList(QDir::Files, QDir::Name) ==
          QStringList{"late-09998.png", "late-09999.png", "late-10000.png", "late-10001.png"},
          "Late frames do not sort chronologically");
    auto beyond = options;
    beyond.prefix = "past-end";
    ++beyond.last;
    check(writePngSequence(doc, beyond).status == SequenceStatus::Failed, "Export passed the scene end");
}

void safeguards(QDir root) {
    const Document doc = fixture();
    SequenceOptions options{root.path(), "cancelled", 1, Frames, doc.size};
    const auto entries = [&] { return root.entryList(QDir::AllEntries | QDir::Hidden | QDir::NoDotAndDotDot); };
    const auto before = entries();
    for (int stop : {0, 18, Frames}) {
        auto cancelled = writePngSequence(doc, options, [=](int done) { return done < stop; });
        check(cancelled.status == SequenceStatus::Cancelled && entries() == before, "Cancellation leaked output");
    }
    options.prefix = "../escape";
    check(writePngSequence(doc, options).status == SequenceStatus::Failed, "Accepted a path in the prefix");
    options.prefix = "race";
    options.first = 5;
    options.last = 4;
    check(writePngSequence(doc, options).status == SequenceStatus::Failed, "Accepted an inverted range");
    options.last = 6;
    auto conflict = writePngSequence(doc, options, [&](int done) {
        if (done == 1) check(root.mkdir(options.prefix), "Could not simulate a concurrent job");
        return true;
    });
    check(conflict.status == SequenceStatus::Failed && QDir(root.filePath(options.prefix)).isEmpty(),
          "Replaced a folder created during export");
    check(entries().size() == before.size() + 1, "Failed export leaked the staging folder");
}
} // namespace

int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    try {
        QTemporaryDir root;
        check(root.isValid(), "Could not create test folder");
        fidelity(QDir(root.path()));
        animated(QDir(root.path()));
        longRange(QDir(root.path()));
        safeguards(QDir(root.path()));
        std::cout << "PNG sequence checks passed\n";
        return 0;
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
