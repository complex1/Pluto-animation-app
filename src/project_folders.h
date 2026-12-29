#pragma once
#include "projects.h"

namespace cel {
struct ImportOrigin;
// Only root() is an on-disk location. Folder tokens are stable IDs, including
// top(), and can never be used as components of a filesystem path.
class ProjectFolders {
public:
    ProjectFolders();
    QString root() const {return base;}
    bool configured() const {return !identity.isEmpty();}
    QString top() const {return identity;}
    static QString defaultRoot();
    bool setRoot(const QString &absolute,QString &error);
    bool accessible(const QString &folder) const;
    QString parentFolder(const QString &folder) const;
    QString folderName(const QString &folder) const;
    QString displayFolder(const QString &folder) const;
    QVector<QPair<QString,QString>> destinations(const QString &excludeSubtree={}) const;
    QString projectNameError(const QString &parent,const QString &name) const;
    QString suggestedName(const QString &parent,QString stem) const;
    QString folderForProject(const QString &path) const;
    bool managedPath(const QString &path) const;
    static bool inStorage(const QString &path);
    static QString renamedPath(const QString &path,QString name,QString &error);
    QString createFolder(const QString &parent,const QString &name,QString &error) const;
    QString createProject(const QString &parent,Project &project,QString &error,
                          const ImportOrigin *origin=nullptr) const;
    QVector<ProjectEntry> contents(const QString &parent,QString &error) const;
    QVector<ProjectEntry> recent(QString &error) const;
    bool moveItem(const ProjectEntry &,const QString &parent,QString &error) const;
    bool renameFolder(const QString &folder,const QString &name,QString &error) const;
    bool removeFolder(const QString &folder,QString &error) const;
    bool remember(const QString &path,const Project &,const QByteArray &png,QString &error) const;
    bool setThumbnail(const QString &path,const QByteArray &png,bool custom,QString &error) const;
    bool forget(const QString &path,QString &error) const;
    bool trash(const ProjectEntry &,const std::function<bool(const QString &)> &,QString &error) const;
    bool renameProject(const ProjectEntry &,QString name,
                       const std::function<QString(const QString &)> &retitle,QString &error) const;
private:
    QString base,identity;
    QVector<ProjectEntry> listing(const QString &parent,QString &error) const;
};
}
