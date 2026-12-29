#include "pen_value.h"
#include "pen_text.h"
#include "inline_color.h"
#include "color_controls.h"
#include "workspace_icons.h"
#include <array>
#include <optional>

namespace cel {
using namespace color_controls;

struct InlineColor::Panel {
    InlineColor &owner;
    Tone tone;
    std::optional<Tone> start;
    Spectrum *field;
    QLineEdit *code;
    std::array<ColorBar *,4> bars;
    std::array<QSpinBox *,4> numbers;
    bool syncing=false;

    void refresh() {
        QScopedValueRollback<bool> guard(syncing,true);
        const auto c=tone.color;
        field->tone=tone;
        field->update();
        code->setText(hex(c));
        const int rgba[]{c.red(),c.green(),c.blue(),c.alpha()};
        for (int i=0;i<4;++i) {
            bars[i]->tone=tone;
            bars[i]->setValue(rgba[i]);
            bars[i]->update();
            numbers[i]->setValue(rgba[i]);
        }
    }
    void begin() {
        if (!start) start=tone;
    }
    void send(bool final) {
        if (final) start.reset();
        refresh();
        if (owner.changed) owner.changed(tone.color,final);
    }
    void adjust(int i,int value,bool final) {
        if (syncing) return;
        auto c=tone.color;
        if (i==0) c.setRed(value);
        if (i==1) c.setGreen(value);
        if (i==2) c.setBlue(value);
        if (i==3) c.setAlpha(value);
        tone.read(c);
        send(final);
    }
    void cancel() {
        if (!start) return;
        tone=*start;
        start.reset();
        field->cancel();
        QScopedValueRollback<bool> guard(syncing,true);
        for (auto *bar : bars) bar->setSliderDown(false);
        refresh();
    }
    explicit Panel(InlineColor &editor):owner(editor) {
        auto *box=new QVBoxLayout(&editor);
        box->setContentsMargins(0,0,0,0);
        box->setSpacing(3);
        auto *top=new QHBoxLayout;
        box->addLayout(top);
        code=new QLineEdit;
        penText(code);
        code->setObjectName("inlineHex");
        code->setAccessibleName("Hex color");
        code->setToolTip("#RRGGBB or #RRGGBBAA");
        code->setMaxLength(9);
        code->setMinimumWidth(96);
        top->addWidget(code,1);
        auto *picker=new QPushButton;
        picker->setObjectName("inlinePick");
        iconButton(picker,Glyph::Picker,"Sample from canvas",26);
        top->addWidget(picker);
        connect(picker,&QPushButton::clicked,&editor,[this]{
            if (owner.pickRequested) owner.pickRequested();
        });
        connect(code,&QLineEdit::editingFinished,&editor,[this]{
            if (syncing || !code->isModified()) return;
            const auto c=parseHex(code->text());
            if (!c.isValid()) {refresh();return;}
            tone.read(c);
            send(true);
        });
        field=new Spectrum;
        field->classic=true;
        field->setObjectName("inlineField");
        field->setMinimumWidth(132);
        field->setFixedHeight(112);
        field->changed=[this](double h,double s,double v,bool final){
            begin();
            tone.setHsv(h,s,v);
            send(final);
        };
        box->addWidget(field);
        for (int i=0;i<4;++i) {
            const auto name=i==3 ? QStringLiteral("Alpha") : labels[Red+i];
            auto *row=new QHBoxLayout;
            box->addLayout(row);
            auto *label=new QLabel(name.left(1));
            label->setFixedWidth(14);
            row->addWidget(label);
            auto *bar=bars[i]=new ColorBar(Red+i);
            bar->setObjectName("inline"+name+"Bar");
            bar->setRange(0,255);
            bar->setAccessibleName(name);
            row->addWidget(bar,1);
            auto *number=numbers[i]=new Number;
            number->setObjectName("inline"+name);
            number->setAccessibleName(name);
            number->setRange(0,255);
            number->setFixedWidth(46);
            number->setKeyboardTracking(false);
            number->setAlignment(Qt::AlignRight);
            number->setButtonSymbols(QAbstractSpinBox::NoButtons);
            penValue(number);
            row->addWidget(number);
            connect(bar,&QSlider::sliderPressed,&editor,[this]{begin();});
            connect(bar,&QSlider::valueChanged,&editor,[this,i,bar](int v){adjust(i,v,!bar->isSliderDown());});
            connect(bar,&QSlider::sliderReleased,&editor,[this]{if (!syncing && start) send(true);});
            connect(number,&QSpinBox::valueChanged,&editor,[this,i](int v){adjust(i,v,true);});
        }
        tone.read(Qt::black);
        refresh();
    }
};

InlineColor::InlineColor(QWidget *parent):QWidget(parent),panel(std::make_unique<Panel>(*this)) {
    setAccessibleName("Color and opacity");
}
InlineColor::~InlineColor()=default;
void InlineColor::setColor(QColor c) {
    if (!c.isValid() || dragging() || panel->tone.color==c) return;
    panel->tone.read(c);
    panel->refresh();
}
QColor InlineColor::color() const {return panel->tone.color;}
bool InlineColor::dragging() const {return panel->start.has_value();}
void InlineColor::cancel() {panel->cancel();}
}
