#pragma once
#include "store.h"
#include <QDateTime>
#include <functional>

class QWidget;

namespace cel {
struct ImportOrigin;
struct ProjectEntry {
    QString path,name,manifestHash;
    QString folderId; // Parent in the active library. Empty for external files.
    QImage thumbnail;
    QDateTime modified; // Last use in Recent, modification time in folders.
    QSize size;
    int fps=0,frames=0;
    bool folder=false,recovery=false,available=true;
};

class ProjectLibrary {
public:
    bool backup(const Document &doc, QString &error);
    static QStringList versions(const QString &id);
    static bool readMetadata(ProjectEntry &entry);
    static void readImportHistory(ImportOrigin &,const Project &);
    static QString versionLabel(const QString &path);
    static bool keepVersion(const Document &doc,const QString &id,int minutes,int keep,QString &error);
    bool hasBackup() const;
    void clearBackup();
    bool isBackup(const QString &path) const;
    void remember(const QString &path, const Project &project,QString *warning=nullptr);
    static QImage preview(const Document &doc,int frame=-1);
    static bool setThumbnail(const QString &path,const Project &,int frame,QString &error);
    QVector<ProjectEntry> recent() const;
    QVector<ProjectEntry> recoveries() const;
    QVector<ProjectEntry> contents(const QString &folder) const;
    QString renameProject(const ProjectEntry &,const QString &name,const QString &activePath,QString &error) const;
    bool moveToTrash(const ProjectEntry &,const QString &activePath,QString &error,
                     const std::function<bool(const QString &)> &trash={}) const;
    bool forget(const QString &path,QString &error) const;
    QString choose(QWidget *parent);

private:
    bool canManage(const ProjectEntry &,const QString &activePath,QString &error) const;
    QString backupPath;
    QString backupId;
    QString backupHash;
    int backupRevision = 0;
};
}
