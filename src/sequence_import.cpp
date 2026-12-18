#include "sequence_import.h"
#include "store.h"
#include <QtWidgets>
#include <algorithm>

namespace cel {
namespace {
// Compare numeric runs by significant length, then by digits. No locale
// dependence or integer overflow for long studio asset numbers.
bool naturalOrder(const QString &a, const QString &b) {
    const auto left = QFileInfo(a).fileName().toCaseFolded();
    const auto right = QFileInfo(b).fileName().toCaseFolded();
    qsizetype i = 0, j = 0;
    while (i < left.size() && j < right.size()) {
        // Keep digits in one ordering class across writing systems.
        if (left[i].isDigit() != right[j].isDigit()) return left[i].isDigit();
        if (left[i].isDigit()) {
            auto x = i, y = j;
            while (i < left.size() && left[i].isDigit()) ++i;
            while (j < right.size() && right[j].isDigit()) ++j;
            while (x < i && left[x].digitValue() == 0) ++x;
            while (y < j && right[y].digitValue() == 0) ++y;
            if (i - x != j - y) return i - x < j - y;
            for (; x < i; ++x, ++y)
                if (left[x].digitValue() != right[y].digitValue())
                    return left[x].digitValue() < right[y].digitValue();
        } else {
            if (left[i] != right[j]) return left[i] < right[j];
            ++i;
            ++j;
        }
    }
    if (i < left.size() || j < right.size()) return i == left.size();
    return a < b;
}

using TileCache = QHash<QPair<QSize, QByteArray>, QImage>;

bool placeFrame(const QString &path, Surface &surface, TileCache &cache, QString &error) {
    QImageReader reader(path);
    reader.setDecideFormatFromContent(true);
    reader.setAutoTransform(true);
    const auto name = QFileInfo(path).fileName();
    if (reader.format().toLower() != "png") {
        error = QString("Cannot read %1 as a PNG image.").arg(name);
        return false;
    }
    QImage source = reader.read();
    if (source.isNull()) {
        error = QString("Could not load %1. %2").arg(name, reader.errorString());
        return false;
    }
    source.setDevicePixelRatio(1);
    if (source.colorSpace().isValid()) source.convertToColorSpace(QColorSpace::SRgb);
    else source.setColorSpace(QColorSpace::SRgb);
    source = std::move(source).convertToFormat(QImage::Format_ARGB32_Premultiplied);
    const auto size = source.size().scaled(surface.size, Qt::KeepAspectRatio).expandedTo({1, 1});
    if (size != source.size()) source = source.scaled(size, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    if (source.isNull()) {
        error = QString("Could not fit %1 to the canvas.").arg(name);
        return false;
    }
    const QRect target((surface.size.width() - size.width()) / 2,
                       (surface.size.height() - size.height()) / 2, size.width(), size.height());
    // Copy directly into the grid so transparent padding needs no full-frame buffer.
    for (int key = 0; key < surface.tileCount(); ++key) {
        const auto bounds = surface.tileRect(key);
        if (!target.intersects(bounds)) continue;
        auto tile = source.copy(bounds.translated(-target.topLeft()));
        if (tile.isNull()) {
            error = QString("Could not allocate a tile for %1.").arg(name);
            return false;
        }
        const auto *pixels = reinterpret_cast<const QRgb *>(tile.constBits());
        if (std::none_of(pixels, pixels + tile.width() * tile.height(), [](QRgb c) { return qAlpha(c); }))
            continue;
        // Share repeated pixels while staging. Bound distinct allocations before
        // fitsStorage checks the complete project, including its existing artwork.
        const QByteArrayView bytes(tile.constBits(), tile.sizeInBytes());
        const auto id = qMakePair(tile.size(), QCryptographicHash::hash(bytes, QCryptographicHash::Sha256));
        if (!cache.contains(id)) {
            if (cache.size() >= MaxObjects) {
                error = QString("This sequence exceeds %1 distinct image tiles. Choose fewer files.").arg(MaxObjects);
                return false;
            }
            cache.insert(id, std::move(tile));
        }
        surface.tiles.insert(key, cache.value(id));
    }
    return true;
}

QIcon thumbnail(const Surface &surface) {
    const auto size = surface.size.scaled(128, 72, Qt::KeepAspectRatio).expandedTo({1, 1});
    QPixmap pixmap(size);
    pixmap.fill(QColor("#d4d4d8"));
    QPainter p(&pixmap);
    for (int y = 0; y < size.height(); y += 6)
        for (int x = y % 12; x < size.width(); x += 12)
            p.fillRect(x, y, 6, 6, QColor("#fafafa"));
    p.setRenderHint(QPainter::SmoothPixmapTransform);
    p.scale(double(size.width()) / surface.size.width(), double(size.height()) / surface.size.height());
    surface.composite(p);
    p.end();
    return QIcon(pixmap);
}

// The view requests thumbnails only for visible rows.
class PreviewModel final : public QAbstractListModel {
public:
    explicit PreviewModel(const Layer &layer, QObject *parent)
        : QAbstractListModel(parent), drawings(layer.drawings) {}

    int rowCount(const QModelIndex &parent) const override {
        return parent.isValid() ? 0 : int(drawings.size());
    }

    QVariant data(const QModelIndex &index, int role) const override {
        if (!index.isValid() || index.row() >= drawings.size()) return {};
        const auto &drawing = drawings.at(index.row());
        const auto &art = drawing.artwork.first();
        if (role == Qt::DecorationRole) return thumbnail(art.pixels);
        if (role == Qt::ToolTipRole) return art.name;
        if (role == Qt::DisplayRole)
            return QString("%1    %2").arg(drawing.begin + 1, 2, 10, QChar('0')).arg(art.name);
        return {};
    }

private:
    QVector<Drawing> drawings;
};
}

bool readPngSequence(Document &doc, int frame, QStringList files, QString &error,
                     const std::function<bool(int)> &progress) {
    error.clear();
    if (files.isEmpty()) return false;
    if (frame < 0 || frame >= MaxFrames || !doc.valid()) {
        error = "Choose a valid scene and starting frame.";
        return false;
    }
    if (doc.layers.size() >= MaxLayers) {
        error = QString("The scene already has %1 timeline layers.").arg(MaxLayers);
        return false;
    }
    if (files.size() > MaxFrames - frame) {
        error = QString("Selected %1 images. Only %2 frames fit from frame %3. "
                        "Start earlier or choose fewer files.").arg(files.size()).arg(MaxFrames - frame).arg(frame + 1);
        return false;
    }
    std::sort(files.begin(), files.end(), naturalOrder);
    Document staged = doc;
    Layer row{staged.nextId++, "Image sequence", true, false, {}};
    TileCache cache;
    row.drawings.reserve(files.size());
    for (int i = 0; i < files.size(); ++i) {
        auto drawing = staged.blankDrawing(frame + i, frame + i + 1);
        auto &art = drawing.artwork.first();
        art.name = QFileInfo(files[i]).fileName();
        if (!placeFrame(files[i], art.pixels, cache, error)) return false;
        row.drawings.append(std::move(drawing));
        if (progress && !progress(i + 1)) return false;
    }
    staged.length = std::max(staged.length, frame + int(files.size()));
    staged.layers.prepend(std::move(row));
    if (!staged.valid()) {
        error = "The sequence could not be added to this scene.";
        return false;
    }
    if (!fitsStorage(staged, error)) return false;
    doc = std::move(staged);
    return true;
}

bool importSequence(QWidget *parent, Document &doc, int frame) {
    const auto files = QFileDialog::getOpenFileNames(parent, "Import PNG sequence", {},
                                                     "PNG images (*.png *.PNG)");
    if (files.isEmpty()) return false;
    Document staged = doc;
    QString error;
    QProgressDialog progress("Reading PNG sequence…", "Cancel", 0, int(files.size()), parent);
    progress.setWindowModality(Qt::WindowModal);
    progress.setMinimumDuration(350);
    progress.setAutoReset(false);
    progress.setValue(0);
    const bool loaded = readPngSequence(staged, frame, files, error, [&](int n) {
        progress.setValue(n);
        return !progress.wasCanceled();
    });
    progress.hide();
    if (!loaded) {
        if (!error.isEmpty()) QMessageBox::warning(parent, "Import PNG sequence", error);
        return false;
    }

    QDialog dialog(parent);
    dialog.setWindowTitle("Preview PNG sequence");
    dialog.resize(525, 480);
    auto *layout = new QVBoxLayout(&dialog);
    auto *summary = new QLabel(QString("%1 images  ·  Frames %2–%3  ·  %4 fps")
                               .arg(files.size()).arg(frame + 1).arg(frame + files.size()).arg(doc.fps));
    layout->addWidget(summary);
    auto *list = new QListView;
    list->setUniformItemSizes(true);
    list->setModel(new PreviewModel(std::as_const(staged.layers).first(), list));
    list->setIconSize({128, 72});
    list->setSpacing(3);
    list->setTextElideMode(Qt::ElideMiddle);
    list->setSelectionMode(QAbstractItemView::NoSelection);
    layout->addWidget(list, 1);
    const auto note = staged.length > doc.length ?
        QString("The scene will extend to frame %1.").arg(staged.length) : QString();
    auto *info = new QLabel(("One drawing per frame on a new top layer. " + note).trimmed());
    info->setWordWrap(true);
    layout->addWidget(info);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    buttons->button(QDialogButtonBox::Ok)->setText("Import");
    QObject::connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    QObject::connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    layout->addWidget(buttons);
    if (dialog.exec() != QDialog::Accepted) return false;
    doc = std::move(staged);
    return true;
}
}
