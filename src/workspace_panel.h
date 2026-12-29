#pragma once

#include "workspace_layout.h"
#include <QWidget>
#include <functional>

class QComboBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QPushButton;
class QSlider;
class QStackedWidget;

namespace cel {
class ShortcutPanel;
class ShortcutMap;

// An ordinary child of the editor, independent of the inspector it configures.
class WorkspacePanel final : public QWidget {
public:
    WorkspacePanel(WorkspaceProfiles &,ShortcutMap &,QWidget *parent);
    void open(bool keyboard);
    void focusShortcut(const QString &id);
    bool cancel();
    void sync();
    int preferredHeight() const;
    void storeError();
    std::function<void()> changed,closeRequested,pageChanged;
    std::function<QIcon(QString)> toolIcon;
    std::function<QString(QString)> toolShortcut;
protected:
    bool eventFilter(QObject *,QEvent *) override;
private:
    WorkspaceProfiles &profiles;
    ShortcutPanel *shortcuts;
    QStackedWidget *pages,*title;
    QWidget *layoutPage,*toolPage,*preview,*appearancePage,*keyPage;
    QPushButton *appearance;
    std::function<void()> syncAppearance;
    QPushButton *layouts,*keyboard,*save,*overwrite,*erase,*restore,*editTools;
    QPushButton *inspectorLeft,*inspectorRight,*toolsLeft,*toolsRight;
    QPushButton *header,*inspector,*tools,*timeline,*earlier,*later;
    QLineEdit *name;
    QComboBox *selector;
    QListWidget *list;
    QSlider *widthSlider,*heightSlider;
    QLabel *message,*confirm;
    bool syncing=false;
    void buildLayout();
    void buildTools();
    void showPage(QWidget *);
    void move(int step);
    void readTools();
    void syncTools();
    void apply();
};
} // namespace cel
