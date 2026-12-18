#include "transform.h"
#include <QApplication>
#include <iostream>
#include <stdexcept>

using namespace cel;
namespace {
using Op = SelectionOptions::Operation;
void check(bool ok, const char *message) {
    if (!ok) throw std::runtime_error(message);
}
int alpha(const QImage &mask, int x, int y) {
    check(mask.format() == QImage::Format_Alpha8 && mask.rect().contains(x, y), "Invalid coverage");
    return mask.constScanLine(y)[x];
}

void matches() {
    QImage source(17, 11, QImage::Format_ARGB32_Premultiplied);
    source.fill(Qt::transparent);
    source.setPixelColor(2, 2, QColor(100, 150, 50));
    source.setPixelColor(3, 2, QColor(110, 150, 50));
    source.setPixelColor(4, 2, QColor(120, 150, 50));
    source.setPixelColor(3, 3, QColor(100, 150, 50));
    source.setPixelColor(12, 8, QColor(100, 150, 50));
    source.setPixelColor(12, 9, QColor(100, 150, 50, 220));
    const auto copy = source.copy();
    auto mask = wandMask(source, {2, 2}, 0, true, 0);
    check(alpha(mask, 2, 2) == 255 && !alpha(mask, 3, 2) && !alpha(mask, 3, 3) &&
          !alpha(mask, 12, 8), "A contiguous match crossed a diagonal or a separate region");
    mask = wandMask(source, {2, 2}, 10, true, 0);
    check(alpha(mask, 3, 2) == 255 && alpha(mask, 3, 3) == 255 && !alpha(mask, 4, 2),
          "Tolerance must include the endpoint and compare with the seed");
    mask = wandMask(source, {2, 2}, 0, false, 0);
    check(alpha(mask, 12, 8) && alpha(mask, 3, 3) && !alpha(mask, 12, 9), "Global alpha match");
    mask = wandMask(source, {12, 9}, 0, false, 0);
    check(alpha(mask, 12, 9) && !alpha(mask, 12, 8), "Premultiplied color mismatch");
    mask = wandMask(source, {16, 10}, 0, true, 0);
    check(alpha(mask, 0, 0) == 255 && !alpha(mask, 2, 2), "Transparent sample or edge seed");
    mask = wandMask(source, {12, 8}, 255, true, 0);
    check(alpha(mask, 0, 0) == 255 && alpha(mask, 3, 2) == 255, "Highest tolerance");
    check(wandMask(source, {17, 1}, 0, false, 0).isNull() &&
          wandMask(source, {0, -1}, 0, true, 0).isNull() &&
          wandMask(mask, {}, 0, true, 0).isNull() && source == copy, "Validation or mutation");
}

void combineMasks() {
    QImage source(51, 35, QImage::Format_ARGB32_Premultiplied);
    source.fill(Qt::transparent);
    QPainter p(&source);
    p.fillRect(5, 5, 14, 14, Qt::red);
    p.end();
    const auto soft = wandMask(source, {8, 8}, 0, true, 3);
    const int border = alpha(soft, 5, 10);
    check(border > 0 && border < 255 && alpha(soft, 4, 10) > 0, "Missing feather");
    PixelSelection s;
    s.combine(soft, Op::Subtract);
    check(s.mask.isNull(), "Subtract with no selection");
    s.combine(soft, Op::Replace);
    QPainterPath rectangle;
    rectangle.addRect(30, 3, 10, 24);
    s.apply(soft.size(), rectangle, Op::Add, 0);
    check(alpha(s.mask, 5, 10) == border && alpha(s.mask, 32, 8) == 255, "Add destroyed old feather");
    s.combine(soft, Op::Subtract);
    check(!alpha(s.mask, 5, 10) && alpha(s.mask, 32, 8) == 255 && alpha(soft, 5, 10) == border,
          "Aliasing or subtraction lost coverage");
    s.combine(soft, Op::Intersect);
    check(!s.mask.isNull() && !alpha(s.mask, 32, 8) && !alpha(s.mask, 8, 8),
          "Empty intersection removed protection");
    s.invert(soft.size());
    s.combine(soft, Op::Intersect);
    check(s.mask == soft, "Intersect lost fractional coverage");
    s.invert(soft.size());
    check(alpha(s.mask, 5, 10) == 255 - border, "Invert lost partial alpha");
    s.invert(soft.size());
    check(s.mask == soft, "Double inversion changed selection");
    s.combine(s.mask, Op::Subtract);
    check(!alpha(s.mask, 8, 8) && !s.mask.isNull(), "A zero mask must protect all pixels");
}

void transformed() {
    Session s;
    const QSize size(513, 241);
    s.project.doc = Document::create(false, size);
    s.select({0, 0});
    QImage image(size, QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    QPainter brush(&image);
    brush.fillRect(230, 40, 60, 40, Qt::red);
    brush.fillRect(250, 45, 12, 20, Qt::green);
    brush.fillRect(450, 100, 5, 5, Qt::red);
    brush.end();
    s.pixels().importImage(image);
    PixelSelection selection;
    selection.combine(wandMask(fillReference(s, {}), {235, 41}, 0, true, 0), Op::Replace);
    const auto before = selection.mask;
    const auto lift = PixelLift::from(s, selection);
    check(lift && lift->clip.bounds == QRect(230, 40, 60, 40), "Tile boundary changed clip bounds");
    check(transformPixels(s, selection, QTransform::fromTranslate(0, 80)), "Wand transform failed");
    const auto moved = s.project.doc.image(0);
    check(moved.pixelColor(235, 129) == Qt::red && moved.pixelColor(256, 50) == Qt::green &&
          moved.pixelColor(452, 102) == Qt::red && !alpha(selection.mask, 256, 130) &&
          alpha(selection.mask, 235, 129), "Moved a hole, separate island or wrong coverage");
    check(s.history(true, &selection) && selection.mask == before &&
          s.history(false, &selection) && alpha(selection.mask, 235, 129), "Undo or redo lost wand mask");
}

void overlay() {
    QImage coverage(1025, 1025, QImage::Format_Alpha8);
    for (int y = 0; y < coverage.height(); ++y) {
        auto *line = coverage.scanLine(y);
        for (int x = 0; x < coverage.width(); ++x) line[x] = ((x + y) & 1) ? 0 : 255;
    }
    PixelSelection region;
    region.combine(coverage, Op::Replace);
    check(region.outline.isEmpty(), "A noisy selection must not construct an unbounded vector outline");
    QImage viewport(48, 36, QImage::Format_ARGB32_Premultiplied);
    viewport.fill(0);
    QPainter p(&viewport);
    p.translate(32, 8);
    p.scale(-8, 8);
    const auto previous = p.worldTransform();
    region.paintOverlay(p);
    check(previous == p.worldTransform(), "Overlay leaked painter state");
    p.end();
    check(qAlpha(viewport.pixel(28, 12)) == 0 && qAlpha(viewport.pixel(20, 12)) == 35 &&
          qAlpha(viewport.pixel(24, 12)) == 255 && qAlpha(viewport.pixel(40, 12)) == 0,
          "Mirrored overlay missed an edge, island or outside boundary");
}
}

int main(int argc, char **argv) {
    QApplication app(argc, argv);
    try {
        matches();
        combineMasks();
        transformed();
        overlay();
        std::cout << "Wand matching, soft mask operations, transform history and zoomed overlay passed.\n";
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
    return 0;
}
