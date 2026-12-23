#pragma once
#include "store.h"

namespace cel {
// Locations for user-created projects are independent of recovery and recents.
class ProjectFolders {
public:
    ProjectFolders();
    QString root() const {return base;}
    static QString defaultRoot();
    bool setRoot(const QString &absolute,QString &error);
    bool accessible(const QString &folder) const;
    QString projectNameError(const QString &parent,const QString &name) const;
    // Both creation calls return the new absolute path or an empty string.
    QString createFolder(const QString &parent,const QString &name,QString &error) const;
    QString createProject(const QString &parent,Project &project,QString &error) const;
private:
    QString base;
    QString destination(const QString &parent,QString name,bool project,QString &error) const;
};
}
