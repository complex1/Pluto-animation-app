#include "inline_curve.h"
#include "puppet_keys.h"
#include "pen_value.h"
#include "workspace_icons.h"
#include <QtWidgets>
#include <algorithm>
#include <cmath>

namespace cel {
namespace {
template<class Pin>
auto &trackFor(Pin &pin,int channel) {
    return channel==PositionX ? pin.x : channel==PositionY ? pin.y : pin.rotation;
}

// Match the Motion panel. A key owns the interval to its right, except
// at the final key where the interval on the left is still editable.
auto segment(const Track &track,int frame) {
    const auto &keys=track.keys;
    auto right=keys.upperBound(frame);
    if (right==keys.cbegin()) return right;
    if (right==keys.cend() && keys.size()>1) --right;
    return std::prev(right);
}

}

class PuppetKeys::Graph final : public CurveGraph {};
PuppetKeys::PuppetKeys(QWidget *parent):QWidget(parent) {
    setObjectName("puppetKeys");
    setAccessibleName("Puppet keyframes");
    auto *body=new QVBoxLayout(this);
    body->setContentsMargins(0,0,0,0);
    body->setSpacing(4);
    auto row=[&] {
        auto *r=new QHBoxLayout;
        r->setSpacing(4);
        body->addLayout(r);
        return r;
    };
    auto icon=[](QHBoxLayout *line,QString id,Glyph glyph,QString hint) {
        auto *b=new QPushButton;
        iconButton(b,glyph,hint,26);
        b->setObjectName("puppet"+id);
        line->addWidget(b);
        return b;
    };
    setStyleSheet(ui::style(R"(
        QWidget#puppetKeys QPushButton[parameter=true]{padding:1px 3px;text-align:left;background:transparent;color:@text;}
        QWidget#puppetKeys QPushButton[parameter=true]:checked{color:@accent;font-weight:600;border:1px solid transparent;}
        QWidget#puppetKeys QPushButton[parameter=true]:hover{background:@hover;}
        QWidget#puppetKeys QPushButton[parameter=true]:focus,QWidget#puppetKeys QDoubleSpinBox:focus{border:1px solid @accent;}
    )"));
    auto combo=[](QHBoxLayout *line,QString id,QString hint) {
        auto *box=new QComboBox;
        box->setObjectName("puppet"+id);
        box->setAccessibleName(hint);
        box->setToolTip(hint);
        box->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Fixed);
        box->setFixedHeight(26);
        line->addWidget(box,1);
        return box;
    };
    auto *pinRow=row();
    pinRow->setObjectName("puppetPinRow");
    pins=combo(pinRow,"Pin","Select a pin on the mesh");
    connect(pins,&QComboBox::currentIndexChanged,this,[this](int i) {
        if (i>=0 && !playing && pinSelected) pinSelected(i);
    });

    for (int i:{PositionX,PositionY,Rotation}) {
        auto *bar=row();
        auto &field=fields[i];
        const auto id=QString(i==PositionX?"X":i==PositionY?"Y":"Rotation");
        const auto name=channelName(i);
        auto *label=field.label=new QPushButton(name);
        label->setObjectName("puppetLabel"+id);
        label->setProperty("parameter",true);
        label->setCheckable(true);
        label->setCursor(Qt::PointingHandCursor);
        label->setToolTip("Show "+name+" keys");
        label->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Fixed);
        label->setFixedHeight(26);
        bar->addWidget(label,1);
        connect(label,&QPushButton::clicked,this,[this,i]{focusProperty(i);});
        auto *number=field.number=new QDoubleSpinBox;
        number->setObjectName("puppet"+id);
        number->setAccessibleName(name);
        number->setRange(channelMin(i),channelMax(i));
        number->setDecimals(2);
        number->setSuffix(i==Rotation?"°":" px");
        number->setButtonSymbols(QAbstractSpinBox::NoButtons);
        number->setKeyboardTracking(false);
        number->setAlignment(Qt::AlignRight);
        number->setFixedSize(108,26);
        penValue(number);
        number->installEventFilter(this);
        if (auto *edit=number->findChild<QLineEdit *>()) edit->installEventFilter(this);
        bar->addWidget(number);
        connect(number,&QDoubleSpinBox::valueChanged,this,[this,i](double v) {
            if (!fields[i].number->isEnabled()) return;
            focusProperty(i);
            if (valueChanged) valueChanged(i,v);
        });
        field.diamond=icon(bar,id+"Key",Glyph::Key,"Add "+name+" key");
        field.diamond->setCheckable(true);
        connect(field.diamond,&QPushButton::clicked,this,[this,i] {
            focusProperty(i);
            toggleKey();
        });
    }

    auto *timing=row();
    previous=icon(timing,"PreviousKey",Glyph::Previous,"Previous property key");
    ease=combo(timing,"Ease","Outgoing easing for the focused property");
    for (int i=0;i<int(Ease::Count);++i) ease->addItem(easeName(Ease(i)));
    connect(ease,&QComboBox::currentIndexChanged,this,[this](int i){
        if (i>=0 && i<int(Ease::Count)) changeEase(Ease(i));
    });
    next=icon(timing,"NextKey",Glyph::Next,"Next property key");
    connect(previous,&QPushButton::clicked,this,[this]{jumpKey(-1);});
    connect(next,&QPushButton::clicked,this,[this]{jumpKey(1);});

    custom=new QWidget;
    auto *box=new QVBoxLayout(custom);
    box->setContentsMargins(0,0,0,0);
    box->setSpacing(4);
    graph=new Graph;
    graph->setObjectName("puppetCurve");
    graph->adjust=[this](EaseCurve c,bool final){
        if (playing || !ease->isEnabled()) return;
        syncCurve(c);
        auto result=eased(Ease::Custom,c);
        if (!final) {
            if (preview) preview(result);
        } else if (changed) changed(std::move(result));
    };
    box->addWidget(graph);
    auto *coords=new QHBoxLayout;
    coords->setSpacing(3);
    box->addLayout(coords);
    for (int i=0;i<4;++i) {
        const auto handle=QString(i%2?"Y":"X")+QString::number(i/2+1);
        auto *field=values[i]=new QDoubleSpinBox;
        field->setObjectName("puppetCurve"+handle);
        const auto hint=handle+"  ·  "+(i<2?"Outgoing ":"Incoming ")+(i%2?"progress":"time");
        field->setAccessibleName(hint);
        field->setToolTip(hint);
        field->setKeyboardTracking(false);
        field->setButtonSymbols(QAbstractSpinBox::NoButtons);
        field->setAlignment(Qt::AlignCenter);
        field->setDecimals(3);
        field->setSingleStep(.01);
        field->setFixedHeight(24);
        field->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Fixed);
        penValue(field);
        field->setStyleSheet(ui::style(i<2?"color:@accent;padding:1px;":"color:@text;padding:1px;"));
        coords->addWidget(field,1);
        connect(field,&QDoubleSpinBox::valueChanged,this,[this]{
            changeEase(Ease::Custom,EaseCurve{values[0]->value(),values[1]->value(),
                                            values[2]->value(),values[3]->value(),overshoot->isChecked()});
        });
    }
    overshoot=icon(coords,"CurveOvershoot",Glyph::Curve,"Allow Bézier overshoot");
    overshoot->setCheckable(true);
    connect(overshoot,&QPushButton::clicked,this,[this](bool on) {
        auto curve=graph->curve;
        curve.overshoot=on;
        if (!on) {
            curve.y1=std::clamp(curve.y1,0.,1.);
            curve.y2=std::clamp(curve.y2,0.,1.);
        }
        changeEase(Ease::Custom,curve);
    });
    auto *curveTools=new QHBoxLayout;
    curveTools->setContentsMargins(0,0,0,0);
    curveTools->setSpacing(4);
    box->addLayout(curveTools);
    curveTools->addStretch();
    auto *copy=icon(curveTools,"CurveCopy",Glyph::Copy,"Copy this curve for another property");
    auto *paste=icon(curveTools,"CurvePaste",Glyph::Paste,"Paste a curve from another animation inspector");
    connect(copy,&QPushButton::clicked,this,[this]{InlineCurve::clipboard=graph->curve;});
    connect(paste,&QPushButton::clicked,this,[this]{
        if (InlineCurve::clipboard && ease->isEnabled() && !playing)
            changeEase(Ease::Custom,*InlineCurve::clipboard);
    });
    body->addWidget(custom);
    tuning=new InlineCurve(body,"puppetPreset");
    tuning->changed=[this](EaseCurve curve){
        if (ease->currentIndex()>int(Ease::Hold)) changeEase(Ease(ease->currentIndex()),curve);
    };
    auto *footer=row();
    automatic=new QPushButton("Auto key");
    automatic->setObjectName("puppetAuto");
    automatic->setCheckable(true);
    automatic->setChecked(true);
    automatic->setToolTip("Start keying static properties. Animated properties always key edits.");
    footer->addWidget(automatic,1);
    connect(automatic,&QPushButton::toggled,this,[this](bool enabled) {
        if (autoKeyChanged) autoKeyChanged(enabled);
    });
    all=new QPushButton("Key pose");
    all->setIcon(workspaceIcon(Glyph::KeyAll));
    all->setObjectName("puppetKeyAll");
    all->setToolTip("Key all pins and properties  ·  Return");
    all->setAccessibleName(all->toolTip());
    all->setAutoDefault(false);
    footer->addWidget(all,1);
    connect(all,&QPushButton::clicked,this,[this]{if (keyAll) keyAll();});
    sync({}, {},0,0,1,false);
}

void PuppetKeys::setAutoKey(bool enabled) {
    const QSignalBlocker quiet(automatic);
    automatic->setChecked(enabled);
}

bool PuppetKeys::eventFilter(QObject *object,QEvent *event) {
    if (event->type()==QEvent::MouseButtonPress || event->type()==QEvent::FocusIn) {
        if (event->type()==QEvent::FocusIn) {
            const auto reason=static_cast<QFocusEvent *>(event)->reason();
            if (reason!=Qt::MouseFocusReason && reason!=Qt::TabFocusReason &&
                reason!=Qt::BacktabFocusReason) return false;
        }
        for (int i:{PositionX,PositionY,Rotation})
            if (object==fields[i].number || object->parent()==fields[i].number) focusProperty(i);
    }
    return QWidget::eventFilter(object,event);
}

void PuppetKeys::focusProperty(int i) {
    setProperty(i);
    if (propertySelected) propertySelected(channel);
}

void PuppetKeys::setProperty(int i) {
    if (i<PositionX || i>Rotation) return;
    channel=i;
    for (int c:{PositionX,PositionY,Rotation}) fields[c].label->setChecked(c==channel);
    previous->setEnabled(!playing && adjacent(-1)>=0);
    next->setEnabled(!playing && adjacent(1)>=0);
    syncEasing();
}

// Draw a gesture's current coordinates without touching the authoritative
// tracks, playhead or undo state. At release sync() restores the saved pose.
void PuppetKeys::showPose(const PuppetPin &pin) {
    for (int i:{PositionX,PositionY,Rotation}) {
        auto *num=fields[i].number;
        const QSignalBlocker quiet(num);
        num->setSpecialValueText({});
        num->setValue(i==Rotation ? pin.angle : i==PositionX ? pin.position.x() : pin.position.y());
    }
}

void PuppetKeys::sync(const PuppetAnimation &value,const QSet<int> &selected,int f,int first,int last,bool running) {
    animation=value;
    selection=selected;
    frame=f;
    begin=first;
    end=last;
    playing=running;
    const QSignalBlocker quiet(pins);
    const auto n=animation.pins.size();
    if (pins->count()!=n) {
        pins->clear();
        for (int i=0;i<n;++i) pins->addItem(QString("Pin %1").arg(i+1));
    }
    const int single=selection.size()==1 ? *selection.cbegin() : -1;
    const bool one=single>=0 && single<n;
    const bool editable=!playing && frame>=begin && frame<end;
    pins->setEnabled(n && editable);
    pins->setPlaceholderText(!n ? "Click the mesh to add a pin" :
        selection.isEmpty() ? "All pins" : QString("%1 pins selected").arg(selection.size()));
    pins->setCurrentIndex(one ? single : -1);
    automatic->setEnabled(editable);
    all->setEnabled(n && editable);
    for (int c:{PositionX,PositionY,Rotation}) {
        auto &field=fields[c];
        auto *num=field.number;
        const QSignalBlocker stop(num);
        num->setEnabled(one && editable);
        num->setSpecialValueText(one ? QString{} : QString("—"));
        num->setValue(one ? trackFor(animation.pins.at(single),c).value(frame) : channelMin(c));
        bool keyed=true,animated=false,found=false;
        for (int i=0;i<n;++i) {
            if (!chosen(i)) continue;
            found=true;
            const auto &keys=trackFor(animation.pins.at(i),c).keys;
            keyed&=keys.contains(frame);
            animated|=!keys.isEmpty();
        }
        auto *b=field.diamond;
        b->setEnabled(found && editable);
        field.label->setEnabled(found && editable);
        b->setChecked(found && keyed);
        b->setIcon(b->isChecked()?workspaceIcon(Glyph::Keyed,QColor(ui::accent)):
                   animated?workspaceIcon(Glyph::KeyBetween,QColor(ui::accent)):workspaceIcon(Glyph::Key));
        const auto hint=(b->isChecked()?"Remove ":"Add ")+channelName(c)+" key";
        b->setAccessibleName(hint);
        b->setToolTip(!b->isChecked() && animated ? hint+" · Edits insert a key" : hint);
    }
    setProperty(channel);
}

bool PuppetKeys::cancelPreview() {
    if (!graph->cancel()) return false;
    syncCurve(graph->curve);
    return true;
}

int PuppetKeys::adjacent(int direction) const {
    int candidate=-1;
    for (int i=0;i<animation.pins.size();++i) {
        if (!chosen(i)) continue;
        const auto &keys=trackFor(animation.pins.at(i),channel).keys;
        if (direction<0) {
            auto left=keys.lowerBound(frame);
            if (left==keys.cbegin()) continue;
            const int time=(--left).key();
            if (time>=begin && time<end) candidate=std::max(candidate,time);
        } else {
            auto right=keys.upperBound(frame);
            if (right==keys.cend()) continue;
            const int time=right.key();
            if (time>=begin && time<end && (candidate<0 || time<candidate)) candidate=time;
        }
    }
    return candidate;
}

bool PuppetKeys::jumpKey(int direction) {
    if (!seek || playing || !direction) return false;
    const int destination=adjacent(direction);
    if (destination<0) return false;
    seek(destination);
    return true;
}

bool PuppetKeys::toggleKey() {
    if (playing || !changed || !fields[channel].diamond->isEnabled()) return false;
    bool remove=true;
    for (int i=0;i<animation.pins.size();++i)
        if (chosen(i) && !trackFor(animation.pins.at(i),channel).keys.contains(frame)) remove=false;
    auto result=animation;
    for (int i=0;i<result.pins.size();++i) {
        if (!chosen(i)) continue;
        auto &pin=result.pins[i];
        auto motion=pin.motion();
        if (remove) motion.deleteKey(channel,frame);
        else {
            if (anchorFirst && frame>begin && motion.tracks[channel].keys.isEmpty())
                motion.setKey(channel,begin);
            motion.setKey(channel,frame);
        }
        trackFor(pin,channel)=motion.tracks[channel];
    }
    changed(std::move(result));
    return true;
}

void PuppetKeys::syncCurve(const EaseCurve &curve) {
    const double v[]={curve.x1,curve.y1,curve.x2,curve.y2};
    for (int i=0;i<4;++i) {
        const QSignalBlocker block(values[i]);
        const bool allow=curve.overshoot && i%2;
        values[i]->setRange(allow?-2.:0.,allow?3.:1.);
        values[i]->setValue(v[i]);
    }
    overshoot->setChecked(curve.overshoot);
}

void PuppetKeys::syncEasing() {
    cancelPreview();
    std::optional<Key> reference;
    double phase=0.;
    bool mixed=false;
    for (int i=0;i<animation.pins.size();++i) {
        if (!chosen(i)) continue;
        const auto &t=trackFor(animation.pins.at(i),channel);
        const auto left=segment(t,frame);
        if (left==t.keys.cend()) continue;
        if (!reference) {
            reference=*left;
            const auto right=std::next(left);
            if (right!=t.keys.cend())
                phase=std::clamp(double(frame-left.key())/(right.key()-left.key()),0.,1.);
        } else if (left->ease!=reference->ease ||
                   (left->ease==Ease::Custom && left->curve!=reference->curve)) mixed=true;
    }
    const QSignalBlocker quiet(ease);
    ease->setEnabled(fields[channel].diamond->isEnabled() && reference.has_value());
    ease->setPlaceholderText(mixed?"Mixed":"No keys");
    ease->setCurrentIndex(reference && !mixed?int(reference->ease):-1);
    const bool show=reference && !mixed && reference->ease==Ease::Custom;
    tuning->showKey(reference && !mixed && !show ? reference->ease : Ease::Linear,
                    reference ? reference->curve : EaseCurve{});
    tuning->setEnabled(ease->isEnabled() && !playing);
    custom->setVisible(show);
    custom->setEnabled(ease->isEnabled());
    if (show) {
        syncCurve(reference->curve);
        graph->sync(reference->curve,phase);
    }
}

PuppetAnimation PuppetKeys::eased(Ease mode,std::optional<EaseCurve> curve) const {
    auto result=animation;
    for (int i=0;i<result.pins.size();++i) {
        if (!chosen(i)) continue;
        auto &track=trackFor(result.pins[i],channel);
        const auto key=segment(track,frame);
        if (key==track.keys.cend()) continue;
        auto updated=*key;
        updated.ease=mode;
        // A mixed selection must resolve to one editable curve, even
        // when the channels had different saved control points.
        if (!curve && mode==Ease::Custom) curve=key->curve;
        if (curve) updated.curve=*curve;
        if (updated==*key) continue;
        track.keys.insert(key.key(),updated);
    }
    return result;
}

void PuppetKeys::changeEase(Ease mode,std::optional<EaseCurve> curve) {
    if (!changed || playing || !ease->isEnabled()) return;
    auto result=eased(mode,curve);
    if (result.pins!=animation.pins) changed(std::move(result));
}

} // namespace cel
