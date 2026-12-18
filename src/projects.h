#pragma once
#include "store.h"

class QWidget;

namespace cel {
class ProjectLibrary {
public:
    bool backup(const Document &doc, QString &error);
    bool hasBackup() const;
    void clearBackup();
    bool isBackup(const QString &path) const;
    void remember(const QString &path, const Project &project);
    QString choose(QWidget *parent);

private:
    QString backupPath;
    QString backupId;
    QString backupHash;
    int backupRevision = 0;
};
}
