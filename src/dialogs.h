#pragma once
#include "canvas.h"
#include <functional>

namespace cel {
struct Project;
class ProjectFolders;
void projectInformation(QWidget *parent,const Project &,const QString &path,int frame,
                        qint64 cacheBytes,const std::function<void()> &releaseCache);
std::optional<Document> newDocument(QWidget *parent,const QString &folder={},
                                    const std::function<QString(const QString &)> &nameError={},
                                    bool *startWithKeys=nullptr,QString *selectedFolder=nullptr,
                                    const QString &root={},const ProjectFolders *library=nullptr);
bool libraryDestination(QWidget *parent,const ProjectFolders &library,QString &folder,
                        QString &name,const QString &title);
QImage placeImage(QWidget *parent, const QString &file, QSize size);
}
