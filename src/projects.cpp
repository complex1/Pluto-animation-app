#include "projects.h"
#include "project_folders.h"
#include "project_import.h"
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
#include <QSaveFile>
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

QString manifestDigest(const QJsonDocument &json) {
    return QString::fromLatin1(QCryptographicHash::hash(json.toJson(QJsonDocument::Compact),
                                                       QCryptographicHash::Sha256).toHex());
}

// A manifest contains the active scene's actual duration. The top-level
// "frames" field is the extent of all scenes and symbols and can be longer.
// Never decode artwork, audio or video while browsing a directory.
bool describeProject(ProjectEntry &item,QString *sceneLabel=nullptr) {
    constexpr qint64 maxBytes=4*1024*1024; // Same metadata bound as the project reader.
    for (const auto file:{"manifest.json","previous.json"}) {
        const QFileInfo info(QDir(item.path),file);
        if (!info.isFile() || info.isSymLink() || info.size()>maxBytes) continue;
        QFile input(info.absoluteFilePath());
        if (!input.open(QIODevice::ReadOnly)) continue;
        const auto json=QJsonDocument::fromJson(input.read(maxBytes));
        const auto data=json.object();
        if (!data["schema"].isDouble() || QUuid(data["project"].toString()).isNull()) continue;
        if (file==QStringLiteral("manifest.json")) item.manifestHash=manifestDigest(json);
        const auto name=data["name"].toString().trimmed();
        if (!name.isEmpty()) item.name=name;
        item.modified=info.lastModified();
        const auto camera=data["cameraRect"].toArray();
        item.size=camera.size()==4 ? QSize(camera.at(2).toInt(),camera.at(3).toInt()) :
            QSize(data["width"].toInt(),data["height"].toInt());
        item.fps=data["fps"].toInt();
        const auto scenes=data["scenes"].toArray();
        const int active=data["activeScene"].toInt();
        if (active>=0 && active<scenes.size()) {
            const auto scene=scenes.at(active).toObject();
            item.frames=scene["length"].toInt();
            if (sceneLabel) *sceneLabel=scene["sceneName"].toString()+" · "+
                QString("%1/%2").arg(active+1).arg(scenes.size());
        }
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
    if (fresh) {
        item.modified=manifest.lastModified();
        item.manifestHash=index->value(key+"/manifest").toString();
    }
    // Preserve old thumbnails from versions that did not cache metadata.
    if (cached && (fresh || !item.available || !index->contains(key+"/stamp")))
        item.thumbnail=QImage::fromData(index->value(key+"/thumbnail").toByteArray(),"PNG");
    if (item.available && item.manifestHash.isEmpty() && !describeProject(item)) {
        // Even a damaged package is never a folder for organizing projects.
        item.folder=!package && !cached;
        item.available=item.folder;
    }
    return item;
}
}

bool ProjectLibrary::readMetadata(ProjectEntry &item) {return describeProject(item);}

QString ProjectLibrary::versionLabel(const QString &path) {
    ProjectEntry item;
    item.path=path;
    QString active;
    const bool readable=describeProject(item,&active);
    const auto date=(readable?item.modified:QFileInfo(path).lastModified()).toLocalTime()
        .toString("ddd, d MMM yyyy  ·  HH:mm:ss");
    if (!readable) return date+"\nProject details unavailable";
    return date+"\n"+active+QString(" · %1 frames at %2 fps").arg(item.frames).arg(item.fps);
}

QImage ProjectLibrary::preview(const Document &doc,int frame) {
    // Prefer a frame with artwork on the highest visible row.
    if (frame<0) for (const auto &layer : doc.layers) {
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
    doc.render(painter,qBound(0,frame,doc.length-1));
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

namespace {
QString versionFolder(const QString &id) {
    if (QUuid(id).isNull() || dataFolder().isEmpty()) return {};
    return QDir(dataFolder()).filePath("Versions/"+QUuid(id).toString(QUuid::WithoutBraces));
}
}
QStringList ProjectLibrary::versions(const QString &id) {
    const auto folder=versionFolder(id);
    if (folder.isEmpty() || QFileInfo(folder).isSymLink()) return {};
    QStringList result;
    for (const auto &entry:QDir(folder).entryInfoList({"pluto-*.celproj"},QDir::Dirs|QDir::NoSymLinks,QDir::Name|QDir::Reversed))
        if (QFileInfo::exists(entry.filePath()+"/manifest.json")) result.append(entry.filePath());
    return result;
}

bool ProjectLibrary::keepVersion(const Document &doc,const QString &id,int minutes,int keep,QString &error) {
    const auto path=versionFolder(id);
    if (path.isEmpty() || keep<1 || keep>30 || minutes<0 || QFileInfo(path).isSymLink() || !QDir().mkpath(path)) {
        error="Save this project first and check the version storage folder.";
        return false;
    }
    QDir parent(path);
    QLockFile lock(parent.filePath("history.lock"));
    if (!lock.tryLock(0)) {error="Another version is being written.";return false;}
    auto previous=versions(id);
    const auto now=QDateTime::currentDateTimeUtc();
    if (minutes && !previous.isEmpty() && QFileInfo(previous.first()).lastModified().secsTo(now)<minutes*60) return true;
    QTemporaryDir stage(parent.filePath(".snapshot-XXXXXX"));
    if (!stage.isValid()) {error="Cannot stage this version.";return false;}
    Project copy{doc,{},0};
    const QString file=stage.filePath("snapshot.celproj");
    if (!save(file,copy,error)) return false;
    QFile marker(file+"/.pluto-version");
    const auto hash=copy.manifestHash.toLatin1();
    if (hash.isEmpty() || !marker.open(QIODevice::WriteOnly|QIODevice::NewOnly) ||
        marker.write(hash)!=hash.size() || !marker.flush()) {
        error="Could not mark the completed version.";return false;
    }
    marker.close();
    const auto name="pluto-"+now.toString("yyyyMMdd-hhmmss-zzz")+"-"+copy.id+".celproj";
    if (!parent.rename(file,name)) {error="Cannot publish the new version.";return false;}
    // Prune only snapshots created by this routine whose manifest still
    // matches our marker. Skip any independently changed or locked copy.
    for (int i=keep-1;i<previous.size();++i) {
        QDir old(previous.at(i));
        QLockFile writer(old.filePath("writer.lock"));
        if (!writer.tryLock(0)) continue;
        QFile stamp(old.filePath(".pluto-version"));
        if (QFileInfo(stamp).isSymLink() || !stamp.open(QIODevice::ReadOnly) || stamp.size()!=hash.size()) continue;
        const auto stored=QString::fromLatin1(stamp.readAll());
        if (!matchesSavedManifest(old.absolutePath(),stored) || QFileInfo(old.filePath("objects")).isSymLink()) continue;
        stamp.close();
        if (!old.remove("manifest.json")) continue;
        old.remove(".pluto-version");
        QDir(old.filePath("objects")).removeRecursively();
        writer.unlock();
        parent.rmdir(old.dirName());
    }
    return true;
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

bool ProjectLibrary::setThumbnail(const QString &path,const Project &project,int frame,QString &error) {
    const auto location=QFileInfo(path).canonicalFilePath();
    if (path.isEmpty() || location.isEmpty() || dataFolder().isEmpty() || project.recovered ||
        project.id.isEmpty() || frame< -1 || frame>=project.doc.length ||
        !matchesSavedManifest(location,project.manifestHash)) {
        error="Save the project before changing its Home thumbnail.";
        return false;
    }
    QByteArray png;
    QBuffer buffer(&png);
    if (!buffer.open(QIODevice::WriteOnly) || !preview(project.doc,frame).save(&buffer,"PNG")) {
        error="Could not render this thumbnail.";
        return false;
    }
    if (ProjectFolders::inStorage(location))
        return ProjectFolders().setThumbnail(location,png,frame>=0,error);
    QSettings index(QDir(dataFolder()).filePath("recent.ini"),QSettings::IniFormat);
    index.beginGroup(cacheKey(location));
    if (index.value("path").toString()!=location) {
        error="Reopen this project from Home and try again.";
        return false;
    }
    index.setValue("thumbnail",png);
    if (frame<0) index.remove("coverProject");
    else index.setValue("coverProject",project.id);
    index.sync();
    if (index.status()!=QSettings::NoError) {error="Could not update the Home index.";return false;}
    return true;
}

void ProjectLibrary::remember(const QString &path, const Project &project,QString *warning) {
    if (warning) warning->clear();
    if (dataFolder().isEmpty() || path.isEmpty() || project.recovered || isBackup(path)) return;
    const auto location = QFileInfo(path).canonicalFilePath();
    if (location.isEmpty()) return;
    if (ProjectFolders::inStorage(location)) {
        QByteArray thumbnail;
        QBuffer buffer(&thumbnail);
        buffer.open(QIODevice::WriteOnly);
        preview(project.doc).save(&buffer,"PNG");
        QString error;
        if (!ProjectFolders().remember(location,project,thumbnail,error)) {
            if (warning) *warning=error;
            else qWarning().noquote()<<error;
        }
        return;
    }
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
    if (project.id.isEmpty() || index.value("coverProject").toString()!=project.id ||
        !index.contains("thumbnail")) {
        QByteArray png;
        QBuffer buffer(&png);
        buffer.open(QIODevice::WriteOnly);
        preview(project.doc).save(&buffer,"PNG");
        index.setValue("thumbnail",png);
        index.remove("coverProject");
    }
    index.setValue("path",location);
    index.setValue("name",project.doc.name);
    index.setValue("manifest",project.manifestHash);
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
        index.remove(older.at(i)+"/coverProject");
    }
}

bool ProjectLibrary::canManage(const ProjectEntry &item,const QString &activePath,QString &error) const {
    error.clear();
    const QFileInfo package(item.path);
    const QDir dir(item.path);
    if (item.folder || item.recovery || !item.available || item.manifestHash.isEmpty() ||
        !item.path.endsWith(".celproj",Qt::CaseInsensitive) || !package.isDir() ||
        package.isSymLink() || package.isJunction() || package.canonicalFilePath()!=item.path ||
        isBackup(item.path) || dir.exists(".pluto-version")) {
        error="Only saved Pluto projects can be renamed or moved to Trash.";
        return false;
    }
    for (const auto &part:package.absolutePath().split('/')) {
        if (!part.endsWith(".celproj",Qt::CaseInsensitive)) continue;
        error="Cannot change a folder inside another project.";
        return false;
    }
    if (!activePath.isEmpty() && package==QFileInfo(activePath)) {
        error="Open a different project before changing this one.";
        return false;
    }
    for (const auto name:{"manifest.json","previous.json","objects","writer.lock"}) {
        const QFileInfo component(dir,name);
        if (component.isSymLink() || component.isJunction()) {
            error="This project contains linked files. Check the project folder first.";
            return false;
        }
    }
    // Recheck the exact displayed revision after the prompt. Copies can share
    // a title, project ID and revision number. Never act on just those fields.
    const auto saved=load(item.path,error);
    if (!saved || saved->recovered || saved->manifestHash!=item.manifestHash ||
        dir.exists("writer.lock") || !matchesSavedManifest(item.path,item.manifestHash)) {
        error="The project changed, is being saved or could not be verified. Refresh Home and try again.";
        return false;
    }
    return true;
}

namespace {
// Change only the title. Preserve the original schema, artwork, previous
// revision and any other files in the package without re-encoding the project.
QString retitle(const QString &path,const QString &oldHash,const QString &name) {
    const QDir dir(path);
    QLockFile writer(dir.filePath("writer.lock"));
    writer.setStaleLockTime(0);
    if (!writer.tryLock(0)) return {};
    QFile file(dir.filePath("manifest.json"));
    constexpr int limit=4*1024*1024;
    if (QFileInfo(file).isSymLink() || !file.open(QIODevice::ReadOnly) || file.size()>limit) return {};
    auto json=QJsonDocument::fromJson(file.read(limit));
    file.close();
    if (!json.isObject() || manifestDigest(json)!=oldHash) return {};
    auto data=json.object();
    data["name"]=name;
    json.setObject(data);
    const auto bytes=json.toJson(QJsonDocument::Compact);
    QSaveFile replacement(file.fileName());
    if (bytes.size()>limit || !replacement.open(QIODevice::WriteOnly) ||
        replacement.write(bytes)!=bytes.size() || !replacement.commit()) return {};
    return manifestDigest(json);
}

bool updateRecent(const QString &path,QString &error,const ProjectEntry *replacement=nullptr) {
    if (dataFolder().isEmpty()) return true;
    QSettings index(QDir(dataFolder()).filePath("recent.ini"),QSettings::IniFormat);
    const auto old=cacheKey(path);
    if (replacement && index.value(old+"/path").toString()==path) {
        const auto key=cacheKey(replacement->path);
        if (old!=key) {
            index.remove(key);
            index.beginGroup(old);
            const auto fields=index.childKeys();
            index.endGroup();
            for (const auto &field:fields) index.setValue(key+"/"+field,index.value(old+"/"+field));
        }
        const QFileInfo manifest(QDir(replacement->path),"manifest.json");
        index.setValue(key+"/path",replacement->path);
        index.setValue(key+"/name",replacement->name);
        index.setValue(key+"/manifest",replacement->manifestHash);
        index.setValue(key+"/fps",replacement->fps);
        index.setValue(key+"/frames",replacement->frames);
        index.setValue(key+"/size",replacement->size);
        index.setValue(key+"/stamp",manifest.lastModified().toMSecsSinceEpoch());
        index.setValue(key+"/bytes",manifest.size());
        if (replacement->thumbnail.isNull()) {
            index.remove(key+"/thumbnail");
            index.remove(key+"/coverProject");
        }
    }
    for (const auto &key:index.childGroups())
        if (index.value(key+"/path").toString()==path && (!replacement || replacement->path!=path))
            index.remove(key);
    index.sync();
    if (index.status()==QSettings::NoError) return true;
    error="Could not save the updated Recent list.";
    return false;
}
}

QString ProjectLibrary::renameProject(const ProjectEntry &item,const QString &name,
                                      const QString &activePath,QString &error) const {
    if (!item.folderId.isEmpty() || ProjectFolders::inStorage(item.path)) {
        if (!canManage(item,activePath,error)) return {};
        const auto change=[&](const QString &title){return retitle(item.path,item.manifestHash,title);};
        return ProjectFolders().renameProject(item,name,change,error) ? item.path : QString{};
    }
    const auto target=ProjectFolders::renamedPath(item.path,name,error);
    if (target.isEmpty() || !canManage(item,activePath,error)) return {};
    if (target!=item.path && !QDir().rename(item.path,target)) {
        error="Cannot rename this project. Check the name and folder permissions.";
        return {};
    }
    auto next=item;
    next.path=QFileInfo(target).canonicalFilePath();
    next.name=QFileInfo(target).completeBaseName();
    next.manifestHash=retitle(target,item.manifestHash,next.name);
    if (next.manifestHash.isEmpty()) {
        error="Could not update the project title.";
        if (target!=item.path && !QDir().rename(target,item.path))
            error+=" The project folder is now at "+target;
        return {};
    }
    if (!updateRecent(item.path,error,&next)) error.prepend("The project was renamed. ");
    return next.path;
}

bool ProjectLibrary::forget(const QString &path,QString &error) const {
    error.clear();
    if (ProjectFolders::inStorage(path)) return ProjectFolders().forget(path,error);
    return updateRecent(path,error);
}

bool ProjectLibrary::moveToTrash(const ProjectEntry &item,const QString &activePath,QString &error,
                                const std::function<bool(const QString &)> &trash) const {
    if (!canManage(item,activePath,error)) return false;
    if (!item.folderId.isEmpty() || ProjectFolders::inStorage(item.path)) return ProjectFolders().trash(item,trash,error);
    if (!(trash ? trash(item.path) : QFile::moveToTrash(item.path))) {
        error="Could not move the project to Trash. Check permissions and whether this drive supports Trash.";
        return false;
    }
    if (!forget(item.path,error)) error.prepend("The project was moved to Trash. ");
    return true;
}

void ProjectLibrary::readImportHistory(ImportOrigin &origin,const Project &project) {
    if (dataFolder().isEmpty()) return;
    QSettings index(QDir(dataFolder()).filePath("recent.ini"),QSettings::IniFormat);
    index.beginGroup(cacheKey(origin.source.path));
    if (index.value("path").toString()!=origin.source.path) return;
    origin.lastUsed=index.value("time").toLongLong();
    if (index.value("coverProject").toString()!=project.id) return;
    const auto cover=index.value("thumbnail").toByteArray();
    if (!cover.isEmpty() && !QImage::fromData(cover,"PNG").isNull()) {
        origin.thumbnail=cover;
        origin.customCover=true;
    }
}

QVector<ProjectEntry> ProjectLibrary::recent() const {
    const ProjectFolders folders;
    QString error;
    auto items=folders.configured()?folders.recent(error):QVector<ProjectEntry>{};
    // Older and explicitly opened external packages stay available in place.
    // Never leak a managed UUID or merge another drive's library into this one.
    if (dataFolder().isEmpty()) return items;
    QSettings index(QDir(dataFolder()).filePath("recent.ini"),QSettings::IniFormat);
    const auto imported=importedRevisions(folders);
    for (const auto &key:recentKeys(index)) {
        const auto path=index.value(key+"/path").toString();
        if (!QDir::isAbsolutePath(path) || ProjectFolders::inStorage(path)) continue;
        auto item=entry(QFileInfo(path),&index,key);
        if (!imported.isEmpty() && imported.contains(importFingerprint(path,item.manifestHash))) continue;
        item.modified=QDateTime::fromMSecsSinceEpoch(index.value(key+"/time").toLongLong());
        items.append(std::move(item));
    }
    std::stable_sort(items.begin(),items.end(),[](const ProjectEntry &a,const ProjectEntry &b){return a.modified>b.modified;});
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
        const auto location=ProjectFolders::inStorage(path)?QString("Pluto library"):QDir::toNativeSeparators(path);
        auto *item = new QListWidgetItem(QIcon(QPixmap::fromImage(image)),
            label+"\n"+location,list);
        item->setData(Qt::UserRole,path);
        item->setToolTip(location);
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
