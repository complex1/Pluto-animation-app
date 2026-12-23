#pragma once
#include "project_folders.h"
#include "projects.h"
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
    std::function<void()> create,browse,resume,demo;
    std::function<void(const QString &)> open;
    void present(const QString &activeName);
    bool canResume() const;
    QString destination() const;
    bool changeRoot(const QString &path,QString &error);
private:
    enum Page { Recent, Projects, Recovery, Settings };
    ProjectLibrary &library;
    ProjectFolders &folders;
    Page page=Recent;
    QString current;
    QVector<ProjectEntry> entries;
    QListWidget *items;
    QLineEdit *search;
    QStackedWidget *body;
    QWidget *empty,*settings,*trail;
    QHBoxLayout *crumbs;
    QLabel *title,*count,*pathLabel,*emptyTitle,*emptyHint;
    QPushButton *back,*add,*addFolder,*grid,*list,*reload,*emptyAction;
    QPushButton *pages[4];
    void select(Page to);
    void enter(const QString &path);
    void changeFolder();
    void newFolder();
    void refresh();
    void showPath();
    void showEntries();
    void layoutItems();
    void setGrid(bool enabled);
    void activate(int index);
    bool eventFilter(QObject *object,QEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
};
}
