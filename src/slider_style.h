#pragma once
#include "direct_slider.h"
#include "ui_theme.h"
#include <QCursor>
#include <QSpinBox>

namespace cel {
// Reserve the full text line for input. Only the thumb and rail are painted.
inline constexpr int SliderRowHeight=26;
inline constexpr int SliderThumbSize=10;
inline QString propertySliderStyle() {
    return ui::style(R"(
        QSlider::groove:horizontal{height:4px;background:@line;border-radius:2px;}
        QSlider::sub-page:horizontal{background:@accent;border-radius:2px;}
        QSlider::handle:horizontal{background:@text;width:10px;margin:-3px 0;border-radius:5px;}
        QSlider::handle:horizontal:hover,QSlider::handle:horizontal:focus{background:@accent;}
        QSlider::handle:horizontal:disabled{background:@dim;}
        QSlider::sub-page:horizontal:disabled{background:@line;}
    )");
}

// Keep native slider signals for tools that preview throughout a drag and
// commit to history only on release.
inline DirectSlider *makePropertySlider() {
    auto *slider=new DirectSlider;
    slider->setStyleSheet(propertySliderStyle());
    slider->setFixedHeight(SliderRowHeight);
    slider->setMinimumWidth(38);
    slider->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Fixed);
    slider->setCursor(Qt::PointingHandCursor);
    return slider;
}
inline void styleSliderValue(QAbstractSpinBox *box,int width=0) {
    if (width>0) box->setFixedWidth(width);
    box->setFixedHeight(SliderRowHeight-2);
    box->setButtonSymbols(QAbstractSpinBox::NoButtons);
    box->setAlignment(Qt::AlignRight|Qt::AlignVCenter);
    box->setCursor(Qt::SizeHorCursor);
    box->setStyleSheet(ui::style("QAbstractSpinBox{background:@well;color:@text;border:1px solid transparent;"
                                 "border-radius:4px;padding:1px 4px;}QAbstractSpinBox:disabled{color:@dim;}"
                                 "QAbstractSpinBox:focus{border-color:@accent;}"));
}
inline QSpinBox *percentageReadout(QSlider *slider) {
    auto *box=new QSpinBox;
    box->setObjectName(slider->objectName()+"Value");
    box->setAccessibleName(slider->accessibleName());
    box->setToolTip(slider->toolTip());
    box->setKeyboardTracking(false);
    box->setRange(0,100);
    box->setSuffix("%");
    box->setValue(slider->value());
    styleSliderValue(box,50);
    QObject::connect(slider,&QSlider::valueChanged,box,&QSpinBox::setValue);
    QObject::connect(box,&QSpinBox::valueChanged,slider,&QSlider::setValue);
    return box;
}
}
