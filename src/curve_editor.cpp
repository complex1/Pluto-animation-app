#include "curve_editor.h"
#include "pen_value.h"
#include "workspace_icons.h"
#include <QtWidgets>
#include <algorithm>
namespace cel {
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

LoopEditor::LoopEditor() {
    setObjectName("inlineLoop");
    auto *grid=new QGridLayout(this);
    grid->setContentsMargins(0,3,0,3);
    grid->setSpacing(4);
    end=new QSpinBox;
    end->setObjectName("loopEnd");
    end->setAccessibleName("Loop end frame");
    end->setPrefix("End  ");
    prior=new QSpinBox;
    prior->setObjectName("loopPrevious");
    prior->setAccessibleName("Previous keys");
    prior->setPrefix("Keys  ");
    for (auto *box:{end,prior}) {
        box->setKeyboardTracking(false);
        box->setButtonSymbols(QAbstractSpinBox::NoButtons);
        box->setFixedHeight(40);
        box->setProperty("penRate",.125);
        penValue(box);
        box->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Fixed);
    }
    grid->addWidget(end,0,0);
    grid->addWidget(prior,0,1);
    span=new QLabel;
    span->setWordWrap(true);
    span->setObjectName("loopRange");
    span->setStyleSheet(ui::style("color:@accent;"));
    grid->addWidget(span,1,0,1,2);
    for (int i=0;i<ChannelCount;++i) {
        boxes[i]=new QCheckBox(channelName(i));
        boxes[i]->setMinimumHeight(34);
        boxes[i]->setAccessibleName("Loop "+channelName(i));
        connect(boxes[i],&QCheckBox::toggled,this,[this]{updateRange(false);});
        grid->addWidget(boxes[i],2+i/2,i%2);
    }
    auto *foot=new QHBoxLayout;
    remove=new QPushButton;
    iconButton(remove,Glyph::Trash,"Remove loop",40);
    auto *cancel=new QPushButton("Cancel");
    auto *save=new QPushButton("Apply");
    save->setObjectName("loopApply");
    for (auto *b:{remove,cancel,save}) {b->setFixedHeight(40);foot->addWidget(b);}
    seam=new QLabel;
    seam->setObjectName("loopSeam");
    seam->setAlignment(Qt::AlignCenter);
    cycle=new QLabel;
    cycle->setAlignment(Qt::AlignCenter);
    auto *play=new QPushButton("Preview one repeat");
    play->setObjectName("loopPreview");
    timer=new QTimer(this);
    timer->setInterval(100);
    grid->addWidget(seam,6,0,1,2);
    grid->addWidget(play,7,0,1,2);
    grid->addWidget(cycle,8,0,1,2);
    grid->addLayout(foot,9,0,1,2);
    connect(play,&QPushButton::clicked,this,[this]{
        cursor=end->value();
        if (preview && cursor<stop) {
            timer->start();
            cycle->show();
        }
    });
    connect(timer,&QTimer::timeout,this,[this]{
        if (!isVisible() || !preview || cursor>=stop) return timer->stop();
        const auto image=preview(channels(),end->value()-1,prior->value(),cursor);
        auto pixmap=QPixmap::fromImage(image);
        pixmap.setDevicePixelRatio(2.);
        cycle->setPixmap(pixmap);
        // Sample up to 24 thumbnails, including the last frame of the repeat.
        const int stride=std::max(1,(stop-end->value()+23)/24);
        cursor=cursor+1>=stop ? stop : std::min(stop-1,cursor+stride);
    });
    connect(end,&QSpinBox::valueChanged,this,[this]{updateRange(true);});
    connect(prior,&QSpinBox::valueChanged,this,[this]{updateRange(false);});
    connect(save,&QPushButton::clicked,this,[this]{apply(false);});
    connect(remove,&QPushButton::clicked,this,[this]{apply(true);});
    connect(cancel,&QPushButton::clicked,this,&QWidget::hide);
    hide();
}
void LoopEditor::open(const Motion &motion,int property,int frame,int length,bool noOpacity,
                      int selectedPrior,const QVector<int> &selected) {
    channel=property;
    limit=length;
    track=motion.tracks[channel];
    count=noOpacity ? Opacity : ChannelCount;
    const int target=loopTarget(track,frame);
    if (target<0 || property>=count) return hide();
    const QSignalBlocker block(end);
    end->setRange(track.keys.firstKey()+2,std::max(target+1,length));
    end->setValue(target+1);
    for (int i=0;i<ChannelCount;++i) {
        boxes[i]->setVisible(i<count);
        const bool paired=channel<=PositionY && i<=PositionY && motion.linkedPosition(target);
        const int start=track.loopStart(target);
        const QSignalBlocker guard(boxes[i]);
        boxes[i]->setChecked(i==channel || paired || (selectedPrior ? selected.contains(i) :
                             start>=0 && motion.tracks[i].loopStart(target)==start));
        boxes[i]->setEnabled(i!=channel);
    }
    updateRange(true);
    if (selectedPrior) prior->setValue(selectedPrior);
    show();
    for (auto *p=parentWidget();p;p=p->parentWidget())
        if (auto *scroll=qobject_cast<QScrollArea *>(p)) {scroll->ensureWidgetVisible(this);break;}
}
void LoopEditor::updateRange(bool reset) {
    timer->stop();
    cycle->hide();
    const auto times=track.keys.keys();
    const int last=end->value()-1;
    const auto it=std::lower_bound(times.cbegin(),times.cend(),last);
    if (it==times.cbegin()) return;
    const QSignalBlocker block(prior);
    prior->setRange(1,int(it-times.cbegin()));
    const auto n=track.keys.value(last).loop;
    if (reset) prior->setValue(std::max(1,n));
    const int first=*(it-prior->value());
    const auto next=track.keys.upperBound(last);
    const int interrupt=next==track.keys.cend() ? limit : std::min(limit,next.key());
    stop=std::min(interrupt,last+1+last-first+1);
    auto text=QString("F%1–%2   ·   %3f per cycle").arg(first+1).arg(last+1).arg(last-first+1);
    if (interrupt<limit) text+=QString("   ·   Next key F%1").arg(interrupt+1);
    span->setText(text);
    findChild<QPushButton *>("loopPreview")->setEnabled(bool(preview) && stop>last+1);
    seam->setVisible(bool(preview));
    if (preview) {
        QPixmap image(440,154);
        image.setDevicePixelRatio(2.);
        image.fill(QColor(ui::well));
        QPainter p(&image);
        p.setPen(QColor(ui::text));
        for (int i:{0,1}) {
            const int frame=i?first:last;
            const auto sample=preview(channels(),last,prior->value(),frame);
            p.drawImage(QRectF(i*110+55-sample.width()/4.,30-sample.height()/4.,
                               sample.width()/2.,sample.height()/2.),sample);
            p.drawText(QRect(i*110,59,110,18),Qt::AlignCenter,
                       QString(i?"First  F%1":"Last  F%1").arg(frame+1));
        }
        p.end();
        seam->setPixmap(image);
    }
    remove->setEnabled(n>0);
}
QVector<int> LoopEditor::channels() const {
    QVector<int> selected{channel};
    for (int i=0;i<count;++i) if (i!=channel && boxes[i]->isChecked()) selected.append(i);
    return selected;
}
void LoopEditor::apply(bool removing) {
    hide();
    if (commit) commit(channels(),end->value()-1,removing?0:prior->value());
}
}
