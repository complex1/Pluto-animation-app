#pragma once
#include "style_track.h"
#include "workspace_icons.h"
#include <QDoubleSpinBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QSignalBlocker>
#include <functional>

namespace cel {
struct StyleControl {
    QDoubleSpinBox *value=nullptr;
    QPushButton *key=nullptr,*timing=nullptr;
    void build(QHBoxLayout *bar,QString id,QString label,std::function<void(bool,double)> change,bool radius=false) {
        bar->addWidget(new QLabel(label),1);
        value=new QDoubleSpinBox;
        value->setObjectName(id);
        value->setAccessibleName(label);
        value->setKeyboardTracking(false);
        value->setRange(0,radius ? 4096 : 100);
        value->setDecimals(2);
        value->setSuffix(radius ? " px" : "%");
        value->setButtonSymbols(QAbstractSpinBox::NoButtons);
        bar->addWidget(value);
        key=new QPushButton;
        key->setCheckable(true);
        key->setObjectName(id+"Key");
        key->setAccessibleName(label+" keyframe");
        key->setFixedSize(29,26);
        bar->addWidget(key);
        timing=new QPushButton;
        iconButton(timing,Glyph::Curve,"Edit "+label+" keys and easing on the timeline",25);
        timing->setObjectName(id+"Timing");
        bar->addWidget(timing);
        QObject::connect(value,&QDoubleSpinBox::valueChanged,value,[change](double v){change(false,v);});
        QObject::connect(key,&QPushButton::clicked,key,[change,this]{change(true,value->value());});
    }
    void sync(const Track &track,int frame,bool canKey=true) const {
        const QSignalBlocker hold(value);
        value->setValue(track.value(frame));
        key->setEnabled(canKey);
        timing->setEnabled(canKey);
        const bool here=track.keys.contains(frame);
        key->setChecked(here);
        key->setIcon(workspaceIcon(here ? Glyph::Keyed : Glyph::Key));
        key->setToolTip((here ? QString("Remove key") : QString("Add key"))+
            QString(" at frame %1 · %2 keys").arg(frame+1).arg(track.keys.size()));
    }
    static void set(Track &track,int frame,bool toggle,double v) {
        if (toggle && track.keys.contains(frame)) {
            const double previous=track.value(frame);
            track.keys.remove(frame);
            if (track.keys.isEmpty()) track.base=previous;
        } else if (toggle) track.keys.insert(frame,Key{track.value(frame)});
        else if (!track.keys.isEmpty()) track.keys[frame].value=v;
        else track.base=v;
    }
};
}
