#include "projects.h"
#include <QBuffer>
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QFileDialog>
#include <QListWidget>
#include <QLockFile>
#include <QPushButton>
#include <QSettings>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QUuid>
#include <QVBoxLayout>
#include <algorithm>

namespace cel {
namespace {
QString dataFolder() {
    const auto path=QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    // Share the existing recent-project index and recovery directory with
    // earlier releases. Keep platform-specific roots and test profiles intact.
    if (QCoreApplication::applicationName()=="Pluto" && QFileInfo(path).fileName()=="Pluto")
        return QFileInfo(path).dir().filePath("Cel Studio");
    return path;
}

QString recoveryFolder() {
    return QDir(dataFolder()).filePath("Recovery");
}

QImage thumbnail(const Document &doc) {
    // Prefer a frame with artwork on the highest visible row.
    int frame = 0;
    for (const auto &layer : doc.layers) {
        if (!layer.visible || layer.opacity == 0) continue;
        const auto it = std::find_if(layer.drawings.cbegin(),layer.drawings.cend(),[](const Drawing &drawing) {
            return std::any_of(drawing.artwork.cbegin(),drawing.artwork.cend(),[](const Artwork &art) {
                return art.visible && art.opacity > 0 && !art.pixels.tiles.isEmpty();
            });
        });
        if (it != layer.drawings.cend()) {
            frame = it->begin;
            break;
        }
    }
    QImage image(160,90,QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    QSizeF fit(doc.outputSize());
    fit.scale(image.size(),Qt::KeepAspectRatio);
    QPainter painter(&image);
    painter.setRenderHint(QPainter::SmoothPixmapTransform);
    painter.translate((image.width()-fit.width())/2,(image.height()-fit.height())/2);
    painter.scale(fit.width()/doc.outputSize().width(),fit.height()/doc.outputSize().height());
    painter.fillRect(QRect({},doc.outputSize()),Qt::white);
    doc.render(painter,frame);
    painter.end();
    return image;
}

QStringList recentKeys(const QSettings &index) {
    auto keys = index.childGroups();
    std::sort(keys.begin(),keys.end(),[&](const QString &a,const QString &b) {
        return index.value(a+"/time").toLongLong() > index.value(b+"/time").toLongLong();
    });
    return keys;
}
}

bool ProjectLibrary::backup(const Document &doc, QString &error) {
    if (dataFolder().isEmpty()) {
        error = "The local recovery folder is unavailable.";
        return false;
    }
    if (!backupPath.isEmpty()) {
        const QFileInfo folder(backupPath);
        if (folder.isDir() && !folder.isSymLink() && isBackup(backupPath)) {
            Project copy{doc,backupId,backupRevision,false,false,backupHash};
            if (save(backupPath,copy,error)) {
                backupRevision=copy.revision;
                backupHash=copy.manifestHash;
                return true;
            }
            // A busy writer, full disk or invalid edit may leave the existing
            // recovery copy healthy. Keep it and report the original failure.
            QString why;
            const auto old=load(backupPath,why);
            if (old && !old->recovered && old->manifestHash==backupHash) return false;
        }
    }

    // Publish a fresh snapshot only after a verified save. Leave a damaged
    // or externally replaced snapshot in place for independent recovery.
    const QDir root(recoveryFolder());
    if (!root.mkpath(".")) {
        error = "Could not create a local recovery folder.";
        return false;
    }
    QTemporaryDir pending(root.filePath(".autosave-XXXXXX"));
    if (!pending.isValid()) {
        error=pending.errorString();
        return false;
    }
    Project copy{doc,{},0};
    if (!save(pending.path(),copy,error)) return false;
    const auto next=root.filePath(QUuid::createUuid().toString(QUuid::WithoutBraces)+".celproj");
    if (!QDir().rename(pending.path(),next)) {
        error="Could not publish the local recovery copy.";
        return false;
    }
    pending.setAutoRemove(false);
    backupPath=next;
    backupId = copy.id;
    backupRevision = copy.revision;
    backupHash=copy.manifestHash;
    return true;
}

bool ProjectLibrary::hasBackup() const {
    if (backupPath.isEmpty()) return false;
    const QFileInfo folder(backupPath);
    return folder.isDir() && !folder.isSymLink() && isBackup(backupPath) &&
        matchesSavedManifest(backupPath,backupHash);
}

void ProjectLibrary::clearBackup() {
    // The recovery folder may have been restored or replaced since the last
    // autosave. Only discard this session's exact snapshot under a writer lock.
    if (backupPath.isEmpty()) return;
    const QFileInfo folder(backupPath);
    if (folder.isDir() && !folder.isSymLink() && isBackup(backupPath)) {
        QDir dir(backupPath);
        QLockFile lock(dir.filePath("writer.lock"));
        lock.setStaleLockTime(0);
        if (lock.tryLock(0) && matchesSavedManifest(backupPath,backupHash)) {
            const QFileInfo objects(dir.filePath("objects"));
            if (!objects.isSymLink() && dir.remove("manifest.json")) {
                dir.remove("previous.json");
                QDir(objects.absoluteFilePath()).removeRecursively();
                lock.unlock();
                folder.dir().rmdir(folder.fileName());
            }
        }
    }
    backupPath.clear();
    backupId.clear();
    backupHash.clear();
    backupRevision = 0;
}

bool ProjectLibrary::isBackup(const QString &path) const {
    if (path.isEmpty() || dataFolder().isEmpty()) return false;
    const auto canonical = QFileInfo(path).canonicalFilePath();
    return QDir(QFileInfo(canonical.isEmpty() ? path : canonical).absolutePath()) == QDir(recoveryFolder());
}

void ProjectLibrary::remember(const QString &path, const Project &project) {
    if (dataFolder().isEmpty() || path.isEmpty() || project.recovered || isBackup(path)) return;
    const auto location = QFileInfo(path).canonicalFilePath();
    if (location.isEmpty()) return;
    const auto hash = QCryptographicHash::hash(location.toUtf8(),QCryptographicHash::Sha256);
    QSettings index(QDir(dataFolder()).filePath("recent.ini"),QSettings::IniFormat);
    index.beginGroup(QString::fromLatin1(hash.toHex()));
    QByteArray png;
    QBuffer buffer(&png);
    buffer.open(QIODevice::WriteOnly);
    thumbnail(project.doc).save(&buffer,"PNG");
    index.setValue("path",location);
    index.setValue("name",project.doc.name);
    index.setValue("thumbnail",png);
    index.setValue("time",QDateTime::currentMSecsSinceEpoch());
    index.endGroup();
    for (const auto &key : recentKeys(index).mid(24)) index.remove(key);
}

QString ProjectLibrary::choose(QWidget *parent) {
    const auto browse = [](QWidget *owner) {
        return QFileDialog::getExistingDirectory(owner,"Choose a .celproj folder");
    };
    if (dataFolder().isEmpty()) return browse(parent);

    QDialog dialog(parent);
    dialog.setWindowTitle("Open Project");
    dialog.resize(680,440);
    auto *layout = new QVBoxLayout(&dialog);
    auto *list = new QListWidget;
    layout->addWidget(list);
    list->setIconSize({112,63});
    list->setSpacing(4);
    list->setTextElideMode(Qt::ElideMiddle);
    auto append = [list](const QString &label, const QString &path, const QImage &image) {
        auto *item = new QListWidgetItem(QIcon(QPixmap::fromImage(image)),
            label+"\n"+QDir::toNativeSeparators(path),list);
        item->setData(Qt::UserRole,path);
        item->setToolTip(path);
    };

    // Discover the actual snapshots after a crash, independently of the recent index.
    const QDir recovery(recoveryFolder());
    const auto backups = recovery.entryInfoList({"*.celproj"},QDir::Dirs|QDir::NoSymLinks,QDir::Time);
    for (const auto &folder : backups) {
        if (folder.absoluteFilePath() == backupPath) continue;
        QString error;
        const auto copy = load(folder.absoluteFilePath(),error);
        if (!copy) continue;
        const auto date = folder.lastModified().toString("MMM d, yyyy  HH:mm");
        append("Recovery copy  ·  "+copy->doc.name+"  ·  "+date,folder.absoluteFilePath(),thumbnail(copy->doc));
    }
    QSettings index(QDir(dataFolder()).filePath("recent.ini"),QSettings::IniFormat);
    for (const auto &key : recentKeys(index)) {
        const auto location = index.value(key+"/path").toString();
        if (!QFileInfo(location).isDir()) continue;
        const auto image = QImage::fromData(index.value(key+"/thumbnail").toByteArray(),"PNG");
        append(index.value(key+"/name").toString(),location,image);
    }
    if (list->count()==0) return browse(parent);

    list->setCurrentRow(0);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Open | QDialogButtonBox::Cancel);
    auto *other = buttons->addButton("Browse…",QDialogButtonBox::ActionRole);
    layout->addWidget(buttons);
    QObject::connect(buttons,&QDialogButtonBox::accepted,&dialog,&QDialog::accept);
    QObject::connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
    QObject::connect(list,&QListWidget::itemActivated,&dialog,&QDialog::accept);
    QString selected;
    QObject::connect(other,&QPushButton::clicked,&dialog,[&] {
        selected = browse(&dialog);
        if (!selected.isEmpty()) dialog.accept();
    });
    if (dialog.exec() != QDialog::Accepted) return {};
    if (!selected.isEmpty()) return selected;
    return list->currentItem() ? list->currentItem()->data(Qt::UserRole).toString() : QString{};
}
}
