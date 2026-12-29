#include "liquify_controls.h"
#include "pen_value.h"
#include "ui_theme.h"
#include "workspace_icons.h"
#include <QtWidgets>
#include <algorithm>
#include <array>

namespace cel {
namespace {
using Mode=LiquifyMode;
struct ModeInfo {
    Mode mode;
    const char *id,*label,*hint;
};
constexpr std::array<ModeInfo,6> tools{{
    {Mode::Push,"Push","Push","Drag to move pixels along the stroke"},
    {Mode::Clockwise,"Clockwise","Twirl CW","Hold to turn pixels clockwise"},
    {Mode::Counterclockwise,"Counterclockwise","Twirl CCW","Hold to turn pixels counterclockwise"},
    {Mode::Pinch,"Pinch","Pinch","Pull pixels toward the center of the brush"},
    {Mode::Expand,"Expand","Expand","Spread pixels away from the center of the brush"},
    {Mode::Reconstruct,"Reconstruct","Reconstruct","Brush over a change to restore the original shape"}
}};

void drawMode(QPainter &p,Mode mode,QColor color) {
    p.setPen(QPen(color,1.8,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));
    auto arrow=[&](QPointF a,QPointF b,double length=3.4){
        const QPointF u=(b-a)*(length/QLineF(a,b).length()),v(-u.y(),u.x());
        p.drawLine(a,b);
        p.drawPolyline(QPolygonF{b-u+v,b,b-u-v});
    };
    switch (mode) {
    case Mode::Push:
        for (int x : {-10,-5}) {
            QPainterPath bend(QPointF(x,-10));
            bend.cubicTo(x,-4,x+6,-6,x+6,0);
            bend.cubicTo(x+6,6,x,4,x,10);
            p.drawPath(bend);
        }
        arrow({4,0},{11,0});
        break;
    case Mode::Clockwise:
    case Mode::Counterclockwise: {
        if (mode==Mode::Clockwise) p.scale(-1,1);
        QPainterPath swirl(QPointF(1,-1));
        swirl.cubicTo(-4,-5,-7,5,0,5);
        swirl.cubicTo(10,5,10,-10,0,-10);
        swirl.cubicTo(-12,-10,-15,10,1,10);
        p.drawPath(swirl);
        arrow({1,10},{6,9});
        break;
    }
    case Mode::Pinch:
    case Mode::Expand:
        for (int i=0;i<4;++i) {
            if (mode==Mode::Pinch) arrow({9,9},{3,3},2.9);
            else arrow({3,3},{9,9},2.9);
            p.rotate(90);
        }
        break;
    case Mode::Reconstruct:
        p.drawArc(QRectF(-10,-10,20,20),-48*16,269*16);
        arrow({-9.9,2},{-7,7.5});
        p.drawPolyline(QPolygonF{{-4,0},{-1,3},{5,-3}});
        break;
    }
}

class ModeButton final : public QPushButton {
    const Mode mode;
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        QStyleOptionButton option;
        initStyleOption(&option);
        option.text.clear();
        style()->drawControl(QStyle::CE_PushButton,&option,&p,this);
        p.setRenderHint(QPainter::Antialiasing);
        if (!isEnabled()) p.setOpacity(.45);
        p.save();
        p.translate(width()*.5,20.);
        drawMode(p,mode,QColor(isChecked()?ui::accent:ui::muted));
        p.restore();
        p.setPen(QColor(isChecked()?ui::onSelected:ui::text));
        p.drawText(rect().adjusted(1,33,-1,-3),Qt::AlignCenter,text());
    }
public:
    explicit ModeButton(const ModeInfo &tool):QPushButton(tool.label),mode(tool.mode) {
        setObjectName("liquify"+QString(tool.id));
        setAccessibleName(mode==Mode::Clockwise?"Twirl clockwise":
                          mode==Mode::Counterclockwise?"Twirl counterclockwise":tool.label);
        setToolTip(tool.hint);
        setCheckable(true);
        setAutoDefault(false);
        setFocusPolicy(Qt::TabFocus);
        setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Fixed);
        setStyleSheet(ui::style("QPushButton{padding:0;font-size:11px;min-height:56px;max-height:56px;}"
                      "QPushButton:focus{border-color:@accent;}"));
        setCursor(Qt::PointingHandCursor);
    }
};

QLabel *label(QString name,QString style={}) {
    auto *w=new QLabel;
    w->setObjectName("liquify"+name);
    w->setTextFormat(Qt::PlainText);
    w->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Preferred);
    if (!style.isEmpty()) w->setStyleSheet(ui::style(style));
    return w;
}

QPushButton *action(QHBoxLayout *row,QString id,Glyph icon,QString name,QString hint) {
    auto *b=new QPushButton(workspaceIcon(icon),name);
    b->setObjectName("liquify"+id);
    b->setAccessibleName(name);
    b->setToolTip(hint);
    b->setAutoDefault(false);
    b->setFocusPolicy(Qt::TabFocus);
    b->setCursor(Qt::PointingHandCursor);
    b->setStyleSheet(ui::style("QPushButton:pressed{background:@selected;border-color:@edge;}"
                     "QPushButton:focus{border-color:@accent;}"));
    row->addWidget(b);
    return b;
}
}

LiquifyControls::LiquifyControls(QWidget *parent):QWidget(parent) {
    setObjectName("liquifyControls");
    setAccessibleName("Liquify settings");
    auto *root=new QVBoxLayout(this);
    root->setContentsMargins(10,5,10,10);
    root->setSpacing(7);
    auto *header=new QHBoxLayout;
    root->addLayout(header);
    auto *title=new QLabel("LIQUIFY");
    title->setStyleSheet(ui::style("font-size:11px;font-weight:600;color:@muted;"));
    header->addWidget(title,1);
    gridButton=new QPushButton;
    gridButton->setObjectName("liquifyGrid");
    iconButton(gridButton,Glyph::Grid,"Show Liquify reference grid",27);
    gridButton->setCheckable(true);
    header->addWidget(gridButton);
    auto *close=new QPushButton;
    close->setObjectName("liquifyClose");
    iconButton(close,Glyph::Close,"Close Liquify",27);
    header->addWidget(close);
    connect(close,&QPushButton::clicked,this,[this]{if (closeRequested) closeRequested();});
    auto refresh=[this]{if (changedSettings) changedSettings();};
    connect(gridButton,&QPushButton::toggled,this,refresh);

    auto *target=new QVBoxLayout;
    root->addLayout(target);
    target->setSpacing(3);
    layer=label("Target","font-weight:600;");
    frames=label("Range","font-size:11px;color:@accent;");
    target->addWidget(layer);
    target->addWidget(frames);
    split=new QPushButton(workspaceIcon(Glyph::Split),"Split here");
    split->setObjectName("liquifySplit");
    split->setToolTip("Start a new drawing here and keep the earlier frames untouched");
    split->hide();
    target->addWidget(split);
    connect(split,&QPushButton::clicked,this,[this]{if (splitRequested) splitRequested();});
    message=label("Warning","color:@playhead;");
    message->setWordWrap(true);
    root->addWidget(message);

    auto *scroll=new QScrollArea;
    scroll->setStyleSheet(ui::style(R"(
        QScrollBar:vertical{width:7px;background:@panel;}
        QScrollBar::handle:vertical{background:@hover;border-radius:3px;min-height:24px;}
        QScrollBar::add-line:vertical,QScrollBar::sub-line:vertical{height:0;}
    )"));
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    root->addWidget(scroll,1);
    brush=new QWidget;
    scroll->setWidget(brush);
    auto *stack=new QVBoxLayout(brush);
    stack->setContentsMargins(0,5,3,5);
    stack->setSpacing(13);
    auto *buttons=new QGridLayout;
    buttons->setSpacing(6);
    stack->addLayout(buttons);
    modes=new QButtonGroup(this);
    for (const auto &tool:tools) {
        auto *b=new ModeButton(tool);
        const int i=int(tool.mode);
        modes->addButton(b,i);
        buttons->addWidget(b,i/3,i%3);
    }
    const LiquifySettings defaults;
    modes->button(int(defaults.mode))->setChecked(true);
    connect(modes,&QButtonGroup::idClicked,this,refresh);

    auto *parameters=new QVBoxLayout;
    stack->addLayout(parameters);
    parameters->setSpacing(7);
    auto parameter=[&](int row,QString name,int low,int high,double initial,QString tip) {
        auto *slider=new QSlider(Qt::Horizontal);
        auto *field=new QSpinBox;
        const auto id="liquify"+name;
        slider->setObjectName(id+"Slider");
        slider->setAccessibleName(name);
        slider->setToolTip(tip);
        slider->setRange(low,high);
        field->setObjectName(id);
        const auto label=row==1 ? QString("Strength") : name;
        field->setAccessibleName(label);
        field->setToolTip(tip);
        field->setRange(low,high);
        field->setSuffix(name=="Size"?" px":"%");
        field->setAlignment(Qt::AlignRight);
        field->setButtonSymbols(QSpinBox::NoButtons);
        field->setKeyboardTracking(false);
        parameters->addWidget(penRow(label,field,slider,row==0));
        penPreview(field,[this,row,refresh](double value){
            previewBrush=settings();
            if (row==0) previewBrush->diameter=value;
            if (row==1) previewBrush->intensity=value;
            if (row==2) previewBrush->hardness=value;
            refresh();
        },[this,refresh]{previewBrush.reset();refresh();});
        connect(slider,&QSlider::valueChanged,field,&QSpinBox::setValue);
        connect(field,&QSpinBox::valueChanged,slider,&QSlider::setValue);
        field->setValue(qRound(initial));
        connect(field,&QSpinBox::valueChanged,this,refresh);
        return field;
    };
    diameter=parameter(0,"Size",4,1024,defaults.diameter,"Brush diameter in drawing pixels. Resize with [ and ].");
    intensity=parameter(1,"Intensity",0,100,defaults.intensity,"Strength of each pass");
    hardness=parameter(2,"Hardness",0,100,defaults.hardness,"How far full strength extends toward the brush edge");
    pressure=new QCheckBox("Pen pressure");
    pressure->setObjectName("liquifyPressure");
    pressure->setToolTip("Use pen pressure to control intensity");
    pressure->setChecked(true);
    stack->addWidget(pressure);
    connect(pressure,&QCheckBox::toggled,this,refresh);

    auto *method=new QHBoxLayout;
    stack->addLayout(method);
    method->addWidget(new QLabel("Sampling"));
    sampling=new QComboBox;
    sampling->setObjectName("liquifyFilter");
    sampling->setAccessibleName("Interpolation");
    sampling->setToolTip("Interpolation used when sampling the original artwork");
    sampling->addItems({"Nearest neighbor","Bilinear","Bicubic"});
    sampling->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Fixed);
    setFilter(LiquifyFilter::Bilinear);
    method->addWidget(sampling,1);
    connect(sampling,&QComboBox::currentIndexChanged,this,[this](int i){
        if (i>=0 && filterChanged) filterChanged(LiquifyFilter(i));
    });
    stack->addStretch();

    auto *footer=new QHBoxLayout;
    root->addLayout(footer);
    original=action(footer,"Original",Glyph::Eye,"Hold to compare","Hold to show original artwork");
    footer->setStretchFactor(original,1);
    reset=action(footer,"Reset",Glyph::Reset,"Reset","Restore the original pixels for this drawing");
    cancel=action(footer,"Cancel",Glyph::Close,"Cancel stroke","Discard the pending Liquify stroke");
    connect(cancel,&QPushButton::clicked,this,[this]{if (cancelRequested) cancelRequested();});
    connect(original,&QPushButton::pressed,this,[this]{if (compare) compare(true);});
    connect(original,&QPushButton::released,this,[this]{if (compare) compare(false);});
    connect(reset,&QPushButton::clicked,this,[this]{if (resetRequested) resetRequested();});
    sync({},{},{},false,false,false);
}

LiquifySettings LiquifyControls::settings() const {
    return {LiquifyMode(modes->checkedId()),double(diameter->value()),
            double(intensity->value()),double(hardness->value())};
}
bool LiquifyControls::usePressure() const {return pressure->isChecked();}
bool LiquifyControls::grid() const {return gridButton->isChecked();}
LiquifyFilter LiquifyControls::filter() const {return LiquifyFilter(sampling->currentIndex());}
void LiquifyControls::setFilter(LiquifyFilter value) {
    const QSignalBlocker guard(sampling);
    sampling->setCurrentIndex(int(value));
}
void LiquifyControls::resizeBrush(int direction) {
    if (diameter->isEnabled())
        diameter->setValue(diameter->value()+direction*std::max(1,diameter->value()/10));
}

void LiquifyControls::setSplitFrame(int frame) {
    split->setVisible(frame>0);
    if (frame>0) split->setText(QString("Split here  ·  F%1").arg(frame+1));
}

void LiquifyControls::fitLabels() {
    const int available=width()-layout()->contentsMargins().left()-layout()->contentsMargins().right();
    for (auto *w:{layer,frames})
        w->setText(w->fontMetrics().elidedText(w->accessibleName(),Qt::ElideRight,available));
}
void LiquifyControls::resizeEvent(QResizeEvent *event) {
    QWidget::resizeEvent(event);
    fitLabels();
}
void LiquifyControls::sync(QString target,QString range,QString warning,bool writable,bool changed,bool busy) {
    if (layer->accessibleName()!=target || frames->accessibleName()!=range) {
        layer->setAccessibleName(target);
        layer->setToolTip(target);
        frames->setAccessibleName(range);
        frames->setToolTip(range);
        fitLabels();
    }
    layer->setVisible(!target.isEmpty());
    frames->setVisible(!range.isEmpty());
    message->setText(warning);
    message->setVisible(!warning.isEmpty());
    brush->setEnabled(writable && !busy);
    cancel->setVisible(busy);
    original->setVisible(!busy);
    reset->setVisible(!busy);
    original->setEnabled(original->isDown() || (changed && !busy));
    reset->setEnabled(changed && writable && !busy);
}
}
