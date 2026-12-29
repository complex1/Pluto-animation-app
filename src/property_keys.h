#pragma once
#include "session.h"
#include <QWidget>
#include <functional>
#include <variant>

class QComboBox;
class QPushButton;
class QLabel;
namespace cel {
class InlineCurve;
class PropertyLane;
// A shared timeline strip for the active layer or artwork. Bindings are
// resolved anew after every commit. Undo replaces the underlying document.
class PropertyKeys final : public QWidget {
    Session &s;
    QComboBox *list,*ease;
    QPushButton *toggle,*copy,*paste,*tune,*back,*forward;
    QLabel *info;
    InlineCurve *curve;
    PropertyLane *lane;
    using Value=std::variant<Key,PointKey,FxColorKey,double,TimeKey>;
    std::optional<Value> clipboard;
    QString copiedType;
    enum Op { Toggle,Move,Copy,Paste,Easing };
    void edit(Op op,int from,int to,Ease easing=Ease::Linear,std::optional<EaseCurve> shape={});
    void jump(int direction);
public:
    explicit PropertyKeys(Session &session);
    std::function<bool()> prepare;
    std::function<void()> changed;
    std::function<void(int)> seek;
    std::function<void(QString)> notice;
    std::function<double()> unit;
    std::function<int()> labelWidth,scroll;
    void sync();
    void alignTimeline();
};
}
