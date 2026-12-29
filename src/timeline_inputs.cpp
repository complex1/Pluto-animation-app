#include "pen_value.h"
#include "timeline_inputs.h"
#include "frame_rate.h"
#include "ui_theme.h"
#include "workspace_icons.h"
#include <QCheckBox>
#include <QComboBox>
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
        box->setFixedSize(width,32);
        box->setButtonSymbols(QAbstractSpinBox::NoButtons);
        box->setProperty("penRate",name=="Seconds"?.02:.125);
        penValue(box);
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
    selection=button("Selection",Glyph::Loop,"Loop selection");
    reset=button("Full",Glyph::Reset,"Full scene");
    holds=new QCheckBox("Continue holds");
    holds->setObjectName("timelineHolds");
    holds->setToolTip("Extend the final drawings, including locked backgrounds");
    bar->addWidget(holds);
    playback=new QComboBox;
    playback->setObjectName("timelinePlayback");
    playback->setAccessibleName("Playback mode");
    playback->addItems({"Loop","Once","Boomerang"});
    playback->setToolTip("Preview this range once, on repeat or forward and backward");
    bar->addWidget(playback);
    rewind=new QCheckBox("Return on pause");
    rewind->setObjectName("timelineRewind");
    rewind->setToolTip("Return to the playback start position when paused");
    bar->addWidget(rewind);
    keepDuration=new QCheckBox("Keep duration");
    keepDuration->setObjectName("timelineKeepDuration");
    keepDuration->setToolTip("Retime drawings and keyframes to the nearest frame. Uncheck to keep frame numbers and change playback speed.");
    bar->addWidget(keepDuration);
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
        if (current!=Mode::Loop) return;
        if (n<first->value()) first->setValue(n);
        refresh();
    });
    connect(seconds,&QDoubleSpinBox::valueChanged,this,[this](double value){
        if (current!=Mode::Duration) return;
        first->setValue(qRound(value*fps));
        refresh();
    });
    connect(keepDuration,&QCheckBox::toggled,this,&TimelineInputs::refresh);
    connect(markIn,&QPushButton::clicked,this,[this]{
        last->interpretText();
        first->setValue(playheadValue());
    });
    connect(markOut,&QPushButton::clicked,this,[this]{
        first->interpretText();
        last->setValue(playheadValue());
    });
    connect(selection,&QPushButton::clicked,this,[this]{
        if (drawingRange) if (const auto range=drawingRange()) {
            first->setValue(range->first+1);
            last->setValue(range->second+1);
            playback->setCurrentIndex(0);
        }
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
    if (mode==Mode::Rate) return openRate(duration,rate,false,1);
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
    playback->setCurrentIndex(int(range.mode));
    rewind->setChecked(range.returnToStart);
    showFields(loop?"Preview":count?"Duration":"Go to frame");
    first->setFocus(Qt::ShortcutFocusReason);
    first->selectAll();
}

void TimelineInputs::openRate(int duration,int rate,bool hasAudio,int scenes,bool symbolSource) {
    current=Mode::Rate;
    length=std::clamp(duration,1,MaxFrames);
    fps=std::clamp(rate,1,MaxFps);
    rateHasAudio=hasAudio;
    rateSource=symbolSource;
    rateScenes=std::max(1,scenes);
    {
        QSignalBlocker a(first),b(keepDuration);
        first->setRange(1,MaxFps);
        first->setValue(fps);
        keepDuration->setChecked(true);
    }
    showFields(rateSource ? "Symbol FPS" : rateScenes>1 ? QString("All %1 scenes").arg(rateScenes) : QString("Frame rate"));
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
    const bool rate=current==Mode::Rate;
    const auto glyph=loop?Glyph::Loop:duration?Glyph::Frame:rate?Glyph::Timeline:current==Mode::Number?Glyph::Move:Glyph::Target;
    symbol->setPixmap(workspaceIcon(glyph,QColor(ui::accent)).pixmap(20,20));
    title->setToolTip(label);
    title->setText(title->fontMetrics().elidedText(label,Qt::ElideRight,340));
    first->setSuffix(duration?" f":rate?" fps":"");
    first->setKeyboardTracking(!loop);
    first->setAccessibleName(loop?"First frame of loop":duration?"Scene length in frames":
                             rate?(rateSource?"Symbol frame rate":"Project frame rate"):label);
    first->setToolTip(first->accessibleName());
    seconds->setVisible(duration);
    separator->setVisible(loop);
    last->setVisible(loop);
    markIn->setVisible(loop);
    markOut->setVisible(loop);
    reset->setVisible(loop);
    selection->setVisible(loop && drawingRange && drawingRange().has_value());
    // Keep both preview shortcuts and the range visible on a narrow timeline.
    symbol->setVisible(!loop);
    first->setFixedWidth(loop ? 76 : 94);
    last->setFixedWidth(76);
    playback->setVisible(loop);
    rewind->setVisible(loop);
    keepDuration->setVisible(rate);
    refresh();
}

void TimelineInputs::refresh() {
    const int value=first->value();
    const bool extending=current==Mode::Jump && value>extent;
    holds->setVisible(current==Mode::Duration || extending);
    holds->setEnabled(extending || value>length);
    const auto time=[this](int frames){return QString::number(double(frames)/fps,'f',3)+" s";};
    QString hint,action,detail;
    bool valid=true;
    switch (current) {
    case Mode::Rate: {
        const bool keep=keepDuration->isChecked();
        const int frames=keep ? FrameScale{fps,value,length}.duration(length) : length;
        const bool rounded=keep && frames*fps!=length*value;
        valid=frames<=MaxFrames;
        hint=QString("%1 f · %2 s").arg(frames).arg(double(frames)/value,0,'f',3);
        if (rateScenes>1) hint.prepend("This scene · ");
        if (rounded) hint+=" · Rounded";
        if (!valid) hint=QString("Exceeds the %1 frame limit").arg(MaxFrames);
        else if (rateHasAudio && value!=fps)
            hint+=keep ? " · Audio unchanged" : " · Audio may drift";
        detail=rateSource?"This rate applies to this symbol source.":"The project frame rate applies to all scenes.";
        if (keep) detail+=" Durations are rounded to whole frames.";
        if (rateHasAudio) detail+=" Audio stays at the same times in seconds.";
        action=rateSource?"Set symbol frame rate":"Set project frame rate";
        break;
    }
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
    summary->setToolTip(detail.isEmpty()?hint:hint+"\n"+detail);
    apply->setEnabled(valid);
    apply->setAccessibleName(action);
    apply->setToolTip(action+" (Return)");
}

void TimelineInputs::submit() {
    first->interpretText();
    if (!apply->isEnabled()) return;
    if (current==Mode::Loop) {
        last->interpretText();
        if (rangeAccepted) rangeAccepted({first->value()-1,last->value()-1,rewind->isChecked(),PreviewMode(playback->currentIndex())});
    } else {
        if (current==Mode::Duration) seconds->interpretText();
        const bool option=current==Mode::Rate ? keepDuration->isChecked() : current!=Mode::Number && holds->isChecked();
        if (accepted) accepted(first->value(),option);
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
