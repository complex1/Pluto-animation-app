#pragma once
#include <QMouseEvent>
#include <QSlider>
#include <QStyle>
#include <QStyleOptionSlider>
#include <QWheelEvent>
#include <algorithm>

namespace cel {
// Treat a press anywhere on the track and the entire subsequent drag as
// one gesture. Leave keyboard changes to QSlider for native accessibility.
class DirectSlider final : public QSlider {
    void updateAt(const QMouseEvent *e) {
        QStyleOptionSlider opt;
        initStyleOption(&opt);
        const int w=style()->subControlRect(QStyle::CC_Slider,&opt,QStyle::SC_SliderHandle,this).width();
        setValue(QStyle::sliderValueFromPosition(minimum(),maximum(),
            qRound(e->position().x())-w/2,std::max(1,width()-w),opt.upsideDown));
    }
    void mousePressEvent(QMouseEvent *e) override {
        if (e->button()!=Qt::LeftButton) return;
        setSliderDown(true);
        updateAt(e);
    }
    void mouseMoveEvent(QMouseEvent *e) override {if (isSliderDown()) updateAt(e);}
    void mouseReleaseEvent(QMouseEvent *e) override {
        if (e->button()==Qt::LeftButton && isSliderDown()) {
            updateAt(e);
            setSliderDown(false);
        }
    }
    void wheelEvent(QWheelEvent *e) override {e->ignore();}
public:
    DirectSlider():QSlider(Qt::Horizontal) {setFocusPolicy(Qt::StrongFocus);}
};

} // namespace cel
