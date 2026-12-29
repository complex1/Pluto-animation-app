#pragma once
#include "project_folders.h"
#include "projects.h"
#include <QHash>
#include <QWidget>
#include <functional>

class QLabel;
class QLineEdit;
class QListWidget;
class QPushButton;
class QStackedWidget;
class QHBoxLayout;

namespace cel {
class ProjectHome final : public QWidget {
public:
    ProjectHome(ProjectLibrary &library,ProjectFolders &folders,QWidget *parent);
    std::function<void()> create,browse,resume,demo,importProject;
    std::function<void(const QString &)> open;
    std::function<QString(ProjectEntry,QString,QString &)> closeAndRename;
    void present(const QString &activeName,const QString &path={});
    bool canResume() const;
    QString destination() const;
    bool changeRoot(const QString &path,QString &error);
private:
    enum Page { Recent, Projects, Recovery, Settings };
    ProjectLibrary &library;
    ProjectFolders &folders;
    Page page=Recent;
    QString current,activePath,libraryError;
    QHash<QString,QString> locations;
    QVector<ProjectEntry> entries;
    QListWidget *items=nullptr;
    QLineEdit *search;
    QStackedWidget *body;
    QWidget *empty,*settings,*trail;
    QHBoxLayout *crumbs;
    QLabel *title,*count,*pathLabel,*emptyTitle,*emptyHint;
    QPushButton *back,*add,*addFolder,*importCopy,*importTree,*change,*grid,*list,*reload,*emptyAction;
    QPushButton *pages[4];
    bool importing=false;
    void select(Page to);
    void enter(const QString &path);
    void changeFolder();
    void newFolder();
    void importFolder();
    void refresh();
    void showPath();
    void showEntries();
    void selectItem(const QString &path);
    void layoutItems();
    void setGrid(bool enabled);
    void activate(int index);
    void projectMenu(const ProjectEntry &item,QPoint position);
    void moveItem(const ProjectEntry &item);
    void renameFolder(const ProjectEntry &item);
    void removeFolder(const ProjectEntry &item);
    void renameProject(const ProjectEntry &item);
    void trashProject(const ProjectEntry &item);
    bool eventFilter(QObject *object,QEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
};
}
