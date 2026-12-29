#pragma once
#include "canvas.h"
#include "ui_theme.h"
#include <QMenu>
#include <QMouseEvent>
#include <QPainter>
#include <QPushButton>
#include <QTabletEvent>
#include <cmath>

namespace cel {
class BrushOutput final : public QPushButton {
    Canvas &canvas;
    Session &s;
    QMenu menu;
    QString label(const Brush &b) const {
        const bool vector=s.graphicRow().vectorArt.has_value();
        if (b.target!=InkTarget::Automatic && (b.target==InkTarget::Pixel)==vector)
            return vector ? "Needs pixels" : "Needs vector";
        if (!vector) return b.pixelPerfect ? "Pixel Perfect" : "Pixels";
        if (b.target==InkTarget::VectorShape) return "Shape";
        if (b.target==InkTarget::Automatic && canvas.pressureShape) return "Pen shape";
        return "Stroke";
    }
    void options() {
        menu.clear();
        const bool vector=s.graphicRow().vectorArt.has_value();
        auto *saved=menu.addAction("Preset  ·  "+label(canvas.brush));
        saved->setCheckable(true);
        saved->setChecked(!canvas.nextStroke);
        connect(saved,&QAction::triggered,this,[this]{canvas.nextStroke.reset();sync();});
        menu.addSection("Next brush stroke only");
        const auto add=[this](QString title,InkTarget target) {
            auto *action=menu.addAction(title);
            action->setCheckable(true);
            action->setChecked(canvas.nextStroke && canvas.nextStroke->target==target);
            connect(action,&QAction::triggered,this,[this,target]{
                if (!canvas.nextStroke) canvas.nextStroke=canvas.brush;
                canvas.nextStroke->target=target;
                sync();
            });
        };
        add("Follow layer",InkTarget::Automatic);
        if (vector) {
            add("Vector stroke",InkTarget::VectorStroke);
            add("Vector shape",InkTarget::VectorShape);
        } else add("Pixel",InkTarget::Pixel);
        menu.addSeparator();
        const auto flag=[this](QString title,bool Brush::*field){
            auto *item=menu.addAction(title);
            item->setCheckable(true);
            item->setChecked((canvas.nextStroke ? *canvas.nextStroke : canvas.brush).*field);
            connect(item,&QAction::triggered,this,[this,field](bool on){
                if (!canvas.nextStroke) canvas.nextStroke=canvas.brush;
                (*canvas.nextStroke).*field=on;
                sync();
            });
        };
        if (!vector || s.graphicRow().morph.isEmpty()) flag("Draw behind",&Brush::behind);
        if (!vector) flag("Pixel Perfect",&Brush::pixelPerfect);
    }
public:
    BrushOutput(Canvas &view,Session &session):canvas(view),s(session),menu(this) {
        setObjectName("brushOutput");
        setMenu(&menu);
        setAutoDefault(false);
        setFixedHeight(31);
        setStyleSheet(ui::style("QPushButton#brushOutput{font-size:11px;padding:3px 13px 3px 5px;}"
                                 "QPushButton#brushOutput:checked{color:@accent;border:1px solid @edge;}"));
        setCheckable(true);
        connect(&menu,&QMenu::aboutToShow,this,[this]{options();});
    }
    void sync() {
        const auto &b=canvas.nextStroke ? *canvas.nextStroke : canvas.brush;
        QString text=label(b);
        if (b.behind && s.graphicRow().morph.isEmpty()) text+=" ↓";
        setText((canvas.nextStroke?"1× ":"")+text);
        setChecked(canvas.nextStroke.has_value());
        setToolTip((canvas.nextStroke ? "Next stroke only · " : "Brush output · ")+text+
                   (text.contains("↓") ? " · Draw behind" : "")+
                   (text=="Pen shape" ? " · Mouse draws a uniform stroke" : ""));
        setAccessibleName(toolTip());
    }
};

// A pressure test has no reference to the document trace or undo history.
class PressureTest final : public QWidget {
    const Canvas &canvas;
    QString device;
    double pressure=0;
    void read(QString source,double raw) {
        device=source;
        pressure=std::clamp(raw,0.,1.);
        update();
    }
    void mousePressEvent(QMouseEvent *e) override {
        if (e->button()==Qt::LeftButton && e->source()==Qt::MouseEventNotSynthesized) read("Mouse",1);
    }
    void tabletEvent(QTabletEvent *e) override {
        e->accept();
        if (e->type()!=QEvent::TabletRelease)
            read(e->pointerType()==QPointingDevice::PointerType::Eraser ? "Eraser" : "Pen",e->pressure());
    }
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(ui::well));
        p.drawRoundedRect(rect(),5,5);
        p.setPen(QColor(ui::text));
        if (device.isEmpty()) {
            p.drawText(rect(),Qt::AlignCenter,"Test pressure here");
            return;
        }
        auto f=font();
        f.setPixelSize(11);
        p.setFont(f);
        const double adjusted=std::pow(pressure,canvas.pressureExponent);
        const auto value=canvas.brush.pressureAt(adjusted);
        p.drawText(rect().adjusted(4,1,-4,-19),Qt::AlignCenter,
            QString("%1 %2%   ·   All %3%   ·   Brush %4%").arg(device).arg(qRound(pressure*100))
                .arg(qRound(adjusted*100)).arg(qRound(value*100)));
        p.fillRect(QRectF(6,26,(width()-12)*pressure,4),QColor(ui::muted));
        p.fillRect(QRectF(6,33,(width()-12)*value,4),QColor(ui::accent));
    }
public:
    explicit PressureTest(const Canvas &view):canvas(view) {
        setObjectName("pressureTest");
        setFixedHeight(44);
        setToolTip("Try the pen here without drawing. Raw input, all-brush response and final preset response.");
        setAccessibleName(toolTip());
    }
};
}
