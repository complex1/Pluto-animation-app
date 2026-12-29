#pragma once
#include "project_folders.h"
#include <QSet>

namespace cel {
struct ImportSource {
    QString path;
    QStringList folders;
};
struct ImportOrigin {
    ImportSource source;
    QString fingerprint;
    QByteArray thumbnail;
    qint64 lastUsed=0;
    bool customCover=false;
};
struct ImportPlan {
    QVector<ImportSource> sources;
    QStringList problems;
    bool cancelled=false;
};
struct ImportReport {
    int imported=0,skipped=0;
    bool cancelled=false;
    QStringList problems;
    QVector<QPair<QString,QString>> copies; // Original and independently saved package
};

ImportPlan scanProjects(const QString &root,const std::function<bool()> &keepGoing={});
ImportReport importProjects(const ProjectFolders &library,const QString &destination,const ImportPlan &plan,
                            const std::function<bool(int,int,const QString &)> &progress={});

// The catalog keeps only a fingerprint of a source revision, never an
// absolute path. A different edit of the same original remains importable.
QString importFingerprint(const QString &path,const QString &manifest);
QSet<QString> importedRevisions(const ProjectFolders &library);
}
