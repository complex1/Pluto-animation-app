#include "projects.h"
#include <QBuffer>
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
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

constexpr int previewLimit=64;

QString cacheKey(const QString &path) {
    return QString::fromLatin1(QCryptographicHash::hash(path.toUtf8(),QCryptographicHash::Sha256).toHex());
}

// A manifest contains the active scene's actual duration. The top-level
// "frames" field is the extent of all scenes and symbols and can be longer.
// Never decode artwork, audio or video while browsing a directory.
bool describeProject(ProjectEntry &item) {
    constexpr qint64 maxBytes=4*1024*1024; // Same metadata bound as the project reader.
    for (const auto file:{"manifest.json","previous.json"}) {
        const QFileInfo info(QDir(item.path),file);
        if (!info.isFile() || info.isSymLink() || info.size()>maxBytes) continue;
        QFile input(info.absoluteFilePath());
        if (!input.open(QIODevice::ReadOnly)) continue;
        const auto data=QJsonDocument::fromJson(input.read(maxBytes)).object();
        if (!data["schema"].isDouble() || QUuid(data["project"].toString()).isNull()) continue;
        const auto name=data["name"].toString().trimmed();
        if (!name.isEmpty()) item.name=name;
        item.modified=info.lastModified();
        const auto camera=data["cameraRect"].toArray();
        item.size=camera.size()==4 ? QSize(camera.at(2).toInt(),camera.at(3).toInt()) :
            QSize(data["width"].toInt(),data["height"].toInt());
        item.fps=data["fps"].toInt();
        const auto scenes=data["scenes"].toArray();
        const int active=data["activeScene"].toInt();
        if (active>=0 && active<scenes.size()) item.frames=scenes.at(active).toObject()["length"].toInt();
        else if (data["schema"].toInt()<3) item.frames=data["frames"].toInt();
        return true;
    }
    return false;
}

ProjectEntry entry(const QFileInfo &info,const QSettings *index=nullptr,const QString &key={}) {
    ProjectEntry item;
    item.path=info.absoluteFilePath();
    item.modified=info.lastModified();
    const bool package=info.fileName().endsWith(".celproj",Qt::CaseInsensitive);
    item.name=package ? info.completeBaseName() : info.fileName();
    const bool cached=index && !key.isEmpty() && index->contains(key+"/path");
    if (cached) {
        item.name=index->value(key+"/name",item.name).toString();
        item.size=index->value(key+"/size").toSize();
        item.fps=index->value(key+"/fps").toInt();
        item.frames=index->value(key+"/frames").toInt();
    }
    item.available=info.isDir() && !info.isSymLink() && !info.isJunction();
    const QFileInfo manifest(QDir(item.path),"manifest.json");
    const bool fresh=cached && item.available && manifest.isFile() && !manifest.isSymLink() &&
        index->value(key+"/stamp").toLongLong()==manifest.lastModified().toMSecsSinceEpoch() &&
        index->value(key+"/bytes").toLongLong()==manifest.size();
    if (fresh) item.modified=manifest.lastModified();
    // Preserve old thumbnails from versions that did not cache metadata.
    if (cached && (fresh || !item.available || !index->contains(key+"/stamp")))
        item.thumbnail=QImage::fromData(index->value(key+"/thumbnail").toByteArray(),"PNG");
    if (item.available && !fresh && !describeProject(item)) {
        // Even a damaged package is never a folder for organizing projects.
        item.folder=!package && !cached;
        item.available=item.folder;
    }
    return item;
}
}

QImage ProjectLibrary::preview(const Document &doc) {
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
    QImage image(320,180,QImage::Format_ARGB32_Premultiplied);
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

namespace {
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
    QSettings index(QDir(dataFolder()).filePath("recent.ini"),QSettings::IniFormat);
    const auto key=cacheKey(location);
    auto older=recentKeys(index);
    older.removeAll(key);
    auto time=QDateTime::currentMSecsSinceEpoch();
    if (!older.isEmpty()) {
        const auto last=index.value(older.first()+"/time").toLongLong();
        if (last>=time && last-time<1000) time=last+1;
    }
    index.beginGroup(key);
    QByteArray png;
    QBuffer buffer(&png);
    buffer.open(QIODevice::WriteOnly);
    preview(project.doc).save(&buffer,"PNG");
    index.setValue("path",location);
    index.setValue("name",project.doc.name);
    index.setValue("thumbnail",png);
    index.setValue("time",time);
    index.setValue("size",project.doc.outputSize());
    index.setValue("fps",project.doc.fps);
    index.setValue("frames",project.doc.length);
    const QFileInfo manifest(QDir(location),"manifest.json");
    index.setValue("stamp",manifest.lastModified().toMSecsSinceEpoch());
    index.setValue("bytes",manifest.size());
    index.endGroup();
    // Keep the full history searchable while bounding the PNG cache.
    for (qsizetype i=previewLimit-1;i<older.size();++i) {
        const auto previewKey=older.at(i)+"/thumbnail";
        if (index.contains(previewKey)) index.remove(previewKey);
    }
}

QVector<ProjectEntry> ProjectLibrary::recent() const {
    QVector<ProjectEntry> items;
    if (dataFolder().isEmpty()) return items;
    QSettings index(QDir(dataFolder()).filePath("recent.ini"),QSettings::IniFormat);
    for (const auto &key:recentKeys(index)) {
        const auto path=index.value(key+"/path").toString();
        if (!QDir::isAbsolutePath(path)) continue;
        auto item=entry(QFileInfo(path),&index,key);
        item.modified=QDateTime::fromMSecsSinceEpoch(index.value(key+"/time").toLongLong());
        items.append(std::move(item));
    }
    return items;
}

QVector<ProjectEntry> ProjectLibrary::recoveries() const {
    QVector<ProjectEntry> items;
    if (dataFolder().isEmpty()) return items;
    const QDir recovery(recoveryFolder());
    const auto backups=recovery.entryInfoList({"*.celproj"},QDir::Dirs|QDir::NoSymLinks,QDir::Time);
    for (const auto &info:backups) {
        if (info.absoluteFilePath()==backupPath) continue;
        auto item=entry(info);
        if (!item.available) continue;
        item.recovery=true;
        items.append(std::move(item));
    }
    return items;
}

QVector<ProjectEntry> ProjectLibrary::contents(const QString &folder) const {
    QVector<ProjectEntry> items;
    if (folder.isEmpty()) return items;
    const QDir dir(QDir::cleanPath(folder));
    for (const auto &component:dir.absolutePath().split('/'))
        if (component.endsWith(".celproj",Qt::CaseInsensitive)) return items;
    if (!entry(QFileInfo(dir.absolutePath())).folder) return items;
    std::optional<QSettings> index;
    if (!dataFolder().isEmpty()) index.emplace(QDir(dataFolder()).filePath("recent.ini"),QSettings::IniFormat);
    const auto children=dir.entryInfoList(QDir::Dirs|QDir::NoDotAndDotDot|QDir::NoSymLinks,
                                          QDir::Name|QDir::IgnoreCase);
    for (const auto &info:children) {
        if (info.isJunction() || info.fileName().startsWith('.')) continue;
        auto item=entry(info,index ? &*index : nullptr,cacheKey(info.canonicalFilePath()));
        items.append(std::move(item));
    }
    std::stable_partition(items.begin(),items.end(),[](const ProjectEntry &item){return item.folder;});
    return items;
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
    for (const auto &item : recoveries()) {
        QString error;
        const auto copy = load(item.path,error);
        if (!copy) continue;
        const auto date = item.modified.toString("MMM d, yyyy  HH:mm");
        append("Recovery copy  ·  "+copy->doc.name+"  ·  "+date,item.path,preview(copy->doc));
    }
    for (const auto &item:recent()) if (item.available) append(item.name,item.path,item.thumbnail);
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
