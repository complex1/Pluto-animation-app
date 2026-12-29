#include "canvas.h"
#include <QToolTip>
#include <algorithm>
#include <cmath>

namespace cel {
bool Canvas::commitTools(DrawingTools next) {
    const auto &doc=s.project.doc;
    if (next==static_cast<const DrawingTools &>(doc)) return false;
    auto draft=doc;
    static_cast<DrawingTools &>(draft)=std::move(next);
    QString message;
    if (!draft.validTools() || !fitsStorage(draft,message) || !s.commit(std::move(draft),s.target)) {
        QToolTip::showText(mapToGlobal(rect().center()),
            message.isEmpty() ? "Could not apply these drawing settings." : message,this);
        return false;
    }
    if (changed) changed();
    update();
    return true;
}

bool Canvas::curvedGuideStroke() const {
    return !freeStroke && guide.assist && guide.mode==GuideMode::Fisheye &&
        QLineF(snapOrigin,{guide.origin.x()*s.project.doc.size.width(),guide.origin.y()*s.project.doc.size.height()}).length()
        <=guide.radius*std::min(s.project.doc.size.width(),s.project.doc.size.height())+1.e-8;
}
bool Canvas::cancelRulerDrag() {
    if (!rulerDrag) return false;
    rulerDrag.reset();
    updateCursor();
    update();
    return true;
}
int Canvas::activeRuler() const {
    const int count=int(s.project.doc.rulers.size());
    return count ? std::clamp(selectedRuler,0,count-1) : -1;
}
void Canvas::selectRuler(int index) {
    cancelRulerDrag();
    selectedRuler=index;
    update();
}
void Canvas::setRulerMode(bool editing) {
    finish();
    if (editing) {
        setMotionMode(false);
        cameraPreview=false;
        tool=Tool::Pen;
    }
    rulerMode=editing;
    setMouseTracking(editing || motion);
    updateCursor();
    update();
}

bool Canvas::addRuler(RulerKind kind) {
    if (s.project.doc.rulers.size()>=MaxRulers) return false;
    setRulerMode(true);
    DrawingTools next=s.project.doc;
    selectedRuler=int(next.rulers.size());
    auto ruler=makeRuler(kind,s.project.doc.size,selectedRuler);
    // New instruments land inside the current view even on panoramic stages.
    const auto visible=sceneTransform().inverted().mapRect(QRectF(rect())).intersected(QRectF({},s.project.doc.size));
    if (!visible.isEmpty() && visible.size()!=QSizeF(s.project.doc.size)) {
        const auto size=visible.size().toSize().expandedTo({1,1});
        ruler=makeRuler(kind,size,selectedRuler);
        for (auto *p:{&ruler.a,&ruler.b,&ruler.c}) *p+=visible.topLeft();
    }
    next.rulers.append(ruler);
    return commitTools(std::move(next));
}
bool Canvas::removeRuler() {
    const int index=activeRuler();
    if (index<0 || readOnlyPreview()) return false;
    finish();
    DrawingTools next=s.project.doc;
    next.rulers.removeAt(index);
    selectedRuler=std::min(index,int(next.rulers.size())-1);
    if (next.rulers.isEmpty()) setRulerMode(false);
    return commitTools(std::move(next));
}

void Canvas::rulerEvent(bool start,bool stop,bool pen,QPointF point,Qt::KeyboardModifiers modifiers) {
    const auto view=sceneTransform();
    const auto stage=view.inverted().map(point);
    const auto scale=std::max(.00001,std::hypot(view.m11(),view.m12()));
    if (start && !rulerDrag && prepare) prepare();
    const auto &list=s.project.doc.rulers;
    if (!rulerDrag) {
        int h=-1;
        int i=hitRuler(list,stage,10./scale,activeRuler(),h);
        if (!start) {
            setCursor(i<0 ? Qt::CrossCursor : h<0 ? Qt::OpenHandCursor : Qt::SizeAllCursor);
            return;
        }
        if (i<0) {
            // Dragging clear of any instrument places the selected ruler
            // between two precise points. A click by itself is a no-op.
            i=activeRuler();
            if (i<0 || !list[i].visible || !QRectF({},s.project.doc.size).contains(stage)) return;
            h=-2;
        }
        selectedRuler=i;
        rulerDrag=RulerDrag{i,h,pen,stage,list[i]};
        updateCursor();
        update();
        if (changed) changed();
        return;
    }
    if (rulerDrag->tablet!=pen) return;
    const auto &drag=*rulerDrag;
    if (drag.index<0 || drag.index>=list.size()) {cancelRulerDrag();return;}
    const auto &original=list[drag.index];
    Ruler current=original;
    const auto offset=stage-drag.start;
    const bool shift=angleSnapRuler || modifiers.testFlag(Qt::ShiftModifier);
    if (drag.handle==-1) {
        current.a+=offset;current.b+=offset;current.c+=offset;
    } else if (drag.handle==-2) {
        if (QLineF(point,view.map(drag.start)).length()>=3) {
            const QLineF from(original.a,original.b),to(drag.start,stage);
            const double ratio=to.length()/from.length();
            double angle=-to.angle();
            if (shift) angle=std::round(angle/15.)*15.;
            QTransform place;
            place.translate(drag.start.x(),drag.start.y()).rotate(angle+from.angle()).scale(ratio,ratio)
                 .translate(-original.a.x(),-original.a.y());
            current.a=drag.start;
            current.b=place.map(original.b);
            current.c=place.map(original.c);
        }
    } else if (!offset.isNull()) {
        const auto anchor=drag.handle==0?current.a:drag.handle==1?current.b:current.c;
        moveRuler(current,drag.handle,anchor+offset,shift);
    }
    if (validRuler(current)) rulerDrag->current=current;
    update();
    if (!stop) return;
    DrawingTools next=s.project.doc;
    next.rulers[drag.index]=drag.current;
    cancelRulerDrag();
    commitTools(std::move(next));
}
void Canvas::paintRulers(QPainter &p) const {
    const auto &doc=s.project.doc;
    if (doc.rulers.isEmpty()) return;
    auto rulers=doc.rulers;
    if (rulerPreview && activeRuler()>=0) rulers[activeRuler()]=*rulerPreview;
    if (rulerDrag && rulerDrag->index<rulers.size()) rulers[rulerDrag->index]=rulerDrag->current;
    drawRulers(p,rulers,doc.size,rulerMode?activeRuler():-1,rulerMode);
}
}
