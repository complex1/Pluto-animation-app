#pragma once
#include <QFrame>
#include <functional>

class QPushButton;
class QAction;
namespace cel {
class Canvas;
struct Session;

// Lives above the view, outside the document, exports and navigator.
class SelectionActions final : public QFrame {
public:
    SelectionActions(Canvas &, Session &, const QHash<QString,QAction *> &);
    void sync(bool allowed);
    void place();
    std::function<void()> maskSelection;
    std::function<bool()> canMask;
private:
    Canvas &canvas;
    Session &s;
    const QHash<QString,QAction *> &actions;
    QPushButton *transform,*duplicate,*mask,*kind,*cut,*clear,*more,*refine;
    qint64 maskId=0;
    QRect bounds;
    void menu();
    void compact();
    void previewCut();
    bool eventFilter(QObject *, QEvent *) override;
};
}
