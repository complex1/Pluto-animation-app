#pragma once
#include "canvas.h"
#include "ruler_bar.h"
#include "workspace_icons.h"
#include <QHoverEvent>
#include <QHBoxLayout>
#include <QComboBox>
#include <QLabel>
#include <QTabletEvent>

namespace cel {
// Session-only overrides. The one-shot bypass is consumed in sample() only
// when a stroke has a valid destination. Neither changes saved drawing tools.
class GuideActions final : public QFrame {
    Canvas &view;
    Session &s;
    QPushButton *free,*mirror;
    QComboBox *axis;
    QLabel *cue,*line;
    QPointF origin;
    void highlight(QPointF pen) {
        const auto &g=s.project.doc.guide;
        const int axis=view.drawingAxis();
        if (!line->isHidden() || axis<0 || g.mode!=GuideMode::Fisheye || view.snappedKind()) return;
        const auto t=view.sceneTransform();
        const auto start=t.inverted().map(origin);
        const auto size=s.project.doc.size;
        const QPointF center(g.origin.x()*size.width(),g.origin.y()*size.height());
        if (QLineF(start,center).length()>g.radius*std::min(size.width(),size.height())+1.e-8) return;
        auto along=pen-origin;
        if (QLineF({},along).length()<1) return;
        along/=QLineF({},along).length();
        const auto local=[&](QPointF pt){
            int token=axis;
            return t.map(guidePoint(g,size,start,t.inverted().map(pt),token))-origin+QPointF(90,90);
        };
        QPolygonF arc;
        for(int i=-80;i<=80;i+=4) arc.append(local(origin+i*along));
        QPixmap px(180,180);px.fill(Qt::transparent);
        QPainter painter(&px);painter.setRenderHint(QPainter::Antialiasing);
        painter.setPen(QPen(QColor(10,15,20,165),3));painter.drawPolyline(arc);
        painter.setPen(QPen(QColor(ui::accent),1.6,Qt::DashLine));painter.drawPolyline(arc);painter.end();
        line->setPixmap(px);line->move(origin.toPoint()-QPoint(90,90));line->show();line->raise();
    }
    bool following=false;
    void indicate(QPointF point,bool active) {
        if(isHidden() || !following || !view.rect().contains(point.toPoint())){cue->hide();return;}
        const auto &doc=s.project.doc;
        const auto map=view.sceneTransform();
        const auto stage=map.inverted().map(point);
        const auto &guide=doc.guide;
        const auto page=doc.size;
        int near=snapRuler(doc.rulers,stage,12./std::max(.00001,std::hypot(map.m11(),map.m12())));
        QString label;
        if (active ? view.freeStroke : view.freehandOnce) label="Freehand";
        else if (active ? view.snappedKind().has_value():near>=0)
            label=RulerBar::name(active?*view.snappedKind():doc.rulers.at(near).kind)+" ruler";
        else if (guide.assist) {
            const int direction=active?view.drawingAxis():view.lensLock;
            if (guide.mode==GuideMode::Fisheye) {
                const QPointF center(guide.origin.x()*page.width(),guide.origin.y()*page.height());
                const bool outside=QLineF(center,stage).length()>guide.radius*std::min(page.width(),page.height())+1.e-8;
                label=(outside && (!active || direction<0))?"Freehand":direction==0?"Horizontal arc":
                    direction==1?"Vertical arc":direction>=2?"Depth ray":"Fisheye";
            } else label=guide.mode==GuideMode::Grid?"Grid":guide.mode==GuideMode::Isometric?"Isometric":"Perspective";
        }
        if (label.isEmpty()) {cue->hide();return;}
        if (cue->text()!=label) {cue->setText(label);cue->adjustSize();}
        cue->move(std::clamp(qRound(point.x())+18,0,std::max(0,view.width()-cue->width())),
                  std::max(0,qRound(point.y())-cue->height()-15));
        cue->show();cue->raise();
    }
    bool eventFilter(QObject *watched,QEvent *event) override {
        if (watched!=&view) return false;
        if(event->type()==QEvent::TabletPress || event->type()==QEvent::MouseButtonPress)
            origin=static_cast<QSinglePointEvent *>(event)->position();
        if(event->type()==QEvent::Leave || event->type()==QEvent::TabletRelease || event->type()==QEvent::MouseButtonRelease ||
           event->type()==QEvent::WindowDeactivate || event->type()==QEvent::KeyPress) {cue->hide();line->hide();}
        if (isHidden() || !following) return false;
        if(event->type()==QEvent::HoverMove && !view.tracing) indicate(static_cast<QHoverEvent *>(event)->position(),false);
        if(event->type()==QEvent::TabletMove) {
            auto *e=static_cast<QTabletEvent *>(event);
            if (!e->buttons()) indicate(e->position(),false);
        }
        return false;
    }
public:
    GuideActions(Canvas &c,Session &session):QFrame(&c),view(c),s(session) {
        setObjectName("guideActions");
        auto *row=new QHBoxLayout(this);
        row->setContentsMargins(4,3,4,3);row->setSpacing(3);
        setStyleSheet(ui::style("#guideActions{background:@panel;border:1px solid @edge;border-radius:7px;} QPushButton:checked{background:@selected;color:@onSelected;}"));
        free=new QPushButton(workspaceIcon(Glyph::Pen),"Freehand 1×");
        free->setObjectName("freehandOnce");free->setCheckable(true);
        free->setToolTip("Bypass guide and ruler constraints for the next stroke");
        row->addWidget(free);
        connect(free,&QPushButton::clicked,this,[this](bool on){view.freehandOnce=on;view.setFocus();});
        axis=new QComboBox;
        axis->setObjectName("lensAxis");
        axis->setAccessibleName("Lock fisheye direction");
        axis->addItems({"Auto","Arc X","Arc Y","Ray"});
        row->addWidget(axis);
        connect(axis,&QComboBox::activated,this,[this](int i){view.lensLock=i-1;view.setFocus();});
        mirror=new QPushButton(workspaceIcon(Glyph::Symmetry),"");
        mirror->setObjectName("pauseSymmetry");mirror->setCheckable(true);
        row->addWidget(mirror);
        connect(mirror,&QPushButton::clicked,this,[this](bool on){view.symmetryPaused=on;sync(true);view.setFocus();view.update();});
        line=new QLabel(&view);
        line->setAttribute(Qt::WA_TransparentForMouseEvents);
        line->setStyleSheet("background:transparent;");
        line->setFixedSize(180,180);
        line->hide();
        cue=new QLabel(&view);
        cue->setAttribute(Qt::WA_TransparentForMouseEvents);
        cue->setStyleSheet(ui::style("QLabel{padding:3px 6px;color:@onSelected;background:@selected;border:1px solid @edge;border-radius:5px;}"));
        cue->hide();hide();
        view.installEventFilter(this);
        view.constraintCue=[this](QPointF p){
            if (view.freeStroke) free->setChecked(false);
            if (following && !view.freeStroke) highlight(p);
            indicate(p,true);
        };
    }
    void sync(bool draw,bool eraserTracking=false) {
        const auto &doc=s.project.doc;
        const bool snap=doc.guide.assist || std::any_of(doc.rulers.cbegin(),doc.rulers.cend(),[](const Ruler &r){
            return r.visible && r.assist && r.kind!=RulerKind::Measure;
        });
        if (!doc.symmetry.enabled) view.symmetryPaused=false;
        if (!snap) view.freehandOnce=false;
        bool lens=doc.guide.assist && doc.guide.mode==GuideMode::Fisheye;
        if(!lens) view.lensLock=-1;
        following=draw && snap;
        view.setAttribute(Qt::WA_Hover,following || eraserTracking);
        view.setAttribute(Qt::WA_TabletTracking,following || eraserTracking || view.bendingArc());
        if(!following) {cue->hide();line->hide();}
        if (!draw || (!snap && !doc.symmetry.enabled)) {hide();return;}
        free->setVisible(snap);
        free->setChecked(view.freehandOnce);
        axis->setVisible(lens);axis->setCurrentIndex(view.lensLock+1);
        mirror->setVisible(doc.symmetry.enabled);
        mirror->setChecked(view.symmetryPaused);
        mirror->setText(view.symmetryPaused?"Paused":"×"+QString::number(symmetryTransforms(doc.symmetry,doc.size).size()));
        mirror->setToolTip(view.symmetryPaused?"Resume symmetry":"Pause symmetry without changing the setup");
        adjustSize();
        const auto *eraser=view.findChild<QFrame *>("vectorEraseBar");
        move(8,eraser && !eraser->isHidden() && eraser->y()<50 ? eraser->geometry().bottom()+6 : 8);
        show();raise();
    }
};
}
