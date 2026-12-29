#include "selection_panel.h"
#include "pen_value.h"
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
QSlider *slider(QVBoxLayout *v,QString id,QString title,int max,QSpinBox *&amount) {
    auto *slider=new QSlider(Qt::Horizontal);
    slider->setObjectName(id);
    slider->setRange(0,max);
    slider->setAccessibleName(title);
    slider->setFocusPolicy(Qt::NoFocus);
    amount=new QSpinBox;
    amount->setObjectName(id+"Value");
    amount->setAccessibleName(title);
    amount->setRange(0,max);
    amount->setButtonSymbols(QAbstractSpinBox::NoButtons);
    amount->setMinimumWidth(52);
    amount->setAlignment(Qt::AlignCenter);
    if (max!=255) amount->setSuffix(" px");
    QObject::connect(amount,&QSpinBox::valueChanged,slider,&QSlider::setValue);
    QObject::connect(slider,&QSlider::valueChanged,amount,&QSpinBox::setValue);
    v->addWidget(penRow(title,amount,slider));
    return slider;
}
}

FillPanel::FillPanel(Canvas &view,Session &s,const QList<QAction *> &vectorActions):canvas(view),session(s) {
    setObjectName("fillTools");
    auto *main=stack(this);
    main->addWidget(raster=new QWidget);
    main->addWidget(vector=new QWidget);
    auto *paths=stack(vector);
    auto *boundaries=row(paths);
    vectorSource=new QComboBox;
    vectorSource->setObjectName("vectorBoundary");
    vectorSource->setAccessibleName("Vector boundaries");
    vectorSource->addItems({"Selected vector","All visible vectors"});
    vectorSource->setToolTip("Use outlines from visible vector layers. The fill stays on the selected vector.");
    vectorSource->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Fixed);
    vectorSource->setMinimumHeight(36);
    boundaries->addWidget(vectorSource,1);
    vectorGap=new QSpinBox;
    vectorGap->setObjectName("vectorCloseGap");
    vectorGap->setAccessibleName("Close vector gaps");
    vectorGap->setRange(0,64);
    vectorGap->setSuffix(" px");
    vectorGap->setKeyboardTracking(false);
    vectorGap->setButtonSymbols(QAbstractSpinBox::NoButtons);
    vectorGap->setToolTip("Bridge openings up to this distance for the fill. Zero only highlights gaps.");
    paths->addWidget(penRow("Close gaps",vectorGap));
    connect(vectorSource,&QComboBox::currentIndexChanged,this,[this](int value){
        canvas.vectorAllLayers=value==1;
        canvas.vectorGaps.clear();
        canvas.update();
    });
    connect(vectorGap,&QSpinBox::valueChanged,this,[this](int gap){canvas.vectorCloseGap=gap;});
    for (auto *command:vectorActions) {
        auto *box=new QCheckBox(command->text());
        box->setChecked(command->isChecked());
        connect(box,&QCheckBox::clicked,command,&QAction::trigger);
        connect(command,&QAction::toggled,box,&QCheckBox::setChecked);
        paths->addWidget(box);
    }
    auto *box=stack(raster);
    box->setSpacing(4);
    auto menu=[box](QString label,QString id){
        auto *line=row(box);
        auto *title=new QLabel(label);title->setFixedWidth(76);
        line->addWidget(title);
        auto *field=new QComboBox;
        field->setAccessibleName(label);
        field->setObjectName(id);
        field->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Fixed);
        field->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
        field->setMinimumHeight(34);
        line->addWidget(field,1);
        return field;
    };
    source=menu("Boundary","fillReference");
    mode=menu("Blend","fillMode");
    mode->addItems({"Paint over","Paint behind","Erase","Automatic"});
    mode->setToolTip("Automatic paints behind an empty region and over existing artwork.");
    auto number=[this](QVBoxLayout *area,QString label,QString id,QString help,int limit,int FillOptions::*property){
        auto *field=new QSpinBox;
        field->setObjectName(id);
        field->setAccessibleName(label);
        field->setToolTip(help);
        field->setRange(0,limit);
        field->setSuffix(" px");
        field->setKeyboardTracking(false);
        field->setButtonSymbols(QAbstractSpinBox::NoButtons);
        field->setAlignment(Qt::AlignCenter);
        area->addWidget(penRow(label,field));
        connect(field,&QSpinBox::valueChanged,this,[this,property](int n){canvas.fillOptions.*property=n;});
        return field;
    };
    gap=number(box,"Close gaps","fillCloseGap","Bridge small gaps in the boundary",16,&FillOptions::closeGap);
    auto *flags=row(box);
    smart=action(flags,"fillSmart","Smart recolor","Preserve opacity when recoloring paint",true);
    antialias=action(flags,"fillAntialias","Anti-alias","Smooth stepped edges",true);
    auto *more=action(flags,"fillMore","More","Expand and soften the fill edge",true);
    more->setFixedWidth(52);
    for (auto *b:{smart,antialias,static_cast<QAbstractButton *>(more)}) b->setMinimumHeight(36);
    auto *extra=new QWidget;
    auto *options=stack(extra);
    options->setSpacing(4);
    expand=number(options,"Expand","fillExpand","Extend paint under the outline",32,&FillOptions::expand);
    feather=number(options,"Soften","fillSoften","Blur edges of the filled region",16,&FillOptions::feather);
    extra->hide();
    box->addWidget(extra);
    connect(more,&QPushButton::toggled,extra,&QWidget::setVisible);
    connect(smart,&QAbstractButton::clicked,this,[this](bool on){canvas.fillOptions.smartRecolor=on;});
    connect(antialias,&QAbstractButton::clicked,this,[this](bool on){canvas.fillOptions.antialias=on;});
    connect(source,&QComboBox::currentIndexChanged,this,[this](int i){
        if (i<0 || i>=references.size()) return;
        auto &o=canvas.fillOptions;
        const auto &choice=references.at(i);
        o.reference=choice.reference;o.rowId=choice.rowId;o.artIndex=choice.artIndex;o.artName=choice.artName;
        source->setToolTip(source->currentText());
    });
    connect(mode,&QComboBox::currentIndexChanged,this,[this](int i){
        if (i<0) return;
        const auto selected=PaintMode(i);
        canvas.fillOptions.mode=selected;
        smart->setEnabled(selected==PaintMode::Front || selected==PaintMode::Automatic);
    });

    retryBar=new QFrame(&canvas);
    retryBar->setAttribute(Qt::WA_NoMousePropagation);
    retryBar->setObjectName("fillRetryBar");
    retryBar->setStyleSheet(ui::style("QFrame#fillRetryBar{background:@panel;border:1px solid @edge;border-radius:7px;}"
                                      "#fillRetryBar QPushButton{padding:0 3px;font-size:11px;}"));
    retryBar->setCursor(Qt::ArrowCursor);
    retryBar->hide();
    auto *bar=new QBoxLayout(QBoxLayout::LeftToRight,retryBar);
    bar->setContentsMargins(5,5,5,5);
    bar->setSpacing(4);
    auto *settings=new QHBoxLayout;
    auto *decide=new QHBoxLayout;
    bar->addLayout(settings);
    bar->addLayout(decide);
    retryBoundary=new QComboBox;
    retryBoundary->setObjectName("retryBoundary");
    retryBoundary->setAccessibleName("Boundary");
    retryBoundary->setToolTip("Boundary layer for this fill");
    retryBoundary->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    retryBoundary->setFixedWidth(120);
    retryGap=new QSpinBox;
    retryGap->setObjectName("retryGap");
    retryGap->setAccessibleName("Close gaps");
    retryGap->setToolTip("Close gaps in pixels");
    retryGap->setFixedWidth(86);
    retryGap->setPrefix("Gap ");
    retryGap->setSuffix(" px");
    retryGap->setButtonSymbols(QAbstractSpinBox::NoButtons);
    retryGap->setRange(0,16);
    retryGap->setKeyboardTracking(false);
    penValue(retryGap);
    retry=new QPushButton("Retry");
    retry->setObjectName("retryFill");
    retry->setMinimumWidth(58);
    auto *dismiss=new QPushButton("Cancel");
    dismiss->setObjectName("retryCancel");
    dismiss->setAccessibleName("Cancel fill retry");
    dismiss->setToolTip("Keep the previous fill");
    dismiss->setMinimumWidth(58);
    settings->addWidget(retryBoundary);
    settings->addWidget(retryGap);
    decide->addWidget(retry);
    decide->addWidget(dismiss);
    for (QWidget *item:QList<QWidget *>{retryBoundary,retryGap,retry,dismiss}) {
        item->setFixedHeight(40);
    }
    connect(retryBoundary,&QComboBox::activated,this,[this]{previewRetry();});
    connect(retryGap,&QSpinBox::valueChanged,this,[this]{previewRetry();});
    connect(retry,&QAbstractButton::clicked,this,[this]{
        if (canvas.retryingFill()) canvas.applyFillRetry();
        else previewRetry();
    });
    connect(dismiss,&QAbstractButton::clicked,this,[this]{
        canvas.cancelFillRetry();
        retryBar->setProperty("dismissedRevision",session.version);
        retryBar->hide();
    });
}

void FillPanel::previewRetry() {
    const int i=retryBoundary->currentIndex();
    if (i<0 || i>=references.size()) return;
    auto settings=canvas.fillOptions;
    const auto &r=references.at(i);
    settings.reference=r.reference;
    settings.rowId=r.rowId;
    settings.artIndex=r.artIndex;
    settings.artName=r.artName;
    settings.closeGap=retryGap->value();
    const bool valid=canvas.previewFillRetry(settings);
    retry->setText(valid?"Apply":"Empty");
    retry->setEnabled(valid);
    retry->setToolTip(valid?"Replace this fill in one Undo step":"This boundary produces no paint at the last seed.");
}

void FillPanel::placeRetry() {
    if (retryBar->isHidden()) return;
    const auto point=canvas.lastFillPoint();
    static_cast<QBoxLayout *>(retryBar->layout())->setDirection(
        canvas.width()<384 ? QBoxLayout::TopToBottom : QBoxLayout::LeftToRight);
    retryBar->adjustSize();
    const int w=retryBar->width(),h=retryBar->height();
    retryBar->move(std::clamp(point.x()-w/2,4,std::max(4,canvas.width()-w-4)),
        std::clamp(point.y()+h+20<canvas.height()?point.y()+16:point.y()-h-16,4,std::max(4,canvas.height()-h-4)));
}

void FillPanel::syncRetry(bool active) {
    if (!active || !canvas.canRetryFill()) {
        canvas.cancelFillRetry();
        retryBar->hide();
        if (!canvas.canRetryFill()) retryBar->setProperty("dismissedRevision",{});
        return;
    }
    if (retryBar->property("dismissedRevision").toULongLong()==session.version) return;
    if (!canvas.retryingFill()) {
        if (!isVisible()) sync();
        const QSignalBlocker stop(retryGap);
        retryBoundary->clear();
        for (int i=0;i<source->count();++i) retryBoundary->addItem(source->itemText(i));
        retryBoundary->setCurrentIndex(source->currentIndex());
        retryGap->setValue(canvas.fillOptions.closeGap);
        retry->setText("Retry");
        retry->setEnabled(true);
        retry->setToolTip("Preview the last fill using current settings");
    }
    retryBar->show();
    retryBar->raise();
    placeRetry();
}

void FillPanel::sync() {
    const bool paths=session.graphicRow().vectorArt.has_value();
    raster->setVisible(!paths);
    vector->setVisible(paths);
    if (paths) {
        vectorSource->setCurrentIndex(canvas.vectorAllLayers?1:0);
        vectorGap->setValue(canvas.vectorCloseGap);
        vectorSource->setEnabled(canvas.vectorRegions);
        vectorGap->setEnabled(canvas.vectorRegions);
        return;
    }
    const auto &opt=canvas.fillOptions;
    const QSignalBlocker lock(source),modeBlock(mode);
    using Ref=FillOptions::Reference;
    QStringList labels;
    references.clear();
    int selected=-1;
    auto add=[&](QString text,Ref ref,int row=0,int index=0,QString name={}) {
        if (opt.reference==ref && opt.rowId==row && opt.artIndex==index && opt.artName==name)
            selected=labels.size();
        labels.append(text);
        references.append(FillOptions{ref,row,index,name});
    };
    add("Selected artwork",Ref::Selected);
    add("All visible layers",Ref::Visible);
    const auto &doc=session.project.doc;
    for (int i=0;i<doc.layers.size();++i) {
        const auto &layer=doc.layers.at(i);
        if (!stackVisible(doc.layers,i) || layer.stack.group || layer.special()) continue;
        const auto *drawing=layer.at(layerFrame(doc,i,session.target.frame));
        if (!drawing) continue;
        const auto prefix=QString("%1 · %2").arg(i+1).arg(layer.name);
        add(prefix,Ref::Row,layer.id);
        for (int j=0;j<drawing->artwork.size();++j) {
            const auto &art=drawing->artwork.at(j);
            if (art.stack.group || !stackVisible(drawing->artwork,j)) continue;
            add(prefix+" / "+art.name,Ref::Artwork,layer.id,j,art.name);
        }
    }
    if (selected<0) {
        selected=labels.size();
        labels.append("Reference unavailable");
        references.append(opt);
    }
    bool rebuild=source->count()!=labels.size();
    for (int i=0;!rebuild && i<labels.size();++i) rebuild=source->itemText(i)!=labels.at(i);
    if (rebuild) {source->clear();source->addItems(labels);}
    source->setCurrentIndex(selected);
    source->setToolTip(source->currentText());
    mode->setCurrentIndex(int(opt.mode));
    gap->setValue(opt.closeGap);expand->setValue(opt.expand);feather->setValue(opt.feather);
    smart->setChecked(opt.smartRecolor);antialias->setChecked(opt.antialias);
    smart->setEnabled(opt.mode==PaintMode::Front || opt.mode==PaintMode::Automatic);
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

    });
    wandFields=new QWidget;
    auto *wand=stack(wandFields);
    v->addWidget(wandFields);
    tolerance=slider(wand,"wandTolerance","Tolerance",255,value);
    connect(tolerance,&QSlider::valueChanged,this,[this](int n){
        canvas.wandOptions.tolerance=n;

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
    setEnabled(!canvas.editingSelection());
    title->setText(name(shape));
    for (int i=0;i<int(modes.size());++i) modes[i]->setChecked(i==int(shape));
    for (int i=0;i<int(operations.size());++i) {
        operations[i]->setChecked(i==int(canvas.selectionOptions.operation));
        operations[i]->setEnabled(!canvas.polygonActive());
    }
    feather->setValue(canvas.selectionOptions.feather);

    wandFields->setVisible(shape==Shape::Wand);
    tolerance->setValue(canvas.wandOptions.tolerance);

    connected->setChecked(canvas.wandOptions.contiguous);
    visible->setChecked(canvas.wandOptions.visible);
    polygonFields->setVisible(shape==Shape::Polygon);
    close->setEnabled(canvas.polygonCorners()>=3);
    remove->setEnabled(canvas.polygonActive());
    inverse->setEnabled(canvas.hasSelection() && !canvas.polygonActive());
    clear->setEnabled(canvas.polygonActive() || canvas.hasSelection());
    clear->setText(canvas.polygonActive() ? "Cancel polygon" : "Deselect");
    if (canvas.editingSelection()) hint->setText("Apply or cancel the change on the canvas.");
    else if (shape==Shape::Wand) hint->setText("Drag left or right to adjust tolerance.");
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
    primary->setMinimumHeight(38);
    secondary->setMinimumHeight(38);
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
        c->setMinimumHeight(36);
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
