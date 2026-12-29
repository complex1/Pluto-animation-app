#include "library_db.h"
#include <QDir>
#include <QFileInfo>
#include <QUuid>

namespace cel::catalog {
QString storage(const QString &base) {return QDir(base).filePath("Pluto Library");}
QString pool(const QString &base) {return QDir(storage(base)).filePath("Projects");}
QString newId() {return QUuid::createUuid().toString(QUuid::WithoutBraces);}
bool validId(const QString &id) {
    const QUuid uuid(id);
    return !uuid.isNull() && uuid.toString(QUuid::WithoutBraces)==id;
}
QString package(const QString &base,const QString &id) {
    // Even a damaged or externally modified database cannot supply a path.
    if (!validId(id)) throw QString("Invalid project identifier in the library.");
    return QDir(pool(base)).filePath(id+".celproj");
}
bool linked(const QString &path) {
    const QFileInfo info(path);
    return info.isSymLink() || info.isJunction();
}
bool plainFolder(const QString &path) {
    const QFileInfo info(path);
    return !path.isEmpty() && info.isAbsolute() && info.isDir() && !linked(path) &&
           info.canonicalFilePath()==path;
}
namespace {
void check(int rc,sqlite3 *db) {
    if (rc==SQLITE_OK) return;
    if (rc==SQLITE_CONSTRAINT) throw QString("This name is already in use or the folder has changed. Refresh and try again.");
    if (rc==SQLITE_BUSY || rc==SQLITE_LOCKED) throw QString("The Pluto library is busy. Try again in a moment.");
    throw QString("Cannot access the Pluto library. %1").arg(QString::fromUtf8(db?sqlite3_errmsg(db):sqlite3_errstr(rc)));
}
}
Statement::Statement(sqlite3 *db,const char *sql,Values values) {
    sqlite3_stmt *raw=nullptr;
    auto result=sqlite3_prepare_v2(db,sql,-1,&raw,nullptr);
    stmt.reset(raw);
    check(result,db);
    if (sqlite3_bind_parameter_count(raw)!=int(values.size())) throw QString("Invalid library query.");
    int i=0;
    for (const auto &v:values) {
        ++i;
        if (!v.isValid()) result=sqlite3_bind_null(raw,i);
        else if (v.typeId()==QMetaType::QByteArray) {
            const auto bytes=v.toByteArray();
            result=sqlite3_bind_blob(raw,i,bytes.constData(),int(bytes.size()),SQLITE_TRANSIENT);
        } else if (v.typeId()==QMetaType::QString) {
            const auto text=v.toString().toUtf8();
            result=sqlite3_bind_text(raw,i,text.constData(),int(text.size()),SQLITE_TRANSIENT);
        } else result=sqlite3_bind_int64(raw,i,v.toLongLong());
        check(result,db);
    }
}
bool Statement::next() {
    const int result=sqlite3_step(stmt.get());
    if (result==SQLITE_ROW) return true;
    if (result!=SQLITE_DONE) check(result,sqlite3_db_handle(stmt.get()));
    return false;
}
QString Statement::text(int column) const {
    const auto *data=sqlite3_column_text(stmt.get(),column);
    return data?QString::fromUtf8(reinterpret_cast<const char *>(data),sqlite3_column_bytes(stmt.get(),column)):QString{};
}
qint64 Statement::number(int column) const {return sqlite3_column_int64(stmt.get(),column);}
QByteArray Statement::blob(int column) const {
    const auto *data=static_cast<const char *>(sqlite3_column_blob(stmt.get(),column));
    return data?QByteArray(data,sqlite3_column_bytes(stmt.get(),column)):QByteArray{};
}
Statement Database::query(const char *sql,Values params) const {return {db.get(),sql,params};}
QString Database::value(const char *sql,Values params) const {
    auto stmt=query(sql,params);
    return stmt.next()?stmt.text():QString{};
}
void Database::run(const char *sql,Values params) const {
    auto stmt=query(sql,params);
    while (stmt.next()) {}
}
Database::Database(const QString &root,const QString &expectedId,bool setup) {
    if (!plainFolder(root) || (!setup && !validId(expectedId)))
        throw QString("Select a library in Home settings or reconnect its drive.");
    const auto dir=storage(root),file=QDir(dir).filePath("catalog.sqlite3");
    const bool fresh=setup && !QFileInfo::exists(file);
    if (fresh && !QFileInfo::exists(dir) && !QDir().mkdir(dir))
        throw QString("Could not create the Pluto library in this folder.");
    if (!plainFolder(dir) || linked(file) || linked(file+"-journal") || linked(file+"-shm") || linked(file+"-wal"))
        throw QString("The library is unavailable or contains a linked location.");
    if (fresh && !QFileInfo::exists(pool(root)) && !QDir().mkdir(pool(root)))
        throw QString("Could not create project storage in this library.");
    if (!plainFolder(pool(root)) || (!fresh && (!QFileInfo(file).isFile() || QFileInfo(file).size()==0)))
        throw QString("Library storage is missing. Reconnect the drive or check the selected folder.");
    sqlite3 *raw=nullptr;
    int flags=SQLITE_OPEN_READWRITE;
    if (fresh) flags|=SQLITE_OPEN_CREATE;
#ifdef SQLITE_OPEN_NOFOLLOW
    flags|=SQLITE_OPEN_NOFOLLOW;
#endif
    const int result=sqlite3_open_v2(file.toUtf8().constData(),&raw,flags,nullptr);
    db.reset(raw);
    check(result,raw);
    sqlite3_busy_timeout(raw,1500);
    sqlite3_limit(raw,SQLITE_LIMIT_LENGTH,8*1024*1024);
    run("PRAGMA trusted_schema=OFF");
    run("PRAGMA foreign_keys=ON");
    run("PRAGMA synchronous=FULL");
    if (fresh) {
        begin();
        // One namespace per parent. Relationships and package keys remain
        // valid when the entire library moves to another volume.
        run("CREATE TABLE items("
            "id TEXT PRIMARY KEY NOT NULL,parent TEXT REFERENCES items(id) ON DELETE RESTRICT,"
            "folder INTEGER NOT NULL CHECK(folder IN (0,1)),name TEXT NOT NULL,sort_name TEXT NOT NULL,"
            "stamp INTEGER,bytes INTEGER,manifest TEXT,width INTEGER,height INTEGER,fps INTEGER,frames INTEGER,"
            "last_used INTEGER,thumbnail BLOB,custom_cover INTEGER DEFAULT 0,"
            "CHECK(parent IS NOT NULL OR folder=1),UNIQUE(parent,sort_name))");
        run("CREATE INDEX recent ON items(last_used DESC) WHERE last_used IS NOT NULL");
        run("CREATE UNIQUE INDEX library_root ON items(folder) WHERE parent IS NULL");
        run("INSERT INTO items(id,folder,name,sort_name) VALUES(?,1,'Projects','projects')",{newId()});
        run("PRAGMA application_id=0x504c5554");
        run("PRAGMA user_version=1");
        commit();
    }
    if (value("PRAGMA application_id").toInt()!=0x504c5554 || value("PRAGMA user_version")!="1")
        throw QString("This folder contains an incompatible library. Choose another location or update Pluto.");
    id=value("SELECT id FROM items WHERE parent IS NULL AND folder=1");
    if (!validId(id) || (!setup && expectedId!=id))
        throw QString("This is a different library. Select it explicitly in Home settings.");
}
}
