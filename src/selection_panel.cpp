#include "selection_panel.h"
#include "ui_theme.h"
#include <QtWidgets>

namespace cel {
namespace {
using Shape=SelectionOptions::Shape;
using Operation=SelectionOptions::Operation;

QVBoxLayout *stack(QWidget *w) {
    auto *v=new QVBoxLayout(w);
    v->setContentsMargins(0,0,0,0);
    v->setSpacing(7);
    return v;
}
QHBoxLayout *row(QVBoxLayout *v) {
    auto *r=new QHBoxLayout;
    r->setSpacing(4);
    v->addLayout(r);
    return r;
}
QLabel *header(QHBoxLayout *r,QString text) {
    auto *label=new QLabel(text);
    label->setStyleSheet(ui::style("font-size:11px;font-weight:600;color:@muted;"));
    r->addWidget(label);
    return label;
}
QPushButton *action(QHBoxLayout *r,QString id,QString text,QString tip,bool toggle=false) {
    auto *b=new QPushButton(text);
    b->setFocusPolicy(Qt::NoFocus);
    b->setCursor(Qt::PointingHandCursor);
    b->setCheckable(toggle);
    b->setObjectName(id);
    b->setToolTip(tip);
    b->setAccessibleName(tip);
    b->setStyleSheet("QPushButton{padding:3px 1px;min-height:19px;font-size:11px;}");
    b->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Fixed);
    r->addWidget(b,1);
    return b;
}
QSlider *slider(QVBoxLayout *v,QString id,QString title,int max,QLabel *&amount) {
    auto *r=row(v);
    auto *label=new QLabel(title);
    label->setFixedWidth(69);
    r->addWidget(label);
    auto *slider=new QSlider(Qt::Horizontal);
    slider->setObjectName(id);
    slider->setRange(0,max);
    slider->setAccessibleName(title);
    slider->setFocusPolicy(Qt::NoFocus);
    r->addWidget(slider,1);
    amount=new QLabel;
    amount->setAlignment(Qt::AlignRight|Qt::AlignVCenter);
    amount->setMinimumWidth(44);
    r->addWidget(amount);
    return slider;
}
}

QString SelectionPanel::name(Shape shape) {
    switch (shape) {
    case Shape::Freehand:return "Freehand lasso";
    case Shape::Rectangle:return "Rectangle";
    case Shape::Ellipse:return "Ellipse";
    case Shape::Polygon:return "Polygonal lasso";
    case Shape::Wand:return "Magic wand";
    }
    return {};
}

QIcon SelectionPanel::icon(Shape shape) {
    QPixmap pix(48,48);
    pix.fill(Qt::transparent);
    QPainter p(&pix);
    p.scale(2,2);
    p.setRenderHint(QPainter::Antialiasing);
    const QColor ink(ui::text);
    p.setPen(QPen(ink,1.6,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));
    switch (shape) {
    case Shape::Freehand: {
        QPainterPath loop({6,15});
        loop.cubicTo(-1,11,5,4,13,4);
        loop.cubicTo(24,4,23,14,14,16);
        loop.cubicTo(8,18,5,14,8,13);
        loop.cubicTo(12,12,11,20,5,21);
        p.drawPath(loop);
        p.drawLine(6,15,9,16);
        break;
    }
    case Shape::Rectangle:
    case Shape::Ellipse:
        p.setPen(QPen(ink,1.6,Qt::DashLine,Qt::FlatCap,Qt::RoundJoin));
        if (shape==Shape::Rectangle) p.drawRoundedRect(QRectF(3,4,18,16),1,1);
        else p.drawEllipse(QRectF(2.5,4.5,19,15));
        break;
    case Shape::Polygon: {
        const QPolygonF corners{{4,9},{15,3},{21,14},{10,21}};
        p.drawPolygon(corners);
        p.setBrush(ink);
        for (auto corner:corners) p.drawEllipse(corner,1.2,1.2);
        break;
    }
    case Shape::Wand:
        p.drawPolygon(QPolygonF{{3,18},{13,8},{16,11},{6,21}});
        p.drawLine(11,10,14,13);
        p.setPen(QPen(ink,1.6,Qt::SolidLine,Qt::RoundCap));
        for (const auto &pt:QList<QPointF>{{18,5},{7,6},{19,16}}) {
            const double radius=pt.x()==18 ? 3. : 1.6;
            p.drawLine(pt-QPointF(0,radius),pt+QPointF(0,radius));
            p.drawLine(pt-QPointF(radius,0),pt+QPointF(radius,0));
        }
        break;
    }
    p.end();
    pix.setDevicePixelRatio(2);
    return QIcon(pix);
}

SelectionPanel::SelectionPanel(Canvas &target):canvas(target) {
    setObjectName("selectionTools");
    auto *v=stack(this);
    auto *top=row(v);
    header(top,"SELECTION");
    top->addStretch();
    title=new QLabel;
    title->setStyleSheet(ui::style("font-weight:600;color:@text;"));
    top->addWidget(title);
    auto *shapes=row(v);
    for (const auto shape:{Shape::Freehand,Shape::Rectangle,Shape::Ellipse,Shape::Polygon,Shape::Wand}) {
        auto *b=action(shapes,"shape"+QString::number(int(shape)),{},name(shape),true);
        modes[int(shape)]=b;
        b->setIcon(icon(shape));
        b->setIconSize({22,22});
        b->setFixedHeight(32);
        connect(b,&QPushButton::clicked,this,[this,shape]{if (choose) choose(shape);});
    }
    auto *ops=row(v);
    const QStringList names={"Replace","Add","Subtract","Intersect"};
    const QStringList hints={"Start a new selection","Add to selection · Shift","Subtract · Option / Alt",
                             "Keep only the overlap · Shift + Option / Alt"};
    for (int i=0;i<4;++i) {
        auto *b=action(ops,"combine"+QString::number(i),names.at(i),hints.at(i),true);
        operations[i]=b;
        connect(b,&QPushButton::clicked,this,[this,i]{
            canvas.selectionOptions.operation=Operation(i);
            sync();
        });
    }
    feather=slider(v,"selectionFeather","Feather",32,featherValue);
    connect(feather,&QSlider::valueChanged,this,[this](int n){
        canvas.selectionOptions.feather=n;
        featherValue->setText(QString::number(n)+" px");
    });
    wandFields=new QWidget;
    auto *wand=stack(wandFields);
    v->addWidget(wandFields);
    tolerance=slider(wand,"wandTolerance","Tolerance",255,value);
    connect(tolerance,&QSlider::valueChanged,this,[this](int n){
        canvas.wandOptions.tolerance=n;
        value->setText(QString::number(n));
    });
    auto *options=row(wand);
    connected=action(options,"wandContiguous","Contiguous","Off selects matching pixels throughout the image",true);
    visible=action(options,"wandVisible","All visible layers","Off samples only the active artwork",true);
    connect(connected,&QAbstractButton::clicked,this,[this](bool on){canvas.wandOptions.contiguous=on;});
    connect(visible,&QAbstractButton::clicked,this,[this](bool on){canvas.wandOptions.visible=on;});
    polygonFields=new QWidget;
    auto *polygon=stack(polygonFields);
    v->addWidget(polygonFields);
    auto *corners=row(polygon);
    remove=action(corners,"removeCorner","Undo point","Remove the last corner · Backspace");
    close=action(corners,"closePolygon","Close polygon","Finish the selection · Return");
    connect(remove,&QAbstractButton::clicked,this,[this]{canvas.removeCorner();});
    connect(close,&QAbstractButton::clicked,this,[this]{canvas.closePolygon();});
    hint=new QLabel;
    hint->setStyleSheet(ui::style("font-size:11px;color:@muted;"));
    hint->setWordWrap(true);
    v->addWidget(hint);
    auto *commands=row(v);
    inverse=action(commands,"invertRegion","Invert","Invert pixel selection");
    clear=action(commands,"clearRegion","Deselect","Remove the selection");
    connect(inverse,&QAbstractButton::clicked,this,[this]{if (invert) invert();});
    connect(clear,&QAbstractButton::clicked,this,[this]{
        if (canvas.polygonActive()) {canvas.finish();canvas.changed();}
        else if (deselect) deselect();
    });
    sync();
}

void SelectionPanel::sync() {
    const auto shape=canvas.selectionOptions.shape;
    title->setText(name(shape));
    for (int i=0;i<int(modes.size());++i) modes[i]->setChecked(i==int(shape));
    for (int i=0;i<int(operations.size());++i) {
        operations[i]->setChecked(i==int(canvas.selectionOptions.operation));
        operations[i]->setEnabled(!canvas.polygonActive());
    }
    feather->setValue(canvas.selectionOptions.feather);
    featherValue->setText(QString::number(feather->value())+" px");
    wandFields->setVisible(shape==Shape::Wand);
    tolerance->setValue(canvas.wandOptions.tolerance);
    value->setText(QString::number(tolerance->value()));
    connected->setChecked(canvas.wandOptions.contiguous);
    visible->setChecked(canvas.wandOptions.visible);
    polygonFields->setVisible(shape==Shape::Polygon);
    close->setEnabled(canvas.polygonCorners()>=3);
    remove->setEnabled(canvas.polygonActive());
    inverse->setEnabled(canvas.hasSelection() && !canvas.polygonActive());
    clear->setEnabled(canvas.polygonActive() || canvas.hasSelection());
    clear->setText(canvas.polygonActive() ? "Cancel polygon" : "Deselect");
    if (shape==Shape::Wand) hint->setText("Drag left or right to adjust tolerance.");
    else if (shape==Shape::Polygon) hint->setText(canvas.polygonActive() ?
        QString("%1 points  ·  Double-click to finish  ·  Esc cancels").arg(canvas.polygonCorners()) :
        "Click to place corners. Click the first to close.");
    else if (shape==Shape::Freehand) hint->setText("Draw a loop. Release to close it.");
    else hint->setText("Drag from one corner to the opposite corner.");
}

PickerPanel::PickerPanel(Canvas &target):canvas(target) {
    setObjectName("pickerTools");
    auto *v=stack(this);
    header(row(v),"COLOR PICKER");
    auto *inks=row(v);
    primary=action(inks,"pickPrimary","Primary","Set primary ink",true);
    secondary=action(inks,"pickSecondary","Secondary","Set secondary ink · Shift",true);
    connect(primary,&QAbstractButton::clicked,this,[this]{canvas.pickerSecondary=false;sync();});
    connect(secondary,&QAbstractButton::clicked,this,[this]{canvas.pickerSecondary=true;sync();});
    auto combo=[&](QString id,QString name,QStringList options){
        auto *r=row(v);
        auto *label=new QLabel(name);
        label->setFixedWidth(64);
        r->addWidget(label);
        auto *c=new QComboBox;
        c->setObjectName(id);
        c->setAccessibleName(name);
        c->addItems(options);
        c->setFocusPolicy(Qt::NoFocus);
        r->addWidget(c,1);
        return c;
    };
    source=combo("pickerSource","Source",{"All visible layers","Active artwork"});
    sizeBox=combo("pickerRadius","Sample",{"Single pixel","3 × 3 average","5 × 5 average"});
    connect(source,&QComboBox::activated,this,[this](int n){canvas.pickerVisible=n==0;});
    connect(sizeBox,&QComboBox::activated,this,[this](int n){canvas.pickerRadius=n;});
    sync();
}
void PickerPanel::sync() {
    primary->setChecked(!canvas.pickerSecondary);
    secondary->setChecked(canvas.pickerSecondary);
    source->setCurrentIndex(canvas.pickerVisible ? 0 : 1);
    sizeBox->setCurrentIndex(canvas.pickerRadius);
}
}
