#pragma once
#include "motion.h"
#include "ui_theme.h"
#include <QtWidgets>
#include <functional>
#include <algorithm>
namespace cel {
class CurveGraph : public QWidget {
public:
    EaseCurve curve;
    double phase=0.;
    std::function<void(EaseCurve,bool)> adjust;
    CurveGraph() {
        setObjectName("curveGraph");
        setAccessibleName("Custom Bézier curve");
        setToolTip("Drag the blue handle to adjust the start and the white handle to adjust the end.");
        setFixedHeight(88);
        setMouseTracking(true);
    }
    void sync(EaseCurve c,double t) {
        curve=c;
        phase=t;
        update();
    }
    bool cancel() {
        if (drag<0) return false;
        drag=-1;
        curve=original;
        unsetCursor();
        update();
        return true;
    }
protected:
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(QColor(ui::line));
        p.setBrush(QColor(ui::well));
        p.drawRoundedRect(rect().adjusted(0,0,-1,-1),5,5);
        p.setPen(QColor(ui::bar));
        for (int i=0;i<=4;++i) {
            p.drawLine(point(i*.25,0),point(i*.25,1));
            p.drawLine(point(0,i*.25),point(1,i*.25));
        }
        const auto a=point(0,0),b=point(1,1);
        p.setPen(QPen(QColor(ui::line),1,Qt::DashLine));
        p.drawLine(a,b);
        QPainterPath path(a);
        path.cubicTo(handle(0),handle(1),b);
        p.setPen(QPen(QColor(ui::text),1.8));
        p.setBrush(Qt::NoBrush);
        p.drawPath(path);
        for (int i=0;i<2;++i) {
            const auto color=QColor(i?ui::muted:ui::accent);
            p.setPen(QPen(color,1.7));
            p.drawLine(i?b:a,handle(i));
            p.setBrush(drag==i?color:QColor(ui::well));
            p.drawEllipse(handle(i),5,5);
        }
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(ui::playhead));
        p.drawEllipse(point(phase,curve.value(phase)),3,3);
    }
    void mousePressEvent(QMouseEvent *e) override {
        if (e->button()!=Qt::LeftButton) return;
        drag=hit(e->position());
        start=e->position();
        if (drag<0) return;
        original=curve;
        moved=false;
        offset=handle(drag)-start;
        setCursor(Qt::ClosedHandCursor);
    }
    void mouseMoveEvent(QMouseEvent *e) override {
        if (drag<0) setCursor(hit(e->position())<0?Qt::ArrowCursor:Qt::OpenHandCursor);
        else if (e->buttons()&Qt::LeftButton) {
            const auto previous=curve;
            moveHandle(e->position());
            if (previous==curve) return;
            moved=true;
            if (adjust) adjust(curve,false);
        }
    }
    void mouseReleaseEvent(QMouseEvent *e) override {
        if (drag<0 || e->button()!=Qt::LeftButton) return;
        moveHandle(e->position());
        drag=-1;
        setCursor(Qt::OpenHandCursor);
        // Even returning to the original handle must end the canvas preview.
        if (adjust && (moved || curve!=original)) adjust(curve,true);
    }
private:
    int drag=-1;
    QPointF start,offset;
    EaseCurve original;
    bool moved=false;
    QRectF area() const {return QRectF(rect()).adjusted(9,9,-9,-9);}
    QPointF point(double x,double y) const {
        const auto r=area();
        if (curve.overshoot) y=(y+2.)/5.;
        return {r.left()+x*r.width(),r.bottom()-y*r.height()};
    }
    QPointF handle(int i) const {return i?point(curve.x2,curve.y2):point(curve.x1,curve.y1);}
    int hit(QPointF at) const {
        const auto a=QLineF(handle(0),at).length(), b=QLineF(handle(1),at).length();
        return std::min(a,b)>11?-1:a<=b?0:1;
    }
    void moveHandle(QPointF at) {
        if (at==start) {
            curve=original;
            update();
            return;
        }
        at+=offset;
        const auto r=area();
        double x=std::clamp((at.x()-r.left())/r.width(),0.,1.);
        double y=std::clamp((r.bottom()-at.y())/r.height(),0.,1.);
        if (curve.overshoot) y=y*5.-2.;
        (drag?curve.x2:curve.x1)=qRound(1000*x)/1000.;
        (drag?curve.y2:curve.y1)=qRound(1000*y)/1000.;
        update();
    }
};


// All inspectors share the same clipboard. One drag writes one history step.
class InlineCurve final : public QWidget {
    CurveGraph *graph=new CurveGraph;
    QPushButton *extend,*reset;
    std::array<QDoubleSpinBox*,7> inputs{};
    static constexpr double EaseCurve::*fields[]={&EaseCurve::x1,&EaseCurve::y1,&EaseCurve::x2,
        &EaseCurve::y2,&EaseCurve::strength,&EaseCurve::amplitude,&EaseCurve::period};
    void populate(EaseCurve c) {
        for (int i=0;i<7;++i) {
            auto *box=inputs[i];
            const QSignalBlocker quiet(box);
            if (i==1 || i==3) box->setRange(c.overshoot?-2.:0.,c.overshoot?3.:1.);
            box->setValue(c.*fields[i]);
        }
        extend->setChecked(c.overshoot);
    }
    QWidget *tools;
public:
    inline static std::optional<EaseCurve> clipboard;
    std::function<void(EaseCurve)> changed;
    explicit InlineCurve(QBoxLayout *parent,const QString &name) {
        setObjectName(name);
        auto *box=new QVBoxLayout(this);
        box->setContentsMargins(0,0,0,0);
        box->setSpacing(3);
        box->addWidget(graph);
        auto *grid=new QGridLayout;
        grid->setSpacing(3);
        box->addLayout(grid);
        const QStringList labels{"X1","Y1","X2","Y2","Strength","Amplitude","Period"};
        const QStringList hints{"Outgoing time","Outgoing progress","Incoming time","Incoming progress",
                                "Preset strength","Rebound or overshoot","Elastic period"};
        for (int i=0;i<7;++i) {
            auto *spin=inputs[i]=new QDoubleSpinBox;
            spin->setObjectName(name+labels[i]);
            spin->setAccessibleName(hints[i]);
            spin->setToolTip(hints[i]);
            spin->setButtonSymbols(QAbstractSpinBox::NoButtons);
            spin->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Fixed);
            spin->setRange(i==6?.05:0.,i==5?3.:i==6?2.:1.);
            spin->setPrefix(labels[i]+"  ");
            spin->setDecimals(3);
            spin->setSingleStep(.01);
            spin->setKeyboardTracking(false);
            grid->addWidget(spin,i/2,i%2);
            connect(spin,&QDoubleSpinBox::valueChanged,this,[this,i](double value){
                auto c=graph->curve;
                c.*fields[i]=value;
                save(c);
            });
        }
        reset=new QPushButton("Reset");
        reset->setObjectName(name+"Reset");
        grid->addWidget(reset,3,1);
        connect(reset,&QPushButton::clicked,this,[this]{save(EaseCurve{});});
        tools=new QWidget;
        auto *line=new QHBoxLayout(tools);
        line->setContentsMargins(0,0,0,0);
        box->addWidget(tools);
        auto button=[&](const QString &label){
            auto *b=new QPushButton(label);
            b->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Fixed);
            line->addWidget(b);
            return b;
        };
        auto *copy=button("Copy"),*paste=button("Paste");
        copy->setObjectName(name+"Copy");
        paste->setObjectName(name+"Paste");
        paste->setToolTip("Paste a curve copied from any animation inspector");
        extend=button("Overshoot");
        extend->setCheckable(true);
        connect(copy,&QPushButton::clicked,this,[this]{clipboard=graph->curve;});
        connect(paste,&QPushButton::clicked,this,[this]{if (clipboard) save(*clipboard);});
        connect(extend,&QPushButton::clicked,this,[this](bool on){
            auto next=graph->curve;
            next.overshoot=on;
            if (!on) {
                next.y1=std::clamp(next.y1,0.,1.);
                next.y2=std::clamp(next.y2,0.,1.);
            }
            save(next);
        });
        graph->adjust=[this](EaseCurve c,bool final){if (final) save(c);else populate(c);};
        parent->addWidget(this);
        hide();
    }
    void save(const EaseCurve &value) {
        if (!value.valid()) return;
        graph->sync(value,graph->phase);
        populate(value);
        if (changed) changed(value);
    }
    void showKey(Ease easing,EaseCurve c,double phase=0.) {
        const bool custom=easing==Ease::Custom;
        const bool tune=easing>Ease::Hold && easing<Ease::Custom && objectName()!="motionInlineCurve";
        if (!custom || graph->curve!=c) graph->cancel();
        setVisible(custom || tune);
        if (!custom && !tune) return;
        graph->setVisible(custom);
        tools->setVisible(custom);
        for (int i=0;i<4;++i) inputs[i]->setVisible(custom);
        inputs[4]->setVisible(tune);
        inputs[5]->setVisible(tune && (easing==Ease::Bounce || easing==Ease::Back || easing==Ease::Elastic));
        inputs[6]->setVisible(tune && easing==Ease::Elastic);
        graph->sync(c,phase);
        populate(c);
    }
};
}
