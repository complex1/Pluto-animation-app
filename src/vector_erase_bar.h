#pragma once
#include "canvas.h"
#include "workspace_icons.h"
#include <QFrame>
#include <QHBoxLayout>
#include <QHoverEvent>
#include <QMenu>
#include <QTabletEvent>

namespace cel {
// This strip belongs to the canvas. It has no document state of its own.
class VectorEraseBar final : public QFrame {
    Canvas &canvas;
    Session &session;
    QPushButton *cut,*trim,*whole,*restore;
    bool hover=false,atBottom=false;

    void place() {
        restore->setText(canvas.width()<380 ? "Restore" : "Restore cuts");
        adjustSize();
        move((canvas.width()-width())/2,atBottom ? canvas.height()-height()-8 : 8);
    }
    void point(std::optional<QPointF> next) {
        if (next==canvas.eraseHover) return;
        canvas.eraseHover=next;
        canvas.update();
    }
    bool eventFilter(QObject *,QEvent *event) override {
        if (isHidden()) return false;
        if (event->type()==QEvent::Resize) place();
        if (!hover) return false;
        switch (event->type()) {
        case QEvent::HoverMove:
            if (canvas.acceptsExternalEdit()) point(static_cast<QHoverEvent *>(event)->position());
            break;
        case QEvent::TabletMove:
            if (canvas.acceptsExternalEdit()) point(static_cast<QTabletEvent *>(event)->position());
            break;
        case QEvent::WindowDeactivate: case QEvent::Leave: case QEvent::HoverLeave:
        case QEvent::TabletPress: case QEvent::MouseButtonPress:
            point({});
            break;
        default:break;
        }
        return false;
    }
    void restorePath() {
        const auto &art=session.graphicRow().vectorArt;
        if (!art || !canvas.acceptsExternalEdit()) return;
        QVector<int> paths;
        for (int i=0;i<art->shapes.size();++i)
            if (!art->shapes.at(i).hiddenSegments.isEmpty()) paths.append(i);
        if (paths.size()==1) canvas.restoreVectorCuts(paths.first());
        else if (!paths.isEmpty()) {
            const auto target=session.target;
            const auto version=session.version;
            QMenu menu;
            for (int i:std::as_const(paths))
                menu.addAction(QString("Restore path %1").arg(i+1))->setData(i);
            auto *picked=menu.exec(restore->mapToGlobal(restore->rect().bottomLeft()));
            if (picked && version==session.version && session.target.row==target.row &&
                session.target.art==target.art && session.target.frame==target.frame)
                canvas.restoreVectorCuts(picked->data().toInt());
        }
    }
public:
    VectorEraseBar(Canvas &surface,Session &s):QFrame(&surface),canvas(surface),session(s) {
        setObjectName("vectorEraseBar");
        setCursor(Qt::ArrowCursor);
        setStyleSheet(ui::style("QFrame#vectorEraseBar{background:@bar;border:1px solid @line;border-radius:7px;}"
                                 "QPushButton{padding:4px 6px;min-width:0;}"
                                 "QPushButton#eraseWhole:checked{color:@danger;border-color:@danger;background:@well;}"));
        auto *row=new QHBoxLayout(this);
        row->setContentsMargins(4,4,4,4);
        row->setSpacing(3);
        auto add=[&](QString name,QString text,QString hint){
            auto *button=new QPushButton(text);
            button->setObjectName(name);
            button->setAccessibleName(text);
            button->setToolTip(hint);
            button->setFocusPolicy(Qt::TabFocus);
            button->setMinimumHeight(28);
            row->addWidget(button);
            return button;
        };
        cut=add("eraseCut","Cut","Cut along the eraser stroke");
        trim=add("eraseTrim","Trim","Hide the stroke up to its nearest intersections");
        whole=add("eraseWhole","Whole path","Remove the highlighted paths and their morph keys on release");
        for (auto *mode:{cut,trim,whole}) {
            mode->setCheckable(true);
            connect(mode,&QPushButton::clicked,this,[this,mode]{
                if (canvas.acceptsExternalEdit()) {
                    canvas.trimEraser=mode==trim;
                    canvas.wholePathEraser=mode==whole;
                }
                if (canvas.changed) canvas.changed();
            });
        }
        restore=add("eraseRestore","Restore cuts","Restore hidden portions of a path and keep its morph keys");
        connect(restore,&QPushButton::clicked,this,[this]{restorePath();});
        auto *dock=add("eraseDock","","Move controls to the opposite canvas edge");
        dock->setAccessibleName(dock->toolTip());
        dock->setIcon(workspaceIcon(Glyph::Down));
        connect(dock,&QPushButton::clicked,this,[this,dock]{
            atBottom=!atBottom;
            dock->setIcon(workspaceIcon(atBottom ? Glyph::Up : Glyph::Down));
            place();
        });
        canvas.installEventFilter(this);
        hide();
    }
    bool tracking() const {return hover;}
    void sync(bool active) {
        const auto &art=session.graphicRow().vectorArt;
        const bool open=active && art && !canvas.cameraPreview && !canvas.playing;
        const bool canEdit=open && session.atSource() && !session.targetLocked() && session.graphicVisible();
        const bool warn=canEdit && canvas.wholePathEraser;
        if (warn!=hover) {
            hover=warn;
            canvas.setAttribute(Qt::WA_Hover,hover);
            if (!canvas.bendingArc()) canvas.setAttribute(Qt::WA_TabletTracking,hover);
            if (!hover) point({});
        }
        if (!open) {hide();return;}
        cut->setChecked(!canvas.trimEraser && !canvas.wholePathEraser);
        trim->setChecked(canvas.trimEraser);
        whole->setChecked(canvas.wholePathEraser);
        restore->setVisible(std::any_of(art->shapes.cbegin(),art->shapes.cend(),
            [](const VectorShape &path){return !path.hiddenSegments.isEmpty();}));
        restore->setEnabled(canEdit);
        show();
        place();
        raise();
    }
};
} // namespace cel
