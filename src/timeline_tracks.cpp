#include "timeline.h"
#include "pen_text.h"
#include "layer_move.h"
#include "spacing_math.h"
#include "ui_theme.h"
#include "workspace_icons.h"
#include <QApplication>
#include <QLineEdit>
#include <QScrollArea>
#include <QScrollBar>
#include <QTimer>
#include <QToolTip>
#include <algorithm>
#include <cmath>

namespace cel {
namespace {
const QColor &accent=ui::accentRole.color;
const QColor &muted=ui::mutedRole.color;
const QColor &ink=ui::textRole.color;

int holdEnd(const SpacingPath &path,int index) {
    return index+1<path.points.size() ? path.points.at(index+1).frame-1 : path.last;
}
}

void Timeline::initTrackControls() {
    nameEditor=new QLineEdit(this);
    nameEditor->setObjectName("trackRename");
    nameEditor->setAccessibleName("Timeline layer name");
    penText(nameEditor);
    nameEditor->setStyleSheet(ui::style("QLineEdit{background:@well;color:@text;border:1px solid @accent;"
                                     "border-radius:4px;padding:1px 4px;font-size:12px;}"));
    nameEditor->hide();
    nameEditor->installEventFilter(this);
    connect(nameEditor,&QLineEdit::editingFinished,this,[this]{finishRename(true);});

    autoScroll=new QTimer(this);
    autoScroll->setInterval(42);
    connect(autoScroll,&QTimer::timeout,this,[this] {
        if (!area || !track.moved) return;
        const auto local=track.pos-origin();
        const bool rows=track.handle==Handle::Row;
        auto *bar=rows ? area->verticalScrollBar() : area->horizontalScrollBar();
        const int n=rows ? rowHeight : std::max(14,qRound(2*unit()));
        const auto at=rows ? local.y() : local.x();
        const int first=rows ? trackTop() : labelWidth;
        const int end=rows ? area->viewport()->height() : area->viewport()->width();
        const int direction=at<first+10 ? -1 : at>end-10 ? 1 : 0;
        if (!direction) return;
        const int old=bar->value();
        bar->setValue(old+n*direction);
        if (old!=bar->value()) trackMove(local+origin());
    });
}

void Timeline::setPlaybackRange(int first,int last) {
    if (first==loopFirst && last==loopLast) return;
    loopFirst=first;
    loopLast=last;
    update();
}

void Timeline::setOnionFrames(QVector<int> before,QVector<int> after,QColor beforeColor,QColor afterColor,
                              bool priorPinned,bool nextPinned) {
    OnionTicks prior{std::move(before),beforeColor,priorPinned},next{std::move(after),afterColor,nextPinned};
    if (prior==onionBefore && next==onionAfter) return;
    onionBefore=std::move(prior);
    onionAfter=std::move(next);
    const auto view=viewportRect();
    update(view.left()+labelWidth,view.top(),view.width()-labelWidth,ruler);
}

bool Timeline::onionPress(QPointF pos,Qt::KeyboardModifiers mods) {
    if (!pinOnion || mods!=Qt::AltModifier) return false;
    const auto local=pos-origin();
    if (local.y()<0 || local.y()>=ruler || local.x()<labelWidth) return false;
    if (pos.x()<width()-margin) pinOnion(frameAt(pos.x()));
    return true;
}

void Timeline::setSpacingFocus(int path,bool editing) {
    // Creating a new path leaves the first saved path visible for reference.
    // It must not be retimed until the artist selects it again.
    editing=editing && path>=0 && path<doc.spacing.paths.size();
    if (path==spacingFocus && editing==editingSpacing) return;
    if (track.handle==Handle::Spacing) resetTrackDrag();
    spacingFocus=path;
    editingSpacing=editing;
    update();
}

int Timeline::spacingIndex() const {
    if (doc.spacing.paths.isEmpty()) return -1;
    return spacingFocus>=0 && spacingFocus<doc.spacing.paths.size() ? spacingFocus : 0;
}

int Timeline::spacingHit(double x) const {
    const auto &guide=doc.spacing;
    const int index=spacingIndex();
    if (!editingSpacing || index<0 || index!=spacingFocus || !guide.visible ||
        guide.locked || !commit || x>=width()-margin) return -1;
    const auto &path=guide.paths.at(index);
    const int frame=frameAt(x);
    const int point=spacingIndexAt(path,frame);
    if (point<0 || path.points.at(point).frame!=frame) return -1;
    return std::abs(x-labelWidth-(frame+.5)*unit())<=9 ? point : -1;
}

void Timeline::activateSpacing(QPointF pos) {
    cancelDrag();
    const auto x=pos.x()-origin().x();
    if (x<32 || (x>=labelWidth-28 && x<labelWidth)) return;
    int point=-1;
    if (x>=labelWidth && pos.x()<width()-margin) {
        const int frame=frameAt(pos.x());
        if (select) select(currentRow,frame);
        const int index=spacingIndex();
        if (index<0) return;
        const auto &path=doc.spacing.paths.at(index);
        point=spacingIndexAt(path,frame);
    }
    if (openSpacing && spacingIndex()>=0) openSpacing(spacingIndex(),point);
}

void Timeline::pressSpacing(QPointF pos,Qt::KeyboardModifiers mods) {
    const auto local=pos-origin();
    if (local.x()<labelWidth) {
        if (local.x()>=32 && local.x()<labelWidth-28) return activateSpacing(pos);
        if (!commit) return;
        if (prepare) prepare();
        auto next=doc;
        if (local.x()<32) next.spacing.visible=!next.spacing.visible;
        else next.spacing.locked=!next.spacing.locked;
        commit(std::move(next),currentRow,currentFrame);
        return;
    }
    if (pos.x()>=width()-margin) return;
    // Scrubbing remains available over every mark while drawing. Retiming
    // requires opening the guide, and Shift forces a scrub even then.
    marked.clear();
    selectedKeys.clear();
    drag.action=Action::Scrub;
    if (select) select(currentRow,frameAt(pos.x()));
    const int point=spacingHit(pos.x());
    if (point<0 || (mods & Qt::ShiftModifier)) return;
    drag={};
    track.handle=Handle::Spacing;
    track.start=track.pos=local+origin();
    track.source=spacingIndex();
    track.scene=doc.activeScene;
    auto &move=track.spacing;
    move.point=point;
    move.original=move.preview=doc.spacing.paths.at(track.source);
    setCursor(Qt::ClosedHandCursor);
}

bool Timeline::validSpacingDrag() const {
    return track.handle==Handle::Spacing && editingSpacing && !doc.spacing.locked && doc.spacing.visible &&
        doc.activeScene==track.scene && track.source==spacingIndex() &&
        track.spacing.original==doc.spacing.paths.at(track.source);
}

void Timeline::moveSpacing(QPointF pos) {
    auto &move=track.spacing;
    const auto &path=move.original;
    const int i=move.point;
    int first=i;
    while (first>0 && path.points[first-1].frame==path.points[i].frame) --first;
    const int lo=first>0 ? path.points.at(first-1).frame+1 : path.first;
    const int hi=holdEnd(path,i);
    const int delta=qRound((pos.x()-track.start.x())/unit());
    for (int j=first;j<=i;++j)
        move.preview.points[j].frame=std::clamp(path.points.at(i).frame+delta,lo,hi);
}

void Timeline::releaseSpacing(QPointF pos) {
    const auto &move=track.spacing;
    if (!commit || !validSpacingDrag() || !viewportRect().contains(pos.toPoint()) ||
        pos.x()<origin().x()+labelWidth || move.original==move.preview) {
        resetTrackDrag();
        return;
    }
    const int frame=move.preview.points.at(move.point).frame;
    auto next=doc;
    next.spacing.paths[track.source]=move.preview;
    resetTrackDrag(false);
    commit(std::move(next),currentRow,frame);
}

QString Timeline::spacingTip(QPoint pos) const {
    const auto &guide=doc.spacing;
    const auto &path=guide.paths.at(spacingIndex());
    const auto x=pos.x()-origin().x();
    if (x<32) return guide.visible ? "Hide timing guides" : "Show timing guides";
    if (x<labelWidth-28) return QString("Open Timing & Spacing · Path %1 of %2")
        .arg(spacingIndex()+1).arg(guide.paths.size());
    if (x<labelWidth) return guide.locked ? "Unlock timing guides" : "Lock timing guides";
    const int frame=frameAt(pos.x());
    const int i=spacingIndexAt(path,frame);
    QString text;
    if (i>=0) {
        const auto &point=path.points.at(i);
        const int end=holdEnd(path,i);
        const auto kind=point.kind==SpacingKind::Key ? "Key pose" :
                        point.kind==SpacingKind::Breakdown ? "Breakdown" : "In-between";
        text=QString("%1 · %2").arg(kind).arg(point.frame+1);
        if (end>point.frame) text+=QString("–%1 · Hold %2 frames").arg(end+1).arg(end-point.frame+1);
        text+='\n';
    }
    return text+(spacingHit(pos.x())>=0 ? "Drag to retime · Shift-drag to scrub" :
                 "Drag to scrub · Double-click to edit spacing");
}

void Timeline::setTrackLabelWidth(int requested) {
    const int maxWidth=std::clamp(viewportRect().width()-180,156,420);
    const int next=std::clamp(requested,156,maxWidth);
    if (labelWidth==next) return;
    labelWidth=next;
    updateSize();
    positionName();
    update();
}

int Timeline::labelRow(QPointF pos) const {
    const auto local=pos-origin();
    if (local.x()<0 || local.x()>=labelWidth || local.y()<trackTop()) return -1;
    if (!motion) return rowAt(pos.y());
    const int i=laneAt(pos.y());
    if (i<0 || lanes[i].effect>=0 || lanes[i].channel!=-1) return -1;
    return lanes[i].row;
}

void Timeline::renameLayer(int row) {
    if (row<0 || row>=doc.layers.size() || stackHidden(doc.layers,row)) return;
    if (stackLocked(doc.layers,row)) {
        if (notice) notice("Unlock the layer or its parent to rename it.");
        return;
    }
    finishRename(false);
    resetSelection();
    if (prepare) prepare();
    if (select && row!=currentRow) select(row,currentFrame);
    if (row!=currentRow) return;
    int y=trackTop()+viewRows.indexOf(row)*rowHeight;
    if (motion) {
        const auto i=lanes.indexOf({row,-1,-1});
        if (i<0) return;
        y=trackTop()+int(i)*laneHeight;
    }
    if (area) {
        auto *bar=area->verticalScrollBar();
        if (y<bar->value()+trackTop()) bar->setValue(y-trackTop());
        else if (y+rowHeight>bar->value()+bar->pageStep()) bar->setValue(y+rowHeight-bar->pageStep());
    }
    renameId=doc.layers.at(row).id;
    renameScene=doc.activeScene;
    nameEditor->setText(doc.layers.at(row).name);
    nameEditor->show();
    nameEditor->raise();
    positionName();
    nameEditor->setFocus(Qt::OtherFocusReason);
    nameEditor->selectAll();
}

void Timeline::positionName() {
    if (renameId<0) return;
    const int i=motion ? int(lanes.indexOf({currentRow,-1,-1})) : int(viewRows.indexOf(currentRow));
    const int h=motion?laneHeight:rowHeight;
    const int y=trackTop()+i*h;
    if (i<0 || y<origin().y()+trackTop() || y>=viewportRect().bottom()) {finishRename(false);return;}
    nameEditor->setGeometry(origin().x()+24,y+1,labelWidth-31,h-2);
}

void Timeline::finishRename(bool accept) {
    if (renameId<0) return;
    const auto id=std::exchange(renameId,-1);
    const auto name=nameEditor->text().trimmed();
    nameEditor->hide();
    if (!accept || !commit || doc.activeScene!=renameScene || currentRow>=doc.layers.size()) return;
    const auto &row=doc.layers.at(currentRow);
    if (name.isEmpty() || !name.isValidUtf16() || name.contains(QChar::Null) || row.id!=id || name==row.name || stackLocked(doc.layers,currentRow)) return;
    auto next=doc;
    next.layers[currentRow].name=name;
    commit(std::move(next),currentRow,currentFrame);
}

bool Timeline::cancelInteraction() {
    if (renameId>=0) {finishRename(false);return true;}
    if (track.handle==Handle::Idle && drag.action==Action::None) return false;
    cancelDrag();
    return true;
}

void Timeline::resetTrackDrag(bool restore) {
    if (track.handle==Handle::Idle) return;
    autoScroll->stop();
    if (restore && track.handle==Handle::Divider) setTrackLabelWidth(track.initialWidth);
    track={};
    unsetCursor();
    update();
}

bool Timeline::trackPress(QPointF pos,Qt::KeyboardModifiers mods) {
    const auto local=pos-origin();
    if (onionPress(pos,mods)) return true;
    if (onDivider(local)) {
        track.handle=Handle::Divider;
        track.initialWidth=labelWidth;
        setCursor(Qt::SplitHCursor);
        return true;
    }
    if (onSpacing(local.y())) {
        pressSpacing(pos,mods);
        return true;
    }
    if (local.y()<ruler && local.x()<labelWidth && !motion) {
        const int index=int(local.x()*4/labelWidth);
        if (index==0) moveKeys->toggle();
        if (index==1 && findLayer) findLayer();
        if (index==2) magnet->toggle();
        if (index==3 && addLayer) addLayer();
        return true;
    }
    if (local.y()<ruler && local.x()>=labelWidth && rangeChanged) {
        const bool custom=loopLast>=0 && (loopFirst>0 || loopLast<doc.length-1);
        const bool left=custom && local.y()>=ruler-10 && std::abs(pos.x()-labelWidth-loopFirst*unit())<=5;
        const bool right=custom && local.y()>=ruler-10 && std::abs(pos.x()-labelWidth-(loopLast+1)*unit())<=5;
        if (left || right || (mods & Qt::ShiftModifier)) {
            if (prepare) prepare();
            track.handle=Handle::Range;
            track.start=track.pos=pos;
            track.first=track.last=track.anchor=std::min(doc.length-1,frameAt(pos.x()));
            if (left || right) {
                track.anchor=left?loopLast:loopFirst;
                track.gripFrame=left?loopFirst:loopLast;
                track.first=loopFirst;
                track.last=loopLast;
            }
            setCursor(Qt::SizeHorCursor);
            update();
            return true;
        }
    }
    const int row=labelRow(pos);
    if (motion || row<0 || local.x()<32 || local.x()>=labelWidth-28) return false;
    if (row==currentRow && local.x()>=labelWidth-58 && timelineClip(doc,row)) {
        clipMenu(row,currentFrame,mapToGlobal(pos.toPoint()));
        return true;
    }
    const auto &l=doc.layers.at(row);
    if (l.stack.group && local.x()<50+std::min(l.stack.depth*9,45)) return false;
    marked.clear();
    if (select) select(row,currentFrame);
    if (commit && !stackLocked(doc.layers,row) && !doc.layers.at(row).camera) {
        track.handle=Handle::Row;
        // Selecting another row can reveal the playhead and scroll the widget.
        track.start=track.pos=local+origin();
        track.source=row;
        track.layerId=doc.layers.at(row).id;
        track.scene=doc.activeScene;
    }
    return true;
}

std::optional<Timeline::RowDrop> Timeline::rowDrop() const {
    const auto local=track.pos-origin();
    if (local.x()<0 || local.x()>labelWidth+32 || local.y()<trackTop() ||
        local.y()>=viewportRect().height() || viewRows.isEmpty()) return {};
    const int i=std::clamp(qFloor((track.pos.y()-trackTop())/rowHeight),0,int(viewRows.size())-1);
    const int target=viewRows.at(i);
    const auto &l=doc.layers.at(target);
    const int y=trackTop()+i*rowHeight;
    const double t=(track.pos.y()-y)/rowHeight;
    if (l.stack.group && t>=.25 && t<.75) return RowDrop{target,0,y};
    if (t<.5) return RowDrop{target,-1,y};
    int following=i+1;
    while (following<viewRows.size() && doc.layers.at(viewRows[following]).stack.depth>l.stack.depth)
        ++following;
    return RowDrop{target,1,trackTop()+following*rowHeight};
}

int Timeline::moveTrack(Document &next,RowDrop drop) const {
    if (track.source<0 || track.source>=next.layers.size() || next.activeScene!=track.scene ||
        next.layers.at(track.source).id!=track.layerId) return -1;
    using Where=layerops::DropPosition;
    const auto dest=drop.edge<0?Where::Before:drop.edge>0?Where::After:Where::Inside;
    return layerops::moveBlock(next.layers,{track.source},drop.target,dest);
}

bool Timeline::trackMove(QPointF pos) {
    const auto local=pos-origin();
    if (track.handle==Handle::Idle) {
        if (drag.action!=Action::None) return false;
        if (penSelecting && local.y()>=ruler) {
            setCursor(local.x()>=labelWidth && local.y()>=trackTop() ? Qt::CrossCursor : Qt::ArrowCursor);
            return true;
        }
        if (onDivider(local)) {setCursor(Qt::SplitHCursor);return true;}
        if (onSpacing(local.y())) {
            setCursor(local.x()>=labelWidth && spacingHit(pos.x())>=0 ?
                      Qt::OpenHandCursor : Qt::PointingHandCursor);
            return true;
        }
        const int row=labelRow(pos);
        if (!motion && row>=0 && local.x()>=32 && local.x()<labelWidth-28 &&
            !stackLocked(doc.layers,row) && !doc.layers.at(row).camera) {
            setCursor(Qt::OpenHandCursor);
            return true;
        }
        return false;
    }
    track.pos=pos;
    if (track.handle==Handle::Divider) {
        setTrackLabelWidth(qRound(local.x()));
        return true;
    }
    if (!track.moved && (pos-track.start).manhattanLength()>=QApplication::startDragDistance()) {
        track.moved=true;
        if (area) autoScroll->start();
    }
    if (track.handle==Handle::Spacing) {
        moveSpacing(pos);
    } else if (track.handle==Handle::Range) {
        const int f=track.gripFrame<0 ? std::min(frameAt(pos.x()),doc.length-1) :
            std::clamp(track.gripFrame+qRound((pos.x()-track.start.x())/unit()),0,doc.length-1);
        track.first=std::min(track.anchor,f);
        track.last=std::max(track.anchor,f);
    } else if (track.moved) {
        const auto dest=rowDrop();
        // Rig validation can visit every bone and key. Recheck on a change of
        // destination and always validate the actual drop on release.
        if (!dest) {
            track.checkedTarget=-1;
            track.allowed=false;
        } else if (dest->target!=track.checkedTarget || dest->edge!=track.checkedEdge) {
            auto next=doc;
            track.allowed=moveTrack(next,*dest)>=0;
            track.checkedTarget=dest->target;
            track.checkedEdge=dest->edge;
        }
        setCursor(track.allowed ? Qt::ClosedHandCursor : Qt::ForbiddenCursor);
    }
    update();
    return true;
}

bool Timeline::trackRelease(QPointF pos) {
    const auto action=track.handle;
    if (action==Handle::Idle) return false;
    if (pos!=track.pos && action!=Handle::Divider) trackMove(pos);
    if (action==Handle::Spacing) {
        releaseSpacing(pos);
        return true;
    }
    if (action==Handle::Range) {
        const auto first=track.first,last=track.last;
        resetTrackDrag(false);
        if (rangeChanged) rangeChanged(first,last);
        return true;
    }
    if (action==Handle::Row && track.moved && commit) {
        const auto dest=rowDrop();
        auto next=doc;
        const int index=dest?moveTrack(next,*dest):-1;
        resetTrackDrag(false);
        if (index>=0) {
            resetSelection();
            commit(std::move(next),index,currentFrame);
        } else if (notice && dest) notice("Choose a different position or unlock the group.");
        return true;
    }
    resetTrackDrag(false);
    return true;
}

bool Timeline::trackTip(QPoint pos,QPoint global) {
    const auto local=pos-origin();
    QString text;
    if (onDivider(local))
        text="Drag to resize track names · Double-click to reset";
    else if (onSpacing(local.y()))
        text=spacingTip(pos);
    else if (local.y()<ruler && local.x()>=labelWidth) {
        text="Drag to scrub · Shift-drag to loop · Double-click for the full scene";
        if (pinOnion && pos.x()<width()-margin) {
            const int f=frameAt(pos.x());
            const auto &ticks=f<currentFrame?onionBefore:onionAfter;
#ifdef Q_OS_MACOS
            text+="\nOption-click ";
#else
            text+="\nAlt-click ";
#endif
            if (f==currentFrame) text+="to clear both onion pins";
            else {
                const bool pinned=ticks.pinned && !ticks.frames.isEmpty() && ticks.frames.first()==f;
                if (pinned) text+=QString("to unpin frame %1").arg(f+1);
                else text+=QString("to pin frame %1 as the %2 onion reference")
                        .arg(f+1).arg(f<currentFrame?"previous":"next");
            }
        }
    } else if (local.y()<ruler && !motion && local.x()>=0) {
        const QString labels[]={moveKeys->isChecked()?"Keys follow drawings":"Move keys with drawings",
            "Find a layer",magnet->isChecked()?"Magnetic timing on":"Magnetic timing off","New layer"};
        text=labels[local.x()*4/labelWidth];
    } else if (motion && local.x()>=0 && local.x()<24 && local.y()>=trackTop() &&
               laneAt(pos.y())>=0 && lanes.at(laneAt(pos.y())).channel>=0) {
        text="Add or remove a key at the playhead";
    } else if (const int row=labelRow(pos);row>=0) {
        const auto &l=doc.layers.at(row);
        if (!motion && local.x()<32) text=l.visible?"Hide layer":"Show layer";
        else if (!motion && row==currentRow && local.x()>=labelWidth-58 && local.x()<labelWidth-28 && timelineClip(doc,row))
            text="Clip actions · Split, trim, restore or set exact timing";
        else if (local.x()>=labelWidth-25)
            text=stackLocked(doc.layers,stackParent(doc.layers,row))?"Locked by parent":l.locked?"Unlock layer":"Lock layer";
        else text=l.name+(motion?"\nDouble-click to rename":"\nDrag to reorder · Double-click to rename · Right-click for actions");
    }
    if (text.isEmpty()) return false;
    QToolTip::showText(global,text.toHtmlEscaped().replace("\n","<br>"),this);
    return true;
}

void Timeline::paintTrackTools(QPainter &p,int top) const {
    p.save();
    const Glyph glyphs[]={Glyph::KeyBetween,Glyph::Search,Glyph::Magnet,Glyph::Plus};
    for (int i=0;i<4;++i) {
        const bool active=i==0?moveKeys->isChecked():i==2 && magnet->isChecked();
        const QRect box(i*labelWidth/4+4,top+3,labelWidth/4-8,22);
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(active ? ui::selected : ui::bar));
        p.drawRoundedRect(box,5,5);
        const auto tint=active ? accent : muted;
        workspaceIcon(glyphs[i],tint).paint(&p,box.center().x()-8,box.center().y()-8,17,17);
    }
    p.restore();
}

void Timeline::paintSpacingLabel(QPainter &p,int y) const {
    const auto &guide=doc.spacing;
    const auto tint=guide.visible ? guide.color : muted;
    p.save();
    p.fillRect(0,y,labelWidth,laneHeight,QColor(editingSpacing ? ui::selected : ui::panel));
    if (editingSpacing) p.fillRect(0,y,3,laneHeight,accent);
    workspaceIcon(guide.visible ? Glyph::Eye : Glyph::EyeOff,muted).paint(&p,8,y+4,16,16);
    workspaceIcon(guide.locked ? Glyph::Lock : Glyph::Unlock,guide.locked ? ink : muted)
        .paint(&p,labelWidth-23,y+4,16,16);
    workspaceIcon(Glyph::Spacing,tint).paint(&p,32,y+4,16,16);
    const QString suffix=guide.paths.size()>1 ?
        QString(" · %1/%2").arg(spacingIndex()+1).arg(guide.paths.size()) : QString();
    const QString full="Timing & Spacing"+suffix;
    const auto text=p.fontMetrics().horizontalAdvance(full)<=labelWidth-80 ? full : "Timing"+suffix;
    p.setPen(guide.visible ? ink : muted);
    p.drawText(QRect(52,y,labelWidth-80,laneHeight),Qt::AlignLeft|Qt::AlignVCenter,
               p.fontMetrics().elidedText(text,Qt::ElideRight,labelWidth-80));
    p.restore();
}

void Timeline::paintSpacing(QPainter &p,int y) const {
    const auto &guide=doc.spacing;
    const bool moving=track.handle==Handle::Spacing && track.source==spacingIndex();
    const auto &path=moving ? track.spacing.preview : guide.paths.at(spacingIndex());
    const auto view=viewportRect();
    const double left=view.left()+labelWidth,right=view.right()+1.;
    if (left>=right) return;
    const QRectF strip(left,y,right-left,laneHeight);
    p.fillRect(strip,QColor(ui::well));
    const int first=std::max(firstVisible(),path.first),last=std::min(lastVisible(),path.last);
    if (first>last) return;
    p.save();
    p.setClipRect(strip,Qt::IntersectClip);
    if (!guide.visible) p.setOpacity(.46);
    const double mid=y+laneHeight*.5;
    const auto x=[this](double frame){return labelWidth+unit()*frame;};
    const double a=std::max(left,x(first)),b=std::min(right,x(last+1));
    p.fillRect(QRectF(a,y+1,b-a,laneHeight-2),ui::alpha(editingSpacing ? accent : muted,24));
    if (path.points.isEmpty()) {
        p.setPen(muted);
        p.drawText(strip.adjusted(8,0,-4,0),Qt::AlignLeft|Qt::AlignVCenter,"No points");
    }

    // Jump directly to the visible marks, including a hold that started offscreen.
    const int active=moving ? track.spacing.point : spacingIndexAt(path,currentFrame);
    const int start=std::max(0,spacingIndexAt(path,first));
    for (int i=start;i<path.points.size();++i) {
        const auto &point=path.points.at(i);
        if (point.frame>last) break;
        if (i+1<path.points.size() && path.points[i+1].frame==point.frame) continue;
        const int end=holdEnd(path,i);
        const auto color=point.kind==SpacingKind::Key ? ink :
                         point.kind==SpacingKind::Breakdown ? accent : guide.color;
        const double head=x(point.frame+.5);
        const double l=std::max(left,x(point.frame)),r=std::min(right,x(end+1));
        if (i==active) p.fillRect(QRectF(l,y+1,r-l,laneHeight-2),QColor(255,255,255,33));
        if (end>point.frame) {
            const double stop=x(end+.5);
            p.setPen(QPen(color,1.5,Qt::SolidLine,Qt::RoundCap));
            p.drawLine(QPointF(std::max(head+7,left-1),mid),QPointF(std::min(stop,right+1),mid));
            if (stop<=right+1) p.drawLine(QPointF(stop,mid-3),QPointF(stop,mid+3));
        }
        if (head<left-8) continue;
        p.setPen(Qt::NoPen);
        p.setBrush(color);
        if (point.kind==SpacingKind::Key)
            p.drawPolygon(QPolygonF{{head,mid-5},{head+5,mid},{head,mid+5},{head-5,mid}});
        else if (point.kind==SpacingKind::Breakdown)
            p.drawRoundedRect(QRectF(head-3.5,mid-3.5,7,7),1,1);
        else p.drawEllipse(QPointF(head,mid),3,3);
        if (i==active) {
            p.setPen(QPen(Qt::white,1.5));
            p.setBrush(Qt::NoBrush);
            p.drawEllipse(QPointF(head,mid),6,6);
        }
    }
    p.restore();
}

void Timeline::paintOnionTicks(QPainter &p,int top) const {
    if (onionBefore.frames.isEmpty() && onionAfter.frames.isEmpty()) return;
    const auto view=viewportRect();
    const int left=view.left()+labelWidth;
    const double w=unit();
    p.save();
    p.setClipRect(QRect(left,top,view.width()-labelWidth,ruler),Qt::IntersectClip);
    // Use the gap between the numbers and the loop stripe. Keep the
    // marks narrower than the space between both handles of a one-frame loop.
    for (const auto *side:{&onionBefore,&onionAfter}) {
        p.setPen(Qt::NoPen);
        p.setBrush(side->color);
        for (int i=0;i<side->frames.size();++i) {
            const int frame=side->frames[i];
            if (frame<0 || frame>=extent || frame==currentFrame) continue;
            const double x=labelWidth+(frame+.5)*w;
            if (x<left || x>view.right()) continue;
            const double y=top+ruler-3;
            if (side->pinned && !i) {
                p.drawPolygon(QPolygonF{{x-3.5,y-4},{x+3.5,y-4},{x,y}});
                p.fillRect(QRectF(x-3.5,y-5,7,1),Qt::white);
                const auto caption=QString::number(frame+1);
                const auto span=p.fontMetrics().horizontalAdvance(caption)+8;
                const double start=side==&onionBefore ? x-span+3 : x-3;
                QRectF pin(start,top+1,span,ruler-10);
                p.save();p.setPen(Qt::NoPen);p.setBrush(side->color);p.drawRoundedRect(pin,3,3);
                p.setPen(side->color.lightness()>143?Qt::black:Qt::white);p.drawText(pin,Qt::AlignCenter,caption);p.restore();
            } else p.drawRoundedRect(QRectF(x-3,y-3,6,3),1.5,1.5);
        }
    }
    p.restore();
}

void Timeline::drawLoop(QPainter &p,int top) const {
    const bool changing=track.handle==Handle::Range;
    const int first=changing?track.first:loopFirst;
    const int last=changing?track.last:loopLast;
    if (last<0 || (!changing && !first && last==doc.length-1)) return;
    const auto view=viewportRect();
    const int l=view.left()+labelWidth,r=view.right()+1;
    const double a=labelWidth+unit()*first,b=labelWidth+unit()*(last+1);
    p.save();
    p.setClipRect(QRect(l,top,r-l,view.height()),Qt::IntersectClip);
    const auto start=std::clamp(a,double(l),double(r)),end=std::clamp(b,double(l),double(r));
    const QColor shade(10,11,12,72);
    p.fillRect(QRectF(l,top,start-l,view.height()),shade);
    p.fillRect(QRectF(end,top,r-end,view.height()),shade);
    p.fillRect(QRectF(start,top+ruler-3,end-start,3),accent);
    p.fillRect(QRectF(start,top,end-start,ruler-3),ui::alpha(accent,25));
    p.setPen(Qt::NoPen);
    p.setBrush(accent);
    for (double x:{a,b}) if (x>=l-3 && x<=r+3)
        p.drawRoundedRect(QRectF(x-3,top+ruler-10,6,10),2,2);
    if (changing) {
        const auto text=QString("%1 – %2    ·    %3 f").arg(first+1).arg(last+1).arg(last-first+1);
        const int w=p.fontMetrics().horizontalAdvance(text)+20;
        const QRect box(std::clamp(qRound(track.pos.x())-w/2,l+2,std::max(l+2,r-w-2)),top+ruler+4,w,22);
        p.drawRoundedRect(box,5,5);
        p.setPen(QColor(ui::bg));
        p.drawText(box,Qt::AlignCenter,text);
    }
    p.restore();
}

void Timeline::paintTrackOverlay(QPainter &p) const {
    const auto view=viewportRect();
    const int divider=view.left()+labelWidth;
    p.save();
    p.setPen(QPen(track.handle==Handle::Divider?accent:QColor(ui::dim),2,Qt::SolidLine,Qt::RoundCap));
    p.drawLine(divider-2,view.top()+9,divider-2,view.top()+19);
    if (track.handle==Handle::Divider)
        p.drawLine(divider-1,view.top(),divider-1,view.bottom());
    if (track.handle==Handle::Spacing && track.moved) {
        const auto &move=track.spacing;
        const int frame=move.preview.points.at(move.point).frame;
        const int last=holdEnd(move.preview,move.point);
        const auto text=frame==last ? QString::number(frame+1) :
            QString("%1–%2").arg(frame+1).arg(last+1);
        const int w=p.fontMetrics().horizontalAdvance(text)+16;
        const int center=qRound(labelWidth+unit()*(frame+.5));
        const int x=std::clamp(center-w/2,divider+2,std::max(divider+2,view.right()-w));
        const QRect box(x,view.top()+soundTop(),w,21);
        p.setPen(Qt::NoPen);
        p.setBrush(accent);
        p.drawRoundedRect(box,4,4);
        p.setPen(QColor(ui::bg));
        p.drawText(box,Qt::AlignCenter,text);
    }
    if (track.handle==Handle::Row && track.moved) {
        const auto dest=rowDrop();
        if (dest && track.allowed) {
            p.setClipRect(view.adjusted(0,trackTop(),0,0));
            p.setPen(QPen(accent,2));
            if (dest->edge) {
                const int x=view.left()+12+doc.layers.at(dest->target).stack.depth*9;
                p.drawLine(x,dest->y,view.right(),dest->y);
                p.setBrush(accent);
                p.drawEllipse(QPointF(x,dest->y),3,3);
            } else {
                p.setBrush(ui::alpha(accent,38));
                p.drawRoundedRect(QRect(view.left()+2,dest->y+1,view.width()-5,rowHeight-2),4,4);
            }
        }
    }
    p.restore();
}
} // namespace cel
