#pragma once
#include "store.h"
#include <QDateTime>

class QWidget;

namespace cel {
struct ProjectEntry {
    QString path,name;
    QImage thumbnail;
    QDateTime modified; // Last use in Recent, modification time in folders.
    QSize size;
    int fps=0,frames=0;
    bool folder=false,recovery=false,available=true;
};

class ProjectLibrary {
public:
    bool backup(const Document &doc, QString &error);
    bool hasBackup() const;
    void clearBackup();
    bool isBackup(const QString &path) const;
    void remember(const QString &path, const Project &project);
    static QImage preview(const Document &doc);
    QVector<ProjectEntry> recent() const;
    QVector<ProjectEntry> recoveries() const;
    QVector<ProjectEntry> contents(const QString &folder) const;
    QString choose(QWidget *parent);

private:
    QString backupPath;
    QString backupId;
    QString backupHash;
    int backupRevision = 0;
};
}
