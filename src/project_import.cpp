#include "project_import.h"
#include "library_db.h"
#include <QCryptographicHash>
#include <QDir>
#include <QFileInfo>
#include <QBuffer>


namespace cel {
namespace {
bool managedTree(QDir dir) {
    do {
        if (dir.dirName().compare("Pluto Library",Qt::CaseInsensitive)==0 &&
            (dir.exists("catalog.sqlite3") || dir.exists("Projects"))) return true;
    } while (dir.cdUp());
    return false;
}
bool packageDir(const QFileInfo &info) {
    return info.fileName().endsWith(".celproj",Qt::CaseInsensitive) ||
        (QFileInfo(info.filePath()+"/manifest.json").isFile() && QFileInfo(info.filePath()+"/objects").isDir());
}
QString validateSource(const QString &path) {
    const QDir dir(path);
    if (!catalog::plainFolder(path) || !dir.isReadable() || managedTree(dir) ||
        dir.exists(".pluto-version") || ProjectLibrary{}.isBackup(path))
        return "Unavailable, linked or reserved project location.";
    if (dir.exists("writer.lock")) return "The project is being saved. Try again later.";
    for (const auto name:{"manifest.json","previous.json","objects"})
        if (catalog::linked(dir.filePath(name))) return "The project contains a linked component.";
    const QDir objects(dir.filePath("objects"));
    if (objects.exists()) {
        if (!objects.isReadable()) return "The project objects are inaccessible.";
        for (const auto &entry:objects.entryInfoList(QDir::AllEntries|QDir::System|QDir::Hidden|QDir::NoDotAndDotDot))
            if (entry.isSymLink() || entry.isJunction()) return "The project contains a linked object.";
    }
    return {};
}
}

ImportPlan scanProjects(const QString &root,const std::function<bool()> &keepGoing) {
    ImportPlan plan;
    QFileInfo source(root);
    if (root.isEmpty() || !source.isAbsolute() || !source.isDir() || source.isSymLink() || source.isJunction()) {
        plan.problems<<"Choose an available folder without links.";
        return plan;
    }
    source=QFileInfo(source.canonicalFilePath());
    if (managedTree(QDir(source.filePath()))) {
        plan.problems<<"Choose a source outside managed library storage.";
        return plan;
    }
    QVector<ImportSource> stack{{source.filePath(),{}}};
    QSet<QString> visited;
    while (!stack.isEmpty()) {
        if (keepGoing && !keepGoing()) {plan.cancelled=true;plan.sources.clear();break;}
        const auto current=stack.takeLast();
        const QDir dir(current.path);
        if (visited.contains(current.path)) continue;
        visited.insert(current.path);
        if (!dir.isReadable() || !catalog::plainFolder(current.path)) {
            plan.problems<<dir.dirName()+": Folder unavailable.";
            continue;
        }
        if (dir.exists(".pluto-version")) continue;
        const bool package=packageDir(QFileInfo(current.path));
        if (package) {
            if (ProjectLibrary{}.isBackup(current.path)) continue;
            plan.sources.append(current);
        }
        auto below=current.folders;
        if (package) below.append(QFileInfo(current.path).completeBaseName()+" (nested)");
        else if (current.path!=source.filePath()) below.append(dir.dirName());
        const auto children=dir.entryInfoList(QDir::Dirs|QDir::NoDotAndDotDot|QDir::NoSymLinks,
                                               QDir::Name|QDir::IgnoreCase|QDir::Reversed);
        for (const auto &child:children) {
            if (child.isSymLink() || child.isJunction() || child.fileName().endsWith(".app",Qt::CaseInsensitive)) continue;
            if (child.fileName().compare("Pluto Library",Qt::CaseInsensitive)==0 && managedTree(QDir(child.filePath()))) continue;
            // Older Save As dialogs allowed a second project directly inside a
            // package. Visit such packages separately, never artwork objects.
            if (package && !child.fileName().endsWith(".celproj",Qt::CaseInsensitive)) continue;
            stack.append({child.filePath(),below});
        }
    }
    return plan;
}

QString importFingerprint(const QString &path,const QString &manifest) {
    return QString::fromLatin1(QCryptographicHash::hash(path.toUtf8()+'\0'+manifest.toUtf8(),QCryptographicHash::Sha256).toHex());
}

QSet<QString> importedRevisions(const ProjectFolders &library) {
    QSet<QString> result;
    if (!library.configured()) return result;
    try {
        catalog::Database db(library.root(),library.top());
        if (db.value("SELECT name FROM sqlite_master WHERE type='table' AND name='import_sources'").isEmpty()) return {};
        auto rows=db.query("SELECT fingerprint,project FROM import_sources");
        while (rows.next())
            if (catalog::validId(rows.text(1)) && catalog::plainFolder(catalog::package(library.root(),rows.text(1))))
                result.insert(rows.text());
    } catch (const QString &) {
        // An offline library must not hide external projects. The write
        // transaction independently checks for duplicates before publishing.
    }
    return result;
}

ImportReport importProjects(const ProjectFolders &library,const QString &destination,const ImportPlan &plan,
                            const std::function<bool(int,int,const QString &)> &progress) {
    ImportReport report;
    report.problems=plan.problems;
    if (plan.cancelled) {report.cancelled=true;return report;}
    if (!library.accessible(destination)) {
        report.problems<<"The destination library is unavailable.";
        return report;
    }
    auto known=importedRevisions(library);
    for (int i=0;i<plan.sources.size();++i) {
        const auto &source=plan.sources.at(i);
        const auto &path=source.path;
        const auto label=(source.folders+QStringList{QFileInfo(path).fileName()}).join(" / ");
        if (progress && !progress(i,int(plan.sources.size()),label)) {report.cancelled=true;break;}
        auto problem=[&](const QString &message){report.problems<<label+": "+message;};
        const auto reason=validateSource(path);
        if (!reason.isEmpty()) {problem(reason);continue;}
        ProjectEntry metadata;
        metadata.path=path;
        if (!ProjectLibrary::readMetadata(metadata) || metadata.manifestHash.isEmpty()) {
            problem("Invalid or incomplete manifest. Check the original in Pluto.");
            continue;
        }
        const auto key=importFingerprint(path,metadata.manifestHash);
        if (known.contains(key)) {++report.skipped;continue;}
        QString error;
        auto project=load(path,error);
        if (!project || project->recovered) {
            problem(error.isEmpty()?"The project requires recovery.":error);
            continue;
        }
        if (metadata.manifestHash!=project->manifestHash || !matchesSavedManifest(path,project->manifestHash)) {
            problem("The source changed during import. Try again.");
            continue;
        }
        ImportOrigin origin{source,key,{}};
        ProjectLibrary::readImportHistory(origin,*project);
        if (!origin.customCover) {
            QBuffer buffer(&origin.thumbnail);
            buffer.open(QIODevice::WriteOnly);
            ProjectLibrary::preview(project->doc).save(&buffer,"PNG");
        }
        const auto copy=library.createProject(destination,*project,error,&origin);
        if (!error.isEmpty()) {problem(error);continue;}
        known.insert(key);
        if (copy.isEmpty()) {++report.skipped;continue;}
        report.copies.append({path,copy});
        ++report.imported;
    }
    return report;
}
}
