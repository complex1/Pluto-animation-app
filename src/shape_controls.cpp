#include "canvas.h"
#include "ui_theme.h"
#include <QtWidgets>

namespace cel {
namespace {
QIcon geometryIcon(AssistKind kind) {
    QPixmap image(44,44);
    image.fill(Qt::transparent);
    QPainter p(&image);
    p.setRenderHint(QPainter::Antialiasing);
    p.scale(2,2);
    p.setPen(QPen(QColor(ui::text),1.6,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));
    switch (kind) {
    case AssistKind::Line: p.drawLine(3,18,19,4);break;
    case AssistKind::Curve: {
        QPainterPath path(QPointF(2,17));
        path.cubicTo(9,17,8,5,20,5);
        p.drawPath(path);
        break;
    }
    case AssistKind::Polyline: p.drawPolyline(QPolygonF{{2,17},{7,5},{14,16},{20,4}});break;
    case AssistKind::Polygon: p.drawPolygon(QPolygonF{{11,2},{20,9},{16,19},{6,19},{2,9}});break;
    case AssistKind::Rectangle: p.drawRect(QRectF(2.5,4.5,17,13));break;
    case AssistKind::Ellipse: p.drawEllipse(QRectF(2,4,18,14));break;
    }
    p.end();
    image.setDevicePixelRatio(2);
    return QIcon(image);
}

class ShapeBar final : public QFrame {
public:
    QVector<QToolButton *> buttons;
    QToolButton *equal,*freehand,*apply;
    QLabel *label;
    explicit ShapeBar(QWidget *parent):QFrame(parent) {
        setObjectName("shapeBar");
        setAccessibleName("Shape Assist");
        setStyleSheet(ui::style(R"(
            QFrame#shapeBar {background:@panel;border:1px solid @line;border-radius:10px;}
            QFrame#shapeBar QLabel {color:@accent;background:transparent;font-weight:600;font-size:12px;}
            QFrame#shapeBar QToolButton {background:@control;color:@text;border:1px solid transparent;
                border-radius:5px;font-size:12px;padding:0;}
            QFrame#shapeBar QToolButton:hover {background:@hover;}
            QFrame#shapeBar QToolButton:checked {background:@selected;border-color:@edge;}
            QFrame#shapeBar QToolButton#shapeApply {color:@well;background:@accent;font-weight:600;}
            QFrame#shapeBar QToolButton#shapeApply:hover {background:@onSelected;}
        )"));
        auto *row=new QHBoxLayout(this);
        row->setContentsMargins(7,6,7,6);
        row->setSpacing(4);
        label=new QLabel;
        label->setAlignment(Qt::AlignCenter);
        label->setFixedWidth(78);
        row->addWidget(label);
        auto button=[row](QString objectName,QString text,QString hint){
            auto *b=new QToolButton;
            b->setObjectName(objectName);
            b->setText(text);
            b->setAccessibleName(text);
            b->setToolTip(hint);
            b->setCursor(Qt::PointingHandCursor);
            b->setFocusPolicy(Qt::NoFocus);
            b->setFixedHeight(38);
            row->addWidget(b);
            return b;
        };
        for (int i=0;i<=int(AssistKind::Ellipse);++i) {
            const auto kind=AssistKind(i);
            const auto text=assistName(kind);
            auto *b=button("shape"+text,text,QString("%1   ·   %2").arg(text).arg(i+1));
            b->setIcon(geometryIcon(kind));b->setIconSize({21,21});
            b->setCheckable(true);
            buttons.append(b);
        }
        equal=button("shapeEqual","Circle","Make both dimensions equal");
        freehand=button("shapeFreehand","Freehand","Restore the original stroke   ·   Esc");
        apply=button("shapeApply","Apply","Keep this shape   ·   Enter");
    }
    void configure(AssistKind kind,int width) {
        const bool compact=width<518,small=width<420;
        label->setVisible(!compact);
        label->setText(assistName(kind));
        for (int i=0;i<buttons.size();++i) {
            auto *b=buttons.at(i);
            b->setFixedWidth(small ? 25 : 32);
            b->setChecked(kind==AssistKind(i));
        }
        const bool ellipse=kind==AssistKind::Ellipse;
        const bool line=kind==AssistKind::Line;
        equal->setVisible(line || ellipse || kind==AssistKind::Rectangle);
        equal->setText(line ? "15°" : small ? "=" : ellipse ? "Circle" : "Square");
        equal->setAccessibleName(line ? "Snap line to 15 degree steps" : ellipse ? "Make circle" : "Make square");
        equal->setToolTip(equal->accessibleName());
        equal->setFixedWidth(small ? 33 : 57);
        apply->setText(small ? "✓" : "Apply");
        freehand->setText(small ? "Free" : "Freehand");
        apply->setFixedWidth(small ? 30 : 56);
        freehand->setFixedWidth(small ? 44 : 74);
        layout()->activate();
        adjustSize();
    }
};
}
void Canvas::positionShapeBar() {
    if (!adjustment || !shapeBar) return;
    auto *bar=static_cast<ShapeBar *>(shapeBar);
    bar->configure(adjustment->kind(),width());
    const auto box=artworkTransform().map(adjustment->path()).boundingRect();
    const int bottom=height()-bar->height()-7;
    const int x=std::clamp(qRound(box.center().x())-bar->width()/2,5,std::max(5,width()-bar->width()-5));
    const int below=qRound(box.bottom())+24,above=qRound(box.top())-bar->height()-24;
    const int y=below<=bottom ? std::max(7,below) : above>=7 ? std::min(bottom,above) :
                box.center().y()<height()/2 ? bottom : 7;
    bar->move(x,y);
}
void Canvas::showShapeBar() {
    if (!shapeBar) {
        auto *bar=new ShapeBar(this);
        shapeBar=bar;
        connect(bar->freehand,&QToolButton::clicked,this,&Canvas::restoreFreehand);
        connect(bar->apply,&QToolButton::clicked,this,&Canvas::applyShape);
        connect(bar->equal,&QToolButton::clicked,this,[this]{
            if (!adjustment || adjustment->dragging()) return;
            bool changed=false;
            if (adjustment->kind()==AssistKind::Line) {
                // Use the same angle constraint as Shift-dragging the end.
                const auto view=artworkTransform();
                const auto end=view.map(adjustment->path().currentPosition());
                if (adjustment->press(end,view)) {
                    changed=adjustment->move(end,view,true);
                    adjustment->release();
                }
            } else changed=adjustment->makeEqual();
            if (changed) {
                updateShape();
                positionShapeBar();
            }
        });
        for (int i=0;i<bar->buttons.size();++i)
            connect(bar->buttons.at(i),&QToolButton::clicked,this,[this,i]{shapeKey(Qt::Key_1+i);});
    }
    positionShapeBar();
    shapeBar->show();
    shapeBar->raise();
}
void Canvas::shapeKey(int key) {
    if (!adjustment) return;
    if (key==Qt::Key_Escape) return restoreFreehand();
    if (key==Qt::Key_Return || key==Qt::Key_Enter) return applyShape();
    if (adjustment->choose(AssistKind(key-Qt::Key_1))) updateShape();
    positionShapeBar();
    setFocus();
}
}
