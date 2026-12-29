#pragma once
#include "inline_color.h"
#include "workspace_icons.h"
#include "ui_theme.h"
#include <QtWidgets>

namespace cel {
// Keep the color controls inside the drawing viewport. They can stay open
// while any inspector owns the drawer and never intercept strokes elsewhere.
class FloatingColor final : public QFrame {
    QLabel *grip=new QLabel("Color");
    QPushButton *slot=new QPushButton;
    QPoint offset;
    QPoint preferred{14,14};
    QColor inks[2];
    bool second() const {return slot->isChecked();}
    void position(QPoint pt) {
        const auto size=parentWidget()->size();
        move(std::clamp(pt.x(),0,std::max(0,size.width()-width())),
             std::clamp(pt.y(),0,std::max(0,size.height()-height())));
    }
    bool eventFilter(QObject *target,QEvent *event) override {
        if (target==parentWidget() && event->type()==QEvent::Resize) position(preferred);
        if (target==grip) {
            if (event->type()==QEvent::MouseButtonPress) {
                auto *e=static_cast<QMouseEvent *>(event);
                if (e->button()==Qt::LeftButton) {
                    offset=e->globalPosition().toPoint()-pos();
                    raise();
                    return true;
                }
            } else if (event->type()==QEvent::MouseMove) {
                auto *e=static_cast<QMouseEvent *>(event);
                if (e->buttons()&Qt::LeftButton) {
                    position(e->globalPosition().toPoint()-offset);
                    preferred=pos();
                    return true;
                }
            } else if (event->type()==QEvent::MouseButtonRelease && moved) {
                moved(preferred);
            }
        }
        return QFrame::eventFilter(target,event);
    }
public:
    InlineColor *picker=new InlineColor;
    std::function<void()> closeRequested;
    std::function<void(bool)> pick;
    std::function<void(QPoint)> moved;
    void restorePosition(QPoint pt) {preferred=pt;position(preferred);}
    std::function<void(QColor,bool,bool)> changed;
    explicit FloatingColor(QWidget *canvas):QFrame(canvas) {
        setObjectName("floatingColor");
        setAttribute(Qt::WA_NoMousePropagation);
        setStyleSheet(ui::style("QFrame#floatingColor{background:@panel;border:1px solid @edge;border-radius:6px;}"));
        auto *box=new QVBoxLayout(this);
        box->setContentsMargins(9,6,9,9);
        box->setSpacing(4);
        auto *head=new QHBoxLayout;
        box->addLayout(head);
        grip->setCursor(Qt::SizeAllCursor);
        grip->setToolTip("Drag to move the color picker");
        grip->installEventFilter(this);
        head->addWidget(grip,1);
        slot->setCheckable(true);
        slot->setObjectName("floatingSecondary");
        iconButton(slot,Glyph::Swap,"Edit the secondary color",24);
        head->addWidget(slot);
        auto *close=new QPushButton;
        close->setObjectName("floatingClose");
        iconButton(close,Glyph::Close,"Close the floating picker",24);
        head->addWidget(close);
        box->addWidget(picker);
        connect(close,&QPushButton::clicked,this,[this]{if (closeRequested) closeRequested();});
        connect(slot,&QPushButton::toggled,this,[this](bool on) {
            grip->setText(on?"Secondary":"Color");
            picker->setColor(inks[on]);
        });
        picker->changed=[this](QColor c,bool final){if (changed) changed(c,second(),final);};
        picker->pickRequested=[this]{if (pick) pick(second());};
        setFixedWidth(225);
        setFixedHeight(sizeHint().height());
        canvas->installEventFilter(this);
        position({14,14});
    }
    void sync(QColor a,QColor b) {
        inks[0]=a;
        inks[1]=b;
        picker->setColor(inks[second()]);
    }
};
}
