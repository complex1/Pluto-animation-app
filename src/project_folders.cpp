#include "project_folders.h"
#include "library_db.h"
#include "project_import.h"
#include <QSet>
#include <QDir>
#include <QFileInfo>
#include <QRegularExpression>
#include <QSettings>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <filesystem>
#include <utility>

namespace cel {
using namespace catalog;
namespace {
const QString suffix=QStringLiteral(".celproj");

bool isFolderPath(const QString &path) {
    if (path.isEmpty() || path.startsWith(':') || !QDir::isAbsolutePath(path) ||
        path.contains(QChar::Null)) return false;
    for (const auto &part:QDir::fromNativeSeparators(path).split('/'))
        if (part==".." || part.endsWith(suffix,Qt::CaseInsensitive)) return false;
    return true;
}

QString directory(const QString &path) {
    if (!isFolderPath(path)) return {};
    const QFileInfo info(QDir::cleanPath(path));
    if (!info.isDir() || !info.isReadable() || info.isSymLink() || info.isJunction()) return {};
    const auto actual=info.canonicalFilePath();
    return isFolderPath(actual) ? actual : QString{};
}

bool validName(const QString &name) {
    // Permit Unicode artwork names but keep each entry one portable component.
    static const QRegularExpression invalid(R"([/\\:*?"<>|\p{Cc}])");
    static const QRegularExpression device(R"(^(CON|PRN|AUX|NUL|COM[1-9]|LPT[1-9])(\.|$))",
                                            QRegularExpression::CaseInsensitiveOption);
    return !name.isEmpty() && name.isValidUtf16() && !name.startsWith('.') && !name.endsWith('.') &&
           !name.endsWith(suffix,Qt::CaseInsensitive) && !name.contains(invalid) && !name.contains(device);
}

bool occupied(const QString &path) {
    const QFileInfo entry(path);
    return entry.exists() || entry.isSymLink() || entry.isJunction();
}

QString normalizedName(QString name,bool project,QString &error) {
    name=name.trimmed();
    if (project && name.endsWith(suffix,Qt::CaseInsensitive)) {
        name.chop(suffix.size());
        name=name.trimmed();
    }
    if (!validName(name)) {
        error="Choose a valid name without path separators or a leading dot.";
        return {};
    }
    return name;
}
template<class F> auto checked(QString &error,F operation) -> decltype(operation()) {
    error.clear();
    try {return operation();}
    catch (const QString &reason) {error=reason;return {};}
}
QString sortName(const QString &name) {return name.normalized(QString::NormalizationForm_C).toCaseFolded();}
void requireFolder(const Database &db,const QString &id) {
    if (!validId(id) || db.value("SELECT id FROM items WHERE id=? AND folder=1",{id}).isEmpty())
        throw QString("The destination folder is no longer available.");
}
QString availableName(const Database &db,const QString &parent,const QString &label,bool project,const QString &except={}) {
    requireFolder(db,parent);
    QString error;
    auto name=normalizedName(label,project,error);
    if (name.isEmpty()) throw error;
    const auto other=db.value("SELECT id FROM items WHERE parent=? AND sort_name=?",{parent,sortName(name)});
    if (!other.isEmpty() && other!=except) throw QString("“%1” is already in this folder. Choose a different name.").arg(name);
    return name;
}
QString uniqueName(const Database &db,const QString &parent,const QString &stem) {
    auto rows=db.query("SELECT sort_name FROM items WHERE parent=?",{parent});
    QSet<QString> taken;
    while (rows.next()) taken.insert(rows.text());
    auto name=stem;
    for (int i=2;taken.contains(sortName(name));++i) name=stem+" "+QString::number(i);
    return name;
}
// Resolve the same branch for every source with a common prefix. The first
// pass is read-only. The second runs in the transaction publishing the copy.
QString importFolder(const Database &db,QString parent,const QStringList &parts,bool create) {
    requireFolder(db,parent);
    for (const auto &part:parts) {
        QString error;
        auto name=normalizedName(part,false,error);
        if (name.isEmpty()) throw error;
        const auto original=name;
        for (int n=1;;++n) {
            auto row=db.query("SELECT id,folder FROM items WHERE parent=? AND sort_name=?",{parent,sortName(name)});
            if (!row.next()) {
                if (!create) return {};
                const auto id=newId();
                db.run("INSERT INTO items(id,parent,folder,name,sort_name) VALUES(?,?,1,?,?)",{id,parent,name,sortName(name)});
                parent=id;
                break;
            }
            if (row.number(1)) {parent=row.text();break;}
            name=original+(n==1?" (folder)":QString(" (folder %1)").arg(n));
        }
    }
    return parent;
}
QString itemId(const QString &base,const QString &path) {
    const auto id=QFileInfo(path).completeBaseName();
    if (!validId(id) || package(base,id)!=path) throw QString("This project belongs to a different library.");
    return id;
}
void insertProject(const Database &db,const QString &id,const QString &parent,const ProjectEntry &item) {
    const QFileInfo manifest(QDir(item.path),"manifest.json");
    db.run("INSERT INTO items(id,parent,folder,name,sort_name,stamp,bytes,manifest,width,height,fps,frames)"
           " VALUES(?,?,0,?,?,?,?,?,?,?,?,?)",
           {id,parent,item.name,sortName(item.name),manifest.lastModified().toMSecsSinceEpoch(),manifest.size(),
            item.manifestHash,item.size.width(),item.size.height(),item.fps,item.frames});
}
// Only scan Pluto's private pool on explicit setup. Recover packages that
// survived an interrupted commit or a missing catalog without altering them.
void reconcile(const Database &db,const QString &base) {
    const auto list=QDir(pool(base)).entryInfoList({"*.celproj"},QDir::Dirs|QDir::NoSymLinks);
    for (const auto &file:list) {
        const auto id=file.completeBaseName();
        if (!validId(id) || file.fileName()!=id+suffix || !plainFolder(file.absoluteFilePath()) ||
            !db.value("SELECT id FROM items WHERE id=?",{id}).isEmpty()) continue;
        ProjectEntry item;
        item.path=file.absoluteFilePath();
        if (linked(item.path+"/manifest.json") || !ProjectLibrary::readMetadata(item) || item.manifestHash.isEmpty()) continue;
        item.name=uniqueName(db,db.id,item.name.isEmpty()?"Recovered project":item.name);
        insertProject(db,id,db.id,item);
    }
}
}
QString ProjectFolders::defaultRoot() {
    const auto path=QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
    const auto canonical=QFileInfo(path).canonicalFilePath();
    return canonical.isEmpty() ? path : canonical;
}
QString ProjectFolders::renamedPath(const QString &path,QString name,QString &error) {
    error.clear();
    const auto parent=QFileInfo(path).absolutePath();
    if (directory(parent)!=parent || !QFileInfo(parent).isWritable()) {
        error="The project folder is unavailable or read-only.";
        return {};
    }
    name=normalizedName(name,true,error);
    if (name.isEmpty()) return {};
    const auto target=QDir(parent).filePath(name+suffix);
    // Windows may preserve the requested case in a canonical path. Compare
    // directory identities so a case-sensitive volume can still hold both
    // Copy.celproj and copy.celproj without one replacing the other.
    const QFileInfo info(target);
    std::error_code ec;
    if (info.isSymLink() || info.isJunction() ||
        (info.exists() && info.canonicalFilePath()!=path &&
         (target.compare(path,Qt::CaseInsensitive)!=0 ||
          !std::filesystem::equivalent(info.filesystemFilePath(),QFileInfo(path).filesystemFilePath(),ec)))) {
        error=QString("“%1” already exists. Choose a different name.").arg(QFileInfo(target).fileName());
        return {};
    }
    return target;
}

ProjectFolders::ProjectFolders() {
    QSettings prefs(QSettings::IniFormat,QSettings::UserScope,"Pluto","projects");
    prefs.setFallbacksEnabled(false);
    // An older root is a picker suggestion, never permission to initialize a
    // library automatically or silently fall back when a drive is disconnected.
    base=prefs.value("root",defaultRoot()).toString();
    identity=prefs.value("catalogId").toString();
}

bool ProjectFolders::setRoot(const QString &absolute,QString &error) {
    return checked(error,[&] {
        const auto path=directory(absolute);
        if (path.isEmpty() || !QFileInfo(path).isWritable())
            throw QString("Choose a writable folder outside any project package.");
        for (QDir parent(path);;) {
            if (parent.dirName().compare("Pluto Library",Qt::CaseInsensitive)==0 &&
                (parent.exists("Projects") || parent.exists("catalog.sqlite3")))
                throw QString("Choose the parent of the Pluto Library folder.");
            if (!parent.cdUp()) break;
        }
        Database db(path,{},true);
        db.begin();
        reconcile(db,path);
        db.commit();
        QSettings prefs(QSettings::IniFormat,QSettings::UserScope,"Pluto","projects");
        prefs.setFallbacksEnabled(false);
        prefs.setValue("root",path);
        prefs.setValue("catalogId",db.id);
        prefs.sync();
        if (prefs.status()!=QSettings::NoError) throw QString("Could not save the library location.");
        base=path;
        identity=db.id;
        return true;
    });
}

bool ProjectFolders::accessible(const QString &folder) const {
    if (!configured() || !validId(folder)) return false;
    QString error;
    return checked(error,[&]{requireFolder(Database(base,identity),folder);return true;});
}
QString ProjectFolders::parentFolder(const QString &folder) const {
    QString error;
    return checked(error,[&]{return Database(base,identity).value("SELECT parent FROM items WHERE folder=1 AND id=?",{folder});});
}
QString ProjectFolders::folderName(const QString &folder) const {
    QString error;
    return checked(error,[&]{return Database(base,identity).value("SELECT name FROM items WHERE folder=1 AND id=?",{folder});});
}
QString ProjectFolders::displayFolder(const QString &folder) const {
    QString error;
    return checked(error,[&]{
        Database db(base,identity);
        auto token=folder;
        QStringList parts;
        QSet<QString> seen;
        while (!token.isEmpty()) {
            if (seen.contains(token)) throw QString("Invalid folder hierarchy.");
            seen.insert(token);
            auto row=db.query("SELECT name,parent FROM items WHERE folder=1 AND id=?",{token});
            if (!row.next()) return QString{};
            parts.prepend(row.text());
            token=row.text(1);
        }
        return parts.join(" / ");
    });
}
QVector<QPair<QString,QString>> ProjectFolders::destinations(const QString &excludeSubtree) const {
    QString error;
    return checked(error,[&]{
        Database db(base,identity);
        auto rows=db.query("WITH RECURSIVE tree(id,label) AS (SELECT id,name FROM items WHERE parent IS NULL AND id<>? "
                           "UNION ALL SELECT i.id,tree.label||' / '||i.name FROM items i JOIN tree ON i.parent=tree.id "
                           "WHERE i.folder=1 AND i.id<>?) SELECT id,label FROM tree ORDER BY label COLLATE NOCASE",
                           {excludeSubtree,excludeSubtree});
        QVector<QPair<QString,QString>> result;
        while (rows.next()) result.append({rows.text(),rows.text(1)});
        return result;
    });
}
QString ProjectFolders::projectNameError(const QString &parent,const QString &name) const {
    QString error;
    checked(error,[&]{return availableName(Database(base,identity),parent,name,true);});
    return error;
}
QString ProjectFolders::suggestedName(const QString &parent,QString stem) const {
    QString error;
    stem=normalizedName(stem,true,error);
    if (stem.isEmpty()) stem="Untitled";
    auto result=checked(error,[&]{return uniqueName(Database(base,identity),parent,stem);});
    return result.isEmpty()?stem:result;
}
bool ProjectFolders::inStorage(const QString &path) {
    return path.endsWith(suffix,Qt::CaseInsensitive) && path.contains("/Pluto Library/Projects/") &&
           validId(QFileInfo(path).completeBaseName()) && QFileInfo(path).absolutePath().endsWith("/Pluto Library/Projects");
}
bool ProjectFolders::managedPath(const QString &path) const {
    return configured() && inStorage(path) && QFileInfo(path).absolutePath()==pool(base);
}
QString ProjectFolders::folderForProject(const QString &path) const {
    if (!managedPath(path)) return {};
    QString error;
    return checked(error,[&]{return Database(base,identity).value("SELECT parent FROM items WHERE id=? AND folder=0",{itemId(base,path)});});
}
QString ProjectFolders::createFolder(const QString &parent,const QString &name,QString &error) const {
    return checked(error,[&]{
        Database db(base,identity);
        db.begin();
        const auto title=availableName(db,parent,name,false),id=newId();
        db.run("INSERT INTO items(id,parent,folder,name,sort_name) VALUES(?,?,1,?,?)",{id,parent,title,sortName(title)});
        db.commit();
        return id;
    });
}

QString ProjectFolders::createProject(const QString &destination,Project &project,QString &error,
                                      const ImportOrigin *origin) const {
    return checked(error,[&]{
        Database db(base,identity);
        Project fresh{project.doc,{},0};
        auto parent=destination;
        if (origin) {
            parent=importFolder(db,destination,origin->source.folders,false);
            const QFileInfo source(origin->source.path);
            const auto stem=source.fileName().endsWith(suffix,Qt::CaseInsensitive)?
                            source.completeBaseName():source.fileName();
            QString reason;
            auto name=normalizedName(stem,true,reason);
            if (name.isEmpty() || validId(name)) name=normalizedName(fresh.doc.name,true,reason);
            if (name.isEmpty()) name="Imported project";
            fresh.doc.name=parent.isEmpty()?name:uniqueName(db,parent,name);
        } else fresh.doc.name=availableName(db,parent,fresh.doc.name,true);
        QTemporaryDir staging(QDir(pool(base)).filePath(".creating-XXXXXX"));
        if (!staging.isValid()) throw staging.errorString();
        QString message;
        if (!save(staging.path(),fresh,message)) throw message;
        const auto path=package(base,fresh.id);
        // Keep the write lock short. Recheck the destination after encoding.
        db.begin();
        if (origin) {
            db.run("CREATE TABLE IF NOT EXISTS import_sources("
                   "fingerprint TEXT PRIMARY KEY NOT NULL,project TEXT NOT NULL UNIQUE REFERENCES items(id) ON DELETE CASCADE)");
            const auto existing=db.value("SELECT project FROM import_sources WHERE fingerprint=?",{origin->fingerprint});
            if (!existing.isEmpty()) {
                if (plainFolder(package(base,existing))) return QString{};
                throw QString("A prior import is missing from the library. Restore its package before retrying.");
            }
            if (QFileInfo::exists(origin->source.path+"/writer.lock") ||
                !matchesSavedManifest(origin->source.path,project.manifestHash))
                throw QString("The source changed during import. Try again.");
            parent=importFolder(db,destination,origin->source.folders,true);
        }
        availableName(db,parent,fresh.doc.name,true);
        ProjectEntry item;
        item.path=staging.path();
        item.name=fresh.doc.name;
        item.size=fresh.doc.outputSize();
        item.fps=fresh.doc.fps;
        item.frames=fresh.doc.length;
        item.manifestHash=fresh.manifestHash;
        insertProject(db,fresh.id,parent,item);
        if (origin) {
            db.run("INSERT INTO import_sources(fingerprint,project) VALUES(?,?)",{origin->fingerprint,fresh.id});
            db.run("UPDATE items SET thumbnail=?,custom_cover=?,last_used=NULLIF(?,0) WHERE id=?",
                   {origin->thumbnail,origin->customCover,origin->lastUsed,fresh.id});
        }
        if (!plainFolder(pool(base)) || occupied(path) || !QDir().rename(staging.path(),path))
            throw QString("Could not publish this project. Check the library drive.");
        staging.setAutoRemove(false);
        try {db.commit();}
        catch (const QString &) {
            throw QString("The package was saved but indexing failed. Select the library folder again to recover it.");
        }
        project=std::move(fresh);
        return path;
    });
}

bool ProjectFolders::moveItem(const ProjectEntry &item,const QString &parent,QString &error) const {
    return checked(error,[&]{
        Database db(base,identity);
        db.begin();
        const auto id=item.folder?item.path:itemId(base,item.path);
        if (id==identity || db.value("SELECT parent FROM items WHERE id=? AND folder=?",{id,item.folder})!=item.folderId ||
            item.folderId.isEmpty()) throw QString("The item moved. Refresh the library first.");
        if (item.folder && !db.value("WITH RECURSIVE ancestors(id) AS (SELECT ? UNION SELECT i.parent "
            "FROM items i JOIN ancestors a ON i.id=a.id) SELECT id FROM ancestors WHERE id=?",{parent,id}).isEmpty())
            throw QString("A folder cannot move into itself or a subfolder.");
        requireFolder(db,parent);
        db.run("UPDATE items SET parent=? WHERE id=?",{parent,id});
        db.commit();
        return true;
    });
}
bool ProjectFolders::renameFolder(const QString &folder,const QString &name,QString &error) const {
    return checked(error,[&]{
        Database db(base,identity);
        db.begin();
        const auto parent=db.value("SELECT parent FROM items WHERE folder=1 AND id=?",{folder});
        const auto title=availableName(db,parent,name,false,folder);
        db.run("UPDATE items SET name=?,sort_name=? WHERE id=?",{title,sortName(title),folder});
        db.commit();
        return true;
    });
}
bool ProjectFolders::removeFolder(const QString &folder,QString &error) const {
    return checked(error,[&]{
        Database db(base,identity);
        db.begin();
        requireFolder(db,folder);
        if (folder==identity || !db.value("SELECT id FROM items WHERE parent=? LIMIT 1",{folder}).isEmpty())
            throw QString("Only empty subfolders can be deleted. Move their contents first.");
        db.run("DELETE FROM items WHERE id=?",{folder});
        db.commit();
        return true;
    });
}
QVector<ProjectEntry> ProjectFolders::listing(const QString &parent,QString &error) const {
    return checked(error,[&]{
        Database db(base,identity);
        const bool recent=parent.isEmpty();
        if (!recent) requireFolder(db,parent);
        auto rows=db.query(recent?
            "SELECT id,parent,folder,name,stamp,bytes,manifest,width,height,fps,frames,thumbnail,last_used FROM items "
            "WHERE last_used IS NOT NULL AND folder=0 ORDER BY last_used DESC":
            "SELECT id,parent,folder,name,stamp,bytes,manifest,width,height,fps,frames,thumbnail,last_used FROM items "
            "WHERE parent=? ORDER BY folder DESC,sort_name",recent?Values{}:Values{parent});
        QVector<ProjectEntry> result;
        // Bound decoded Home previews as in the external Recent list. Keep
        // every catalog record searchable and retain covers on disk.
        int previews=0;
        while (rows.next()) {
            ProjectEntry item;
            item.folderId=rows.text(1);
            item.folder=rows.number(2);
            item.name=rows.text(3);
            if (item.folder) {
                item.path=rows.text();
            } else {
                item.path=package(base,rows.text());
                item.size=QSize(int(rows.number(7)),int(rows.number(8)));
                item.fps=int(rows.number(9));
                item.frames=int(rows.number(10));
                item.manifestHash=rows.text(6);
                const QFileInfo manifest(QDir(item.path),"manifest.json");
                item.available=plainFolder(item.path) && !linked(manifest.filePath()) && manifest.isFile();
                item.modified=manifest.lastModified();
                if (item.available && (manifest.size()!=rows.number(5) || item.modified.toMSecsSinceEpoch()!=rows.number(4))) {
                    item.manifestHash.clear();
                    item.available=ProjectLibrary::readMetadata(item);
                } else if (!recent || previews<64) {
                    item.thumbnail=QImage::fromData(rows.blob(11),"PNG");
                    if (!item.thumbnail.isNull()) ++previews;
                }
                if (recent) item.modified=QDateTime::fromMSecsSinceEpoch(rows.number(12));
            }
            result.append(std::move(item));
        }
        return result;
    });
}
QVector<ProjectEntry> ProjectFolders::contents(const QString &parent,QString &error) const {
    if (parent.isEmpty()) {error="Choose a library folder first.";return {};}
    return listing(parent,error);
}
QVector<ProjectEntry> ProjectFolders::recent(QString &error) const {return listing({},error);}

bool ProjectFolders::remember(const QString &path,const Project &project,const QByteArray &png,QString &error) const {
    return checked(error,[&]{
        const auto id=itemId(base,path);
        Database db(base,identity);
        db.begin();
        const QFileInfo manifest(QDir(path),"manifest.json");
        if (!plainFolder(path) || linked(manifest.filePath()) || !matchesSavedManifest(path,project.manifestHash))
            throw QString("The project changed while updating the library.");
        if (db.value("SELECT parent FROM items WHERE id=? AND folder=0",{id}).isEmpty())
            throw QString("Select the library folder again to index this package.");
        const auto size=project.doc.outputSize();
        // An external title edit can collide with another sibling. Preserve
        // the library label in that case rather than losing the whole update.
        db.run("UPDATE OR IGNORE items SET name=?,sort_name=? WHERE id=?",
               {project.doc.name,sortName(project.doc.name),id});
        db.run("UPDATE items SET stamp=?,bytes=?,manifest=?,width=?,height=?,fps=?,frames=?,"
               "last_used=MAX(?,COALESCE((SELECT MAX(last_used) FROM items),0)+1),"
               "thumbnail=CASE WHEN custom_cover=1 THEN thumbnail ELSE ? END WHERE id=?",
               {manifest.lastModified().toMSecsSinceEpoch(),manifest.size(),project.manifestHash,size.width(),size.height(),
                project.doc.fps,project.doc.length,QDateTime::currentMSecsSinceEpoch(),png,id});
        db.commit();
        return true;
    });
}
bool ProjectFolders::setThumbnail(const QString &path,const QByteArray &png,bool custom,QString &error) const {
    return checked(error,[&]{
        const auto id=itemId(base,path);
        Database db(base,identity);
        db.begin();
        if (db.value("SELECT parent FROM items WHERE id=? AND folder=0",{id}).isEmpty())
            throw QString("Open the project from this library first.");
        db.run("UPDATE items SET thumbnail=?,custom_cover=? WHERE id=?",{png,custom,id});
        db.commit();
        return true;
    });
}
bool ProjectFolders::forget(const QString &path,QString &error) const {
    return checked(error,[&]{
        Database(base,identity).run("UPDATE items SET last_used=NULL WHERE id=? AND folder=0",{itemId(base,path)});
        return true;
    });
}
bool ProjectFolders::trash(const ProjectEntry &item,const std::function<bool(const QString &)> &trash,QString &error) const {
    return checked(error,[&]{
        const auto id=itemId(base,item.path);
        Database db(base,identity);
        db.begin();
        if (item.folderId.isEmpty() || db.value("SELECT parent FROM items WHERE id=? AND folder=0",{id})!=item.folderId ||
            !matchesSavedManifest(item.path,item.manifestHash))
            throw QString("The project changed. Refresh before moving it to Trash.");
        db.run("DELETE FROM items WHERE id=?",{id});
        if (!(trash?trash(item.path):QFile::moveToTrash(item.path)))
            throw QString("Could not move this project to Trash. Check drive permissions.");
        db.commit();
        return true;
    });
}
bool ProjectFolders::renameProject(const ProjectEntry &item,QString name,
        const std::function<QString(const QString &)> &retitle,QString &error) const {
    return checked(error,[&]{
        const auto id=itemId(base,item.path);
        Database db(base,identity);
        db.begin();
        const auto parent=db.value("SELECT parent FROM items WHERE id=? AND folder=0",{id});
        if (parent!=item.folderId) throw QString("The project moved. Refresh before renaming it.");
        name=availableName(db,parent,name,true,id);
        db.run("UPDATE items SET name=?,sort_name=? WHERE id=?",{name,sortName(name),id});
        const auto hash=retitle(name);
        if (hash.isEmpty()) throw QString("The saved project could not be renamed.");
        const QFileInfo file(QDir(item.path),"manifest.json");
        db.run("UPDATE items SET stamp=?,bytes=?,manifest=? WHERE id=?",{file.lastModified().toMSecsSinceEpoch(),file.size(),hash,id});
        db.commit();
        return true;
    });
}
}
