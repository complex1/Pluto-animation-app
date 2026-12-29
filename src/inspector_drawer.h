#pragma once
#include <QFrame>
#include <QHash>
#include <QStackedWidget>
#include <functional>

class QAbstractButton;
class QLabel;
class QPushButton;
class QScrollArea;

namespace cel {
// Only the visible editor should contribute to the scroll range. In
// particular the Motion controls are much taller than a Transform draft.
class DrawerPages final : public QStackedWidget {
public:
    QSize minimumSizeHint() const override;
    int heightForWidth(int width) const override;
    QSize sizeHint() const override {return minimumSizeHint();}
};

// Non-modal child of the workspace. The tab strip and the permanent
// Brush/Layers panel belong to the dock and never move between pages.
class InspectorDrawer final : public QFrame {
public:
    explicit InspectorDrawer(QWidget *parent);
    DrawerPages *pages;
    std::function<void()> closeRequested, pinChanged;
    bool pinned() const;
    void setTarget(const QString &name,const QString &detail);
    QPushButton *target;
    void setTitle(const QString &name);
    void usePageClose(QWidget *page,const char *buttonId);
private:
    QHash<QWidget *,QAbstractButton *> dismiss;
    QLabel *title;
    QPushButton *pin;
    QScrollArea *scroll;
};
} // namespace cel
