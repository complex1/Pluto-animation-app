#include "pen_value.h"
#include "ruler_bar.h"
#include "ui_theme.h"
#include "workspace_icons.h"
#include <QtWidgets>
#include <cmath>
#include <numbers>

namespace cel {
QString RulerBar::name(RulerKind kind) {
    switch (kind) {
    case RulerKind::Straight:return "Straight";
    case RulerKind::Curve:return "Curve";
    case RulerKind::Ellipse:return "Ellipse";
    case RulerKind::Parallel:return "Parallel";
    case RulerKind::Rectangle:return "Rectangle";
    case RulerKind::Measure:return "Measure";
    }
    return {};
}

QIcon RulerBar::icon(RulerKind kind) {
    QPixmap image(48,48);
    image.fill(Qt::transparent);
    QPainter p(&image);
    p.scale(2,2);
    p.setRenderHint(QPainter::Antialiasing);
    const QColor stroke(ui::text),nodeColor(ui::muted);
    p.setPen(QPen(stroke,1.55,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));
    auto point=[&](int x,int y){p.setPen(Qt::NoPen);p.setBrush(nodeColor);p.drawEllipse(QPointF(x,y),2.,2.);};
    switch (kind) {
    case RulerKind::Straight:
        p.translate(12,12);
        p.rotate(-38);
        p.drawRoundedRect(QRectF(-10,-4,20,8),.8,.8);
        for (int i=-2;i<=2;++i) p.drawLine(i*3,-4,i*3,i%2?-2:-1);
        break;
    case RulerKind::Curve:{
        QPainterPath path({3,19});
        path.quadTo(4,2,21,5);
        p.drawPath(path);
        point(3,19);point(21,5);
        break;
    }
    case RulerKind::Rectangle:
        p.drawRect(QRectF(3,6,18,12));
        point(21,12);point(12,6);
        break;
    case RulerKind::Ellipse:
        p.translate(12,12);p.rotate(-30);
        p.drawEllipse(QRectF(-10,-6,20,12));
        point(10,0);point(0,-6);
        break;
    case RulerKind::Parallel:
        for (int i=0;i<3;++i) p.drawLine(3,12+i*4,21,4+i*4);
        break;
    case RulerKind::Measure:
        p.drawLine(3,18,20,6);
        p.drawLine(3,18,21,18);
        p.drawArc( -6,9,18,18,0,35*16);
        point(3,18);point(20,6);
        break;
    }
    p.end();
    image.setDevicePixelRatio(2);
    return QIcon(image);
}

RulerBar::RulerBar(Session &session,Canvas &surface) : s(session),canvas(surface) {
    setObjectName("rulerBar");
    setAttribute(Qt::WA_StyledBackground);
    setFixedHeight(39);
    setStyleSheet(ui::style(R"(
        QWidget#rulerBar{background:@panel;border-bottom:1px solid @line;}
        QWidget#rulerBar QPushButton{padding:3px 6px;min-height:21px;border-radius:5px;}
        QWidget#rulerBar QPushButton:checked{background:@selected;border:1px solid @edge;color:@onSelected;}
        QWidget#rulerBar QPushButton:hover{background:@hover;}
        QWidget#rulerBar QPushButton:disabled{color:@dim;}
        QWidget#rulerBar QComboBox{background:@well;padding-left:7px;}
    )"));
    auto *row=new QHBoxLayout(this);
    row->setContentsMargins(10,4,10,4);row->setSpacing(4);
    auto button=[&](QString id,QString label,QString hint,bool toggle=false) {
        auto *b=new QPushButton(label);
        b->setObjectName(id);b->setAccessibleName(hint);
        b->setCheckable(toggle);
        b->setCursor(Qt::PointingHandCursor);b->setFocusPolicy(Qt::TabFocus);
        b->setSizePolicy(QSizePolicy::Minimum,QSizePolicy::Fixed);
        b->setToolTip(hint);
        row->addWidget(b);
        return b;
    };
    auto rule=[&]{
        auto *line=new QFrame;line->setFixedSize(1,21);
        line->setStyleSheet(ui::style("background:@line;"));
        row->addSpacing(3);row->addWidget(line);row->addSpacing(3);
    };
    auto *label=new QLabel;
    label->setObjectName("addCaption");
    label->setPixmap(workspaceIcon(Glyph::Plus,QColor(ui::muted)).pixmap(14,14));
    label->setAccessibleName("Add ruler");
    label->setToolTip("Choose an icon to add a ruler");
    row->addWidget(label);
    const QStringList hints{"Straight ruler","Curved ruler","Elliptical ruler","Parallel ruler","Measure distance and angle","Rectangular ruler"};
    for (int i=0;i<hints.size();++i) {
        const auto kind=RulerKind(i);
        auto *b=button("add"+name(kind),"",hints[i]);
        b->setFixedSize(34,30);b->setIcon(icon(kind));b->setIconSize({22,22});
        b->setStyleSheet("padding:1px;");
        add.append(b);
        connect(b,&QPushButton::clicked,this,[this,kind]{create(kind);});
    }
    rule();
    list=new QComboBox;
    list->setObjectName("rulerList");list->setAccessibleName("Active ruler");
    list->setMinimumWidth(104);list->setMaximumWidth(155);
    list->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Fixed);
    list->setPlaceholderText("No rulers");
    list->setToolTip("Choose a ruler, including hidden rulers");
    row->addWidget(list,1);
    show=button("rulerVisible","","Show this ruler and its handles",true);
    snap=button("rulerSnap","","Constrain strokes near this ruler. Parallel rulers work anywhere.",true);
    dimensions=button("rulerDimensions","","Set position, length, angle and shape");
    erase=button("removeRuler","","Remove the selected ruler");
    iconButton(show,Glyph::Eye);
    iconButton(snap,Glyph::Magnet);
    auto *angleSnap=button("rulerAngleSnap","15°","Snap ruler rotation to 15 degree steps",true);
    connect(angleSnap,&QPushButton::toggled,this,[this](bool on){canvas.angleSnapRuler=on;});
    iconButton(dimensions,Glyph::Sliders);
    iconButton(erase,Glyph::Trash);
    rule();
    edit=button("rulerEdit","","Move and rotate rulers. Drag in empty space to place the selected ruler.",true);
    draw=button("rulerDraw","","Draw along the rulers with the brush",true);
    iconButton(edit,Glyph::Move);
    iconButton(draw,Glyph::Pen);
    row->addStretch(1);
    guides=button("quickGuides","Guides","Drawing guides and fisheye perspective");
    guides->setIcon(workspaceIcon(Glyph::Grid));
    symmetry=button("quickSymmetry","","Symmetry settings");
    iconButton(symmetry,Glyph::Symmetry);
    auto *close=button("closeRulers","","Close the ruler toolbar and return to drawing");
    iconButton(close,Glyph::Close);
    connect(list,&QComboBox::activated,this,[this](int i){
        if (resolveTransform && !resolveTransform()) return;
        canvas.selectRuler(i);
        editing(true);
    });
    connect(show,&QPushButton::clicked,this,[this](bool on){change([on](Ruler &r){r.visible=on;});});
    connect(snap,&QPushButton::clicked,this,[this](bool on){change([on](Ruler &r){r.assist=on;});});
    connect(erase,&QPushButton::clicked,this,[this]{
        if (resolveTransform && !resolveTransform()) return;
        canvas.removeRuler();sync();canvas.setFocus();
    });
    connect(edit,&QPushButton::clicked,this,[this]{editing(true);});
    connect(draw,&QPushButton::clicked,this,[this]{editing(false);});
    connect(dimensions,&QPushButton::clicked,this,[this]{properties();});
    connect(guides,&QPushButton::clicked,this,[this]{if (openGuides) openGuides();});
    connect(symmetry,&QPushButton::clicked,this,[this]{if (openSymmetry) openSymmetry();});
    connect(close,&QPushButton::clicked,this,[this]{if (closeBar) closeBar();});
    sync();
}

void RulerBar::resizeEvent(QResizeEvent *event) {
    QWidget::resizeEvent(event);
    const bool small=width()<870;
    findChild<QLabel *>("addCaption")->setVisible(!small);
    layout()->setSpacing(small?2:4);
    for (auto *b:add) b->setFixedWidth(small?29:34);
}
void RulerBar::editing(bool enabled) {
    if (resolveTransform && !resolveTransform()) return;
    if (prepare) prepare();
    canvas.setRulerMode(enabled && canvas.activeRuler()>=0);
    canvas.setFocus();
    if (canvas.changed) canvas.changed();
    sync();
}
void RulerBar::create(RulerKind kind) {
    if (resolveTransform && !resolveTransform()) return;
    if (prepare) prepare();
    canvas.addRuler(kind);
    canvas.setFocus();
    sync();
}
void RulerBar::change(std::function<void(Ruler &)> fn) {
    if (canvas.activeRuler()<0) return;
    if (resolveTransform && !resolveTransform()) return;
    canvas.finish();
    DrawingTools tools=s.project.doc;
    fn(tools.rulers[canvas.activeRuler()]);
    canvas.commitTools(std::move(tools));
    canvas.setFocus();
    sync();
}

void RulerBar::sync() {
    const auto &doc=s.project.doc;
    const int i=canvas.activeRuler();
    const bool adjustable=i>=0 && !canvas.cameraPreview && !canvas.playing;
    if (formPanel && (i!=formIndex || !adjustable || formVersion!=s.version)) dismiss();
    const bool shown=i>=0 && doc.rulers[i].visible;
    const bool snapping=i>=0 && doc.rulers[i].kind!=RulerKind::Measure;
    for (auto *b:add) b->setEnabled(doc.rulers.size()<MaxRulers && !canvas.playing);
    while (list->count()>doc.rulers.size()) list->removeItem(list->count()-1);
    for (int n=0;n<doc.rulers.size();++n) {
        const auto &r=doc.rulers[n];
        auto text=QString("%1  %2").arg(n+1).arg(name(r.kind));
        if (!r.visible) text+="  ·  Hidden";
        if (n>=list->count()) list->addItem(text);
        else if (list->itemText(n)!=text) list->setItemText(n,text);
    }
    list->setCurrentIndex(i);
    for (auto *b:{edit,erase,dimensions,show}) b->setEnabled(adjustable);
    list->setEnabled(adjustable);
    edit->setChecked(adjustable && canvas.editingRulers());
    draw->setChecked(!canvas.editingRulers());
    show->setChecked(shown);
    show->setIcon(workspaceIcon(shown?Glyph::Eye:Glyph::EyeOff));
    snap->setEnabled(adjustable && shown && snapping);
    snap->setChecked(shown && snapping && doc.rulers[i].assist);
    guides->setText(doc.guide.mode==GuideMode::Fisheye ? "Fisheye" : "Guides");
    auto tint=[](QPushButton *button,bool enabled) {
        static const auto enabledCss=ui::style("color:@accent;");
        const auto css=enabled ? enabledCss : QString();
        if (button->styleSheet()!=css) button->setStyleSheet(css);
    };
    tint(guides,doc.guide.visible || doc.guide.assist);
    symmetry->setIcon(workspaceIcon(Glyph::Symmetry,QColor(doc.symmetry.enabled?ui::accent:ui::text)));
}

void RulerBar::dismiss() {
    if (!formPanel) return;
    formPanel->hide();
    formPanel->deleteLater();
    formPanel=nullptr;
    canvas.rulerPreview.reset();
    canvas.update();
}

void RulerBar::properties() {
    if (formPanel) {dismiss();return;}
    if (canvas.activeRuler()<0) return;
    if (resolveTransform && !resolveTransform()) return;
    canvas.finish();
    const Ruler original=s.project.doc.rulers[canvas.activeRuler()];
    const bool ellipse=original.kind==RulerKind::Ellipse || original.kind==RulerKind::Rectangle,curve=original.kind==RulerKind::Curve;
    formVersion=s.version;
    formIndex=canvas.activeRuler();
    auto *panel=new QFrame(&canvas);
    formPanel=panel;
    panel->setObjectName("rulerSettings");
    panel->setAccessibleName(name(original.kind)+" ruler");
    panel->setStyleSheet(ui::style("#rulerSettings{background:@panel;border:1px solid @edge;border-radius:7px;}"));
    auto *form=new QFormLayout(panel);
    form->setContentsMargins(10,8,10,8);form->setVerticalSpacing(4);
    form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    auto *title=new QLabel(name(original.kind)+"  ·  "+(ellipse?"Center and radii":"Position and angle"));
    title->setStyleSheet(ui::style("font-size:16px;color:@text;font-weight:600;"));
    form->addRow(title);
    auto field=[&](QString id,QString caption,double value,double lo=-1000000.,double hi=1000000.,QString suffix=" px"){
        auto *box=new QDoubleSpinBox;
        box->setObjectName(id);box->setDecimals(3);box->setRange(lo,hi);
        box->setSuffix(suffix);box->setValue(value);box->setKeyboardTracking(true);
        box->setAccessibleName(caption);penValue(box);
        form->addRow(caption,box);
        return box;
    };
    const double base=QLineF(original.a,original.b).length();
    const auto dir=(original.b-original.a)/base;
    const double degrees=std::fmod(360.-QLineF(original.a,original.b).angle(),360.);
    auto *x=field("rulerX",ellipse?"Center X":"Start X",original.a.x());
    auto *y=field("rulerY",ellipse?"Center Y":"Start Y",original.a.y());
    auto *size=field("rulerLength",ellipse?"First radius":curve?"Chord length":"Length",base,.001,3000000.);
    auto *angle=field("rulerAngle","Clockwise angle",degrees,-360,360,"°");
    const double minor=QPointF::dotProduct(original.c-original.a,QPointF(-dir.y(),dir.x()));
    auto *radius=ellipse ? field("rulerRadius","Second radius",std::abs(minor),.001,3000000.) : nullptr;
    const double along=QPointF::dotProduct(original.c-original.a,dir);
    auto *control=curve ? field("rulerControl","Control along chord",along) : nullptr;
    auto *bend=curve ? field("rulerBend","Control offset",minor) : nullptr;
    auto *note=new QLabel;
    note->setStyleSheet(ui::style("color:@accent;"));
    form->addRow(note);
    auto *buttons=new QDialogButtonBox(QDialogButtonBox::Apply|QDialogButtonBox::Cancel);
    auto *apply=buttons->button(QDialogButtonBox::Apply);
    apply->setObjectName("accent");apply->setDefault(true);
    form->addRow(buttons);
    // Avoid rounding untouched coordinates or dirtying a project on Apply.
    const auto fields=panel->findChildren<QDoubleSpinBox *>();
    QList<double> previous;
    for (auto *box:fields) previous<<box->value();
    auto refresh=[=,this]{
        if (formPanel!=panel) return;
        auto result=original;
        const auto radians=angle->value()*std::numbers::pi/180;
        const QPointF axis(std::cos(radians),std::sin(radians)),perp(-axis.y(),axis.x());
        result.a={x->value(),y->value()};
        result.b=result.a+size->value()*axis;
        if (ellipse) result.c=result.a+perp*std::copysign(radius->value(),minor);
        else if (curve) result.c=result.a+axis*control->value()+perp*bend->value();
        else result.c=(result.a+result.b)*.5;
        const bool valid=validRuler(result);
        apply->setEnabled(valid);
        if (valid) {canvas.rulerPreview=result;canvas.update();}
        note->setText(valid?QString("End     %1, %2 px").arg(result.b.x(),0,'f',2).arg(result.b.y(),0,'f',2):
                      "Choose coordinates within the ruler limits.");
    };
    for (auto *box:fields)
        connect(box,&QDoubleSpinBox::valueChanged,panel,refresh);
    connect(apply,&QPushButton::clicked,panel,[=,this]{
        if (formPanel!=panel) return;
        const auto draft=canvas.rulerPreview;
        const bool current=formVersion==s.version && formIndex==canvas.activeRuler();
        bool modified=false;
        for (int i=0;i<fields.size();++i) modified|=fields[i]->value()!=previous[i];
        dismiss();
        if (current && draft && modified) change([&](Ruler &r){r=*draft;});
    });
    auto *cancel=buttons->button(QDialogButtonBox::Cancel);
    cancel->setObjectName("rulerCancel");
    connect(cancel,&QPushButton::clicked,this,&RulerBar::dismiss);
    (new QShortcut(QKeySequence(Qt::Key_Escape),panel,cancel,&QPushButton::click))->setContext(Qt::WidgetWithChildrenShortcut);
    (new QShortcut(QKeySequence(Qt::Key_Return),panel,apply,&QPushButton::click))->setContext(Qt::WidgetWithChildrenShortcut);
    refresh();
    panel->adjustSize();
    const auto anchor=canvas.sceneTransform().map((original.a+original.b)/2);
    const int left=qRound(anchor.x())+(anchor.x()>canvas.width()/2?-panel->width()-28:28);
    panel->move(std::clamp(left,4,std::max(4,canvas.width()-panel->width()-4)),
                std::clamp(qRound(anchor.y())-panel->height()/2,4,std::max(4,canvas.height()-panel->height()-4)));
    panel->show();panel->raise();x->setFocus();
}
} // namespace cel
