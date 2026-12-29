#pragma once
#include "brush.h"
#include "ui_theme.h"
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QWidget>
#include <algorithm>
#include <cmath>
#include <functional>

namespace cel {
// A single input curve precedes stamp-specific size, flow, wetness and
// opacity dynamics. The endpoints anchor the input range, not the output.
class PressureCurve final : public QWidget {
    Brush &brush;
    double exponent=1;
    bool compare=false;
    int active=2;
    bool dragging=false;
    QVector<QPointF> original;
    QRectF plot() const {return QRectF(rect()).adjusted(12,12,-12,-12);}
    QPointF position(QPointF p) const {
        const auto r=plot();
        return {r.left()+r.width()*p.x(),r.bottom()-p.y()*r.height()};
    }
    QPointF value(QPointF p) const {
        const auto r=plot();
        return {std::clamp((p.x()-r.left())/r.width(),0.,1.),
                std::clamp((r.bottom()-p.y())/r.height(),0.,1.)};
    }
    void publish(QVector<QPointF> points) {
        brush.pressureCurve=std::move(points);
        // Keep approximate quarter samples for earlier brush readers.
        brush.light=brush.pressureAt(.25)*100;
        brush.medium=brush.pressureAt(.5)*100;
        brush.firm=brush.pressureAt(.75)*100;
        if (changed) changed();
        sync();
    }
    void remove() {
        auto points=brush.pressurePoints();
        if (active<=0 || active>=points.size()-1) return;
        points.remove(active);
        --active;
        dragging=false;
        publish(std::move(points));
    }
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(Qt::NoPen);p.setBrush(QColor(ui::well));
        p.drawRoundedRect(rect(),6,6);
        p.setPen(QColor(ui::line));
        for (int i=0;i<=4;++i) {
            const double t=i*.25;
            p.drawLine(position({0,t}),position({1,t}));
            p.drawLine(position({t,0}),position({t,1}));
        }
        p.setPen(QPen(QColor(ui::dim),1,Qt::DashLine));
        p.drawLine(position({0,0}),position({1,1}));
        QPolygonF line;
        for (const auto &point:brush.pressurePoints()) line.append(position(point));
        if (active>=0 && active<line.size()) {
            const auto cursor=line.at(active);
            p.drawLine(QPointF(plot().left(),cursor.y()),cursor);
            p.drawLine(QPointF(cursor.x(),plot().bottom()),cursor);
        }
        p.setPen(QPen(QColor(ui::accent),2));p.drawPolyline(line);
        if (compare) {
            QPolygonF combined;
            for (int i=0;i<=128;++i) {
                const double raw=i/128.;
                combined.append(position({raw,brush.pressureAt(std::pow(raw,exponent))}));
            }
            p.setPen(QPen(QColor(ui::playhead),2,Qt::DashLine));
            p.drawPolyline(combined);
        }
        for (int i=0;i<line.size();++i) {
            const auto r=i==active ? 5.5 : 3.5;
            p.setPen(QPen(QColor(ui::well),1));
            p.setBrush(QColor(i==active ? ui::text : ui::accent));
            p.drawEllipse(line.at(i),r,r);
        }
    }
    void mousePressEvent(QMouseEvent *e) override {
        if (e->button()!=Qt::LeftButton && e->button()!=Qt::RightButton) return;
        setFocus();
        auto points=brush.pressurePoints();
        int hit=-1;
        double distance=10.;
        for (int i=0;i<points.size();++i) {
            const auto d=QLineF(position(points.at(i)),e->position()).length();
            if (d<distance) {hit=i;distance=d;}
        }
        if (e->button()==Qt::RightButton) {
            if (hit>=0) {active=hit;remove();}
            return;
        }
        original=points;
        if (hit<0) {
            auto point=value(e->position());
            if (points.size()>=Brush::MaxPressurePoints) return;
            int i=1;
            while (i<points.size()-1 && points.at(i).x()<point.x()) ++i;
            if (point.x()-points.at(i-1).x()<.001 || points.at(i).x()-point.x()<.001) return;
            points.insert(i,point);
            active=i;
            publish(std::move(points));
        } else {active=hit;sync();}
        dragging=true;
    }
    void mouseMoveEvent(QMouseEvent *e) override {
        if (dragging && e->buttons().testFlag(Qt::LeftButton)) movePoint(value(e->position()));
    }
    void mouseReleaseEvent(QMouseEvent *e) override {
        if (e->button()==Qt::LeftButton) dragging=false;
    }
    void keyPressEvent(QKeyEvent *e) override {
        auto p=brush.pressurePoints().at(active);
        const double step=e->modifiers().testFlag(Qt::ShiftModifier)?.05:.01;
        switch(e->key()) {
        case Qt::Key_Escape:
            if (!dragging) return QWidget::keyPressEvent(e);
            dragging=false;
            publish(original);
            return;
        case Qt::Key_Backspace: case Qt::Key_Delete:remove();return;
        case Qt::Key_Up:p.ry()+=step;break;
        case Qt::Key_Down:p.ry()-=step;break;
        case Qt::Key_Left:p.rx()-=step;break;
        case Qt::Key_Right:p.rx()+=step;break;
        case Qt::Key_Tab:active=(active+1)%int(brush.pressurePoints().size());sync();return;
        default:return QWidget::keyPressEvent(e);
        }
        movePoint(p);
    }
public:
    void compareWithGlobal(bool show,double power) {
        compare=show;
        exponent=power;
        update();
    }
    std::function<void()> changed;
    std::function<void(QPointF,bool,int)> selection;
    explicit PressureCurve(Brush &b):brush(b) {
        setObjectName("pressureGraph");
        setAccessibleName("Brush pressure response");
        setToolTip("Click to add a point. Drag to change input and output. Right-click a point to remove it.");
        setMinimumSize(190,154);
        setFixedHeight(164);
        setFocusPolicy(Qt::StrongFocus);
        setCursor(Qt::CrossCursor);
    }
    void sync() {
        auto points=brush.pressurePoints();
        active=std::clamp(active,0,int(points.size())-1);
        if (selection) selection(points.at(active),active>0 && active<points.size()-1,int(points.size()));
        update();
    }
    void movePoint(QPointF point) {
        auto points=brush.pressurePoints();
        if (active<=0 || active>=points.size()-1) point.setX(points.at(active).x());
        else {
            const auto low=points.at(active-1).x()+.001,high=points.at(active+1).x()-.001;
            point.setX(low<=high?std::clamp(point.x(),low,high):points.at(active).x());
        }
        point.setY(std::clamp(point.y(),0.,1.));
        points[active]=point;
        publish(std::move(points));
    }
    void removePoint() {remove();}
    void reset() {
        dragging=false;active=2;
        brush.light=25;brush.medium=50;brush.firm=75;
        publish({});
    }
};
}
