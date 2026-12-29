#include "figure_panel.h"
#include "pen_value.h"
#include "ui_theme.h"
#include <QtWidgets>

namespace cel {
namespace {
constexpr FigureKind kinds[]={FigureKind::Line,FigureKind::Arc,FigureKind::Rectangle,
    FigureKind::Square,FigureKind::Ellipse,FigureKind::Circle,FigureKind::Triangle,FigureKind::Polygon};

QIcon icon(std::optional<FigureKind> kind={}) {
    QPixmap image(48,48);
    image.setDevicePixelRatio(2.);
    image.fill(Qt::transparent);
    QPainter p(&image);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(QPen(QColor(ui::text),1.65,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));
    if (!kind) {
        p.drawRoundedRect(QRectF(2.5,3,12,12),1.,1.);
        p.setBrush(QColor(ui::panel));
        p.drawEllipse(QPointF(15,15),6.5,6.5);
    } else if (*kind==FigureKind::Arc) {
        p.drawPath(figurePath(*kind,{3,16},{21,16},QPointF(12,7)));
        p.setBrush(QColor(ui::panel));
        for (auto pt:{QPointF(3,16),QPointF(12,7),QPointF(21,16)}) p.drawEllipse(pt,1.65,1.65);
    } else if (*kind==FigureKind::Line) {
        p.drawLine(QPointF(5,19),QPointF(19,5));
        p.setBrush(QColor(ui::text));
        for (auto pt:{QPointF(5,19),QPointF(19,5)}) p.drawEllipse(pt,1.25,1.25);
    } else {
        const bool wide=*kind==FigureKind::Rectangle || *kind==FigureKind::Ellipse;
        p.drawPath(figurePath(*kind,wide ? QPointF(2,6) : QPointF(4,4),
                                   wide ? QPointF(22,18) : QPointF(20,20)));
    }
    p.end();
    return QIcon(image);
}

QString hintFor(FigureKind kind) {
    switch (kind) {
    case FigureKind::Arc:return "Set bend, then Apply";
    case FigureKind::Line:return "Constrain to 45° steps";
    case FigureKind::Ellipse:return "Shift draws a circle";
    case FigureKind::Rectangle:return "Shift draws a square";
    case FigureKind::Triangle:return "Regular draws an equilateral triangle";
    case FigureKind::Polygon:return "Regular keeps all sides equal";
    default:return "Drag from corner to corner";
    }
}
}

QIcon FigurePanel::toolIcon() {return icon();}

FigurePanel::FigurePanel(Canvas &c) : canvas(c) {
    setObjectName("figurePanel");
    auto *stack=new QVBoxLayout(this);
    stack->setContentsMargins(0,0,0,0);
    stack->setSpacing(5);
    auto *tools=new QHBoxLayout;
    tools->setSpacing(3);
    stack->addLayout(tools);
    for (auto k:kinds) {
        auto *b=new QPushButton;
        b->setObjectName("figure"+figureName(k));
        b->setAccessibleName(figureName(k));
        b->setToolTip(figureName(k)+"   ·   "+hintFor(k));
        b->setFocusPolicy(Qt::NoFocus);
        b->setCursor(Qt::PointingHandCursor);
        b->setIcon(icon(k));
        b->setIconSize({21,21});
        b->setCheckable(true);
        b->setFixedHeight(36);
        b->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Fixed);
        b->setStyleSheet(ui::style("QPushButton{padding:0;border:1px solid transparent;background:@bar;border-radius:5px;}"
                                  "QPushButton:hover{background:@hover;}"
                                  "QPushButton:checked{background:@selected;border-color:@edge;}"));
        connect(b,&QPushButton::clicked,this,[this,k]{choose(k);});
        tools->addWidget(b,1);
        buttons.append(b);
    }
    auto *row=new QHBoxLayout;
    row->setSpacing(5);
    stack->addLayout(row);
    name=new QLabel;
    name->setStyleSheet(ui::style("color:@text;font-weight:600;"));
    row->addWidget(name);
    sides=new QSpinBox;
    sides->setObjectName("figureSides");
    sides->setRange(3,32);
    sides->setSuffix(" sides");
    sides->setKeyboardTracking(false);
    sides->setAccessibleName("Polygon sides");
    sides->setToolTip("Tap to enter the number of sides");
    sides->setFixedHeight(38);
    penValue(sides);
    row->addWidget(sides);
    constraint=new QPushButton;
    constraint->setObjectName("figureConstraint");
    constraint->setStyleSheet("QPushButton{padding:2px 5px;}");
    constraint->setCheckable(true);
    constraint->setMinimumHeight(36);
    constraint->setFocusPolicy(Qt::NoFocus);
    row->addWidget(constraint);
    connect(constraint,&QPushButton::clicked,this,[this](bool checked){
        if (canvas.figureKind==FigureKind::Line || canvas.figureKind==FigureKind::Arc)
            canvas.figureAngleSnap=checked;
        else canvas.figureRegular=checked;
    });
    hint=new QLabel;
    hint->setStyleSheet(ui::style("color:@muted;font-size:11px;"));
    hint->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Preferred);
    hint->setAlignment(Qt::AlignRight|Qt::AlignVCenter);
    row->addWidget(hint,1);
    style=new QComboBox;
    style->setObjectName("figureStyle");
    style->setAccessibleName("Shape paint");
    style->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Fixed);
    style->setFixedHeight(36);
    style->setStyleSheet("QComboBox{padding:3px 6px;}");
    style->addItems({"Outline","Fill","Fill + outline"});
    style->setToolTip("Outline or fill uses the primary color. Fill + outline uses the secondary color inside.");
    row->addWidget(style,2);
    connect(sides,&QSpinBox::valueChanged,this,[this](int n){canvas.cancelFigure();canvas.figureSides=n;});
    connect(style,&QComboBox::activated,this,[this](int index){
        canvas.cancelFigure();
        canvas.figureStyle=FigureStyle(index);
        if (selected) selected();
    });
    sync();
}

void FigurePanel::sync() {
    const auto kind=canvas.figureKind;
    for (int i=0;i<buttons.size();++i) buttons[i]->setChecked(kinds[i]==kind);
    const QSignalBlocker block(sides);
    sides->setValue(canvas.figureSides);
    sides->setVisible(kind==FigureKind::Polygon);
    name->setVisible(kind!=FigureKind::Polygon);
    name->setText(figureName(kind));
    name->setToolTip(hintFor(kind));
    const bool line=kind==FigureKind::Line || kind==FigureKind::Arc;
    constraint->setVisible(line || kind==FigureKind::Polygon || kind==FigureKind::Triangle);
    constraint->setText(line ? "Snap 45°" : "Regular");
    constraint->setAccessibleName(line ? "Snap to 45 degree angles" : "Regular polygon");
    constraint->setChecked(line ? canvas.figureAngleSnap : canvas.figureRegular);
    hint->setText(hintFor(kind));
    hint->setVisible(kind==FigureKind::Arc);
    style->setVisible(closedFigure(kind));
    style->setCurrentIndex(int(canvas.figureStyle));
}
void FigurePanel::choose(FigureKind kind) {
    canvas.cancelFigure();
    canvas.figureKind=kind;
    sync();
    if (selected) selected();
}
void FigurePanel::addChoices(QMenu &menu) {
    for (auto k:kinds) {
        auto *action=menu.addAction(icon(k),figureName(k));
        action->setCheckable(true);
        action->setChecked(canvas.figureKind==k);
        connect(action,&QAction::triggered,this,[this,k]{choose(k);});
    }
}
}
