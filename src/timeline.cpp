#include "timeline.h"
#include "rig.h"
#include "ui_theme.h"
#include "workspace_icons.h"

#include <QContextMenuEvent>
#include <QHelpEvent>
#include <QLineEdit>
#include <QToolTip>
#include <QMenu>
#include <QMouseEvent>
#include <QScrollArea>
#include <QScrollBar>
#include <QWheelEvent>
#include <QtEndian>
#include <algorithm>
#include <utility>

namespace cel {
namespace {
const QColor background(ui::bg), grid(ui::line), ink(ui::text), muted(ui::muted), dim(ui::dim);
const QColor accent(ui::accent), selectionFill(ui::selected), onSelection(ui::onSelected);
const QColor playhead(ui::playhead), waveform(ui::waveform), celFill(ui::celFill);
const QColor bandFill(ui::control), bandEdge("#68717C"), gridStripe(ui::panel), audioFill("#30414D");

QString number(int n) {
    return QString::number(n).rightJustified(2, '0');
}

QString playbackName(Playback mode) {
    return mode==Playback::PingPong ? "Ping-pong" : mode==Playback::Loop ? "Loop" : "Once";
}

QString rigSummary(const Skeleton &rig) {
    return QString("Rig   ·   %1 %2   ·   %3 IK   ·   W to pose")
        .arg(rig.bones.size()).arg(rig.bones.size()==1 ? "bone" : "bones").arg(rig.chains.size());
}

void paintRigMarks(QPainter &p,const Scene &scene,int row,int first,int last,double x,double y,double step) {
    const auto &layer=scene.layers.at(row);
    // Several document frames can visit one source key in a loop or ping-pong.
    // Seek into the tracks at visible times, skipping gaps across a loop seam.
    QVector<int> source;
    QMap<int,int> marks;
    for (int f=first;f<=last;++f) {
        const int local=layer.stack.group ? rigFrame(scene,row,f) : layerFrame(scene,row,f);
        source.append(local);
        if (local>=0) marks.insert(local,0);
    }
    if (marks.isEmpty()) return;
    enum { BoneKey=1, MeshKey=2 };
    auto remaining=marks.size();
    auto collect=[&](const auto &keys,int kind) {
        if (!remaining || keys.isEmpty()) return;
        auto it=keys.lowerBound(marks.firstKey());
        while (it!=keys.cend() && it.key()<=marks.lastKey()) {
            auto hit=marks.lowerBound(it.key());
            if (hit.key()!=it.key()) it=keys.lowerBound(hit.key());
            else {
                if (!(hit.value()&kind)) --remaining;
                hit.value()|=kind;
                ++it;
            }
        }
    };
    if (layer.skeleton) {
        for (const auto &bone : layer.skeleton->bones) {
            collect(bone.rotation.keys,BoneKey);
            collect(bone.translation,BoneKey);
        }
        for (const auto &chain : layer.skeleton->chains) collect(chain.keys,BoneKey);
    }
    if (layer.mesh) {
        remaining=marks.size();
        for (const auto &offset : layer.mesh->offsets) {
            collect(offset,MeshKey);
            if (!remaining) break;
        }
    }
    p.save();
    p.setOpacity(stackVisible(scene.layers,row) ? 1. : .55);
    p.setPen(QPen(background,1));
    for (int local : std::as_const(source)) {
        const int kind=marks.value(local);
        const double gap=kind==(BoneKey|MeshKey) ? 3.25 : 0.;
        if (kind&BoneKey) {
            const double cx=x-gap;
            p.setBrush(ink);
            p.drawPolygon(QPolygonF{{cx,y-3},{cx+3,y},{cx,y+3},{cx-3,y}});
        }
        if (kind&MeshKey) {
            p.setBrush(accent);
            p.drawRect(QRectF(x+gap-2.5,y-2.5,5,5));
        }
        x+=step;
    }
    p.restore();
}

bool editableTime(const Instance &instance,int frame) {
    const auto it = instance.time.constFind(frame);
    return it!=instance.time.cend() && frame<instance.outFrame &&
           (it->endpoint ? frame-it->duration+1 : frame)>=instance.first();
}

auto firstDrawing(const Layer &layer, int frame) {
    return std::lower_bound(layer.drawings.cbegin(),layer.drawings.cend(),frame,
                            [](const Drawing &pose,int f){ return pose.end <= f; });
}

void reveal(QScrollBar *bar, int start, int end, int pinned) {
    if (start < bar->value() + pinned) bar->setValue(start - pinned);
    else if (end > bar->value() + bar->pageStep()) bar->setValue(end - bar->pageStep());
}
}

Timeline::Timeline(Document &document) : doc(document), context(new QMenu(this)) {
    setMouseTracking(true);
    initTrackControls();
    setAccessibleName("Animation timeline");
    setStatusTip("Shift-scroll to pan. Ctrl or ⌘-scroll to zoom around the pointer.");
    setToolTip("Shift-drag to select a block. Drag its center to move or an outer edge to retime. Right-click for more edits.");
    magnet = context->addAction("Magnetic timing");
    magnet->setCheckable(true);
    connect(magnet, &QAction::toggled, this, [this](bool on) {
        cancelDrag();
        update();
        if (notice) notice(on ? "Magnetic timing on   ·   Inserting pushes adjacent drawings"
                              : "Magnetic timing off   ·   Overlapping edits are blocked");
    });
    moveKeys = context->addAction("Move keys with drawings");
    moveKeys->setCheckable(true);
    moveKeys->setToolTip("Drag to keep key offsets from each drawing start. Retime selection scales key spacing.");
    connect(moveKeys, &QAction::toggled, this, [this](bool on) {
        cancelDrag();
        update();
        if (notice) notice(on ? "Keys follow drawings   ·   Keep each key at its offset from the drawing start"
                              : "Keys stay at their scene frames when drawings move");
    });
    auto *playback = context->addAction("Group playback…",this,[this] {
        resetSelection();
        if (editGroupPlayback) editGroupPlayback();
    });
    context->addSeparator();
    auto *copy = context->addAction("Copy drawings", this, [this] {
        if (prepare) prepare();
        clipboard = DrawingBlock::capture(doc, selection());
        if (notice) notice(QString("Copied %1   ·   Choose a row and paste at the playhead").arg(clipboard.parts.size()));
    });
    auto *paste = context->addAction("Paste at playhead", this, [this] {
        run({TimingEdit::Paste, currentFrame, currentRow});
    });
    auto *duplicate = context->addAction("Duplicate after selection", this, [this] {
        run({TimingEdit::Duplicate});
    });
    auto *move = context->addAction("Move by frames…", this, [this] {
        if (prepare) prepare();
        const auto block = DrawingBlock::capture(doc, selection());
        if (block.parts.isEmpty()) return;
        if (requestNumber) requestNumber("Move drawings by",0,-block.first,extent-block.end,
            [this,ids=selection()](int delta){
                if (delta && selection()==ids) run({TimingEdit::Move,delta});
            });
    });
    auto *reverse = context->addAction("Reverse timing", this, [this] { run({TimingEdit::Reverse}); });
    auto *stretch = context->addAction("Retime selection…", this, [this] {
        if (prepare) prepare();
        const auto block = DrawingBlock::capture(doc, selection());
        if (block.parts.isEmpty()) return;
        if (requestNumber) requestNumber("Drawing span",block.span(),1,extent-block.first,
            [this,ids=selection(),span=block.span()](int frames){
                if (frames!=span && selection()==ids) run({TimingEdit::Stretch,frames-span});
            });
    });
    auto *separate = context->addAction("Separate artwork into tracks", this, [this] {
        run({TimingEdit::Separate});
    });
    context->addSeparator();
    auto *clear = context->addAction("Clear selected drawings", this, [this] { run({TimingEdit::Clear}); });
    auto *remove = context->addAction("Delete selected drawings", this, [this] { run({TimingEdit::Delete}); });
    connect(context, &QMenu::aboutToShow, this, [=, this] {
        const auto ids = selection();
        const auto *pose = doc.layers.at(currentRow).at(currentFrame);
        for (auto *action : {copy, duplicate, move, stretch, clear, remove}) action->setEnabled(!ids.isEmpty());
        reverse->setEnabled(ids.size() > 1);
        playback->setEnabled(editGroupPlayback && doc.layers.at(currentRow).stack.group &&
                             !stackLocked(doc.layers,currentRow));
        separate->setEnabled(ids.size() == 1 && pose && pose->artwork.size() > 1);
        paste->setEnabled(!clipboard.parts.isEmpty() && clipboard.size == doc.size &&
                          !doc.layers[currentRow].stack.group && !doc.layers[currentRow].special());
    });
    createKeyMenu();
    updateSize();
}

QMenu *Timeline::editMenu() {
    // Native macOS menus need their own container. The check state and all
    // commands are shared between the menu bar, transport and context menu.
    auto *menu = new QMenu("Edit drawings", this);
    menu->addActions(context->actions());
    connect(menu, &QMenu::aboutToShow, context, &QMenu::aboutToShow);
    return menu;
}

QSet<int> Timeline::selection() const {
    if (!marked.isEmpty()) return marked;
    if (!stackHidden(doc.layers, currentRow))
        if (const auto *pose = doc.layers.at(currentRow).at(currentFrame)) return {pose->id};
    return {};
}

QSet<int> Timeline::boxed(int row, int frame, int toRow, int toFrame) const {
    QSet<int> ids;
    for (const int i : viewRows) {
        if (i < std::min(row, toRow) || i > std::max(row, toRow)) continue;
        const auto &layer = doc.layers.at(i);
        for (auto it = firstDrawing(layer,std::min(frame,toFrame));
             it != layer.drawings.cend() && it->begin <= std::max(frame,toFrame); ++it)
            ids.insert(it->id);
    }
    return ids;
}

void Timeline::apply(TimingResult result) {
    if (result.next && commit) {
        marked = std::move(result.ids);
        commit(std::move(*result.next), result.row, result.frame);
    } else if (!result.error.isEmpty() && notice) notice(result.error);
}

void Timeline::run(TimingEdit edit) {
    cancelDrag();
    if (prepare) prepare();
    edit.magnetic = magnet->isChecked();
    edit.moveKeys = moveKeys->isChecked();
    apply(retime(doc, selection(), edit, clipboard));
}

bool Timeline::editSelected(ExposureEdit action) {
    if (motion) {
        if (action == ExposureEdit::Delete) deleteSelectedKeys();
        else if (notice) notice("Switch out of motion mode to edit drawings.");
        return true;
    }
    const bool multi = marked.size() > 1;
    if (!multi && !magnet->isChecked()) return false;
    if (!multi && action == ExposureEdit::Clear) return false;
    if (multi && (action == ExposureEdit::Add || action == ExposureEdit::Split)) {
        if (notice) notice("Choose one drawing to add or split a pose.");
        return true;
    }
    switch (action) {
    case ExposureEdit::Add:
        run({TimingEdit::Insert, currentFrame, currentRow});
        break;
    case ExposureEdit::Duplicate:
        if (selection().isEmpty()) return false;
        run({TimingEdit::Duplicate});
        break;
    case ExposureEdit::Extend:
        if (selection().isEmpty()) return false;
        run({TimingEdit::RightEdge, 1});
        break;
    case ExposureEdit::Delete: run({TimingEdit::Delete}); break;
    case ExposureEdit::Clear: run({TimingEdit::Clear}); break;
    case ExposureEdit::Split: return false;
    }
    return true;
}

void Timeline::resetSelection(bool preserveAudio) {
    if (!preserveAudio) peaks.clear();
    cancelDrag();
    timeFocus = false;
    marked.clear();
    selectedKeys.clear();
    update();
}

void Timeline::showEvent(QShowEvent *event) {
    QWidget::showEvent(event);
    if (area) {
        updateSize();
        revealPlayhead();
        return;
    }
    if (!parentWidget()) return;
    area = qobject_cast<QScrollArea *>(parentWidget()->parentWidget());
    if (!area) return;
    area->viewport()->installEventFilter(this);
    // Repaint the pinned ruler and labels when the viewport scrolls.
    for (auto *bar : {area->horizontalScrollBar(), area->verticalScrollBar()})
        connect(bar, &QScrollBar::valueChanged, this, [this]{positionName();update();});
    updateSize();
    revealPlayhead();
}

bool Timeline::eventFilter(QObject *object, QEvent *event) {
    if (object==nameEditor && event->type()==QEvent::FocusOut &&
        static_cast<QFocusEvent *>(event)->reason()!=Qt::PopupFocusReason) finishRename(true);
    if (object==nameEditor && (event->type()==QEvent::ShortcutOverride || event->type()==QEvent::KeyPress)) {
        const auto key=static_cast<QKeyEvent *>(event)->key();
        if (key==Qt::Key_Escape || key==Qt::Key_Return || key==Qt::Key_Enter) {
            if (event->type()==QEvent::KeyPress) finishRename(key!=Qt::Key_Escape);
            event->accept();
            return true;
        }
    }
    if (area && object == area->viewport() && event->type() == QEvent::Resize) {
        labelWidth=std::clamp(labelWidth,156,std::max(156,area->viewport()->width()-180));
        updateSize();
        positionName();
    }
    return QWidget::eventFilter(object, event);
}

void Timeline::updateSize() {
    extent = doc.extent();
    // Resolving nested symbol audio traverses the source graph. Do that
    // once for the layout, rather than on every exposure's geometry lookup.
    soundVisible=doc.hasSound(true);
    morphIndices.resize(doc.layers.size());
    viewRows.clear();
    for (int i = 0; i < doc.layers.size(); ++i) {
        if (!morphIndices.at(i).source.isSharedWith(doc.layers.at(i).morph))
            morphIndices[i]={};
        if (!stackHidden(doc.layers, i)) viewRows.append(i);
    }
    const int available = area ? area->viewport()->width() - labelWidth - margin : 0;
    const int cells = std::max(14 * extent, available) * magnification / 100;
    if (motion) buildLanes();
    const int rows = motion ? laneHeight * int(lanes.size()) : rowHeight * int(viewRows.size());
    setMinimumSize(labelWidth + cells + margin, trackTop() + rows + 4);
    // Shrinking the minimum only queues a layout. Establish the new scale
    // before sync() computes the playhead position for a shorter scene.
    if (area && width() != minimumWidth()) resize(minimumWidth(),height());
}

void Timeline::sync(int row, int frame) {
    if (track.handle==Handle::Spacing && !validSpacingDrag()) resetTrackDrag();
    if (track.handle==Handle::Row && (track.source!=row || track.scene!=doc.activeScene ||
        track.layerId!=doc.layers.at(row).id)) resetTrackDrag();
    const int distance = std::abs(frame - currentFrame);
    const bool moved = distance || row != currentRow;
    const bool switched = row != currentRow;
    if (motion && moved && !routingKeys) selectedKeys.clear();
    if (switched) {
        effectDraft.reset();
        timeFocus = false;
    }
    currentRow = row;
    currentFrame = frame;
    if (renameId>=0 && (moved || doc.activeScene!=renameScene || doc.layers.at(row).id!=renameId))
        finishRename(false);
    const int previousExtent = extent;
    updateSize();
    if (drag.action == Action::None && !marked.isEmpty()) {
        const auto *active = doc.layers.at(row).at(frame);
        if (!active || !marked.contains(active->id) || DrawingBlock::capture(doc, marked).parts.isEmpty())
            marked.clear();
    }
    if (area && (moved || previousExtent != extent) && drag.action == Action::None) {
        const double halfPage = (area->viewport()->width() - labelWidth) * .5;
        revealPlayhead(previousExtent != extent || distance * unit() > halfPage);
        const QRectF cell = exposure(row, frame, frame + 1);
        if (!motion && viewRows.contains(row)) reveal(area->verticalScrollBar(), qFloor(cell.top()), qCeil(cell.bottom()), trackTop());
        else if (switched) revealProperty();
    }
    update();
}

void Timeline::revealSelectedRow() {
    if (!area || motion || !viewRows.contains(currentRow)) return;
    const int first=viewRows.indexOf(currentRow);
    area->verticalScrollBar()->setValue(first*rowHeight);
}

void Timeline::revealPlayhead(bool centerIfOutside) {
    if (!area) return;
    auto *bar = area->horizontalScrollBar();
    const double center = labelWidth + (currentFrame + .5) * unit();
    if (centerIfOutside && (center < bar->value()+labelWidth || center >= bar->value()+bar->pageStep())) {
        bar->setValue(qRound(center - (bar->pageStep()+labelWidth)*.5));
        return;
    }
    const double half = std::max(24.,unit() / 2);
    reveal(bar, qFloor(center - half), qCeil(center + half), labelWidth);
}

double Timeline::unit() const {
    return (width() - labelWidth - margin) / double(extent);
}

int Timeline::frameAt(double x) const {
    return std::clamp(qFloor((x - labelWidth) / unit()), 0, extent - 1);
}

int Timeline::rowAt(double y) const {
    return viewRows.value(qFloor((y - trackTop()) / rowHeight), -1);
}

QPoint Timeline::origin() const {
    return area ? -pos() : QPoint();
}

QRect Timeline::viewportRect() const {
    return area ? QRect(origin(),area->viewport()->size()) : rect();
}

QRectF Timeline::exposure(int row, int begin, int end) const {
    return {labelWidth + unit() * begin + 1, trackTop() + rowHeight * viewRows.indexOf(row) + 3.,
            unit() * (end - begin) - 2, rowHeight - 6.};
}

void Timeline::zoomAt(int percent, double x) {
    const int bounded = std::clamp(percent, 100, 400);
    if (magnification == bounded || drag.action != Action::None || track.handle!=Handle::Idle) return;
    const double frame = (x - labelWidth) / unit();
    const double offset = x - origin().x();
    magnification = bounded;
    updateSize();
    if (area) area->horizontalScrollBar()->setValue(qRound(labelWidth + frame * unit() - offset));
    if (zoomChanged) zoomChanged(magnification);
    update();
}

void Timeline::setZoom(int percent) {
    const auto view = viewportRect();
    double anchor = labelWidth + (currentFrame + .5) * unit();
    if (anchor < view.left()+labelWidth || anchor > view.right())
        anchor = view.left() + (view.width()+labelWidth)*.5;
    zoomAt(percent,anchor);
}

void Timeline::wheelEvent(QWheelEvent *event) {
    if (area && event->modifiers() == Qt::ShiftModifier) {
        auto *bar = area->horizontalScrollBar();
        const auto pixels = event->pixelDelta(), angles = event->angleDelta();
        const int delta = pixels.isNull() ? qRound((angles.y() ? angles.y() : angles.x()) * unit() / 40)
                                          : (pixels.y() ? pixels.y() : pixels.x());
        bar->setValue(bar->value() - delta);
        event->accept();
        return;
    }
    if (!(event->modifiers() & (Qt::ControlModifier | Qt::MetaModifier))) {
        event->ignore();
        return;
    }
    const int delta = event->angleDelta().y();
    if (delta) {
        const double x = std::max(origin().x() + double(labelWidth), event->position().x());
        zoomAt(magnification + (delta > 0 ? 10 : -10), x);
    }
    event->accept();
}

Timeline::Action Timeline::hit(const Drawing &drawing, double x) const {
    const double grip = std::min(6., unit() / 4);
    if (x < labelWidth + drawing.begin * unit() + grip) return Action::Start;
    if (x > labelWidth + drawing.end * unit() - grip) return Action::End;
    return Action::Move;
}

void Timeline::cancelDrag() {
    resetTrackDrag();
    if (drag.action == Action::None && !preview) return;
    drag = {};
    preview.reset();
    keyDelta = 0;
    keyPreview.reset();
    timePreview.reset();
    originalKeys.clear();
    unsetCursor();
    update();
}

bool Timeline::event(QEvent *event) {
    if (event->type()==QEvent::ToolTip) {
        const auto *help = static_cast<QHelpEvent *>(event);
        if (trackTip(help->pos(),help->globalPos())) return true;
        if (poseTip(help->pos(),help->globalPos())) return true;
    }
    if (event->type() == QEvent::UngrabMouse || event->type() == QEvent::WindowDeactivate ||
        event->type() == QEvent::Hide) cancelDrag();
    return QWidget::event(event);
}

void Timeline::mousePressEvent(QMouseEvent *event) {
    if (event->button() != Qt::LeftButton) return;
    cancelDrag();
    const QPointF pos = event->position();
    const QPointF local = pos - origin();
    const int frame = frameAt(pos.x());
    timeFocus = false;
    if (trackPress(pos,event->modifiers())) return;
    if (local.y() < trackTop()) {
        if (motion && local.y() < ruler && local.x() < labelWidth) {
            (local.x() < labelWidth / 2 ? allLayers : keyedOnly)->toggle();
            return;
        }
        if (local.y() >= markerTop() && local.x() < labelWidth) {
            if (showPoses) showPoses();
            return;
        }
        if (local.y() >= soundTop() && local.x() < labelWidth && editAudio) {
            editAudio();
            return;
        }
        if (local.x() >= labelWidth && select) {
            marked.clear();
            selectedKeys.clear();
            drag.action = Action::Scrub;
            select(currentRow, frame);
        }
        return;
    }
    const int timeRow = timeRowAt(pos);
    if (timeRow>=0 && (motion || !(event->modifiers() & Qt::ShiftModifier)))
        return pressTime(timeRow,pos);
    if (motion) return keyPressAt(pos, event->modifiers());
    const int row = rowAt(pos.y());
    if (row < 0) return;
    const Layer &layer = doc.layers.at(row);
    if (local.x() < labelWidth) {
        marked.clear();
        if (local.x() < 32 && toggleVisibility) toggleVisibility(row);
        else if (local.x() >= labelWidth - 28 && toggleLock) toggleLock(row);
        else if (layer.stack.group && local.x() < 50 + std::min(layer.stack.depth * 9, 45) && commit) {
            if (prepare) prepare();
            Document next = doc;
            next.layers[row].stack.collapsed = !next.layers[row].stack.collapsed;
            commit(std::move(next), row, currentFrame);
        } else if (select) select(row, currentFrame);
        return;
    }
    if (pos.x() >= width() - margin) return;
    if ((layer.special() || layer.stack.group) && !(event->modifiers() & Qt::ShiftModifier)) {
        marked.clear();
        drag.action = Action::Scrub;
        if (select) select(row,frame);
        return;
    }
    const auto *drawing = layer.at(frame);
    const bool extend = event->modifiers() & Qt::ShiftModifier;
    const bool toggle = event->modifiers() & Qt::ControlModifier;
    drag.anchor = drag.cursor = pos;
    drag.row = row;
    drag.frame = frame;
    if (extend || !drawing) {
        // Start on an empty cell or hold Shift to draw over occupied cells.
        // Shift-click extends from the old playhead. A drag uses its own start.
        drag.action = Action::Box;
        drag.extend = toggle;
        drag.original = selection();
        marked = extend ? boxed(currentRow, currentFrame, row, frame) : QSet<int>{};
        if (toggle) marked.unite(drag.original);
    } else if (toggle) {
        marked = selection();
        if (marked.contains(drawing->id) && marked.size() > 1) {
            marked.remove(drawing->id);
            for (int r : std::as_const(viewRows)) {
                for (const auto &pose : doc.layers[r].drawings) {
                    if (marked.contains(pose.id)) {
                        if (select) select(r, pose.begin);
                        update();
                        return;
                    }
                }
            }
        } else marked.insert(drawing->id);
    } else {
        if (!marked.contains(drawing->id)) marked = {drawing->id};
        if (!stackLocked(doc.layers, row)) {
            drag.action = hit(*drawing, pos.x());
            drag.drawingId = drawing->id;
            if (marked.size() > 1 && drag.action != Action::Move) {
                const auto block = DrawingBlock::capture(doc, marked);
                if ((drag.action == Action::Start && drawing->begin != block.first) ||
                    (drag.action == Action::End && drawing->end != block.end)) drag.action = Action::Move;
            }
        }
    }
    if (select) select(row, frame);
    update();
}

void Timeline::contextMenuEvent(QContextMenuEvent *event) {
    const auto pos = event->pos();
    const bool keyboard = event->reason() == QContextMenuEvent::Keyboard;
    if (!keyboard && onSpacing(pos.y()-origin().y())) {
        activateSpacing(pos);
        event->accept();
        return;
    }
    if (!keyboard && layerMenu) {
        const int row=labelRow(pos);
        if (row>=0) {
            resetSelection();
            if (select) select(row,currentFrame);
            layerMenu(row,event->globalPos());
            event->accept();
            return;
        }
    }
    const int timeRow = keyboard ? (timeFocus ? currentRow : -1) : timeRowAt(pos);
    if (timeRow>=0) {
        event->accept();
        const auto frame = keyboard || pos.x()<origin().x()+labelWidth ? currentFrame : frameAt(pos.x());
        return openPoseMenu(timeRow,frame,event->globalPos());
    }
    if (!keyboard && pos.y()>=origin().y()+markerTop() && pos.y()<origin().y()+trackTop()) {
        if (select && pos.x()>=origin().x()+labelWidth) select(currentRow,frameAt(pos.x()));
        if (showPoses) showPoses();
        event->accept();
        return;
    }
    timeFocus = false;
    if (motion) return openKeyMenu(event);
    if (event->reason() == QContextMenuEvent::Mouse && pos.y() >= origin().y() + trackTop()) {
        const int row = rowAt(pos.y());
        if (row < 0) return;
        const int frame = pos.x() < origin().x() + labelWidth ? currentFrame : frameAt(pos.x());
        const auto *drawing = doc.layers.at(row).at(frame);
        if (!drawing || !marked.contains(drawing->id)) marked.clear();
        if (select) select(row, frame);
    }
    context->popup(event->globalPos());
    event->accept();
}

std::optional<Timeline::Drop> Timeline::candidate(QPointF pos) const {
    if (drag.row >= doc.layers.size() || (pos - drag.anchor).manhattanLength() < 4) return {};
    const auto *drawing = doc.layers[drag.row].at(drag.frame);
    if (!drawing || drawing->id != drag.drawingId || !marked.contains(drawing->id)) return {};
    const bool move = drag.action == Action::Move, left = drag.action == Action::Start;
    const int row = move ? rowAt(pos.y()) : drag.row;
    const auto tracks = drawingTracks(doc);
    if (row < 0 || (move && (pos.x() < origin().x() + labelWidth || pos.y() < origin().y() + trackTop())))
        return {};
    const double raw = (pos.x() - drag.anchor.x()) / unit();
    int delta = qRound(raw);
    Drop drop;
    if (magnet->isChecked() && magnification <= 150 && std::abs(raw) > .35) {
        // Favor a neighboring track's boundary just beyond the half-cell
        // threshold. Keep the active alignment visible as a vertical guide.
        double best = .68;
        for (const int t : tracks) {
            if (t == drag.row) continue;
            const auto &layer = doc.layers.at(t);
            auto snap = [&](int from) {
                const double target = from + raw;
                for (auto it = firstDrawing(layer,qFloor(target)-1);
                     it != layer.drawings.cend() && it->begin < target+best; ++it) {
                    if (marked.contains(it->id)) continue;
                    for (const int edge : {it->begin, it->end}) {
                        const double distance = std::abs(target - edge);
                        if (distance < best) {
                            best = distance;
                            delta = edge - from;
                            drop.guide = edge;
                        }
                    }
                }
            };
            if (move || left) snap(drawing->begin);
            if (!left) snap(drawing->end);
        }
    }
    const int begin = drawing->begin + (move || left ? delta : 0);
    const int end = drawing->end + (left ? 0 : delta);
    drop.target = exposure(row, begin, std::max(begin + 1, end));
    if (!tracks.contains(row)) {
        drop.change.error = "Choose a drawing track outside the group header.";
        return drop;
    }
    const auto kind = move ? TimingEdit::Move : left ? TimingEdit::LeftEdge : TimingEdit::RightEdge;
    const int step = int(tracks.indexOf(row) - tracks.indexOf(drag.row));
    if (!delta && !step) return {};
    drop.change = retime(doc, marked, {kind, delta, step, magnet->isChecked(), moveKeys->isChecked()});
    if (drop.change.next) {
        drop.change.row = row;
        drop.change.frame = move ? drag.frame + delta : left ? begin : end - 1;
    }
    return drop;
}

void Timeline::mouseMoveEvent(QMouseEvent *event) {
    const QPointF pos = event->position();
    if (trackMove(pos)) return;
    if (drag.action == Action::Scrub) {
        const int frame = frameAt(pos.x());
        if (select && frame != currentFrame) select(currentRow, frame);
        return;
    }
    if (drag.action==Action::TimeMove) return dragTime(pos);
    if (drag.action==Action::None) {
        const int timeRow = timeRowAt(pos);
        if (timeRow>=0) {
            const auto &cue = doc.layers.at(timeRow).instance;
            const bool canMove = pos.x()>=origin().x()+labelWidth && editableTime(cue,frameAt(pos.x())) &&
                                 !stackLocked(doc.layers,timeRow);
            setCursor(canMove ? Qt::OpenHandCursor : Qt::PointingHandCursor);
            return;
        }
    }
    if (motion) return keyDragAt(pos);
    if (drag.action == Action::Box) {
        drag.cursor = pos;
        if ((pos - drag.anchor).manhattanLength() >= 4) updateBox(pos);
        update();
        return;
    }
    if (drag.action != Action::None) {
        preview = candidate(pos);
        if (preview && !preview->change.next) setCursor(Qt::ForbiddenCursor);
        else setCursor(drag.action == Action::Move ? Qt::ClosedHandCursor : Qt::SizeHorCursor);
        update();
        return;
    }
    const QPointF local = pos - origin();
    const int row = rowAt(pos.y());
    if (local.y() < trackTop() || local.x() < labelWidth || row < 0) {
        setCursor(Qt::PointingHandCursor);
        return;
    }
    const auto *drawing = doc.layers.at(row).at(frameAt(pos.x()));
    if (event->modifiers() & Qt::ShiftModifier) setCursor(Qt::CrossCursor);
    else if (doc.layers.at(row).stack.group) setCursor(Qt::PointingHandCursor);
    else if (!drawing || stackLocked(doc.layers, row)) setCursor(Qt::ArrowCursor);
    else setCursor(hit(*drawing, pos.x()) == Action::Move ? Qt::OpenHandCursor : Qt::SizeHorCursor);
}

void Timeline::updateBox(QPointF pos) {
    if (viewRows.isEmpty()) return;
    const int y = std::clamp(qFloor((pos.y() - trackTop()) / rowHeight), 0, int(viewRows.size()) - 1);
    marked = boxed(drag.row, drag.frame, viewRows[y], frameAt(pos.x()));
    if (drag.extend) marked.unite(drag.original);
}

void Timeline::mouseReleaseEvent(QMouseEvent *event) {
    if (event->button() != Qt::LeftButton) return;
    const QPointF pos = event->position();
    if (trackRelease(pos)) return;
    if (drag.action==Action::TimeMove) return releaseTime(pos);
    if (motion && drag.action != Action::Scrub) return keyReleaseAt(pos);
    if (drag.action == Action::Box) {
        if ((pos - drag.anchor).manhattanLength() >= 4) updateBox(pos);
        cancelDrag();
        if (!marked.isEmpty() && select) {
            const auto block = DrawingBlock::capture(doc, marked);
            if (block.parts.isEmpty()) return;
            const auto &part = block.parts.front();
            select(drawingTracks(doc).at(part.track), part.pose.begin);
        }
        return;
    }
    std::optional<Drop> drop;
    if (drag.action != Action::None && drag.action != Action::Scrub) {
        // Keep the whole block available for dragging until this is a click.
        if ((pos - drag.anchor).manhattanLength() < 4) marked = {drag.drawingId};
        else drop = candidate(pos);
    }
    cancelDrag();
    if (drop) apply(std::move(drop->change));
}

bool Timeline::canEditFrame(int row,int frame,bool warn) const {
    const auto warning=frameEditWarning(doc,row,frame);
    if (warn && !warning.isEmpty() && notice) notice(warning);
    return warning.isEmpty();
}

// A Time lane belongs to the linked instance. Its two endpoints move as
// one action and never enter the clipboard of transform properties.
int Timeline::timeRowAt(QPointF pos) const {
    const QPointF local = pos-origin();
    if (local.y()<trackTop() || pos.x()>=width()-margin) return -1;
    if (motion) {
        const int lane = laneAt(pos.y());
        return lane>=0 && lanes[lane].channel==timeLane ? lanes[lane].row : -1;
    }
    if (local.x()<labelWidth) return -1;
    const int row = rowAt(pos.y());
    return row>=0 && !doc.layers.at(row).instance.source.isEmpty() ? row : -1;
}

void Timeline::pressTime(int row, QPointF pos) {
    marked.clear();
    selectedKeys.clear();
    const bool label = pos.x()<origin().x()+labelWidth;
    const int frame = label ? currentFrame : frameAt(pos.x());
    const auto &layer = doc.layers.at(row);
    if (!label && editableTime(layer.instance,frame) && !stackLocked(doc.layers,row)) {
        drag.action = Action::TimeMove;
        drag.anchor = pos;
        drag.row = row;
        drag.drawingId = layer.id;
        drag.frame = frame;
    } else if (!label) drag.action = Action::Scrub;
    if (select) select(row,frame);
    timeFocus = true;
    if (label && showPoses && canEditFrame(row,frame)) showPoses();
    update();
}

bool Timeline::canMoveTime(int row,int frame,int delta,bool warn) const {
    const auto &keys=doc.layers.at(row).instance.time;
    const auto key=keys.constFind(frame);
    if (key==keys.cend() || !canEditFrame(row,frame,warn)) return false;
    const int from=key->endpoint ? frame-key->duration+1 : frame;
    const int start=from+delta, end=start+key->duration-1;
    // moveTime handles timeline bounds. A group also needs the whole
    // action on its source clock, regardless of the dragged endpoint.
    if (start<0 || end>=extent) return true;
    return canEditFrame(row,from,warn) && canEditFrame(row,start,warn) && canEditFrame(row,end,warn);
}

void Timeline::dragTime(QPointF pos) {
    const int delta = qRound((pos.x()-drag.anchor.x())/unit());
    if (keyDelta==delta) return;
    keyDelta = delta;
    timePreview.reset();
    if (delta && drag.row<doc.layers.size() && doc.layers.at(drag.row).id==drag.drawingId &&
        !stackLocked(doc.layers,drag.row) && canMoveTime(drag.row,drag.frame,delta,false)) {
        auto copy = doc.layers.at(drag.row).instance;
        if (moveTime(copy,drag.frame,drag.frame+delta,extent)) timePreview = std::move(copy);
    }
    setCursor(delta && !timePreview ? Qt::ForbiddenCursor : Qt::ClosedHandCursor);
    update();
}

void Timeline::releaseTime(QPointF pos) {
    dragTime(pos);
    const int row = drag.row, id = drag.drawingId, frame = drag.frame, delta = keyDelta;
    cancelDrag();
    if (!delta || !commit) return;
    if (prepare) prepare();
    if (row>=doc.layers.size() || doc.layers.at(row).id!=id || stackLocked(doc.layers,row)) return;
    if (!canMoveTime(row,frame,delta,true)) return;
    Document next = doc;
    if (moveTime(next.layers[row].instance,frame,frame+delta,extent))
        commit(std::move(next),row,frame+delta);
    else if (notice) notice("Move the whole action to an open span inside this symbol track.");
}

void Timeline::deleteTime() {
    cancelDrag();
    if (prepare) prepare();
    if (!canEditFrame(currentRow,currentFrame)) return;
    if (!commit || stackLocked(doc.layers,currentRow)) {
        if (notice) notice("Unlock the symbol or its parent group first.");
        return;
    }
    Document next = doc;
    if (removeTime(next.layers[currentRow].instance,currentFrame))
        commit(std::move(next),currentRow,currentFrame);
    else if (notice) notice("Select a Time diamond to remove its action.");
}

void Timeline::openPoseMenu(int row, int frame, QPoint global) {
    resetSelection();
    if (select) select(row,frame);
    timeFocus = true;
    auto *menu = new QMenu(this);
    menu->setAttribute(Qt::WA_DeleteOnClose);
    menu->addAction("Show poses",this,[this] {
        if (showPoses && canEditFrame(currentRow,currentFrame)) showPoses();
    });
    auto *remove = menu->addAction("Remove Time action",this,&Timeline::deleteTime);
    remove->setEnabled(editableTime(doc.layers.at(row).instance,frame) && !stackLocked(doc.layers,row));
    menu->popup(global);
}

bool Timeline::poseTip(QPoint pos, QPoint global) {
    const int y = pos.y()-origin().y(), frame = frameAt(pos.x());
    const bool label = pos.x()<origin().x()+labelWidth;
    QStringList lines;
    const int track=!motion && y>=trackTop() ? rowAt(pos.y()) : -1;
    if (track>=0) {
        const auto &layer=doc.layers.at(track);
        if (!layer.effects.isEmpty()) {
            lines << "Shift+F to edit effects. Gold marks show effect keys.";
            for (const auto &effect : layer.effects) lines << (effect.enabled ? effect.name : effect.name+" (off)");
        }
        if (layer.skeleton) lines << rigSummary(*layer.skeleton) << "Pink diamonds mark bone and IK target keys.";
        if (layer.mesh) lines << "Teal squares mark mesh vertex keys.";
    }
    if (motion && editingEffects() && y>=trackTop()) {
        const int index=laneAt(pos.y());
        if (index<0) return false;
        const auto lane=lanes[index];
        const auto &effects=displayEffects(doc,lane.row);
        if (lane.effect>=0 && lane.effect<effects.size()) {
            const auto &fx=effects[lane.effect];
            QString title=fx.name;
            if (lane.channel==-1) title+="  ·  Color and alpha";
            else if (lane.channel>=0 && lane.channel<fx.params.size())
                title+="  ·  "+fxParams(fx.type).at(lane.channel).label;
            lines<<title;
            if (!fx.enabled) lines<<"Disabled in preview and export.";
        } else lines<<doc.layers.at(lane.row).name;
        const auto warning=frameEditWarning(doc,lane.row,label ? currentFrame : frame);
        if (!warning.isEmpty()) lines<<warning;
        else if (stackLocked(doc.layers,lane.row)) lines<<"Unlock this layer or its parent group to edit keys.";
        else if (label && lane.effect>=0 && lane.channel!=effectHeading)
            lines<<"Click the diamond to add or remove a key at the playhead.";
        else if (lane.effect>=0) lines<<"Double-click to key. Drag to retime. Right-click for easing.";
    } else if (!motion && label && y<ruler) {
        if (pos.x()-origin().x()<81) {
            lines << "Move keys with drawings" << moveKeys->toolTip();
            if (marked.size()>1) lines << QString("%1 drawings selected").arg(marked.size());
        } else lines << "Magnetic timing" << "Push adjacent drawings during insertions and edits.";
    } else if (track>=0 && doc.layers.at(track).stack.group) {
        const auto &group=doc.layers.at(track);
        if (group.playback) {
            const auto &p=*group.playback;
            lines << QString("%1   ·   Source frames %2–%3").arg(playbackName(p.mode)).arg(p.begin+1).arg(p.end)
                  << QString("Plays through frame %1%2").arg(groupEnd(p,doc.length)).arg(p.until ? "" : "   ·   Auto");
        }
        lines << "Double-click to edit group playback.";
    } else if (y>=markerTop() && y<trackTop()) {
        if (!label) for (const auto &m : std::as_const(doc.markers)) {
            if (frame>=m.begin && frame<m.end)
                lines << QString("%1   ·   %2").arg(m.name,m.end==m.begin+1 ? number(m.begin+1) :
                    QString("%1–%2%3").arg(m.begin+1).arg(m.end).arg(m.loop ? "   ↻" : ""));
        }
        lines << "Double-click to edit source markers.";
    } else if (const int row = timeRowAt(pos);row>=0) {
        const auto &instance = doc.layers.at(row).instance;
        const auto &time = instance.time;
        const int target = label ? currentFrame : frame;
        auto it = time.upperBound(target);
        if (target>=instance.first() && target<instance.outFrame && it!=time.cbegin()) {
            --it;
            const int start = it->endpoint ? it.key()-it->duration+1 : it.key();
            const QString kind = it->loop ? "Loop" : it->duration==1 ? "Hold" : "Play once";
            lines << QString("%1   ·   %2 from frame %3").arg(it->name,kind).arg(start+1);
            if (!label && editableTime(instance,frame) && !stackLocked(doc.layers,row))
                lines << "Drag the diamond to move the action. Right-click to remove.";
        }
        lines << "Double-click to open poses.";
    }
    if (lines.isEmpty()) return false;
    QToolTip::showText(global,"<qt>"+lines.join('\n').toHtmlEscaped().replace('\n',"<br>")+"</qt>",this);
    return true;
}

void Timeline::paintMarkers(QPainter &p,int y) const {
    const auto view = viewportRect();
    const int left = view.left()+labelWidth, right = view.right()+1;
    p.fillRect(left,y,right-left,laneHeight,background);
    // Names may share a start. Show a count and list all names on hover.
    QMap<int,const FrameMarker*> markers;
    QMap<int,int> starts;
    const int first = firstVisible(), last = lastVisible();
    for (const auto &m : std::as_const(doc.markers)) {
        if (m.end<=first || m.begin>last) continue;
        markers.insert(m.begin,&m);
        ++starts[m.begin];
    }
    for (auto it=markers.cbegin(); it!=markers.cend(); ++it) {
        const auto &m = **it;
        const auto next = std::next(it);
        const int stop = next==markers.cend() ? m.end : std::min(m.end,next.key());
        const double x = std::max(double(left),labelWidth+unit()*m.begin);
        const double end = std::min(double(right),labelWidth+unit()*stop);
        const QRectF tag(x+1,y+2,end-x-2,laneHeight-4);
        if (tag.width()<4) continue;
        const QColor tone(m.loop ? accent : ink);
        const bool active = currentFrame>=m.begin && currentFrame<stop;
        p.setPen(active ? QPen(tone) : QPen(Qt::NoPen));
        p.setBrush(m.loop ? selectionFill : bandFill);
        p.drawRoundedRect(tag,3,3);
        p.setPen(tone);
        QString label = m.loop ? "↻  "+m.name : m.name;
        if (starts[it.key()]>1) label = QString("+%1").arg(starts[it.key()]);
        const int available = int(tag.width())-4;
        label = available<20 ? label.left(1) : p.fontMetrics().elidedText(label,Qt::ElideRight,available);
        p.drawText(tag,Qt::AlignCenter,label);
    }
}

void Timeline::paintTime(QPainter &p, int row, int y, int h) const {
    const bool moving = drag.action==Action::TimeMove && drag.row==row && keyDelta;
    const auto &instance = moving && timePreview ? *timePreview : doc.layers.at(row).instance;
    const auto &keys = instance.time;
    const auto view = viewportRect();
    const int left = view.left()+labelWidth, right = view.right()+1;
    if (right-left<20) return;
    const double w = unit();
    auto edge = [this,w](int frame){ return labelWidth + frame*w; };
    const int first = std::max(firstVisible(),instance.first());
    const int last = std::min(lastVisible(),instance.outFrame-1);
    if (last<first) return;
    const int focus = moving ? drag.frame+keyDelta : currentFrame;
    p.save();
    p.setOpacity(stackLocked(doc.layers,row) ? .55 : stackVisible(doc.layers,row) ? 1. : .7);
    p.setClipRect(QRect(left,y,right-left,h),Qt::IntersectClip);
    if (motion && (keys.isEmpty() || first<keys.firstKey())) {
        p.setPen(muted);
        const double x = std::max(double(left),edge(instance.first()))+8;
        const int stop = keys.isEmpty() ? instance.outFrame : std::min(instance.outFrame,keys.firstKey());
        const double limit = std::min(double(right),edge(stop));
        if (limit-x>160) p.drawText(QPointF(x,y+h/2.+4),"Double-click to choose a pose");
    }
    // Seek to the start that owns the left edge, including a looping
    // action whose endpoints are both thousands of frames offscreen.
    auto it = keys.upperBound(first);
    if (it!=keys.cbegin()) {
        --it;
        if (it->endpoint && it!=keys.cbegin()) --it;
    }
    while (it!=keys.cend() && it.key()<=last) {
        const int start = it.key();
        const auto &key = it.value();
        ++it;
        const bool paired = it!=keys.cend() && it->endpoint;
        if (paired) ++it;
        const int begin = std::max(start,instance.first());
        const int stop = std::min(instance.outFrame,it==keys.cend() ?
                                  std::max(doc.length,start+key.duration) : it.key());
        const int finish = start+key.duration-1;
        const bool active = row==currentRow && focus>=begin && focus<stop;
        const bool selected = active && (moving || timeFocus) &&
                              (focus==start || (paired && focus==finish));
        const QColor tone=active || key.loop ? accent : ink;
        const QColor fill=active ? selectionFill : key.duration>1 ? celFill : bandFill;
        const double x = std::max(left-5.,edge(begin)+1), end = std::min(right+5.,edge(stop)-1);
        const QRectF band(x,y+2,end-x,h-5);
        if (band.width()<=0) continue;
        p.setPen(QPen(selected ? onSelection : active ? accent : bandEdge,selected ? 1.5 : .75));
        p.setBrush(fill);
        p.drawRoundedRect(band,3,3);
        const double mid = band.center().y();
        auto diamond = [&](int f,bool hollow) {
            if (f<first || f>last) return;
            const double center = edge(f)+w*.5, r = selected ? 5 : 4;
            p.setPen(QPen(selected ? ink : tone,1.2));
            p.setBrush(hollow ? fill : selected ? ink : tone);
            p.drawPolygon(QPolygonF{{center,mid-r},{center+r,mid},{center,mid+r},{center-r,mid}});
        };
        diamond(start,false);
        if (paired) diamond(finish,true);
        // Draw the title inside the largest free space between diamonds.
        double a = std::max(x+4.,edge(start)+w*.5+9), b = std::min(right-4.,end-4);
        if (paired) {
            const double tip = edge(finish)+w*.5;
            if (tip-a>b-tip) b = std::min(b,tip-9);
            else a = std::max(a,tip+9);
            const auto lineStart = std::max(x+3,edge(start)+w*.5);
            const auto lineEnd = std::min(end-3,key.loop ? end : tip);
            if (lineEnd>lineStart) {
                p.setPen(QPen(tone,1,key.loop ? Qt::DashLine : Qt::SolidLine));
                p.drawLine(QPointF(lineStart,band.bottom()-3),QPointF(lineEnd,band.bottom()-3));
            }
        }
        if (b-a<8) continue;
        const auto label = key.loop ? "↻  "+key.name : key.name;
        p.setPen(active ? ink : tone);
        p.drawText(QRectF(a,y+1,b-a,h-3),Qt::AlignVCenter|Qt::AlignLeft,
                   b-a<20 ? label.left(1) : p.fontMetrics().elidedText(label,Qt::ElideRight,int(b-a)));
    }
    if (moving && !timePreview) {
        p.setBrush(ui::alpha(QColor(ui::danger),75));
        p.setPen(QPen(QColor(ui::danger),2));
        const double x = std::clamp(edge(focus)+w*.5,left+9.,right-9.);
        p.drawEllipse(QPointF(x,y+h*.5),7,7);
    }
    p.restore();
}

void Timeline::paintLabels(QPainter &p, QPoint offset) const {
    p.fillRect(offset.x(), 0, labelWidth, height(), background);
    p.translate(offset.x(), 0);
    if (motion) paintKeyLabels(p,offset.y());
    else paintDrawingLabels(p,offset.y());
    if (!doc.spacing.paths.isEmpty()) paintSpacingLabel(p,offset.y()+ruler);
    p.setPen(grid);
    p.drawLine(labelWidth, 0, labelWidth, height());
    if (!doc.markers.isEmpty()) {
        p.setPen(ink);
        QString text = QString("Markers   ·   %1").arg(doc.markers.size());
        for (const auto &m : std::as_const(doc.markers)) {
            if (currentFrame>=m.begin && currentFrame<m.end) text = "Marker   ·   "+m.name;
        }
        p.drawText(12,offset.y()+markerTop()+16,p.fontMetrics().elidedText(text,Qt::ElideRight,labelWidth-40));
        p.drawText(labelWidth-22,offset.y()+markerTop()+16,"…");
    }
    if (soundVisible) {
        p.setPen(waveform);
        auto name = doc.audio.isEmpty() ? QString("Symbol audio") : doc.audio.size() == 1 ? doc.audio.constFirst().name : QString("%1 clips").arg(doc.audio.size());
        p.drawText(12, offset.y() + soundTop() + 22, "♪  " + p.fontMetrics().elidedText(name, Qt::ElideMiddle, labelWidth-49));
        p.drawText(labelWidth - 22, offset.y() + soundTop() + 20, "…");
    }
}

void Timeline::paintDrawingLabels(QPainter &p, int top) const {
    for (int index=0;index<viewRows.size();++index) {
        const int y = trackTop() + index * rowHeight;
        if (y+rowHeight<top+trackTop()) continue;
        if (y>viewportRect().bottom()) break;
        const int row=viewRows.at(index);
        const Layer &layer = doc.layers.at(row);
        if (row==currentRow) {
            p.fillRect(0,y,labelWidth,rowHeight,selectionFill);
            p.fillRect(0,y+1,3,rowHeight-1,accent);
        }
        workspaceIcon(layer.visible ? Glyph::Eye : Glyph::EyeOff,layer.visible ? (row==currentRow ? onSelection : muted) : dim)
            .paint(&p,8,y+7,16,16);
        const auto &stack=layer.stack;
        int x=32+std::min(stack.depth*9,45);
        const bool locked=stackLocked(doc.layers,row);
        const auto tint=stackVisible(doc.layers,row) ? (row==currentRow ? onSelection : ink) : muted;
        const Glyph symbol=stack.group ? (stack.collapsed ? Glyph::Right : Glyph::Down) :
            layer.camera ? Glyph::Camera : layer.transformOnly ? Glyph::Transform :
            layer.title ? Glyph::Text : layer.vectorArt ? Glyph::Path : layer.video ? Glyph::Play :
            !layer.instance.source.isEmpty() ? Glyph::Symbols : layer.mesh ? Glyph::Mesh :
            layer.parentId>0 ? Glyph::Parent : stack.clipped ? Glyph::Clip : Glyph::Drawing;
        workspaceIcon(symbol,stack.group ? tint : muted).paint(&p,x,y+7,16,16);
        x+=20;
        const QString prefix=layer.audioMuted ? "×♪ " : layer.referenceOnly ? "◌ " :
            stack.mask==Mask::Hide ? "◐ " : stack.mask==Mask::Invert ? "◑ " : "";
        p.setPen(tint);
        p.drawText(x,y+19,p.fontMetrics().elidedText(prefix+layer.name,Qt::ElideRight,labelWidth-28-x));
        workspaceIcon(locked ? Glyph::Lock : Glyph::Unlock,locked ? ink : dim)
            .paint(&p,labelWidth-23,y+7,16,16);
        p.setPen(grid);
        p.drawLine(0, y, labelWidth, y);
    }
    p.setPen(muted);
    p.fillRect(0, top, labelWidth, trackTop(), background);
    paintTrackTools(p,top);
}

void Timeline::paintSound(QPainter &p, int top) {
    const int pixels = qRound(unit() * doc.length);
    if (mixedRate != doc.fps || mixedLength != doc.length || mixedPixels != pixels || audioSource != doc.audio) {
        mixedRate = doc.fps;
        mixedLength = doc.length;
        mixedPixels = pixels;
        audioSource = doc.audio;
        peaks.clear();
    }
    if (!soundVisible) return;
    const int first = origin().x(), end = std::min(pixels, viewportRect().right() - labelWidth + 1);
    p.fillRect(labelWidth + first, top, viewportRect().width() - labelWidth, 36, background);
    if (end <= first) return;
    const int center = top + 18;
    const qint64 samples = frameSample(doc.length,doc.fps);
    auto sampleAt = [&](int x){ return x*samples/pixels; };
    const double perSample = unit()*doc.fps/SampleRate;
    for (const auto &clip : std::as_const(doc.audio)) {
        const auto x = clip.start * perSample;
        const auto left = std::max(x,double(first)), right = std::min(x+clip.count * perSample,double(end));
        if (right <= left) continue;
        p.fillRect(QRectF(labelWidth + left, top+2, right-left, 32), clip.muted ? bandFill : audioFill);
        if (x >= first) p.fillRect(QRectF(labelWidth + x, top+2, 1, 32), clip.muted ? dim : waveform);
    }
    p.save();
    p.setRenderHint(QPainter::Antialiasing, false);
    p.setPen(waveform);
    // Mix only visible chunks, reusing peaks when the playhead advances.
    // At 14 pixels per frame even 1 fps requires under 10 seconds per chunk.
    constexpr int chunk = 128;
    for (int left = first/chunk*chunk; left < end; left += chunk) {
        const int right = std::min(left+chunk,pixels);
        auto *values = peaks.object(left);
        if (!values) {
            values = new QVector<int>(right-left,0);
            const qint64 from = sampleAt(left), to = sampleAt(right);
            if (!doc.symbols.isEmpty() || std::any_of(doc.audio.cbegin(),doc.audio.cend(),[&](const AudioClip &clip){
                    return !clip.muted && clip.start < to && clip.start+clip.count > from;
                })) {
                const auto pcm = doc.mixRange(doc.fps,from,to-from,true);
                for (int x = left; x < right; ++x) {
                    int &peak = (*values)[x-left];
                    const auto stop = sampleAt(x+1)-from;
                    for (auto i = sampleAt(x)-from; i < stop && i < pcm.size()/2; ++i)
                        peak = std::max(peak,std::abs(int(qFromLittleEndian<qint16>(pcm.constData()+i*2))));
                }
            }
            peaks.insert(left,values);
        }
        for (int x = std::max(first,left); x < std::min(end,right); ++x) {
            const int peak = values->at(x-left);
            if (!peak) continue;
            const int h = std::clamp(qRound(std::sqrt(peak/32768.) * 15),1,15);
            p.drawLine(labelWidth+x,center-h,labelWidth+x,center+h);
        }
    }
    p.restore();
}

void Timeline::paintRuler(QPainter &p, int top) const {
    const double w = unit();
    const auto view = viewportRect();
    const int second = doc.fps;
    const auto metrics = p.fontMetrics();
    const int spacing = std::max({30,metrics.horizontalAdvance(number(extent))+10,
                                 metrics.horizontalAdvance(QString::number(extent/second)+"s")+10});
    const int step = std::max(1, qCeil(spacing / w));
    const double x = labelWidth + w * (currentFrame + .5);
    const auto current = number(currentFrame + 1);
    const int badgeWidth = std::max(24,metrics.horizontalAdvance(current)+10);
    const int left = view.left() + labelWidth, right = view.right() + 1;
    const bool visible = x >= left && x < right;
    const double badgeLeft = std::clamp(x - badgeWidth*.5,double(left),double(std::max(left,right-badgeWidth)));
    const QRectF badge(badgeLeft, top + 2, badgeWidth, 19);
    p.fillRect(view.left(), top, view.width(), ruler, background);
    const int last = lastVisible();
    for (int i = firstVisible(); i <= last; ++i) {
        const double x = labelWidth + i * w;
        const bool seconds = second * w >= std::max(50,spacing);
        const int tick = seconds ? i % second : i;
        const bool major = seconds && tick == 0;
        p.setPen(major ? dim : grid);
        p.drawLine(QPointF(x, top + (major ? 17 : 23)), QPointF(x, top + ruler));
        if (tick % step || (seconds && second - tick < step)) continue;
        const QString label = major ? QString::number(i / second) + "s" : number(i + 1);
        p.setPen(major ? ink : muted);
        const QRectF box(x + (w - spacing) / 2, top + 1, spacing, 20);
        if (box.left() >= left && box.right() <= right && (!visible || !box.intersects(badge)))
            p.drawText(box, Qt::AlignCenter, label);
    }
    drawLoop(p,top);
    paintOnionTicks(p,top);
    if (!visible) return;
    p.setPen(QPen(playhead, 1.7));
    p.drawLine(QPointF(x, top + 19), QPointF(x, height()));
    p.setPen(Qt::NoPen);
    p.setBrush(playhead);
    p.drawRoundedRect(badge, 4, 4);
    p.setPen(background);
    p.drawText(badge, Qt::AlignCenter, current);
}

void Timeline::paintEvent(QPaintEvent *) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const auto view = viewportRect();
    p.fillRect(view, background);
    auto font = p.font();
    font.setPixelSize(11);
    p.setFont(font);
    p.setPen(grid);
    const int last = lastVisible();
    for (int frame = firstVisible(); frame <= last; ++frame) {
        const double x = labelWidth + frame * unit();
        if ((frame / 3) % 2 == 0) p.fillRect(QRectF(x, ruler, unit(), height() - ruler), gridStripe);
        p.drawLine(QPointF(x, ruler), QPointF(x, height()));
    }
    if (motion) paintKeys(p);
    else paintDrawings(p);
    const QPoint offset = origin();
    if (!doc.spacing.paths.isEmpty()) paintSpacing(p,offset.y()+ruler);
    paintSound(p, offset.y() + soundTop());
    if (!doc.markers.isEmpty()) paintMarkers(p,offset.y()+markerTop());
    if (doc.length < extent) {
        const auto end = labelWidth + doc.length * unit();
        const auto start = std::max(end,double(view.left()));
        if (start <= view.right()) p.fillRect(QRectF(start, 0, view.right()+1-start, height()), QColor(12,13,15,160));
        p.fillRect(QRectF(end-1, 0, 2, height()), dim);
    }
    paintRuler(p, offset.y());
    p.save();
    paintLabels(p, offset);
    p.restore();
    paintTrackOverlay(p);
}

void Timeline::paintDrawings(QPainter &p) {
    const bool showing = preview && preview->change.next;
    const auto &scene = showing ? *preview->change.next : doc;
    const auto &layers = scene.layers;
    const auto ids = selection();
    const auto view = viewportRect();
    const auto metrics=p.fontMetrics();
    const int left = view.left()+labelWidth, first = firstVisible(), last = lastVisible();
    // Keep the real handles and round only real ends. Very long holds can
    // exceed the raster paint engine's coordinate range even after scrolling.
    const auto clip = QRectF(view).adjusted(labelWidth-12,-rowHeight,12,rowHeight);
    for (int index=0;index<viewRows.size();++index) {
        const int y = trackTop() + index * rowHeight;
        if (y+rowHeight<view.top()+trackTop()) continue;
        if (y>view.bottom()) break;
        const int row=viewRows.at(index);
        const Layer &layer = layers.at(row);
        const bool active=row==currentRow;
        p.setPen(grid);
        p.drawLine(left, y, view.right(), y);
        if (layer.stack.group) {
            p.fillRect(left, y + 1, view.width() - labelWidth, rowHeight - 1, active ? selectionFill : QColor(ui::bar));
            const auto count = stackEnd(layers, row) - row - 1;
            const QString contents=QString("%1 %2").arg(count).arg(count==1 ? "layer" : "layers");
            if (!layer.playback) {
                if (!layer.effects.isEmpty()) {
                    QStringList names;
                    for (const auto &fx : layer.effects) names.append(fx.enabled ? fx.name : fx.name+" (off)");
                    p.setPen(ink);
                    const auto label="FX    ·    "+names.join("    →    ")+"    ·    "+contents;
                    p.drawText(left+10,y+20,p.fontMetrics().elidedText(label,Qt::ElideRight,std::max(0,view.width()-labelWidth-20)));
                    continue;
                }
                p.setPen(layer.skeleton || active ? ink : muted);
                p.drawText(left+10,y+19,layer.skeleton ? rigSummary(*layer.skeleton)+"    ·    "+contents :
                           contents);
                continue;
            }
            const auto &play=*layer.playback;
            const int stop=groupEnd(play,doc.length);
            if (play.begin>last || stop<=first || stop<=play.begin) continue;
            const auto band=exposure(row,play.begin,stop).intersected(clip);
            p.save();
            p.setOpacity(stackVisible(layers,row) ? 1 : .5);
            p.setPen(active ? accent : bandEdge);
            p.setBrush(active ? selectionFill : celFill);
            p.drawRoundedRect(band,4,4);
            p.setClipRect(band,Qt::IntersectClip);
            // Mark cycle starts only within the viewport. Ping-pong visits
            // each turnaround once, even for a two-frame source.
            const int span=play.end-play.begin;
            const int period=play.mode==Playback::PingPong ? std::max(1,2*span-2) : span;
            p.setPen(QPen(active ? onSelection : ink,1.4));
            if (period>0 && play.mode!=Playback::Once) {
                const int n=std::max(1,(first-play.begin)/period);
                for (int f=play.begin+n*period; f<stop && f<=last; f+=period) {
                    const double x=labelWidth+f*unit();
                    p.drawLine(QPointF(x,band.bottom()-4),QPointF(x,band.bottom()));
                }
            }
            auto caption=band.adjusted(8,0,-5,0);
            caption.setLeft(std::max(caption.left(),left+8.));
            auto text=QString("%1   ·   %2–%3    ·    %4    ·    %5")
                .arg(playbackName(play.mode)).arg(play.begin+1).arg(play.end)
                .arg(play.until ? QString("Ends at %1").arg(stop) : QString("Auto end"),contents);
            if (layer.skeleton) text.prepend(rigSummary(*layer.skeleton)+"    ·    ");
            if (caption.width()>0)
                p.drawText(caption,Qt::AlignVCenter|Qt::AlignLeft,
                           p.fontMetrics().elidedText(text,Qt::ElideRight,int(caption.width())));
            p.restore();
            continue;
        }
        if (layer.special()) {
            // Hold the implicitly shared source so edits, undo and row
            // replacements cannot hit an index for a recycled address.
            auto &marks=morphIndices[row];
            if (!marks.source.isSharedWith(layer.morph))
                marks={layer.morph,morphFrames(layer.morph)};
            const auto &poses=marks.frames;
            const auto &instance = layer.instance;
            const auto *source = doc.symbol(instance.source);
            const int start = layer.graphic() && !layer.reveal.reverse ? layer.reveal.start :
                              layer.camera ? 0 : instance.first();
            int end = std::max(start+1,doc.length);
            QString label = "Camera";
            if (layer.transformOnly) {
                const int children=int(std::count_if(layers.cbegin(),layers.cend(),
                    [&](const Layer &l){return l.parentId==layer.id;}));
                label=QString("Transform    ·    %1 linked").arg(children);
            }
            if (source) {
                end = std::min(end,instance.outFrame);
                if (instance.mode == Playback::Once) {
                    const int count = source->scene.length - instance.offset;
                    const int frames = instance.matchFrames ? count : (count*doc.fps+source->fps-1)/source->fps;
                    end = std::min(end,instance.start+std::max(1,frames));
                }
                static const char *modes[] = {"Once","Loop","Ping-pong","Hold","Freeze"};
                label = QString("%1    ·    %2    ·    %3 fps").arg(source->scene.sceneName,
                    modes[int(instance.mode)]).arg(source->fps);
            }
            if (layer.graphic()) {
                label=layer.title ? QString("Text    ·    %1").arg(layer.title->text.simplified().left(60))
                                 : QString("Vector    ·    %1 paths").arg(layer.vectorArt->shapes.size());
                if (!layer.morph.isEmpty())
                    label=QString("Morph    ·    %1 poses").arg(poses.size());
                if (layer.reveal.duration>1)
                    label.prepend(QString("%1 %2–%3    ·    ").arg(layer.reveal.reverse ? "Hide" : "Reveal")
                        .arg(layer.reveal.start+1).arg(layer.reveal.start+layer.reveal.duration));
            }
            if (layer.video) {
                end=int(layer.video->frames.size());
                label=QString("Video    ·    %1 frames").arg(end);
            }
            if (layer.referenceOnly) label.prepend("Reference    ·    ");
            if (layer.audioMuted) label.prepend("Muted    ·    ");
            if (source && !instance.time.isEmpty()) {
                paintTime(p,row,y,rowHeight);
                end = std::min(end,instance.time.firstKey());
            }
            if (start >= end || end <= first || start > last) continue;
            const QRectF band = exposure(row,start,end).intersected(clip);
            p.save();
            p.setOpacity(layer.camera || stackVisible(layers,row) ? 1 : .55);
            p.setBrush(active ? selectionFill : bandFill);
            p.setPen(active ? accent : bandEdge);
            p.drawRoundedRect(band,4,4);
            p.setPen(active ? onSelection : ink);
            p.setClipRect(band,Qt::IntersectClip);
            if (layer.graphic() && layer.reveal.duration>1) {
                const auto span=exposure(row,layer.reveal.start,layer.reveal.start+layer.reveal.duration);
                p.fillRect(QRectF(span.left(),band.bottom()-3,span.width(),2),p.pen().color());
            }
            if (!layer.morph.isEmpty()) {
                p.save();
                p.setBrush(accent);
                p.setPen(Qt::NoPen);
                auto it=std::lower_bound(poses.cbegin(),poses.cend(),first);
                for (;it!=poses.cend() && *it<=last;++it) {
                    const int f=*it;
                    const auto x=exposure(row,f,f+1).center().x();
                    const auto y=band.bottom()-3.5;
                    p.drawPolygon(QPolygonF{{x,y-3.4},{x+3.4,y},{x,y+3.4},{x-3.4,y}});
                }
                p.restore();
            }
            auto caption = band.adjusted(8,layer.skeleton || layer.mesh ? 2 : 0,-6,layer.morph.isEmpty() ? 0 : -4);
            caption.setLeft(std::max(caption.left(),left+8.));
            if (caption.width() > 0)
                p.drawText(caption,Qt::AlignVCenter | Qt::AlignLeft,
                           p.fontMetrics().elidedText(label,Qt::ElideRight,int(caption.width())));
            p.restore();
            continue;
        }
        p.setOpacity(stackVisible(layers, row) ? 1 : .5);
        const bool locked = stackLocked(layers, row);
        for (auto it = firstDrawing(layer,first); it != layer.drawings.cend() && it->begin <= last; ++it) {
            const Drawing &d = *it;
            const bool selected = ids.contains(d.id);
            const QRectF box = exposure(row, d.begin, d.end);
            const auto *old = showing ? doc.layers.at(row).at(d.begin) : nullptr;
            const bool shifted = showing && (!old || old->id != d.id || old->begin != d.begin || old->end != d.end);
            const QColor outline = shifted ? (selected ? onSelection : accent) : selected ? accent : bandEdge;
            const QColor handle = selected ? onSelection : muted;
            p.setBrush(selected ? selectionFill : celFill);
            p.setPen(QPen(outline, selected || shifted ? 1.65 : .65,
                          shifted && !selected ? Qt::DashLine : Qt::SolidLine));
            const auto visible = box.intersected(clip);
            p.drawRoundedRect(visible, 4, 4);
            p.setPen(Qt::NoPen);
            p.setBrush(handle);
            p.drawEllipse(QPointF(box.left() + std::min(10., box.width() / 2), box.center().y()), 2.5, 2.5);
            if (!locked && box.width() > 17) {
                p.setPen(QPen(handle, 1.3));
                for (double x : {box.left() + 4, box.right() - 4})
                    p.drawLine(QPointF(x, box.top() + 7), QPointF(x, box.bottom() - 7));
            }
            // Keep drawing numbers readable on short holds. The layer name
            // already appears in the frozen column at the left.
            const auto caption=visible.adjusted(16,0,-7,0);
            if (caption.width()<11) continue;
            const auto id=number(int(it-layer.drawings.cbegin())+1);
            if (metrics.horizontalAdvance(id)>caption.width()) continue;
            const auto label=layer.name+" "+id;
            p.setPen(selected ? onSelection : ink);
            p.drawText(caption,Qt::AlignVCenter,metrics.horizontalAdvance(label)<=caption.width() ? label : id);
        }
        if (moveKeys->isChecked() && layer.motion.keyed()) {
            // One small diamond per occupied frame, including drag previews.
            QSet<int> frames;
            for (const auto &track : layer.motion.tracks) {
                for (auto it=track.keys.lowerBound(first);it!=track.keys.cend() && it.key()<=last;++it)
                    frames.insert(it.key());
            }
            p.setPen(QPen(background,1));
            for (int frame : std::as_const(frames)) {
                const double x=labelWidth+(frame+.5)*unit(), bottom=y+rowHeight-5.;
                p.setBrush(layer.at(frame) ? accent : muted);
                p.drawPolygon(QPolygonF{{x,bottom-3},{x+3,bottom},{x,bottom+3},{x-3,bottom}});
            }
        }
        p.setOpacity(1);
    }
    // Keep the upper edge clear of lower-edge morph and transform diamonds.
    // A separate pass also covers symbol Time bands and gaps between drawings.
    const int top=trackTop();
    for (int i=0;i<viewRows.size();++i) {
        const int row=viewRows.at(i), y=top+i*rowHeight;
        if (y+rowHeight<view.top()+top || y>view.bottom()) continue;
        const auto &layer=layers.at(row);
        if (layer.skeleton || (layer.mesh && !layer.mesh->offsets.isEmpty()))
            paintRigMarks(p,scene,row,first,last,labelWidth+(first+.5)*unit(),y+3.75,unit());
        if (!layer.effects.isEmpty()) {
            p.save();
            p.setPen(Qt::NoPen);
            p.setBrush(stackVisible(layers,row) ? ink : muted);
            for (int f=first;f<=last;++f) {
                const int t=layerFrame(scene,row,f);
                if (t<0) continue;
                for (const auto &fx : layer.effects) {
                    if (!fx.colorKeys.contains(t) && !std::any_of(fx.params.cbegin(),fx.params.cend(),
                        [t](const Track &track){return track.keys.contains(t);})) continue;
                    const double x=labelWidth+(f+.5)*unit();
                    p.drawRect(QRectF(x-3,y+1,6,layer.skeleton || layer.mesh ? 1.5 : 4));
                    break;
                }
            }
            p.restore();
        }
    }
    if (preview && !showing) {
        p.setPen(QPen(QColor(ui::danger), 2));
        p.setBrush(ui::alpha(QColor(ui::danger),65));
        p.drawRoundedRect(preview->target.intersected(clip), 4, 4);
    } else if (showing && preview->guide >= 0) {
        const auto x = labelWidth + preview->guide * unit();
        p.setPen(QPen(accent, 1, Qt::DashLine));
        p.drawLine(QPointF(x, ruler), QPointF(x, height()));
    }
    if (drag.action == Action::Box && (drag.cursor - drag.anchor).manhattanLength() >= 4) {
        p.setPen(QPen(accent, 1, Qt::DashLine));
        p.setBrush(ui::alpha(accent,45));
        p.drawRect(QRectF(drag.anchor, drag.cursor).normalized());
    }
}
} // namespace cel
