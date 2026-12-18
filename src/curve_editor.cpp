#include "curve_editor.h"
#include "ui_theme.h"
#include <QtWidgets>
#include <algorithm>

namespace cel {
namespace {
const QColor outHandle(ui::accent), inHandle(ui::muted), light(ui::text), muted(ui::muted);

QCheckBox *checkBox(const QString &title) {
    auto *box=new QCheckBox(title);
    box->setStyleSheet(ui::style("QCheckBox::indicator:unchecked{width:13px;height:13px;background:@well;"
                       "border:1px solid @dim;border-radius:3px;}"
                       "QCheckBox::indicator:unchecked:hover{border-color:@accent;}"));
    return box;
}

QLabel *heading(QString text) {
    auto *label=new QLabel(text);
    label->setStyleSheet(ui::style("font-weight:600;font-size:11px;color:@muted;"));
    return label;
}
QPushButton *action(QString title) {
    auto *button=new QPushButton(title);
    button->setAccessibleName(title);
    button->setAutoDefault(false);
    button->setCursor(Qt::PointingHandCursor);
    return button;
}

EaseCurve loadDefault() {
    QSettings prefs(QSettings::IniFormat,QSettings::UserScope,"Cel Studio","motion");
    const auto data=prefs.value("customEasing").toList();
    if (data.size()!=5) return {};
    EaseCurve curve{data[0].toDouble(),data[1].toDouble(),data[2].toDouble(),data[3].toDouble(),data[4].toBool()};
    return curve.valid() ? curve : EaseCurve{};
}

bool saveDefault(const EaseCurve &c) {
    QSettings prefs(QSettings::IniFormat,QSettings::UserScope,"Cel Studio","motion");
    prefs.setValue("customEasing",QVariantList{c.x1,c.y1,c.x2,c.y2,c.overshoot});
    prefs.sync();
    return prefs.status()==QSettings::NoError;
}

// The graph uses normalized time so curves can be reused across different
// segment lengths. Freeze the drawing bounds during a drag to keep the point
// under the pointer as overshoot changes.
class CurvePlot final : public QWidget {
public:
    std::function<void(EaseCurve)> changed;
    explicit CurvePlot() {
        setAccessibleName("Easing graph");
        setMinimumSize(313,263);
        setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Expanding);
        setMouseTracking(true);
        setToolTip("Drag either handle. Click the graph to inspect progress at that time.");
        connect(&timer,&QTimer::timeout,this,[this]{
            phase=(clock.elapsed()%1900)/1550.;
            update();
        });
        play(true);
    }
    std::function<void()> paused;
    void play(bool on) {
        if (on) {
            phase=0;
            clock.restart();
            timer.start(20);
        } else timer.stop();
        update();
    }
    void setCurve(const EaseCurve &value) {
        curve=value;
        if (drag<0) bounds();
        update();
    }

protected:
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(QColor(ui::line));
        p.setBrush(QColor(ui::well));
        p.drawRoundedRect(rect().adjusted(0,0,-1,-1),8,8);
        auto font=p.font();
        font.setPixelSize(11);
        p.setFont(font);
        const auto begin=point(0,0), end=point(1,1);
        for (int i=0;i<=4;++i) {
            const auto a=point(0,i*.25), b=point(i*.25,0.);
            p.setPen(QPen(i==0 || i==4 ? QColor(ui::line) : QColor(ui::bar),1));
            p.drawLine(a,point(1,i*.25));
            p.drawLine(point(i*.25,high),point(i*.25,low));
            p.setPen(muted);
            p.drawText(QRectF(2,a.y()-8,36,16),Qt::AlignRight|Qt::AlignVCenter,QString::number(25*i)+"%");
            if (i%2==0)
                p.drawText(QRectF(b.x()-21,plot().bottom()+5,42,16),Qt::AlignCenter,QString::number(i*25)+"%");
        }
        p.setPen(QPen(QColor(ui::line),1,Qt::DashLine));
        p.drawLine(begin,end);
        const auto c1=point(curve.x1,curve.y1), c2=point(curve.x2,curve.y2);
        p.setPen(QPen(outHandle,1.5));
        p.drawLine(begin,c1);
        p.setPen(QPen(inHandle,1.5));
        p.drawLine(end,c2);
        QPainterPath line(begin);
        line.cubicTo(c1,c2,end);
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(light,2.25));
        p.drawPath(line);
        const double t=std::min(phase,1.);
        const double value=curve.value(t);
        const auto cursor=point(t,value);
        p.setPen(QPen(QColor(ui::playhead),1,Qt::DashLine));
        p.drawLine(point(t,low),cursor);
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(ui::playhead));
        p.drawEllipse(cursor,4.25,4.25);
        p.setBrush(light);
        p.drawEllipse(begin,3.5,3.5);
        p.drawEllipse(end,3.5,3.5);
        auto handle=[&](QPointF c,QColor color,int index) {
            const bool hot=index==drag || index==hover;
            p.setPen(QPen(color,2.2));
            p.setBrush(hot ? color : QColor(ui::well));
            p.drawEllipse(c,hot ? 8 : 6,hot ? 8 : 6);
        };
        handle(c1,outHandle,0);
        handle(c2,inHandle,1);
        p.setPen(muted);
        p.drawText(QRectF(12,height()-33,width()-24,22),Qt::AlignLeft|Qt::AlignVCenter,
                   QString("Time   %1%").arg(qRound(t*100)));
        p.setPen(QColor(ui::playhead));
        p.drawText(QRectF(12,height()-33,width()-24,22),Qt::AlignRight|Qt::AlignVCenter,
                   QString("Progress   %1%").arg(qRound(value*100)));
    }
    void mousePressEvent(QMouseEvent *e) override {
        if (e->button()!=Qt::LeftButton) return;
        drag=hit(e->position());
        if (drag<0) {
            play(false);
            if (paused) paused();
            drag=2;
            move(e->position());
        } else setCursor(Qt::ClosedHandCursor);
    }
    void mouseMoveEvent(QMouseEvent *e) override {
        if (drag>=0) move(e->position());
        else {
            hover=hit(e->position());
            setCursor(hover>=0 ? Qt::OpenHandCursor : Qt::CrossCursor);
            update();
        }
    }
    void mouseReleaseEvent(QMouseEvent *e) override {
        if (e->button()!=Qt::LeftButton || drag<0) return;
        if (drag==2) move(e->position());
        drag=-1;
        bounds();
        hover=hit(e->position());
        setCursor(hover>=0 ? Qt::OpenHandCursor : Qt::CrossCursor);
        update();
    }
    void leaveEvent(QEvent *) override { hover=-1; update(); }

private:
    QTimer timer;
    QElapsedTimer clock;
    EaseCurve curve;
    double low=0.,high=1.,phase=0.;
    int drag=-1,hover=-1;
    void bounds() {
        low=curve.overshoot ? std::min({-.25,curve.y1-.05,curve.y2-.05}) : 0.;
        high=curve.overshoot ? std::max({1.25,curve.y1+.05,curve.y2+.05}) : 1.;
    }
    QRectF plot() const { return QRectF(rect()).adjusted(48,18,-24,-62); }
    QPointF point(double x,double y) const {
        const auto box=plot();
        return {box.left()+box.width()*x,box.bottom()-box.height()*(y-low)/(high-low)};
    }
    int hit(QPointF pos) const {
        const auto a=QLineF(pos,point(curve.x1,curve.y1)).length();
        const auto b=QLineF(pos,point(curve.x2,curve.y2)).length();
        return std::min(a,b)>14 ? -1 : a<b ? 0 : 1;
    }
    void move(QPointF pos) {
        const auto box=plot();
        const auto x=std::clamp((pos.x()-box.left())/box.width(),0.,1.);
        if (drag==2) { phase=x; update(); return; }
        const auto y=std::clamp(low+(box.bottom()-pos.y())*(high-low)/box.height(),
                                curve.overshoot ? -2. : 0.,curve.overshoot ? 3. : 1.);
        auto next=curve;
        (drag ? next.x2 : next.x1)=qRound(1000*x)/1000.;
        (drag ? next.y2 : next.y1)=qRound(1000*y)/1000.;
        if (changed) changed(next);
    }
};
} // namespace

std::optional<EaseCurve> easingDialog(QWidget *parent,const Key &key,int channel,
                                      int first,int last,std::optional<EaseCurve> &clipboard) {
    QDialog dialog(parent);
    dialog.setWindowTitle("Custom easing");
    dialog.resize(632,411);
    auto *layout=new QVBoxLayout(&dialog);
    layout->setContentsMargins(18,16,18,14);
    layout->setSpacing(13);
    auto *top=new QHBoxLayout;
    const auto interval=QString("%1   ·   Frames %2–%3").arg(channelName(channel)).arg(first+1).arg(last+1);
    auto *title=new QLabel(interval);
    title->setStyleSheet("font-size:14px;font-weight:600;");
    top->addWidget(title);
    top->addStretch();
    auto *play=action("Pause preview");
    play->setMinimumWidth(play->sizeHint().width());
    play->setCheckable(true);
    play->setChecked(true);
    top->addWidget(play);
    layout->addLayout(top);
    auto *body=new QHBoxLayout;
    body->setSpacing(15);
    layout->addLayout(body,1);
    auto *plot=new CurvePlot;
    body->addWidget(plot,1);
    auto *side=new QVBoxLayout;
    body->addLayout(side);
    auto *grid=new QGridLayout;
    grid->setHorizontalSpacing(6);
    grid->setVerticalSpacing(6);
    grid->addWidget(heading("TIME"),0,1);
    grid->addWidget(heading("PROGRESS"),0,2);
    std::array<QDoubleSpinBox *,4> inputs;
    for (int i=0;i<4;++i) {
        const auto row=i/2;
        if (i%2==0) {
            auto *label=heading(row ? "In" : "Out");
            label->setStyleSheet(ui::style(row ? "color:@muted;font-weight:600;" : "color:@accent;font-weight:600;"));
            grid->addWidget(label,row+1,0);
        }
        auto *field=inputs[i]=new QDoubleSpinBox;
        field->setAccessibleName(QString(row ? "Incoming " : "Outgoing ")+(i%2 ? "progress" : "time"));
        field->setDecimals(3);
        field->setSingleStep(.01);
        field->setRange(0.,1.);
        field->setMinimumWidth(81);
        field->setKeyboardTracking(false);
        grid->addWidget(field,1+row,1+i%2);
    }
    side->addLayout(grid);
    auto *overshoot=checkBox("Allow overshoot");
    overshoot->setAccessibleName(overshoot->text());
    side->addWidget(overshoot);
    auto *tools=new QGridLayout;
    auto *copy=action("Copy curve"), *paste=action("Paste curve");
    auto *save=action("Save default"), *load=action("Use default");
    paste->setEnabled(clipboard.has_value());
    tools->addWidget(copy,0,0);
    tools->addWidget(paste,0,1);
    tools->addWidget(save,1,0);
    tools->addWidget(load,1,1);
    side->addSpacing(5);
    side->addLayout(tools);
    side->addStretch();
    auto *message=new QLabel;
    message->setWordWrap(true);
    message->setMinimumHeight(44);
    message->setMaximumWidth(218);
    message->setStyleSheet(ui::style("font-size:11px;color:@muted;"));
    side->addWidget(message);
    auto *foot=new QHBoxLayout;
    foot->addWidget(heading("Drag the handles or click the graph to scrub."));
    foot->addStretch();
    auto *buttons=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel);
    auto *ok=buttons->button(QDialogButtonBox::Ok);
    ok->setText("Apply");
    ok->setObjectName("accent");
    foot->addWidget(buttons);
    layout->addLayout(foot);

    EaseCurve current;
    auto refresh=[&](EaseCurve value) {
        if (!value.overshoot) {
            value.y1=std::clamp(value.y1,0.,1.);
            value.y2=std::clamp(value.y2,0.,1.);
        }
        current=value;
        const double points[]={value.x1,value.y1,value.x2,value.y2};
        for (int i=0;i<4;++i) {
            const QSignalBlocker guard(inputs[i]);
            if (i%2) inputs[i]->setRange(value.overshoot ? -2. : 0.,value.overshoot ? 3. : 1.);
            inputs[i]->setValue(points[i]);
        }
        const QSignalBlocker guard(overshoot);
        overshoot->setChecked(value.overshoot);
        plot->setCurve(value);
        message->setText(value.overshoot ? "Progress can pass either endpoint. Time stays between 0 and 1." :
                         "Time and progress run from 0 to 1. This curve fits any interval.");
    };
    plot->changed=refresh;
    plot->paused=[play]{ play->setChecked(false); };
    QObject::connect(play,&QPushButton::toggled,&dialog,[=](bool on){
        play->setText(on ? "Pause preview" : "Play preview");
        plot->play(on);
    });
    for (int i=0;i<4;++i)
        QObject::connect(inputs[i],&QDoubleSpinBox::valueChanged,&dialog,[&,i](double v) {
            double *fields[]={&current.x1,&current.y1,&current.x2,&current.y2};
            *fields[i]=v;
            refresh(current);
        });
    QObject::connect(overshoot,&QCheckBox::toggled,&dialog,[&](bool on){ current.overshoot=on; refresh(current); });
    QObject::connect(copy,&QPushButton::clicked,&dialog,[&]{
        clipboard=current;
        paste->setEnabled(true);
        message->setText("Copied. Open another key’s curve and choose Paste curve.");
    });
    QObject::connect(paste,&QPushButton::clicked,&dialog,[&]{ if (clipboard) refresh(*clipboard); });
    QObject::connect(load,&QPushButton::clicked,&dialog,[&]{refresh(loadDefault());});
    QObject::connect(save,&QPushButton::clicked,&dialog,[&]{
        message->setText(saveDefault(current) ? "Saved as the starting curve for new custom eases."
                                              : "Could not save the default curve.");
    });
    QObject::connect(buttons,&QDialogButtonBox::accepted,&dialog,&QDialog::accept);
    QObject::connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
    refresh(key.ease==Ease::Custom ? key.curve : loadDefault());
    if (dialog.exec()!=QDialog::Accepted || !current.valid()) return {};
    return current;
}

int loopTarget(const Track &track,int playhead) {
    if (track.keys.size()<2) return -1;
    auto after=track.keys.upperBound(playhead);
    if (after!=track.keys.cbegin()) {
        const auto left=std::prev(after);
        if (left->loop || (left.key()==playhead && left!=track.keys.cbegin())) return left.key();
    }
    if (after==track.keys.cend()) return track.keys.lastKey();
    if (after==track.keys.cbegin()) ++after;
    return after.key();
}

std::optional<LoopSettings> loopDialog(QWidget *parent,const Motion &motion,int channel,
                                        int playhead,int extent,bool noOpacity) {
    const auto &track=motion.tracks[channel];
    const int target=loopTarget(track,playhead);
    if (target<0) return {};
    QDialog dialog(parent);
    dialog.setWindowTitle("Property loop");
    dialog.setMinimumWidth(410);
    auto *column=new QVBoxLayout(&dialog);
    column->setContentsMargins(18,16,18,14);
    column->setSpacing(12);
    column->addWidget(heading("LOOP   ·   "+channelName(channel).toUpper()));
    auto *form=new QGridLayout;
    form->setColumnStretch(0,1);
    form->setColumnStretch(1,1);
    auto *end=new QSpinBox;
    end->setRange(track.keys.firstKey()+2,extent);
    end->setValue(target+1);
    end->setAccessibleName("Loop end frame");
    auto *prior=new QSpinBox;
    prior->setAccessibleName("Previous keys");
    for (auto *box : {end,prior}) box->setKeyboardTracking(false);
    form->addWidget(new QLabel("End frame"),0,0);
    form->addWidget(new QLabel("Previous keys"),0,1);
    form->addWidget(end,1,0);
    form->addWidget(prior,1,1);
    column->addLayout(form);
    auto *span=new QLabel;
    span->setStyleSheet(ui::style("background:@selected;border:1px solid @edge;border-radius:6px;padding:10px;"
                        "font-weight:600;color:@accent;"));
    column->addWidget(span);
    auto *description=new QLabel;
    description->setWordWrap(true);
    description->setMinimumHeight(36);
    column->addWidget(description);
    column->addWidget(heading("REPEAT TOGETHER"));
    auto *group=new QGridLayout;
    group->setVerticalSpacing(9);
    std::array<QCheckBox*,ChannelCount> boxes{};
    const int count=noOpacity ? Opacity : ChannelCount;
    for (int c=0; c<count; ++c) {
        auto *box=boxes[c]=checkBox(channelName(c));
        box->setAccessibleName("Loop "+channelName(c));
        const bool paired=(channel==PositionX || channel==PositionY) && (c==PositionX || c==PositionY)
                          && motion.linkedPosition(target);
        const int start=track.loopStart(target);
        const bool aligned=start>=0 && motion.tracks[c].loopStart(target)==start;
        box->setChecked(c==channel || paired || aligned);
        box->setEnabled(c!=channel);
        group->addWidget(box,c/2,c%2);
    }
    column->addLayout(group);
    auto *info=new QLabel("Each checked property gets the same start and end. Missing boundary keys use the existing pose.");
    info->setWordWrap(true);
    info->setStyleSheet(ui::style("color:@muted;font-size:11px;"));
    column->addWidget(info);
    auto *foot=new QHBoxLayout;
    auto *remove=action("Remove loop");
    foot->addWidget(remove);
    foot->addStretch();
    auto *buttons=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel);
    buttons->button(QDialogButtonBox::Ok)->setText("Apply");
    buttons->button(QDialogButtonBox::Ok)->setObjectName("accent");
    foot->addWidget(buttons);
    column->addLayout(foot);
    bool deleting=false;
    auto selected=[&] {
        QVector<int> channels{channel};
        for (int i=0;i<count;++i)
            if (i!=channel && boxes[i]->isChecked()) channels.append(i);
        return channels;
    };
    const auto times=track.keys.keys();
    auto refresh=[&] {
        const int last=end->value()-1;
        const auto here=std::lower_bound(times.cbegin(),times.cend(),last);
        const int first=*(here-prior->value());
        span->setText(QString("↻   Frames %1–%2     ·     %3 frames per cycle")
                      .arg(first+1).arg(last+1).arg(last-first+1));
        const auto next=track.keys.upperBound(last);
        QString message;
        if (last+1>=extent) message="Extend the scene beyond this frame to see the loop.";
        else if (next!=track.keys.cend() && next.key()==last+1)
            message="The very next frame has a key. Move that key later to leave room for a cycle.";
        else {
            message=QString("Frame %1 repeats frame %2. ").arg(last+2).arg(first+1);
            if (next!=track.keys.cend()) message+=QString("%1 resumes at frame %2.").arg(channelName(channel)).arg(next.key()+1);
            else message+="A later key on each property ends its loop.";
        }
        description->setText(message);
        bool any=false;
        for (int c : selected()) any |= motion.tracks[c].keys.value(last).loop>0;
        remove->setEnabled(any);
    };
    auto changeEnd=[&] {
        const int last=end->value()-1;
        const auto here=std::lower_bound(times.cbegin(),times.cend(),last);
        const QSignalBlocker block(prior);
        prior->setRange(1,int(here-times.cbegin()));
        const int current=track.keys.value(last).loop;
        if (current) prior->setValue(current);
        refresh();
    };
    changeEnd();
    QObject::connect(end,&QSpinBox::valueChanged,&dialog,changeEnd);
    QObject::connect(prior,&QSpinBox::valueChanged,&dialog,refresh);
    for (int i=0;i<count;++i) QObject::connect(boxes[i],&QCheckBox::toggled,&dialog,refresh);
    QObject::connect(remove,&QPushButton::clicked,&dialog,[&]{deleting=true; dialog.accept();});
    QObject::connect(buttons,&QDialogButtonBox::accepted,&dialog,&QDialog::accept);
    QObject::connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
    if (dialog.exec()!=QDialog::Accepted) return {};
    return LoopSettings{selected(),end->value()-1,deleting ? 0 : prior->value()};
}
} // namespace cel
