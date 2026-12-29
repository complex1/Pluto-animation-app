#pragma once
#include "ui_theme.h"
#include <QPainter>
#include <QVector>

namespace cel {
// Screen-space hit boxes shared by pen and mouse, independent of zoom or rotation.
struct AnchorBar {
    QVector<QRectF> cells;
    QRect visible;
    int hit(QPointF point) const {
        for (int i=0;i<cells.size();++i) if (cells.at(i).contains(point)) return i;
        return -1;
    }
    void draw(QPainter &p,QPointF at,const QStringList &items,const QVector<QPointF> &avoid={},
              int active=-1,QColor swatch={}) {
        p.save();
        auto font=p.font();font.setPixelSize(12);font.setWeight(QFont::Medium);p.setFont(font);
        const auto bounds=visible.isEmpty()?p.viewport():visible.intersected(p.viewport());
        const QRectF area=QRectF(bounds).adjusted(5,5,-5,-5);
        cells.clear();
        double w=0;
        for (const auto &label:items) {
            const double size=std::max(32,p.fontMetrics().horizontalAdvance(label)+18);
            cells.append(QRectF(w,0,size,30));
            w+=size;
        }
        double height=30;
        if (w>area.width()) {
            double x=0;
            w=0;
            for (auto &cell:cells) {
                if (x>0 && x+cell.width()>area.width()) {x=0;height+=30;}
                cell.moveTopLeft({x,height-30});
                x+=cell.width();
                w=std::max(w,x);
            }
        }
        const double x=std::clamp(at.x()-w/2,area.left(),std::max(area.left(),area.right()-w));
        QRectF box;
        int best=INT_MAX;
        for (double dy:{-50.,20.,-86.,56.,-122.,92.}) {
            const double y=std::clamp(at.y()+dy-(dy<0 ? height-30 : 0),area.top(),std::max(area.top(),area.bottom()-height));
            QRectF candidate(x,y,w,height);
            int blocked=0;
            const auto expanded=candidate.adjusted(-11,-11,11,11);
            for (const auto &pt:avoid) if (expanded.contains(pt)) ++blocked;
            if (blocked<best) {box=candidate;best=blocked;}
            if (!blocked) break;
        }
        p.setBrush(QColor(ui::panel));p.setPen(QPen(QColor(ui::edge),1.3));
        p.drawRoundedRect(box,6,6);
        for (int i=0;i<cells.size();++i) {
            auto &r=cells[i];r.translate(box.topLeft());
            if (i==active) p.fillRect(r.adjusted(2,2,-2,-2),QColor(ui::selected));
            if (i) {p.setPen(QColor(ui::line));p.drawLine(r.topLeft()+QPointF(0,5),r.bottomLeft()-QPointF(0,5));}
            p.setPen(QColor(i==active ? ui::onSelected : ui::text));
            if (items[i].isEmpty() && swatch.isValid()) {
                swatch.setAlpha(255);
                p.setBrush(swatch);p.drawRoundedRect(r.adjusted(6,5,-6,-5),3,3);
            } else p.drawText(r,Qt::AlignCenter,items[i]);
        }
        p.restore();
    }
};
}
