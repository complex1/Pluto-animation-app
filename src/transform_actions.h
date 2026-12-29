#pragma once
#include "workspace_icons.h"
#include <algorithm>
#include <cmath>

namespace cel {
// Paint and hit-test in widget coordinates so even mirrored, tilted and
// perspective transforms have upright, stylus-sized controls.
struct TransformActions {
    enum Action { None, Cancel, Apply, Mode, Margin };
    QRectF panel, cancel, apply, mode, warning;
    QString modeName;
    bool clipped=false;

    TransformActions(const QPolygonF &box,QPointF knob,QPointF pivot,QRect viewport,
                     QString name={},bool trim=false) : modeName(std::move(name)),clipped(trim) {
        const auto bounds=box.boundingRect();
        const int space=std::max(0,viewport.width()-12);
        const int note=clipped && space>=374 ? 84 : 0;
        const int modeWidth=modeName.isEmpty() ? 0 : std::clamp(space-92,39,110);
        const int width=space>=180+modeWidth ? 84 : 40;
        panel=QRectF(0,0,width*2+12+modeWidth+note,38);
        const double left=viewport.left()+6.,top=viewport.top()+6.;
        const auto x=std::clamp(bounds.center().x()-panel.width()/2,left,
                                std::max(left,viewport.right()-panel.width()-5));
        const auto y=std::clamp(std::max(bounds.bottom(),knob.y())+14.,top,
                                std::max(top,viewport.bottom()-panel.height()-5));
        panel.moveTo(std::round(x),std::round(y));
        // Near the lower viewport edge, move inward far enough to leave
        // all grips accessible. Include the independently movable pivot.
        auto covered=[&] {
            const auto area=panel.adjusted(-10,-10,10,10);
            if (area.contains(pivot) || area.contains(knob)) return true;
            for (int i=0;i<4;++i)
                if (area.contains(box[i]) || area.contains((box[i]+box[(i+1)%4])/2)) return true;
            return false;
        };
        while (panel.top()>=top+12 && covered()) panel.translate(0,-12);
        if (modeWidth) mode=QRectF(panel.left()+4,panel.top()+4,modeWidth-4,30);
        cancel=QRectF(panel.left()+4+modeWidth,panel.top()+4,width,30);
        if (note) warning=cancel.translated(width+4,0);
        apply=cancel.translated(width+4+note,0);
    }

    Action hit(QPointF point) const {
        if (mode.contains(point)) return Mode;
        if (cancel.contains(point)) return Cancel;
        if (apply.contains(point)) return Apply;
        return panel.contains(point) ? Margin : None;
    }

    void paint(QPainter &p,bool enabled,Action down) const {
        p.save();
        p.resetTransform();
        p.setClipping(false);
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(QPen(QColor(ui::line),1));
        p.setBrush(QColor(ui::well));
        p.drawRoundedRect(panel,8,8);
        auto font=p.font();
        font.setPixelSize(12);
        font.setWeight(QFont::DemiBold);
        p.setFont(font);
        auto draw=[&](const QRectF &rect,Action id,Glyph glyph,QString label) {
            const bool primary=id==Apply && enabled;
            const QColor fg(primary ? ui::well : id==Apply ? ui::dim : ui::text);
            const QColor bg(primary ? ui::accent : ui::control);
            p.setPen(Qt::NoPen);
            p.setBrush(down==id && (primary || id==Cancel) ? bg.darker(120) : bg);
            p.drawRoundedRect(rect,5,5);
            const bool compact=rect.width()<60;
            const int text=compact ? 0 : p.fontMetrics().horizontalAdvance(label)+4;
            const int x=qRound(rect.center().x()-(16+text)/2.);
            workspaceIcon(glyph,fg).paint(&p,QRect(x,qRound(rect.top())+7,16,16));
            if (!compact) {
                p.setPen(fg);
                p.drawText(rect.adjusted(x+20-rect.left(),0,0,0),Qt::AlignVCenter|Qt::AlignLeft,label);
            }
        };
        if (!mode.isEmpty()) {
            p.setPen(Qt::NoPen);
            p.setBrush(QColor(down==Mode ? ui::hover : ui::control));
            p.drawRoundedRect(mode,5,5);
            p.setPen(QColor(ui::text));
            const auto available=mode.adjusted(4,0,-17,0);
            const auto label=p.fontMetrics().horizontalAdvance(modeName)>available.width() ?
                modeName.left(1) : modeName;
            p.drawText(available,Qt::AlignCenter,label);
            workspaceIcon(Glyph::Down,QColor(ui::text)).paint(&p,QRect(qRound(mode.right()-17),qRound(mode.top()+7),16,16));
        }
        draw(cancel,Cancel,Glyph::Close,"Cancel");
        draw(apply,Apply,Glyph::Check,"Apply");
        if (!warning.isEmpty()) {
            p.setPen(QColor(ui::playhead));
            p.drawText(warning,Qt::AlignCenter,"Clips pixels");
        } else if (clipped) {
            const auto center=apply.topRight()+QPointF(-4,4);
            p.setPen(QPen(QColor(ui::well),1));
            p.setBrush(QColor(ui::playhead));
            p.drawEllipse(center,8,8);
            p.drawText(QRectF(center-QPointF(7,7),QSizeF(14,14)),Qt::AlignCenter,"!");
        }
        p.restore();
    }
};
} // namespace cel
