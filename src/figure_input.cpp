#include "canvas.h"
#include "figure_paint.h"
#include "ui_theme.h"
#include <QHBoxLayout>
#include <QPushButton>
#include <QToolTip>
#include <QScopeGuard>
#include <algorithm>

namespace cel {
bool Canvas::currentFigure() const {
    return figure && figure->revision==s.version && s.target.row==figure->target.row &&
           s.target.frame==figure->target.frame && s.target.art==figure->target.art;
}

void Canvas::cancelFigure() {
    if (!figure) return;
    figureTexture.stop();
    if (arcActions) arcActions->hide();
    if (bendingArc()) {
        setMouseTracking(motion || rulerMode || inspector);
        setAttribute(Qt::WA_TabletTracking,false);
    }
    figure.reset();
    if (previewChanged) previewChanged();
    update();
}

void Canvas::showArcActions() {
    if (!bendingArc()) return;
    if (!arcActions) {
        arcActions=new QWidget(this);
        arcActions->setObjectName("arcActions");
        auto *row=new QHBoxLayout(arcActions);
        row->setContentsMargins(0,0,0,0);
        row->setSpacing(4);
        auto button=[row](QString label){
            auto *b=new QPushButton(label);
            b->setObjectName("arc"+label);
            b->setAccessibleName(label+" arc");
            b->setFocusPolicy(Qt::NoFocus);
            b->setFixedSize(70,40);
            b->setStyleSheet(ui::style("QPushButton{color:@text;background:@panel;border:1px solid @edge;border-radius:6px;padding:0;}"
                "QPushButton#arcApply:enabled{color:@well;background:@accent;}QPushButton:disabled{color:@dim;}"));
            row->addWidget(b);
            return b;
        };
        connect(button("Back"),&QPushButton::clicked,this,[this]{
            if (!bendingArc() || !currentFigure()) return cancelFigure();
            auto &draft=*figure;
            draft.bendSet=false;
            draft.bend.reset();
            draft.shape.path=figurePath(FigureKind::Arc,draft.start,draft.end);
            previewFigure();
            showArcActions();
        });
        connect(button("Cancel"),&QPushButton::clicked,this,&Canvas::cancelFigure);
        connect(button("Apply"),&QPushButton::clicked,this,&Canvas::commitFigure);
    }
    arcActions->findChild<QPushButton *>("arcBack")->setEnabled(figure->bendSet);
    arcActions->findChild<QPushButton *>("arcApply")->setEnabled(figure->bendSet);
    arcActions->adjustSize();
    const auto box=artworkTransform().map(figure->shape.path).boundingRect();
    const int y=box.center().y()<height()*.5 ? height()-arcActions->height()-8 : 8;
    arcActions->move(std::clamp(qRound(box.center().x())-arcActions->width()/2,4,
        std::max(4,width()-arcActions->width()-4)),std::max(4,y));
    arcActions->show();
    arcActions->raise();
}

// A preview always starts from the saved pixels of this gesture. Neither
// dragging a corner nor choosing the third point creates a cel or undo entry.
void Canvas::previewFigure(bool moving) {
    figureTexture.stop();
    update();
    const auto notify=qScopeGuard([this]{if (previewChanged) previewChanged();});
    auto &draft=*figure;
    draft.preview.reset();
    draft.error.clear();
    const auto &shape=draft.shape;
    if (shape.path.isEmpty() || (!shape.fill.alpha() && !shape.stroke.alpha())) return;
    auto doc=s.graphicDraft();
    auto &row=doc.layers[draft.target.row];
    if (row.vectorArt) {
        auto &shapes=row.vectorArt->shapes;
        const auto first=shapes.size();
        for (const auto &transform:draft.transforms) {
            auto item=shape;
            item.path=transform.map(shape.path);
            if (std::find(shapes.cbegin()+first,shapes.cend(),item)==shapes.cend())
                shapes.append(std::move(item));
        }
        if (!validVector(*row.vectorArt)) {
            draft.error="This shape exceeds the vector layer limit. Try a new layer.";
            return;
        }
    } else {
        if (!s.drawing() && !row.insert(doc.blankDrawing(draft.target.frame,draft.target.frame+1))) {
            draft.error="Cannot add a drawing on this frame.";
            return;
        }
        auto &art=row.drawings[row.indexAt(draft.target.frame)].artwork[draft.target.art];
        // A long textured outline can contain thousands of dabs. Use the
        // geometry while moving and resolve the tip on pause or release.
        auto ink=draft.ink;
        if (moving && ink.brush.active()) {
            ink.brush={};
            figureTexture.start(80);
        }
        if (!paintFigure(art.pixels,shape,ink,draft.transforms,selection.mask,
                         row.alphaLocked || art.alphaLocked)) return;
    }
    draft.preview=s.restoreGraphic(std::move(doc));
}

void Canvas::commitFigure() {
    if (!currentFigure()) {cancelFigure();return;}
    if (figureTexture.isActive()) previewFigure();
    auto &draft=*figure;
    QString error=draft.error;
    if (draft.preview && (!s.graphicRow().vectorArt || fitsStorage(*draft.preview,error))) {
        if (!s.commit(std::move(*draft.preview),draft.target)) error="Cannot apply this shape.";
        else if (draft.ink.brush.active()) ++brushSequence;
    }
    cancelFigure();
    if (!error.isEmpty()) QToolTip::showText(mapToGlobal(rect().center()),error,this);
    if (changed) changed();
}

void Canvas::figureEvent(bool start,bool stop,bool pen,QPointF screen,Qt::KeyboardModifiers mods) {
    const auto view=artworkTransform();
    const auto local=view.inverted().map(screen);
    if (!figure) {
        if (!start || !canEditPixels(screen) || activePreview()) return;
        const QRectF paper({},s.project.doc.size);
        if (!paper.contains(local) || !paper.contains(sceneTransform().inverted().map(screen))) return;
        if (prepare) prepare();
        if (!traceImage.isNull()) return;
        QString reason;
        if (s.graphicRow().vectorArt) {
            if (!s.atSource() || s.targetLocked() ||
                !s.graphicVisible() || s.graphicRow().reveal.at(s.sourceFrame())<=0)
                reason="Choose a visible, unlocked source frame to draw shapes.";
        } else reason=s.blocked();
        if (!reason.isEmpty()) {
            QToolTip::showText(mapToGlobal(screen.toPoint()),reason,this);
            return;
        }
        auto &draft=figure.emplace();
        draft.target=s.target;
        draft.revision=s.version;
        draft.pen=pen;
        draft.start=draft.end=local;
        draft.transforms=drawingCopies();
        auto &ink=draft.ink;
        ink.width=penSize;
        ink.color=color;
        ink.secondary=secondary;
        ink.color.setAlphaF(color.alphaF()*strength/100.);
        ink.secondary.setAlphaF(secondary.alphaF()*strength/100.);
        ink.variant=brushSequence;
        ink.linearBlend=linearBlend;
        const auto style=closedFigure(figureKind) ? figureStyle : FigureStyle::Outline;
        if (!s.graphicRow().vectorArt && style!=FigureStyle::Fill) ink.brush=brush;
        draft.shape.stroke=style==FigureStyle::Fill ? QColor(Qt::transparent) : ink.color;
        draft.shape.width=style==FigureStyle::Fill ? 0 : ink.width;
        draft.shape.join=Qt::MiterJoin;
        if (style!=FigureStyle::Outline) draft.shape.fill=style==FigureStyle::Fill ? ink.color : ink.secondary;
        return;
    }
    auto &draft=*figure;
    if (!currentFigure()) {
        cancelFigure();
        return;
    }
    if (draft.pressed && draft.pen!=pen) return;
    if (draft.placingBend) {
        const auto a=QLineF(view.map(draft.start),screen).length();
        const auto b=QLineF(view.map(draft.end),screen).length();
        if (start) {
            draft.pressed=true;
            draft.pen=pen;
            draft.endpoint=std::min(a,b)<=14 ? (a<b?0:1) : -1;
            update();
        }
        if (stop && !draft.pressed) return;
        if (draft.endpoint>=0) {
            auto &handle=draft.endpoint==0?draft.start:draft.end;
            if (QLineF(local,draft.endpoint==0?draft.end:draft.start).length()>=1.) handle=local;
        } else if (draft.pressed || (!draft.bendSet && std::min(a,b)>14)) draft.bend=local;
    } else {
        draft.end=local;
        draft.constrain=mods.testFlag(Qt::ShiftModifier) ||
            (figureAngleSnap && (figureKind==FigureKind::Line || figureKind==FigureKind::Arc)) ||
            (figureRegular && (figureKind==FigureKind::Polygon || figureKind==FigureKind::Triangle));
    }
    const auto path=figurePath(figureKind,draft.start,draft.end,draft.bend,draft.constrain,figureSides);
    if (path!=draft.shape.path) {
        draft.shape.path=path;
        previewFigure(!stop);
    }
    if (!stop) return;
    if (draft.placingBend) {
        if (draft.endpoint<0) draft.bendSet=true;
        draft.endpoint=-1;
        draft.pressed=false;
        showArcActions();
        update();
        return;
    }
    if (!draft.placingBend && figureKind==FigureKind::Arc && !path.isEmpty()) {
        draft.placingBend=true;
        draft.end=path.currentPosition();
        draft.constrain=false;
        draft.pressed=false;
        setMouseTracking(true);
        setAttribute(Qt::WA_TabletTracking);
        showArcActions();
        update();
        return;
    }
    commitFigure();
}

void Canvas::paintFigureGuides(QPainter &p) const {
    const auto &draft=*figure;
    if (!draft.placingBend || draft.shape.path.isEmpty()) return;
    p.save();
    p.resetTransform();
    p.setRenderHint(QPainter::Antialiasing);
    const auto view=artworkTransform();
    const auto a=view.map(draft.start),b=view.map(draft.shape.path.currentPosition());
    p.setPen(QPen(QColor(36,64,97,175),1.4,Qt::DashLine));
    p.drawLine(a,b);
    p.setPen(QPen(QColor("#213c59"),1.5));
    p.setBrush(Qt::white);
    p.drawEllipse(a,4.5,4.5);
    p.drawEllipse(b,4.5,4.5);
    p.setBrush(QColor("#84baff"));
    p.drawEllipse(draft.bend?view.map(*draft.bend):(a+b)*.5,5.,5.);
    // Stay near the next point without chasing the hovering stylus. Hide as
    // soon as the pen touches down so the arc is clear during adjustment.
    if (draft.pressed) {p.restore();return;}
    p.setClipping(false);
    const QString hint=draft.bendSet ? "Move bend  ·  Apply to finish" : "Set bend  ·  Drag ends to adjust";
    const qreal w=p.fontMetrics().horizontalAdvance(hint)+22.;
    const auto mid=(a+b)*.5;
    const QRectF box(std::clamp(mid.x()-w/2,6.,std::max(6.,width()-w-6.)),
                     std::clamp(mid.y()<51 ? mid.y()+16 : mid.y()-44,6.,height()-34.),w,28);
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(19,23,30,225));
    p.drawRoundedRect(box,6,6);
    p.setPen(Qt::white);
    p.drawText(box,Qt::AlignCenter,hint);
    p.restore();
}
} // namespace cel
