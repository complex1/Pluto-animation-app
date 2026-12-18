#pragma once
#include "canvas.h"

class QComboBox;
class QPushButton;

namespace cel {
class RulerBar final : public QWidget {
    Session &s;
    Canvas &canvas;
    QVector<QPushButton *> add;
    QComboBox *list;
    QPushButton *edit,*draw,*show,*snap,*dimensions,*erase,*guides,*symmetry;
    void change(std::function<void(Ruler &)> fn);
    void properties();
    void resizeEvent(QResizeEvent *) override;
public:
    RulerBar(Session &,Canvas &);
    std::function<void()> prepare,openGuides,openSymmetry,closeBar;
    void sync();
    void create(RulerKind kind);
    void editing(bool enabled);
    static QIcon icon(RulerKind kind);
    static QString name(RulerKind kind);
};
}
