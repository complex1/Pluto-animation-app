#include "spacing_paint.h"
#include "spacing_math.h"
#include <QPainter>
#include <algorithm>

namespace cel {
namespace {
const QColor dark("#111626"),gold("#ffd17b"),lilac("#cfafff"),coral("#ff816e");
struct Label {
    QPointF at;
    int first,last;
    QColor color;
    bool active;
};
void point(QPainter &p,QPointF at,SpacingKind kind,QColor color,bool active,bool selected) {
    p.setPen(QPen(dark,1.5));
    p.setBrush(color);
    if (kind==SpacingKind::Key) {
        const double x=at.x(),y=at.y();
        p.drawPolygon(QPolygonF{{x,y-6},{x+6,y},{x,y+6},{x-6,y}});
    } else if (kind==SpacingKind::Breakdown) {
        p.drawRoundedRect(QRectF(at-QPointF(4.5,4.5),QSizeF(9,9)),1,1);
    } else p.drawEllipse(at,3.8,3.8);
    if (active || selected) {
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(dark,4));
        p.drawEllipse(at,8,8);
        p.setPen(QPen(active?Qt::white:lilac,2));
        p.drawEllipse(at,8,8);
    }
}
}

void paintSpacing(QPainter &p,const SpacingGuide &guide,int frame,const QTransform &stage,
                  int selectedPath,int selectedPoint,const QSet<int> &selection) {
    if (!guide.visible || guide.opacity<=0 || guide.paths.isEmpty()) return;
    p.save();
    p.resetTransform();
    p.setRenderHint(QPainter::Antialiasing);
    const QRectF visible=p.hasClipping() ? p.clipBoundingRect().intersected(p.viewport()) : p.viewport();
    QVector<Label> primary,poses,others;
    const double opacity=guide.opacity*.01;
    for (int i=0;i<guide.paths.size();++i) {
        const auto &path=guide.paths[i];
        if (path.line.size()<2) continue;
        const bool focus=selectedPath<0 || i==selectedPath;
        p.setOpacity(opacity*(focus?1.:.52));
        const auto line=stage.map(QPolygonF(path.line));
        p.setPen(QPen(QColor(10,13,27,182),4,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));
        p.drawPolyline(line);
        p.setPen(QPen(guide.color,1.8,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));
        p.drawPolyline(line);
        const SpacingCurve curve(path.line);
        const int current=spacingIndexAt(path,frame);
        // Draw the playhead mark last so it remains visible at a crossing.
        const int count=int(path.points.size());
        for (int j=0;j<=count;++j) {
            const int index=j==count?current:j;
            if (index<0 || (j<count && j==current)) continue;
            const auto &mark=path.points.at(index);
            const auto pos=stage.map(curve.position(mark));
            if (!visible.adjusted(-10,-10,10,10).contains(pos)) continue;
            const bool active=current>=0 && mark.frame==path.points[current].frame;
            const bool selected=selectedPath==i && (selectedPoint==index || selection.contains(index));
            if (!mark.offset.isNull()) {
                p.setPen(QPen(guide.color,1,Qt::DashLine));
                p.drawLine(stage.map(curve.at(mark.distance)),pos);
            }
            const auto color=mark.kind==SpacingKind::Key ? gold :
                             mark.kind==SpacingKind::Breakdown ? lilac : guide.color;
            point(p,pos,mark.kind,color,active,selected);
            if (selectedPath==i && selection.contains(index)) {
                p.setPen(QPen(lilac,2));
                p.setBrush(Qt::NoBrush);
                p.drawEllipse(pos,11,11);
            }
            if (!guide.labels || (!focus && !active)) continue;
            auto &list=active || selected ? primary : mark.kind==SpacingKind::Inbetween ? others : poses;
            if (list.size()<512) list.append({pos,mark.frame,spacingHoldEnd(path,index),color,active});
        }
    }
    // Give active and key poses first choice of space. Keep marks usable
    // at small zooms by dropping labels that cannot fit on either side.
    p.setOpacity(opacity);
    auto font=p.font();
    font.setPixelSize(11);
    font.setWeight(QFont::DemiBold);
    p.setFont(font);
    QVector<QRectF> occupied;
    for (const auto *labels:{&primary,&poses,&others}) {
        for (const auto &mark:*labels) {
            if (occupied.size()>=96) break;
            QString text=QString::number(mark.first+1);
            if (mark.last>mark.first) text+="–"+QString::number(mark.last+1);
            const auto width=p.fontMetrics().horizontalAdvance(text)+10;
            for (int side:{-1,1}) {
                QRectF box(mark.at.x()-width*.5,mark.at.y()+(side<0?-31:12),width,18);
                if (!visible.contains(box) || std::any_of(occupied.cbegin(),occupied.cend(),
                    [&](const QRectF &r){return r.intersects(box);})) continue;
                occupied.append(box.adjusted(-4,-2,4,2));
                p.setPen(Qt::NoPen);
                p.setBrush(mark.active?coral:dark);
                p.drawRoundedRect(box,4,4);
                p.setPen(mark.active?dark:mark.color);
                p.drawText(box,Qt::AlignCenter,text);
                break;
            }
        }
    }
    p.restore();
}
} // namespace cel
