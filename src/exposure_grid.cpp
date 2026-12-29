#include "exposure_grid.h"
#include "retime.h"
#include "ui_theme.h"
#include "workspace_icons.h"
#include <QHelpEvent>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QScrollBar>
#include <QToolTip>
#include <cmath>

namespace cel {
namespace {
const QColor &base=ui::wellRole.color;
const QColor &panel=ui::panelRole.color;
const QColor &edge=ui::lineRole.color;
const QColor &muted=ui::mutedRole.color;
const QColor &ink=ui::textRole.color;
const QColor &dim=ui::dimRole.color;
const QColor &accent=ui::accentRole.color;
const QColor &selectedFill=ui::selectedRole.color;
const QColor &onSelection=ui::onSelectedRole.color;
const QColor &playhead=ui::playheadRole.color;
const QColor &playheadRow=ui::playheadRowRole.color;
const QColor &currentColumn=ui::currentColumnRole.color;

bool blank(const Drawing &d) {
    return std::none_of(d.artwork.cbegin(),d.artwork.cend(),
        [](const Artwork &a){return !a.pixels.tiles.isEmpty();});
}
QString number(int index) {return QString::number(index+1).rightJustified(2,'0');}
}

ExposureGrid::ExposureGrid(const Document &document,QWidget *parent) : QAbstractScrollArea(parent),doc(document) {
    setObjectName("exposureGrid");
    setAccessibleName("Exposure sheet");
    setAccessibleDescription("Frames run down the sheet. Each column is a drawing layer.");
    setFrameShape(QFrame::NoFrame);
    setFocusPolicy(Qt::StrongFocus);
    setMouseTracking(true);
    setMinimumSize(128,header+line*2);
    setStyleSheet(ui::style(R"(
        QScrollBar{background:@well;margin:0;}
        QScrollBar:vertical{width:9px;}
        QScrollBar:horizontal{height:9px;}
        QScrollBar::handle{background:@hover;border-radius:4px;min-height:22px;min-width:22px;}
        QScrollBar::handle:hover{background:@dim;}
        QScrollBar::add-line,QScrollBar::sub-line{width:0;height:0;}
        QScrollBar::add-page,QScrollBar::sub-page{background:transparent;}
        QAbstractScrollArea::corner{background:@well;}
    )"));
    scroll.setInterval(65);
    connect(&scroll,&QTimer::timeout,this,[this]{
        if (drag.mode==Mode::Idle) {scroll.stop();return;}
        auto *bar=verticalScrollBar();
        const int before=bar->value();
        bar->setValue(before+(drag.pointer.y()<header+8?-line:line));
        if (bar->value()!=before) moveTo(drag.pointer);
        else scroll.stop();
    });
    sync(0,0,-1,-1,false);
}

const SpacingPath *ExposureGrid::path() const {
    return pathIndex>=0 && pathIndex<doc.spacing.paths.size() ? &doc.spacing.paths.at(pathIndex) : nullptr;
}

void ExposureGrid::sync(int row,int frame,int start,int path,bool track) {
    const bool moved=row!=currentRow || frame!=currentFrame || (track && !follow);
    currentRow=row;
    currentFrame=frame;
    anchor=start;
    pathIndex=path;
    follow=track;
    const auto rows=drawingTracks(doc);
    const bool changed=rows!=columns;
    columns=rows;
    extent=doc.extent();
    if (drag.mode!=Mode::Idle && !dragValid()) cancel();
    layoutSheet();
    if (follow && drag.mode==Mode::Idle && (moved || changed)) reveal();
    viewport()->update();
}

void ExposureGrid::setOnions(int before,int after,QColor beforeColor,QColor afterColor) {
    if (before==earlier && after==later && earlierColor==beforeColor && laterColor==afterColor) return;
    earlier=before;later=after;
    earlierColor=beforeColor;laterColor=afterColor;
    viewport()->update(0,header,gutter,viewport()->height());
}

void ExposureGrid::setResizeValid(bool valid) {
    if (drag.mode!=Mode::Resize || drag.valid==valid) return;
    drag.valid=valid;
    viewport()->update();
}

void ExposureGrid::layoutSheet() {
    gutter=(extent>9999 ? 56 : 41)+(path()?16:0);
    const int width=std::max(1,viewport()->width()-gutter);
    const int height=std::max(1,viewport()->height()-header);
    const int count=int(columns.size());
    // Four common drawing columns fit in the default dock. Keep wider
    // cells for very long scenes so six-digit numbers still fit.
    const int minimum=extent>9999 ? 70 : extent>999 ? 58 : 52;
    cellWidth=std::max(minimum,width/std::max(1,count));
    horizontalScrollBar()->setSingleStep(cellWidth);
    horizontalScrollBar()->setPageStep(width);
    horizontalScrollBar()->setRange(0,std::max(0,count*cellWidth-width));
    verticalScrollBar()->setSingleStep(line);
    verticalScrollBar()->setPageStep(height);
    verticalScrollBar()->setRange(0,std::max(0,extent*line-height));
}

void ExposureGrid::resizeEvent(QResizeEvent *e) {
    QAbstractScrollArea::resizeEvent(e);
    layoutSheet();
    if (follow && drag.mode==Mode::Idle) reveal();
}

void ExposureGrid::scrollContentsBy(int,int) {
    // Never move the pinned frame numbers and layer headers with the cells.
    viewport()->update();
}

int ExposureGrid::xAt(int col) const {return gutter+col*cellWidth-horizontalScrollBar()->value();}
int ExposureGrid::yAt(int f) const {return header+f*line-verticalScrollBar()->value();}
int ExposureGrid::rowAt(int x) const {
    return x<gutter ? -1 : columns.value((x-gutter+horizontalScrollBar()->value())/cellWidth,-1);
}
int ExposureGrid::frameAt(int y) const {
    if (y<header) return -1;
    const int f=(y-header+verticalScrollBar()->value())/line;
    return f<extent?f:-1;
}

QRect ExposureGrid::cellRect(int row,int frame) const {
    const int col=int(columns.indexOf(row));
    if (frame<0 || frame>=extent || col<0) return {};
    return {xAt(col),yAt(frame),cellWidth,line};
}

void ExposureGrid::reveal() {
    if (currentFrame<0 || currentFrame>=extent) return;
    auto *v=verticalScrollBar();
    const int y=yAt(currentFrame);
    if (y<header || y+line>viewport()->height()) {
        const bool far=y<header-v->pageStep()/2 || y>viewport()->height()+v->pageStep()/2;
        const int space=std::max(0,v->pageStep()-line);
        v->setValue(currentFrame*line-(far?space/2:y<header?0:space));
    }
    auto *h=horizontalScrollBar();
    const int col=int(columns.indexOf(currentRow));
    if (col<0) return;
    if (xAt(col)<gutter) h->setValue(col*cellWidth);
    else if (xAt(col)+cellWidth>viewport()->width()) h->setValue((col+1)*cellWidth-h->pageStep());
}

const Drawing *ExposureGrid::grip(int row,int frame,int y) const {
    if (row<0 || frame<0 || !resizeHold || y<yAt(frame)+line-5) return nullptr;
    if (stackLocked(doc.layers,row) || layerFrame(doc,row,frame)!=frame) return nullptr;
    const auto *d=doc.layers.at(row).at(frame);
    return d && d->end==frame+1 && layerFrame(doc,row,d->begin)==d->begin ? d : nullptr;
}

bool ExposureGrid::dragValid() const {
    if (drag.scene!=doc.activeScene || !columns.contains(drag.row) || drag.row>=doc.layers.size() ||
        doc.layers.at(drag.row).id!=drag.layerId) return false;
    if (drag.mode==Mode::Scrub) return true;
    const auto *d=doc.layers.at(drag.row).at(drag.first);
    return d && d->begin==drag.first && d->id==drag.drawId && d->end==drag.first+drag.initialDuration &&
        !stackLocked(doc.layers,drag.row) && layerFrame(doc,drag.row,drag.first)==drag.first;
}

void ExposureGrid::mousePressEvent(QMouseEvent *e) {
    if (e->button()!=Qt::LeftButton) return;
    cancel();
    const auto at=e->pos();
    const int f=frameAt(at.y());
    const int colRow=rowAt(at.x());
    if (at.y()<header) {
        if (colRow>=0 && choose) choose(colRow,currentFrame,false);
        return;
    }
    if (f<0) return;
    if ((pickingPin || (at.x()<gutter && e->modifiers().testFlag(Qt::AltModifier))) && pin) {
        pin(f);
        return;
    }
    const int row=at.x()>=gutter ? colRow :
        columns.contains(currentRow)?currentRow:columns.value(0,-1);
    if (row<0 || !choose) return;
    drag.row=row;
    drag.layerId=doc.layers.at(row).id;
    drag.scene=doc.activeScene;
    drag.pointer=at;
    drag.extend=e->modifiers().testFlag(Qt::ShiftModifier);
    const auto *d=drag.extend || selectingRange ? nullptr : grip(colRow,f,at.y());
    if (d) {
        drag.mode=Mode::Resize;
        drag.drawId=d->id;
        drag.first=d->begin;
        drag.initialDuration=drag.duration=d->end-d->begin;
        drag.initialY=at.y()+verticalScrollBar()->value();
        viewport()->setCursor(Qt::SizeVerCursor);
        choose(row,drag.first,false);
    } else {
        drag.mode=Mode::Scrub;
        drag.last=f;
        choose(row,f,drag.extend);
        if (selectingRange) drag.extend=true;
    }
}

void ExposureGrid::mouseDoubleClickEvent(QMouseEvent *e) {
    if (selectingRange) return;
    if (e->button()!=Qt::LeftButton) return;
    cancel();
    const int row=rowAt(e->pos().x()),f=frameAt(e->pos().y());
    if (row>=0 && f>=0 && split && !stackLocked(doc.layers,row) && layerFrame(doc,row,f)==f) split(row,f);
}

void ExposureGrid::moveTo(QPoint at) {
    if (!dragValid()) {cancel();return;}
    drag.pointer=at;
    if (at.y()<header+8 || at.y()>=viewport()->height()-8) {
        if (!scroll.isActive()) scroll.start();
    } else scroll.stop();
    const auto y=std::clamp(at.y(),header,viewport()->height()-1);
    if (drag.mode==Mode::Scrub) {
        const auto frame=std::min((y-header+verticalScrollBar()->value())/line,extent-1);
        if (frame!=drag.last && choose) {
            drag.last=frame;
            choose(drag.row,frame,drag.extend);
        }
        return;
    }
    // Once the sheet runs out of rows, keep measuring the pointer beyond
    // the viewport so a final hold can extend the scene in one drag.
    const auto *bar=verticalScrollBar();
    const int pointerY=bar->value()==bar->maximum() ? std::max(at.y(),header) : y;
    const int delta=qRound(double(pointerY+bar->value()-drag.initialY)/line);
    const int count=std::clamp(drag.initialDuration+delta,1,MaxFrames-drag.first);
    if (drag.duration==count) return;
    drag.duration=count;
    drag.valid=true;
    drag.preview=true;
    viewport()->update();
    if (resizeHold) resizeHold(drag.row,drag.first,count,false);
}

void ExposureGrid::mouseMoveEvent(QMouseEvent *e) {
    if (drag.mode!=Mode::Idle) {moveTo(e->pos());return;}
    const auto at=e->pos();
    const int row=rowAt(at.x()),f=frameAt(at.y());
    if (grip(row,f,at.y())) viewport()->setCursor(Qt::SizeVerCursor);
    else if (f>=0 || row>=0) viewport()->setCursor(Qt::PointingHandCursor);
    else viewport()->unsetCursor();
}

void ExposureGrid::mouseReleaseEvent(QMouseEvent *e) {
    if (e->button()!=Qt::LeftButton || drag.mode==Mode::Idle) return;
    moveTo(e->pos());
    const auto finished=drag;
    scroll.stop();
    drag={};
    viewport()->unsetCursor();
    viewport()->update();
    if (finished.preview && resizeHold) resizeHold(finished.row,finished.first,finished.duration,true);
}

bool ExposureGrid::cancel() {
    if (drag.mode==Mode::Idle) return false;
    const bool resize=drag.mode==Mode::Resize;
    scroll.stop();
    drag={};
    viewport()->unsetCursor();
    viewport()->update();
    if (resize && canceled) canceled();
    return true;
}

bool ExposureGrid::event(QEvent *e) {
    if (drag.mode!=Mode::Idle && (e->type()==QEvent::ShortcutOverride || e->type()==QEvent::KeyPress) &&
        static_cast<QKeyEvent *>(e)->key()==Qt::Key_Escape) {
        if (e->type()==QEvent::KeyPress) cancel();
        e->accept();
        return true;
    }
    if (e->type()==QEvent::WindowDeactivate || e->type()==QEvent::Hide) cancel();
    return QAbstractScrollArea::event(e);
}

bool ExposureGrid::viewportEvent(QEvent *e) {
    if (e->type()==QEvent::UngrabMouse || e->type()==QEvent::Hide) cancel();
    if (e->type()==QEvent::ToolTip) {
        const auto *event=static_cast<QHelpEvent *>(e);
        const auto hint=help(event->pos());
        if (hint.isEmpty()) QToolTip::hideText();
        else QToolTip::showText(event->globalPos(),hint.toHtmlEscaped().replace("\n","<br>"),viewport());
        return true;
    }
    return QAbstractScrollArea::viewportEvent(e);
}

QString ExposureGrid::help(QPoint at) const {
    const int f=frameAt(at.y()),row=rowAt(at.x());
    if (at.x()<gutter) {
        if (f<0) return QString("Frames · %1 fps").arg(doc.fps);
        auto hint=QString("Frame %1 · %2 s").arg(f+1).arg(double(f)/doc.fps,0,'f',3);
        if (const auto *p=path()) {
            const auto it=std::lower_bound(p->points.cbegin(),p->points.cend(),f,
                [](const auto &v,int n){return v.frame<n;});
            if (it!=p->points.cend() && it->frame==f)
                hint+=it->kind==SpacingKind::Key?" · Key pose":
                    it->kind==SpacingKind::Breakdown?" · Breakdown":" · Inbetween";
        }
        if (pin) hint+="\nOption/Alt-click to pin or unpin an onion reference.";
        return hint;
    }
    if (row<0) return {};
    const auto &layer=doc.layers.at(row);
    QString hint=layer.name;
    const bool locked=stackLocked(doc.layers,row);
    if (locked) hint+=layer.locked?" · Locked":" · Locked by parent";
    if (!stackVisible(doc.layers,row)) hint+=" · Hidden";
    if (f<0) return hint;
    const auto why=frameEditWarning(doc,row,f);
    if (!why.isEmpty()) return hint+"\n"+why;
    const int i=layer.indexAt(f);
    if (i<0) return hint+(locked?"\nGap":"\nGap · Double-click to add a drawing.");
    const auto &d=layer.drawings.at(i);
    hint+=QString("\n%1 %2 · Frames %3–%4 · %5 f")
        .arg(blank(d)?"Blank drawing":"Drawing").arg(i+1).arg(d.begin+1).arg(d.end).arg(d.end-d.begin);
    if (!locked) {
        if (grip(row,f,at.y())) hint+="\nDrag to resize this hold.";
        else if (f>d.begin) hint+="\nDouble-click to split here.";
    }
    return hint;
}

void ExposureGrid::paintHeader(QPainter &p) const {
    p.fillRect(0,0,viewport()->width(),header,QColor(ui::bar));
    p.save();
    p.setClipRect(gutter,0,viewport()->width()-gutter,header);
    auto font=p.font();
    font.setWeight(QFont::DemiBold);
    p.setFont(font);
    for (int c=0;c<columns.size();++c) {
        const int x=xAt(c),row=columns.at(c);
        if (x+cellWidth<=gutter || x>=viewport()->width()) continue;
        const bool active=row==currentRow,locked=stackLocked(doc.layers,row),visible=stackVisible(doc.layers,row);
        if (active) {
            p.fillRect(x,0,cellWidth,header,selectedFill);
            p.fillRect(x,header-2,cellWidth,2,accent);
        }
        p.fillRect(x,0,1,header,edge);
        const int iconSpace=locked || !visible ? 15 : 0;
        const QRect text(x+4,0,cellWidth-8-iconSpace,header-1);
        p.setPen(active ? onSelection : visible ? ink : muted);
        p.drawText(text,Qt::AlignCenter,p.fontMetrics().elidedText(doc.layers.at(row).name,Qt::ElideRight,text.width()));
        if (iconSpace) workspaceIcon(locked?Glyph::Lock:Glyph::EyeOff,muted).paint(&p,x+cellWidth-17,8,13,13);
    }
    p.restore();
    p.setPen(muted);
    p.drawText(QRect(0,0,gutter-(path()?16:0),header),Qt::AlignCenter,"Frame");
    if (path()) workspaceIcon(Glyph::Spacing,muted).paint(&p,gutter-17,7,15,15);
}

void ExposureGrid::paintGutter(QPainter &p,int f,int y) const {
    const auto *timing=path();
    const int w=gutter-(timing?16:0);
    const bool active=f==currentFrame;
    p.fillRect(0,y,gutter,line,active ? playheadRow : panel);
    if (active) {
        p.setPen(Qt::NoPen);
        p.setBrush(playhead);
        p.drawRoundedRect(QRectF(3,y+2,w-5,line-4),4,4);
    }
    p.setPen(active ? base : f%doc.fps==0 ? ink : f>=doc.length ? dim : muted);
    p.drawText(QRect(4,y,w-7,line),Qt::AlignCenter,number(f));
    if (f==earlier || f==later) p.fillRect(0,y+4,3,line-8,f==earlier?earlierColor:laterColor);
    if (!timing || f<timing->first || f>timing->last) return;
    const auto it=std::lower_bound(timing->points.cbegin(),timing->points.cend(),f,
        [](const auto &pt,int at){return pt.frame<at;});
    if (it==timing->points.cend() || it->frame!=f) return;
    const auto point=QPointF(gutter-9,y+line/2);
    p.setPen(Qt::NoPen);
    if (it->kind==SpacingKind::Key) {
        p.setBrush(ink);
        p.drawPolygon(QPolygonF{point+QPointF(0,-5),point+QPointF(5,0),
                                point+QPointF(0,5),point+QPointF(-5,0)});
    } else if (it->kind==SpacingKind::Breakdown) p.fillRect(QRectF(point-QPointF(3,3),QSizeF(6,6)),accent);
    else {p.setBrush(doc.spacing.color);p.drawEllipse(point,3.,3.);}
}

void ExposureGrid::paintCell(QPainter &p,int row,int f,int x,int y) const {
    const auto &layer=doc.layers.at(row);
    const bool active=row==currentRow && f==currentFrame;
    const bool selected=row==currentRow && anchor>=0 &&
        f>=std::min(currentFrame,anchor) && f<=std::max(currentFrame,anchor);
    const int local=layerFrame(doc,row,f);
    const bool repeat=local!=f;
    const int i=layer.indexAt(local);
    if (active || selected) p.fillRect(x,y,cellWidth,line,selectedFill);
    else if (f==currentFrame) p.fillRect(x,y,cellWidth,line,playheadRow);
    else if (row==currentRow) p.fillRect(x,y,cellWidth,line,currentColumn);
    else if (i>=0 && i%2) p.fillRect(x,y,cellWidth,line,panel);
    p.fillRect(x,y,1,line,edge);
    if (i<0) {
        p.setPen(active || selected ? onSelection : dim);
        p.drawText(QRect(x,y,cellWidth,line),Qt::AlignCenter,local<0?"×":"–");
    } else {
        const auto &cel=layer.drawings.at(i);
        const bool first=local==cel.begin,last=local==cel.end-1;
        const auto color=active || selected ? onSelection : row==currentRow ? accent : repeat ? dim : muted;
        const int mid=y+line/2;
        const int rail=x+11;
        p.setPen(QPen(color,1.5,repeat?Qt::DotLine:Qt::SolidLine));
        if (!first || !last) p.drawLine(QPointF(rail,first?mid:y),QPointF(rail,last?mid:y+line));
        if (first) {
            const bool empty=blank(cel);
            p.setBrush(empty?QBrush(base):QBrush(color));
            p.setPen(QPen(color,1.4));
            p.drawEllipse(QPointF(rail,mid),3.,3.);
            p.setPen(active || selected ? onSelection : empty ? muted : ink);
            p.drawText(QRect(x+15,y,cellWidth-23,line),Qt::AlignCenter,number(i));
        } else if (last) {
            p.drawLine(rail-3,mid,rail+3,mid);
        }
        if (repeat) workspaceIcon(Glyph::Loop,muted).paint(&p,x+cellWidth-15,y+6,11,11);
        else if (last && !stackLocked(doc.layers,row)) {
            p.setPen(QPen(active || selected ? onSelection : dim,1.5,Qt::SolidLine,Qt::RoundCap));
            p.drawLine(x+cellWidth/2-6,y+line-3,x+cellWidth/2+6,y+line-3);
        }
    }
    if (!stackVisible(doc.layers,row) || f>=doc.length) p.fillRect(x+1,y,cellWidth-1,line,QColor(12,13,15,86));
    if (active) {
        p.setPen(QPen(accent,1.2));p.setBrush(Qt::NoBrush);
        p.drawRoundedRect(QRectF(x+1,y+1,cellWidth-2,line-2),4,4);
    }
}

void ExposureGrid::paintDrag(QPainter &p) const {
    const auto origin=cellRect(drag.row,drag.first);
    const int end=yAt(drag.first+drag.duration);
    const int first=std::max(header,origin.top());
    const int y=std::clamp(end,header+1,viewport()->height()-1);
    const auto color=drag.valid ? accent : QColor(ui::danger);
    if (y>first) p.fillRect(origin.x(),first,cellWidth,y-first,ui::alpha(color,26));
    p.fillRect(origin.x(),y-1,cellWidth,2,color);
    if (drag.valid && shift) {
        const int start=std::max(header,std::min(y,yAt(drag.first+drag.initialDuration)));
        if (start<viewport()->height())
            p.fillRect(origin.x(),start,cellWidth,viewport()->height()-start,ui::alpha(accent,36));
    }
    const auto label=!drag.valid ? QString("Conflict") : QString::number(drag.duration)+" f"+
        (shift ? QString("  ·  %1%2f").arg(shift>0?"+":"").arg(shift):QString{});
    const int width=p.fontMetrics().horizontalAdvance(label)+12;
    const int left=std::clamp(origin.center().x()-width/2,gutter,std::max(gutter,viewport()->width()-width));
    const QRect badge(left,y<header+24?y+3:y-22,width,19);
    p.setPen(Qt::NoPen);p.setBrush(color);p.drawRoundedRect(badge,4,4);
    p.setPen(base);
    p.drawText(badge,Qt::AlignCenter,label);
}

void ExposureGrid::paintEvent(QPaintEvent *) {
    QPainter p(viewport());
    p.fillRect(viewport()->rect(),base);
    p.setRenderHint(QPainter::Antialiasing);
    auto font=p.font();
    font.setPixelSize(11);
    p.setFont(font);
    if (columns.isEmpty()) {
        p.setPen(muted);
        p.drawText(viewport()->rect().adjusted(12,header,-12,0),Qt::AlignCenter|Qt::TextWordWrap,
                   "Add a drawing layer or expand a group.");
        paintHeader(p);
        return;
    }
    const int first=verticalScrollBar()->value()/line;
    for (int f=first;f<extent && yAt(f)<viewport()->height();++f) {
        const int y=yAt(f);
        for (int c=horizontalScrollBar()->value()/cellWidth;c<columns.size() && xAt(c)<viewport()->width();++c)
            paintCell(p,columns.at(c),f,xAt(c),y);
        paintGutter(p,f,y);
        const bool second=f%doc.fps==0;
        if (f==doc.length) p.fillRect(0,y,viewport()->width(),1,muted);
        else if (second) p.fillRect(0,y,viewport()->width(),1,dim);
        else if (f!=currentFrame) p.fillRect(0,y,viewport()->width(),1,ui::alpha(dim,30));
    }
    if (drag.mode==Mode::Resize && drag.preview) paintDrag(p);
    paintHeader(p);
}
} // namespace cel
