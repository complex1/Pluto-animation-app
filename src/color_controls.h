#pragma once
#include <QtWidgets>
#include <algorithm>
#include <cmath>
#include <numbers>

// The drawing color panel and embedded color editors share CSS parsing,
// hue continuity, checkerboards and pointer behavior.
namespace cel::color_controls {
// Use CSS channel order for the user-facing field and the portable file.
// QColor's eight-digit parser expects alpha first.
inline QString hex(QColor c) {
    QString text=c.name().toUpper();
    if (c.alpha()!=255) text+=QString("%1").arg(c.alpha(),2,16,QChar('0')).toUpper();
    return text;
}
inline QColor parseHex(QString value) {
    value=value.trimmed();
    if (value.startsWith('#')) value.remove(0,1);
    static const QRegularExpression valid("^[A-Fa-f0-9]{6}([A-Fa-f0-9]{2})?$");
    if (!valid.match(value).hasMatch()) return {};
    QColor c("#"+value.left(6));
    if (value.size()==8) c.setAlpha(value.right(2).toInt(nullptr,16));
    return c;
}
inline void checker(QPainter &p,QRectF r) {
    QPixmap checks(10,10);
    checks.fill(QColor("#65707c"));
    QPainter q(&checks);
    q.fillRect(0,0,5,5,QColor("#a4aeb9"));
    q.fillRect(5,5,5,5,QColor("#a4aeb9"));
    q.end();
    p.fillRect(r,QBrush(checks));
}
// Draw in logical pixels. The extra space around each sample belongs to
// the same color, so a pen can miss its edge without hitting the next one.
inline constexpr int swatchSide=10, swatchPitch=22;
inline constexpr QSize swatchSize{swatchSide,swatchSide};
inline QIcon swatchIcon(QColor first,QColor second={}) {
    const int width=second.isValid()?2*swatchSide+3:swatchSide;
    QPixmap image(width*2,swatchSide*2);
    image.setDevicePixelRatio(2);
    image.fill(Qt::transparent);
    QPainter painter(&image);
    auto sample=[&](int x,QColor color){
        const QRect square(QPoint(x,0),swatchSize);
        if (color.alpha()!=255) checker(painter,square);
        painter.fillRect(square,color);
    };
    sample(0,first);
    if (second.isValid()) sample(width-swatchSide,second);
    painter.end();
    return QIcon(image);
}
inline QIcon gradientSwatchIcon(const QGradientStops &stops) {
    QPixmap image(swatchSize*2);
    image.setDevicePixelRatio(2);
    image.fill(Qt::transparent);
    QPainter painter(&image);
    const QRect square(QPoint(),swatchSize);
    checker(painter,square);
    QLinearGradient ramp(0,0,swatchSide,0);
    ramp.setStops(stops);
    painter.fillRect(square,ramp);
    painter.end();
    return QIcon(image);
}
inline void paletteButton(QPushButton *button,QColor color) {
    button->setIcon(swatchIcon(color));
    button->setIconSize(swatchSize);
    button->setFixedHeight(swatchPitch);
    button->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Fixed);
    button->setCursor(Qt::PointingHandCursor);
    button->setStyleSheet("QPushButton{background:transparent;border:0;padding:0;min-height:0;}"
                          "QPushButton:hover,QPushButton:focus,QPushButton:pressed{background:rgba(128,128,128,55);}"
                          "QPushButton:checked{border:1px solid rgba(160,160,160,180);border-radius:4px;}");
}
inline void ring(QPainter &p,QPointF at,double radius) {
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(QColor(12,15,20,210),4));
    p.drawEllipse(at,radius,radius);
    p.setPen(QPen(Qt::white,2));
    p.drawEllipse(at,radius,radius);
}
// Keep hue and saturation independent from the quantized RGB values.
// Dragging the value to black and back must restore the same hue.
struct Tone {
    double h=0,s=0,v=0;
    QColor color;
    void read(QColor c) {
        color=QColor::fromRgba(c.rgba());
        const auto hsv=color.toHsv();
        if (hsv.hsvHueF()>=0) h=hsv.hsvHueF();
        if (hsv.value()) s=hsv.hsvSaturationF();
        v=hsv.valueF();
    }
    void setHsv(double hue,double sat,double val) {
        h=hue;s=sat;v=val;
        color=QColor::fromRgba(QColor::fromHsvF(h,s,v,color.alphaF()).rgba());
    }
};
class Spectrum final : public QWidget {
    enum Part {None, Hue, Square};
    Part drag=None;
    double radius() const {return std::min(width(),height())*.5-4;}
    double band() const {return radius()*.172;}
    QPointF center() const {return {width()*.5,height()*.5};}
    QRectF square() const {
        if (classic) return {8.,8.,width()-16.,height()-50.};
        const double d=(radius()-band()-6.)/std::sqrt(2.);
        return {center()-QPointF(d,d),QSizeF(2*d,2*d)};
    }
    QRectF stripe() const {return {8.,height()-27.,width()-16.,18.};}
    void moveTo(QPointF p,bool final) {
        if (drag==None) return;
        auto t=tone;
        if (drag==Hue) {
            if (classic) t.h=std::clamp((p.x()-stripe().x())/stripe().width(),0.,.99999);
            else {
                const auto d=p-center();
                t.h=std::atan2(-d.y(),d.x())/(2*std::numbers::pi);
                if (t.h<0) t.h+=1;
            }
        } else {
            t.s=std::clamp((p.x()-square().left())/square().width(),0.,1.);
            t.v=1-std::clamp((p.y()-square().top())/square().height(),0.,1.);
        }
        if (final) drag=None;
        changed(t.h,t.s,t.v,final);
    }
    void mousePressEvent(QMouseEvent *e) override {
        if (e->button()!=Qt::LeftButton) return;
        const auto p=e->position();
        const double r=QLineF(center(),p).length();
        if (square().contains(p)) drag=Square;
        else if (classic ? stripe().adjusted(-3,-3,3,3).contains(p) :
                 r>=radius()-band()-3 && r<=radius()+3) drag=Hue;
        moveTo(p,false);
    }
    void mouseMoveEvent(QMouseEvent *e) override {moveTo(e->position(),false);}
    void mouseReleaseEvent(QMouseEvent *e) override {moveTo(e->position(),true);}
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(Qt::NoPen);
        const auto rect=square();
        const auto hue=QColor::fromHsvF(tone.h,1,1);
        QLinearGradient sv(rect.topLeft(),rect.topRight());
        sv.setColorAt(0,Qt::white);sv.setColorAt(1,hue);
        p.fillRect(rect,sv);
        QLinearGradient dark(rect.topLeft(),rect.bottomLeft());
        dark.setColorAt(0,QColor(0,0,0,0));dark.setColorAt(1,Qt::black);
        p.fillRect(rect,dark);
        QPointF handle;
        if (classic) {
            QLinearGradient gradient(stripe().topLeft(),stripe().topRight());
            for (int i=0;i<=6;++i) gradient.setColorAt(i/6.,QColor::fromHsvF(i%6/6.,1,1));
            p.setBrush(gradient);p.drawRoundedRect(stripe(),5,5);
            handle={stripe().x()+tone.h*stripe().width(),stripe().center().y()};
        } else {
            QConicalGradient gradient(center(),0);
            for (int i=0;i<=6;++i) gradient.setColorAt(i/6.,QColor::fromHsvF(i%6/6.,1,1));
            const double r=radius()-band()*.5;
            p.setPen(QPen(gradient,band()));p.setBrush(Qt::NoBrush);
            p.drawEllipse(center(),r,r);
            const auto a=2*std::numbers::pi*tone.h;
            handle=center()+QPointF(std::cos(a),-std::sin(a))*r;
        }
        ring(p,handle,7.);
        ring(p,{rect.left()+tone.s*rect.width(),rect.bottom()-tone.v*rect.height()},6.);
    }
public:
    Tone tone;
    bool classic=false;
    std::function<void(double,double,double,bool)> changed;
    void cancel() {drag=None;}
    Spectrum() {
        setObjectName("colorField");setMinimumSize(206,206);setCursor(Qt::CrossCursor);
        setAccessibleName("Hue, saturation and value");
    }
};

enum Channel {Hue,Sat,Value,Red,Green,Blue,Alpha,ChannelCount};
inline const QStringList labels={"Hue","Sat","Value","Red","Green","Blue","Opacity"};
inline constexpr int limits[]={359,100,100,255,255,255,100};
inline constexpr const char *ids[]={"colorHue","colorSat","colorValue","colorRed","colorGreen","colorBlue","colorOpacity"};

// Scrolling a narrow inspector must not edit the value under the cursor.
class Number final : public QSpinBox {
    void wheelEvent(QWheelEvent *e) override {e->ignore();}
};

class ColorBar final : public QSlider {
    void wheelEvent(QWheelEvent *e) override {e->ignore();}
    int index;
    QRectF track() const {return {8.,height()*.5-5.,width()-16.,10.};}
    void sample(double x) {setValue(qRound(maximum()*std::clamp((x-track().left())/track().width(),0.,1.)));}
    void mousePressEvent(QMouseEvent *e) override {
        if (e->button()==Qt::LeftButton) {setSliderDown(true);sample(e->position().x());}
    }
    void mouseMoveEvent(QMouseEvent *e) override {if (isSliderDown()) sample(e->position().x());}
    void mouseReleaseEvent(QMouseEvent *e) override {
        if (isSliderDown()) {sample(e->position().x());setSliderDown(false);}
    }
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const auto area=track();
        QLinearGradient gradient(area.topLeft(),area.topRight());
        auto c=tone.color;c.setAlpha(255);
        if (index==Hue) {
            for (int i=0;i<=6;++i) gradient.setColorAt(i/6.,QColor::fromHsvF(i%6/6.,1,1));
        } else for (int i=0;i<=1;++i) {
            switch (index) {
            case Sat: c=QColor::fromHsvF(tone.h,i,1);break;
            case Value: c=QColor::fromHsvF(tone.h,tone.s,i);break;
            case Red: c.setRed(255*i);break;
            case Green: c.setGreen(255*i);break;
            case Blue: c.setBlue(255*i);break;
            case Alpha: c.setAlpha(255*i);break;
            }
            gradient.setColorAt(i,c);
        }
        if (index==Alpha) {
            QPainterPath mask;mask.addRoundedRect(area,4,4);
            p.save();p.setClipPath(mask);checker(p,area);p.restore();
        }
        p.setPen(Qt::NoPen);p.setBrush(gradient);p.drawRoundedRect(area,4,4);
        ring(p,{area.left()+area.width()*value()/maximum(),area.center().y()},5.8);
    }
public:
    Tone tone;
    explicit ColorBar(int i):QSlider(Qt::Horizontal),index(i) {
        setObjectName(QString(ids[i])+"Bar");setAccessibleName(labels[i]);
        setRange(0,limits[i]);setMinimumSize(80,20);setCursor(Qt::PointingHandCursor);
    }
};

}
