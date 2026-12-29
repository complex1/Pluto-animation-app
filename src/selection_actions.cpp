#include "selection_actions.h"
#include "canvas.h"
#include "morph.h"
#include "pixel_lift.h"
#include "workspace_icons.h"
#include <QAction>
#include <QEvent>
#include <QHBoxLayout>
#include <QMenu>
#include <QMouseEvent>
#include <QTimer>

namespace cel {
SelectionActions::SelectionActions(Canvas &c,Session &session,const QHash<QString,QAction *> &a)
    :QFrame(&c),canvas(c),s(session),actions(a) {
    setObjectName("selectionActions");
    setAccessibleName("Selection shortcuts");
    setStyleSheet(ui::style("#selectionActions{background:@panel;border:1px solid @edge;border-radius:8px;}"));
    auto *row=new QHBoxLayout(this);
    row->setContentsMargins(5,4,5,4);
    row->setSpacing(3);
    auto button=[&](QString id,Glyph icon,QString hint,auto fn) {
        auto *b=new QPushButton;
        b->setObjectName("selection"+id);
        iconButton(b,icon,hint,34);
        // The shared icon stylesheet otherwise shrinks a toolbar button to
        // the height of its icon when the floating bar measures its contents.
        b->setStyleSheet(b->styleSheet()+" QPushButton {min-height:32px;}");
        row->addWidget(b);
        connect(b,&QPushButton::clicked,this,fn);
        return b;
    };
    refine=button("Refine",Glyph::Adjust,"Adjust outline",[this]{
        if(canvas.beginSelectionEdit()) hide();
    });
    transform=button("Transform",Glyph::Transform,"Transform selected pixels",[this]{actions["Transform pixels…"]->trigger();});
    duplicate=button("Duplicate",Glyph::Duplicate,"Duplicate & Move",[this]{actions["Duplicate & Move"]->trigger();});
    mask=button("Mask",Glyph::Mask,"Create mask from selection",[this]{if(canMask())maskSelection();});
    kind=button("Kind",Glyph::Path,"Switch between paths and points",[this]{actions["Lasso vector points"]->trigger();});
    cut=button("Cut",Glyph::Split,"Preview region cut",[this]{previewCut();});
    clear=button("Clear",Glyph::Close,"Deselect",[this]{actions["Deselect"]->trigger();});
    more=button("More",Glyph::More,"More selection actions",[this]{menu();});
    hide();
    c.installEventFilter(this);
}
bool SelectionActions::eventFilter(QObject *o,QEvent *e) {
    if(o==&canvas) {
        if (e->type()==QEvent::TabletPress ||
            (e->type()==QEvent::MouseButtonPress &&
             static_cast<QMouseEvent *>(e)->source()==Qt::MouseEventNotSynthesized)) hide();
        if(e->type()==QEvent::Resize) QTimer::singleShot(0,this,[this]{
            if (isVisible()) sync(true);
        });
    }
    return false;
}
void SelectionActions::place() {
    if(isHidden())return;
    const auto r=canvas.artworkTransform().mapRect(QRectF(bounds)).toAlignedRect();
    const auto safe=canvas.rect().adjusted(4,4,-4,-4);
    if(width()>safe.width() || height()>safe.height()) { hide();return; }
    const int y=r.bottom()+height()+12<=safe.bottom()?r.bottom()+12:r.top()-height()-12;
    move(std::clamp(r.center().x()-width()/2,safe.left(),safe.right()-width()+1),
         std::clamp(y,safe.top(),safe.bottom()-height()+1));
    raise();
}
void SelectionActions::sync(bool allowed) {
    if(!allowed || canvas.tool!=Tool::Select || !canvas.hasSelection() || canvas.selectingPixels() ||
       canvas.editingSelection() || canvas.editingRulers() || canvas.cameraPreview || canvas.playing || canvas.motionMode()) {
        hide(); return;
    }
    const auto &sel=canvas.pixelSelection();
    if(maskId!=sel.mask.cacheKey()) {
        maskId=sel.mask.cacheKey();
        bounds=pixel_lift::coverage(sel.mask);
    }
    if(bounds.isEmpty()){hide();return;}
    const auto &row=s.graphicRow();
    const bool vector=row.vectorArt.has_value();
    const bool wand=canvas.canRefineWand();
    const QString title=wand ? "Refine wand" : "Adjust outline";
    refine->setVisible(wand || canvas.canAdjustOutline());
    refine->setAccessibleName(title);
    refine->setToolTip(title);
    refine->setText(title);
    refine->setFixedWidth(refine->fontMetrics().horizontalAdvance(title)+43);
    kind->setVisible(vector);
    cut->setVisible(vector);
    for(auto *b:{transform,duplicate,mask}) b->setVisible(!vector);
    if(vector) {
        const bool outline=!sel.outline.isEmpty(), animated=!row.morph.isEmpty();
        int n=0;
        if(outline){
            const auto art=morphArt(*row.vectorArt,row.morph,s.sourceFrame());
            for(const auto &shape:art.shapes)
                for(int i=0;i<shape.path.elementCount();++i)
                    if(sel.outline.contains(shape.path.elementAt(i))) ++n;
        }
        const QString state=!outline?"Raster mask":QString("%1 · %2").arg(canvas.selectVectorPoints?"Points":"Region").arg(n);
        kind->setText(state);
        kind->setFixedWidth(kind->fontMetrics().horizontalAdvance(state)+43);
        kind->setEnabled(outline);
        kind->setAccessibleName(state);
        kind->setToolTip(outline?"Switch Region / Points · Count includes control points":"Combined masks are raster only. Make a new outline to edit paths.");
        cut->setEnabled(outline && !animated && s.atSource() && !s.targetLocked() && s.graphicVisible());
        cut->setToolTip(animated?"Animated paths keep their topology. Use Points to move them.":"Preview region cut");
    }else{
        transform->setEnabled(actions["Transform pixels…"]->isEnabled() && s.artwork() && !s.artwork()->stack.group);
        duplicate->setEnabled(actions["Duplicate & Move"]->isEnabled());
        mask->setEnabled(canMask());
        duplicate->setText(canvas.width()>430?"Duplicate && Move":"");
        duplicate->setFixedWidth(duplicate->text().isEmpty()?34:duplicate->fontMetrics().horizontalAdvance("Duplicate & Move")+43);
    }
    compact();
    show();
    place();
}
void SelectionActions::compact() {
    auto fits=[this]{
        layout()->invalidate();
        return layout()->sizeHint().width()<=canvas.width()-8;
    };
    for(auto *b:{duplicate,refine,kind}) {
        if(fits()) break;
        if(!b->isHidden()) {b->setText({});b->setFixedWidth(34);}
    }
    for(auto *b:{mask,cut,duplicate,kind,transform}) {
        if(fits()) break;
        b->hide();
    }
    layout()->invalidate();
    setFixedSize(layout()->sizeHint());
}
void SelectionActions::menu() {
    QMenu popup;
    connect(&popup,&QMenu::aboutToHide,&popup,[&]{popup.setAttribute(Qt::WA_NoMouseReplay);});
    auto overflow=[&](QPushButton *b) {
        if (!b->isHidden()) return;
        auto *action=popup.addAction(b->accessibleName(),b,&QPushButton::click);
        action->setEnabled(b->isEnabled());
    };
    if (s.graphicRow().vectorArt) {overflow(kind);overflow(cut);}
    else {overflow(transform);overflow(duplicate);overflow(mask);}
    if(canvas.canAdjustOutline() || canvas.canRefineWand()){
        popup.addAction(canvas.canAdjustOutline()?"Adjust outline":"Refine wand",this,[this]{
            canvas.setFocus();canvas.beginSelectionEdit();hide();
        });
        popup.addSeparator();
    }
    popup.addAction(actions["Invert selection"]);
    if(!s.graphicRow().vectorArt){
        for(auto name:{"Copy pixels","Cut pixels","Clear selected pixels","Preview paste…"}) popup.addAction(actions[name]);
    }
    popup.addSeparator();
    popup.addAction(actions["Selection shortcuts"]);
    popup.exec(more->mapToGlobal(QPoint{0,more->height()}));
}
void SelectionActions::previewCut() {
    const auto revision=s.version;
    const auto where=s.target;
    const auto key=canvas.selectionMask().cacheKey();
    if(!canvas.previewVectorCut())return;
    QMenu choices;
    connect(&choices,&QMenu::aboutToHide,&choices,[&]{choices.setAttribute(Qt::WA_NoMouseReplay);});
    auto *apply=choices.addAction("Cut region");
    choices.addAction("Cancel");
    auto *chosen=choices.exec(cut->mapToGlobal(QPoint{0,cut->height()}));
    canvas.previewInspector(nullptr);
    if(chosen==apply && revision==s.version && key==canvas.selectionMask().cacheKey() &&
       where.row==s.target.row && where.frame==s.target.frame && where.art==s.target.art) {
        canvas.editVectorSelection({},true);
        if(canvas.changed) canvas.changed();
    }
    canvas.setFocus();
}
}
