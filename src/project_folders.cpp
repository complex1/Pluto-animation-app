#include "project_folders.h"
#include <QDir>
#include <QFileInfo>
#include <QRegularExpression>
#include <QSettings>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <utility>

namespace cel {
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
}

QString ProjectFolders::defaultRoot() {
    const auto path=QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
    const auto canonical=QFileInfo(path).canonicalFilePath();
    return canonical.isEmpty() ? path : canonical;
}

ProjectFolders::ProjectFolders() {
    QSettings settings(QSettings::IniFormat,QSettings::UserScope,"Pluto","projects");
    settings.setFallbacksEnabled(false);
    // Keep a disconnected drive selected until the user explicitly changes it.
    base=settings.contains("root") ? settings.value("root").toString() : defaultRoot();
}

bool ProjectFolders::setRoot(const QString &absolute,QString &error) {
    error.clear();
    const auto path=directory(absolute);
    if (path.isEmpty() || !QFileInfo(path).isWritable()) {
        error="Choose an available, writable folder outside any .celproj folder.";
        return false;
    }
    QSettings settings(QSettings::IniFormat,QSettings::UserScope,"Pluto","projects");
    settings.setFallbacksEnabled(false);
    settings.setValue("root",path);
    settings.sync();
    if (settings.status()!=QSettings::NoError) {
        error="Could not save the project folder setting.";
        return false;
    }
    base=path;
    return true;
}

bool ProjectFolders::accessible(const QString &folder) const {
    const auto path=directory(folder);
    if (path.isEmpty() || base.isEmpty() || directory(base)!=base) return false;
    const auto relative=QDir(base).relativeFilePath(path);
    return !QDir::isAbsolutePath(relative) && relative!=".." && !relative.startsWith("../");
}

QString ProjectFolders::destination(const QString &parent,QString name,bool project,QString &error) const {
    error.clear();
    if (!accessible(parent) || !QFileInfo(parent).isWritable()) {
        error="This folder is unavailable or read-only. Choose another project folder.";
        return {};
    }
    name=name.trimmed();
    if (project && name.endsWith(suffix,Qt::CaseInsensitive)) {
        name.chop(suffix.size());
        name=name.trimmed();
    }
    if (!validName(name)) {
        error="Choose a valid name without path separators or a leading dot.";
        return {};
    }
    const auto path=QDir(parent).absoluteFilePath(project ? name+suffix : name);
    if (occupied(path)) {
        error=QString("“%1” already exists. Choose a different name.").arg(QFileInfo(path).fileName());
        return {};
    }
    return path;
}

QString ProjectFolders::createFolder(const QString &parent,const QString &name,QString &error) const {
    const auto path=destination(parent,name,false,error);
    if (path.isEmpty()) return {};
    if (!QDir().mkdir(path)) {
        error="Could not create this folder. Check the name and folder permissions.";
        return {};
    }
    return path;
}

QString ProjectFolders::projectNameError(const QString &parent,const QString &name) const {
    QString error;
    destination(parent,name,true,error);
    return error;
}

QString ProjectFolders::createProject(const QString &parent,Project &project,QString &error) const {
    const auto path=destination(parent,project.doc.name,true,error);
    if (path.isEmpty()) return {};
    // Publish only a complete, verified project. On failure Qt removes just
    // our private staging folder, leaving existing files and the editor alone.
    QTemporaryDir staging(QDir(parent).filePath(".pluto-XXXXXX"));
    if (!staging.isValid()) {
        error=staging.errorString();
        return {};
    }
    Project fresh{project.doc,{},0};
    fresh.doc.name=QFileInfo(path).completeBaseName();
    if (!save(staging.path(),fresh,error)) return {};
    if (!accessible(parent) || occupied(path) || !QDir().rename(staging.path(),path)) {
        error="Could not create the project. Check the folder and choose an unused name.";
        return {};
    }
    staging.setAutoRemove(false);
    project=std::move(fresh);
    return path;
}
}
