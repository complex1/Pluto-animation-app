#include "timeline_inputs.h"
#include "ui_theme.h"
#include "workspace_icons.h"
#include <QCheckBox>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QSignalBlocker>
#include <QSpinBox>
#include <algorithm>

namespace cel {
TimelineInputs::TimelineInputs(QWidget *parent):QWidget(parent) {
    setObjectName("timelineInputs");
    setAttribute(Qt::WA_StyledBackground);
    setFixedHeight(40);
    setStyleSheet(ui::style(R"(
        QWidget#timelineInputs{background:@panel;border-bottom:1px solid @line;}
        QLabel,QCheckBox{background:transparent;color:@text;font-size:12px;}
        QLabel#timelineTitle{font-weight:600;}
        QLabel#timelineSummary{color:@muted;font-size:11px;}
        QAbstractSpinBox{background:@well;color:@text;border:1px solid @line;
                         padding:3px;border-radius:5px;font-size:12px;}
        QAbstractSpinBox:focus{border-color:@accent;}
        QCheckBox:disabled{color:@dim;}
        QCheckBox::indicator:unchecked{width:13px;height:13px;border:1px solid @dim;
                                       border-radius:4px;background:@well;}
    )"));
    auto *bar=new QHBoxLayout(this);
    bar->setContentsMargins(10,0,8,0);
    bar->setSpacing(5);
    const auto label=[bar](QString name){
        auto *w=new QLabel;
        w->setObjectName("timeline"+name);
        w->setTextFormat(Qt::PlainText);
        bar->addWidget(w);
        return w;
    };
    const auto button=[bar](QString name,Glyph glyph,QString hint){
        auto *b=new QPushButton;
        b->setObjectName("timeline"+name);
        iconButton(b,glyph,hint,28);
        bar->addWidget(b);
        return b;
    };
    const auto field=[bar](QAbstractSpinBox *box,QString name,QString hint,int width){
        box->setObjectName("timeline"+name);
        box->setAccessibleName(hint);
        box->setToolTip(hint);
        box->setAlignment(Qt::AlignCenter);
        box->setFixedSize(width,28);
        bar->addWidget(box);
    };
    symbol=label("Symbol");
    title=label("Title");
    markIn=button("In",Glyph::Previous,"Start loop at the playhead");
    first=new QSpinBox;
    field(first,"Frame","Frame",94);
    seconds=new QDoubleSpinBox;
    field(seconds,"Seconds","Duration in seconds, rounded to the nearest frame",122);
    seconds->setDecimals(3);
    seconds->setSuffix(" s");
    seconds->setKeyboardTracking(false);
    separator=label("Separator");
    separator->setText("–");
    last=new QSpinBox;
    field(last,"Last","Last frame of loop",94);
    last->setKeyboardTracking(false);
    markOut=button("Out",Glyph::Next,"End loop at the playhead");
    reset=button("Full",Glyph::Reset,"Loop the full scene");
    holds=new QCheckBox("Continue holds");
    holds->setObjectName("timelineHolds");
    holds->setToolTip("Extend the final drawings, including locked backgrounds");
    bar->addWidget(holds);
    rewind=new QCheckBox("Return on pause");
    rewind->setObjectName("timelineRewind");
    rewind->setToolTip("Return to the playback start position when paused");
    bar->addWidget(rewind);
    summary=label("Summary");
    summary->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Preferred);
    bar->setStretchFactor(summary,1);
    summary->setMargin(4);
    apply=button("Apply",Glyph::Check,"Apply (Return)");
    apply->setIcon(workspaceIcon(Glyph::Check,QColor(ui::bg)));
    apply->setStyleSheet(ui::style(R"(
        QPushButton{background:@accent;border:1px solid transparent;padding:0;border-radius:5px;}
        QPushButton:hover{background:@onSelected;}
        QPushButton:pressed{background:@edge;}
        QPushButton:focus{border-color:@text;}
    )"));
    cancel=button("Cancel",Glyph::Close,"Cancel (Esc)");

    // While entering an endpoint, don't let an intermediate digit move the
    // other endpoint. Resolve crossings only once the edit is complete.
    connect(first,&QSpinBox::valueChanged,this,[this](int n){
        if (current==Mode::Loop && n>last->value()) last->setValue(n);
        refresh();
    });
    connect(last,&QSpinBox::valueChanged,this,[this](int n){
        if (n<first->value()) first->setValue(n);
        refresh();
    });
    connect(seconds,&QDoubleSpinBox::valueChanged,this,[this](double value){
        first->setValue(qRound(value*fps));
        refresh();
    });
    connect(markIn,&QPushButton::clicked,this,[this]{
        last->interpretText();
        first->setValue(playheadValue());
    });
    connect(markOut,&QPushButton::clicked,this,[this]{
        first->interpretText();
        last->setValue(playheadValue());
    });
    connect(reset,&QPushButton::clicked,this,[this]{
        first->setValue(1);
        last->setValue(length);
    });
    connect(apply,&QPushButton::clicked,this,&TimelineInputs::submit);
    connect(cancel,&QPushButton::clicked,this,[this]{if (cancelRequested) cancelRequested();});
    for (auto *child:findChildren<QWidget *>()) child->installEventFilter(this);
    // Hidden pages also contribute to a stacked widget's minimum width.
    showFields("Go to frame");
}

int TimelineInputs::playheadValue() const {
    return std::clamp(playhead?playhead():initial,0,length-1)+1;
}

void TimelineInputs::open(Mode mode,int frame,int end,int duration,int rate,Loop range) {
    initial=frame;
    length=std::clamp(duration,1,MaxFrames);
    extent=std::clamp(end,length,MaxFrames);
    fps=std::clamp(rate,1,MaxFps);
    current=mode;
    const bool loop=current==Mode::Loop;
    const bool count=current==Mode::Duration;
    {
        QSignalBlocker a(first),b(last),c(seconds);
        first->setRange(1,loop?length:MaxFrames);
        first->setValue(loop?range.first+1:count?length:frame+1);
        last->setRange(1,length);
        last->setValue(std::max(first->value(),range.last+1));
        seconds->setRange(1./fps,double(MaxFrames)/fps);
        seconds->setSingleStep(1./fps);
    }
    holds->setChecked(count);
    rewind->setChecked(range.returnToStart);
    showFields(loop?"Loop":count?"Duration":"Go to frame");
    first->setFocus(Qt::ShortcutFocusReason);
    first->selectAll();
}

void TimelineInputs::openNumber(QString label,int value,int minimum,int maximum) {
    current=Mode::Number;
    {
        QSignalBlocker guard(first);
        first->setRange(minimum,maximum);
        first->setValue(value);
    }
    showFields(label.simplified());
    first->setFocus(Qt::ShortcutFocusReason);
    first->selectAll();
}

void TimelineInputs::showFields(QString label) {
    const bool loop=current==Mode::Loop;
    const bool duration=current==Mode::Duration;
    const auto glyph=loop?Glyph::Loop:duration?Glyph::Frame:current==Mode::Number?Glyph::Move:Glyph::Target;
    symbol->setPixmap(workspaceIcon(glyph,QColor(ui::accent)).pixmap(20,20));
    title->setToolTip(label);
    title->setText(title->fontMetrics().elidedText(label,Qt::ElideRight,340));
    first->setSuffix(duration?" f":"");
    first->setKeyboardTracking(!loop);
    first->setAccessibleName(loop?"First frame of loop":duration?"Scene length in frames":label);
    first->setToolTip(first->accessibleName());
    seconds->setVisible(duration);
    separator->setVisible(loop);
    last->setVisible(loop);
    markIn->setVisible(loop);
    markOut->setVisible(loop);
    reset->setVisible(loop);
    rewind->setVisible(loop);
    refresh();
}

void TimelineInputs::refresh() {
    const int value=first->value();
    const bool extending=current==Mode::Jump && value>extent;
    holds->setVisible(current==Mode::Duration || extending);
    holds->setEnabled(extending || value>length);
    const auto time=[this](int frames){return QString::number(double(frames)/fps,'f',3)+" s";};
    QString hint,action;
    switch (current) {
    case Mode::Duration: {
        QSignalBlocker guard(seconds);
        seconds->setValue(double(value)/fps);
        if (value<length) hint="Later artwork stays editable";
        else if (value>length) hint=value==length+1?"+1 frame":QString("+%1 frames").arg(value-length);
        else hint=QString("%1 fps").arg(fps);
        action="Set duration";
        break;
    }
    case Mode::Jump:
        if (extending) hint="Extend to "+time(value);
        else if (value>length) hint=time(value-1)+"   ·   Beyond scene end";
        else hint=time(value-1)+QString("   ·   %1 fps").arg(fps);
        action=extending?"Extend and go":"Go to frame";
        break;
    case Mode::Loop: {
        const int frames=last->value()-value+1;
        hint=QString("%1 f · ").arg(frames)+time(frames);
        action="Set loop range";
        break;
    }
    case Mode::Number:
        hint=QString("%1 … %2").arg(first->minimum()).arg(first->maximum());
        action="Apply";
        break;
    }
    summary->setText(hint);
    summary->setToolTip(hint);
    apply->setAccessibleName(action);
    apply->setToolTip(action+" (Return)");
}

void TimelineInputs::submit() {
    first->interpretText();
    if (current==Mode::Loop) {
        last->interpretText();
        if (rangeAccepted) rangeAccepted({first->value()-1,last->value()-1,rewind->isChecked()});
    } else {
        if (current==Mode::Duration) seconds->interpretText();
        if (accepted) accepted(first->value(),current!=Mode::Number && holds->isChecked());
    }
}

bool TimelineInputs::eventFilter(QObject *object,QEvent *event) {
    // The editor binds Return to playback and Esc to dismissing tools.
    // Keep both local while a field or a button in this strip has focus.
    if (event->type()==QEvent::ShortcutOverride || event->type()==QEvent::KeyPress) {
        auto *key=static_cast<QKeyEvent *>(event);
        const auto code=key->key();
        if (code==Qt::Key_Escape || code==Qt::Key_Return || code==Qt::Key_Enter) {
            event->accept();
            if (event->type()==QEvent::ShortcutOverride || key->isAutoRepeat()) return true;
            if (code==Qt::Key_Escape) cancel->click();
            else if (auto *button=qobject_cast<QPushButton *>(object)) button->click();
            else submit();
            return true;
        }
    }
    return QWidget::eventFilter(object,event);
}
} // namespace cel
