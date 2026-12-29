#pragma once
#include <QVariant>
#include <memory>
#include <sqlite3.h>

namespace cel::catalog {
using Values=std::initializer_list<QVariant>;

// Connections never outlive an operation. A copied ProjectLibrary (including
// the background recovery worker) cannot retain a drive or share a transaction.
class Statement {
public:
    Statement(sqlite3 *,const char *sql,Values);
    bool next();
    QString text(int column=0) const;
    qint64 number(int column=0) const;
    QByteArray blob(int column) const;
private:
    std::unique_ptr<sqlite3_stmt,decltype(&sqlite3_finalize)> stmt{nullptr,sqlite3_finalize};
};
class Database {
public:
    Database(const QString &root,const QString &expectedId,bool setup=false);
    QString id;
    Statement query(const char *sql,Values values={}) const;
    QString value(const char *sql,Values values={}) const;
    void run(const char *sql,Values values={}) const;
    void begin() const {run("BEGIN IMMEDIATE");}
    void commit() const {run("COMMIT");}
    // Closing an uncommitted handle rolls back, including on exceptions.
private:
    std::unique_ptr<sqlite3,decltype(&sqlite3_close_v2)> db{nullptr,sqlite3_close_v2};
};
QString storage(const QString &base);
QString pool(const QString &base);
QString package(const QString &base,const QString &id);
QString newId();
bool validId(const QString &id);
bool plainFolder(const QString &path);
bool linked(const QString &path);
}
