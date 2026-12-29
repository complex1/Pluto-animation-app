#include "pen_value.h"
#include "live_sheet.h"
#include "ui_theme.h"
#include "canvas.h"
#include "exposure_grid.h"
#include "retime.h"
#include "workspace_icons.h"
#include <QtWidgets>
#include <algorithm>

namespace cel {
namespace {
using Act=SheetAction;
bool ordinary(const Layer &l) {return !l.special() && !l.stack.group;}
}

LiveSheet::LiveSheet(Session &session,Canvas &surface):s(session),canvas(surface) {
    setObjectName("sheetInspector");
    setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Preferred);
    setStyleSheet(ui::style(R"(
        QWidget#sheetInspector{background:@panel;}
        QLabel{color:@text;font-size:12px;}
        QLabel#sheetTitle{color:@muted;font-size:11px;font-weight:600;}
        QComboBox,QSpinBox{border:1px solid @line;background:@well;border-radius:5px;
            color:@text;padding:2px 4px;min-height:20px;}
        QComboBox:focus,QSpinBox:focus{border-color:@accent;}
        QPushButton{padding:2px 4px;font-size:12px;}
        QPushButton:checked{color:@onSelected;background:@selected;border-color:@edge;}
        QPushButton:focus{border-color:@accent;}
        QPushButton:disabled,QSpinBox:disabled{color:@dim;}
    )"));
    auto *column=new QVBoxLayout(this);
    column->setContentsMargins(0,5,0,6);column->setSpacing(5);
    auto bar=[&](QWidget **wrapper=nullptr) {
        auto *part=new QWidget;
        if (wrapper) *wrapper=part;
        column->addWidget(part);
        auto *layout=new QHBoxLayout(part);
        layout->setContentsMargins(9,0,9,0);layout->setSpacing(4);
        return layout;
    };
    const auto tool=[this](QBoxLayout *layout,QString id,Glyph glyph,QString help,auto action){
        auto *b=new QPushButton;
        b->setObjectName("sheet"+id);iconButton(b,glyph,help,26);
        layout->addWidget(b);
        connect(b,&QPushButton::clicked,this,action);
        return b;
    };
    const auto button=[this](QBoxLayout *layout,QString id,QString text,QString hint,auto action){
        auto *b=new QPushButton(text);
        b->setObjectName("sheet"+id);b->setFixedHeight(26);
        b->setToolTip(hint);b->setAccessibleName(hint);
        b->setFocusPolicy(Qt::TabFocus);b->setCursor(Qt::PointingHandCursor);
        layout->addWidget(b);
        connect(b,&QPushButton::clicked,this,action);
        return b;
    };
    auto *top=bar();
    auto *title=new QLabel("X-SHEET");title->setObjectName("sheetTitle");
    top->addWidget(title);top->addStretch();
    ripple=button(top,"Ripple","Ripple","Move later drawings when a hold changes",[]{});
    ripple->setIcon(workspaceIcon(Glyph::Magnet));ripple->setIconSize({15,15});
    ripple->setCheckable(true);ripple->setChecked(true);
    tool(top,"Reveal",Glyph::Target,"Show the playhead",[this]{grid->reveal();grid->setFocus();});
    tool(top,"Close",Glyph::Check,"Return to the drawing inspector",[this]{
        if (closeRequested) closeRequested();
    })->setIcon(workspaceIcon(Glyph::Check,QColor(ui::accent)));

    auto *timing=bar();
    timing->addWidget(new QLabel("Hold"));
    hold=new QSpinBox;
    hold->setProperty("penRate",.125);
    penValue(hold);
    hold->setObjectName("sheetHold");hold->setSuffix(" f");hold->setRange(1,MaxFrames);
    hold->setKeyboardTracking(false);hold->setFocusPolicy(Qt::StrongFocus);
    hold->setMinimumWidth(78);hold->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Fixed);
    hold->setAccessibleName("Hold in frames");hold->setToolTip("Set the duration of each selected drawing");
    timing->addWidget(hold,1);
    connect(hold,&QSpinBox::valueChanged,this,[this](int n) {
        if (!updating && n>0) run(Act::Duration,n);
    });
    for (int i=0;i<4;++i) {
        const auto n=QString::number(i+1);
        auto *b=button(timing,n,n,i?"Hold each drawing for "+n+" frames":"Hold each drawing for one frame",
                       [this,i]{run(Act::Duration,i+1);});
        b->setCheckable(true);b->setFixedWidth(29);cadence[i]=b;
    }
    auto *guide=bar(&pathBar);
    paths=new QComboBox;paths->setObjectName("sheetPath");
    paths->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Fixed);
    paths->setAccessibleName("Timing path");paths->setToolTip("Display pose marks from a timing path");
    guide->addWidget(paths,1);
    connect(paths,&QComboBox::activated,this,[this](int i){
        pathIndex=i;
        if (focusPath) focusPath(i);
        sync();
    });
    match=button(guide,"Match","Match","Match selected drawings to consecutive marks on this path",
                 [this]{run(Act::MatchSpacing);});
    match->setIcon(workspaceIcon(Glyph::Spacing));match->setIconSize({18,18});
    grid=new ExposureGrid(s.project.doc);
    grid->setObjectName("sheetGrid");
    grid->setFocusPolicy(Qt::StrongFocus);
    grid->installEventFilter(this);
    column->addWidget(grid,1);
    grid->choose=[this](int r,int f,bool extend){selectCell(r,f,extend);};
    grid->split=[this](int r,int f) {
        selectCell(r,f,false);
        if (s.target.row==r && s.target.frame==f) run(s.drawing()?Act::Split:Act::Add);
    };
    grid->resizeHold=[this](int r,int f,int n,bool end){resizeHold(r,f,n,end);};
    grid->canceled=[this]{clearDraft();};
    auto *details=bar();
    readout=new QLabel;readout->setObjectName("sheetReadout");
    readout->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Fixed);
    details->addWidget(readout,1);
    span=new QLabel;span->setStyleSheet(ui::style("color:@muted;font-size:11px;"));
    details->addWidget(span);
    auto *range=button(details,"Range","Range","Sweep to select drawings without resizing holds",[]{});
    range->setCheckable(true);
    connect(range,&QPushButton::toggled,this,[this](bool on){
        grid->cancel();
        grid->selectingRange=on;
    });
    auto *pin=tool(details,"Pin",Glyph::Pin,"Tap a frame to pin or unpin it. Tap the current frame to clear pins.",[]{});
    pin->setCheckable(true);
    connect(pin,&QPushButton::toggled,this,[this,range](bool on){
        if (on) range->setChecked(false);
        grid->cancel();
        grid->pickingPin=on;
    });
    connect(range,&QPushButton::toggled,this,[pin](bool on){if (on) pin->setChecked(false);});
    grid->pin=[this,pin](int f){
        pin->setChecked(false);
        if (pinFrame) pinFrame(f);
        grid->setFocus();
    };
    auto *tools=bar();
    prev=tool(tools,"Previous",Glyph::Previous,"Previous drawing",[this]{
        selectCell(row,s.adjacent(-1),false);
    });
    next=tool(tools,"Next",Glyph::Next,"Next drawing",[this]{
        selectCell(row,s.adjacent(1),false);
    });
    tools->addStretch();
    all=tool(tools,"All",Glyph::Sheet,"Select all drawings in this column",[this]{selectAll();});
    add=tool(tools,"Add",Glyph::Drawing,"New blank drawing here  ·  A",[this]{run(Act::Add);});
    split=tool(tools,"Split",Glyph::Split,"Split a hold at this frame  ·  S",[this]{run(Act::Split);});
    copy=tool(tools,"Duplicate",Glyph::Duplicate,"Duplicate after this drawing  ·  D",[this]{run(Act::Duplicate);});
    remove=tool(tools,"Delete",Glyph::Trash,"Delete selected drawings  ·  Backspace",[this]{run(Act::Delete);});
}

void LiveSheet::resetScene() {
    cancel();
    row=frame=anchor=scene=layer=-1;
    pathIndex=0;
}

void LiveSheet::open(int index) {
    resetScene();
    pathIndex=std::max(index,0);
    sync();
    grid->reveal();
    grid->setFocus();
}

void LiveSheet::selectCell(int r,int f,bool extend) {
    const auto &doc=s.project.doc;
    if (r<0 || r>=doc.layers.size() || f<0 || f>=doc.extent() || !navigate) return;
    QScopedValueRollback routing(internal,true);
    if (!extend || r!=row || anchor<0) anchor=f;
    navigate(r,f);
}

void LiveSheet::selectAll() {
    if (!ordinary(s.row()) || s.row().drawings.isEmpty()) return;
    const auto &poses=s.row().drawings;
    anchor=poses.first().begin;
    selectCell(s.target.row,poses.last().end-1,true);
    grid->setFocus();
}

void LiveSheet::sync() {
    if (updating) return;
    QScopedValueRollback updateGuard(updating,true);
    const auto &doc=s.project.doc;
    const bool switched=scene!=doc.activeScene || row!=s.target.row || layer!=s.row().id;
    const bool changed=switched || frame!=s.target.frame || version!=s.version;
    if (!internal && changed) {
        grid->cancel();
        anchor=s.target.frame;
    }
    scene=doc.activeScene;row=s.target.row;frame=s.target.frame;layer=s.row().id;version=s.version;
    if (anchor<0 || anchor>=doc.extent()) anchor=frame;
    if (pathIndex>=doc.spacing.paths.size()) pathIndex=0;
    if (paths->count()!=doc.spacing.paths.size()) {
        paths->clear();
        for (int i=0;i<doc.spacing.paths.size();++i)
            paths->addItem(QString("Timing path %1").arg(i+1));
    }
    pathBar->setVisible(paths->count()>0);
    if (paths->count()) paths->setCurrentIndex(pathIndex);
    grid->sync(row,frame,anchor,paths->count()?pathIndex:-1,changed || internal);
    const auto &view=canvas.onions;
    const bool pins=canvas.onion && !canvas.playing && !canvas.cameraPreview;
    grid->setOnions(pins ? view.before.pinned : -1,pins ? view.after.pinned : -1,
                    canvas.previous.color,canvas.next.color);
    configureControls();
}

void LiveSheet::configureControls() {
    const auto &doc=s.project.doc;
    const auto &track=s.row();
    const auto &poses=track.drawings;
    const bool drawing=ordinary(track);
    const bool locked=stackLocked(doc.layers,row);
    const bool writable=drawing && !locked && s.atSource() && !canvas.playing;
    const auto *pose=s.drawing();
    const auto [first,last]=std::minmax(anchor,frame);
    const auto begin=std::lower_bound(poses.cbegin(),poses.cend(),first,
        [](const Drawing &d,int f){return d.end<=f;});
    const auto end=std::upper_bound(begin,poses.cend(),last,
        [](int f,const Drawing &d){return f<d.begin;});
    const int count=int(end-begin);
    const bool selected=writable && count>0;
    const bool single=frame==anchor || (count==1 && pose);
    int duration=0;
    if (count) {
        duration=begin->end-begin->begin;
        for (auto it=begin+1;it!=end;++it) {
            if (it->end-it->begin!=duration) {duration=0;break;}
        }
    }
    hold->setEnabled(selected);
    hold->setMinimum(duration>0?1:0);
    hold->setSpecialValueText(duration>0?QString():QString("—"));
    hold->setValue(duration);
    for (int i=0;i<4;++i) {
        cadence[i]->setEnabled(selected);
        cadence[i]->setChecked(duration==i+1);
    }
    all->setEnabled(drawing && !poses.isEmpty());
    prev->setEnabled(all->isEnabled());next->setEnabled(all->isEnabled());
    add->setEnabled(writable && single && (!pose || pose->begin<frame));
    split->setEnabled(writable && single && pose && pose->begin<frame);
    copy->setEnabled(writable && single && pose);
    remove->setEnabled(selected);
    match->setEnabled(selected && paths->count()>0);
    QString summary;
    if (!drawing) summary="Choose a drawing column";
    else if (!s.atSource()) summary="Playback copy";
    else if (count>1) summary=QString("%1 drawings").arg(count);
    else if (count==1) summary=QString("Drawing %1").arg(begin-poses.cbegin()+1,2,10,QChar('0'));
    else summary="Gap";
    if (locked && drawing) summary+="  ·  Locked";
    readout->setText(summary);
    readout->setToolTip(track.name);
    if (count) span->setText(QString("F %1–%2").arg(begin->begin+1).arg((end-1)->end));
    else span->setText(QString("F %1").arg(frame+1));
}

void LiveSheet::run(Act action,int value) {
    if (prepare) prepare();
    if (row!=s.target.row || frame!=s.target.frame || scene!=s.project.doc.activeScene ||
        layer!=s.row().id || version!=s.version) {
        sync();return;
    }
    auto result=editSheet(s.project.doc,{action,row,frame,anchor,value,ripple->isChecked(),pathIndex});
    if (result.next && action==Act::MatchSpacing) {
        const auto rev=version;
        const int at=frame,target=row,from=anchor;
        const auto &before=s.row().drawings;
        const auto &after=result.next->layers.at(row).drawings;
        QMenu menu;
        menu.setObjectName("sheetTimingPreview");
        int count=0;
        for(int i=0;i<std::min(before.size(),after.size());++i) {
            const auto &a=before.at(i),&b=after.at(i);
            if (a.begin==b.begin && a.end==b.end) continue;
            if (++count<=6) menu.addAction(QString("F%1–%2  →  F%3–%4").arg(a.begin+1).arg(a.end)
                                    .arg(b.begin+1).arg(b.end))->setEnabled(false);
        }
        menu.addSeparator();
        auto *ok=menu.addAction(QString("Match timing · %1 drawings").arg(count));
        menu.setDefaultAction(menu.addAction("Cancel"));
        if (preview) preview(&*result.next);
        auto *selection=menu.exec(match->mapToGlobal(QPoint(0,match->height())));
        if (preview) preview(nullptr);
        if (selection!=ok || rev!=s.version || target!=s.target.row || at!=s.target.frame || from!=anchor) {sync();return;}
    }
    if (result.next && publish) {
        QScopedValueRollback routing(internal,true);
        const auto oldAnchor=anchor;
        anchor=result.anchor;
        if (!publish(std::move(*result.next),row,result.frame)) anchor=oldAnchor;
    } else if (!result.error.isEmpty() && notice) notice(result.error);
    sync();
}

void LiveSheet::resizeHold(int r,int f,int n,bool final) {
    if (r!=row || f!=frame || version!=s.version) {clearDraft();return;}
    if (final) {
        clearDraft();
        run(Act::Duration,n);
        return;
    }
    auto result=editSheet(s.project.doc,{Act::Duration,r,f,f,n,ripple->isChecked()});
    grid->setResizeValid(result.error.isEmpty());
    const auto *drawing=s.row().at(f);
    const int delta=drawing && ripple->isChecked() && drawing->end<s.row().drawings.last().end ?
        n-(drawing->end-drawing->begin) : 0;
    grid->showShift(delta);
    ripple->setText(delta ? QString("Ripple %1%2f").arg(delta>0?"+":"").arg(delta):"Ripple");
    if (!result.next) {clearDraft();return;}
    draftFrame=f+n-1;
    if (preview) preview(&*result.next);
    const QSignalBlocker guard(hold);
    hold->setValue(n);
    for (int i=0;i<4;++i) cadence[i]->setChecked(n==i+1);
    span->setText(QString("F %1–%2").arg(f+1).arg(draftFrame+1));
}

void LiveSheet::clearDraft() {
    grid->showShift(0);
    ripple->setText("Ripple");
    if (draftFrame<0) return;
    draftFrame=-1;
    if (preview) preview(nullptr);
    if (!updating && row==s.target.row && frame==s.target.frame && version==s.version) {
        QScopedValueRollback guard(updating,true);
        configureControls();
    }
}

bool LiveSheet::cancel() {
    // Editor::select also cancels gestures. A scrub routed from this grid
    // must keep its mouse capture all the way through release.
    if (internal) return false;
    const bool active=draftFrame>=0;
    const bool handled=grid->cancel();
    clearDraft();
    return active || handled;
}

void LiveSheet::hideEvent(QHideEvent *event) {
    cancel();
    QWidget::hideEvent(event);
}

// Keep pixel tools and horizontal timeline shortcuts untouched unless the
// artist is actively interacting with the vertical sheet.
bool LiveSheet::handleEdit(ExposureEdit edit) {
    // Native menu activation can temporarily move application focus away
    // from this window. Route edits by the editor's own focus target.
    if (!isVisible() || window()->focusWidget()!=grid) return false;
    QPushButton *b=nullptr;
    switch (edit) {
    case ExposureEdit::Add: b=add;break;
    case ExposureEdit::Split: b=split;break;
    case ExposureEdit::Duplicate: b=copy;break;
    case ExposureEdit::Delete: b=remove;break;
    default:return false;
    }
    if (b->isEnabled()) b->click();
    else if (notice) notice("Choose an editable cell for this action.");
    return true;
}

bool LiveSheet::key(QKeyEvent *key,bool execute) {
    const auto mods=key->modifiers() & ~Qt::KeypadModifier;
    const auto code=key->key();
    if (key->matches(QKeySequence::SelectAll)) {
        if (execute) selectAll();
        return true;
    }
    if (shortcut && shortcut(QKeySequence(key->keyCombination()),execute && !key->isAutoRepeat())) return true;
    if (mods!=Qt::NoModifier && mods!=Qt::ShiftModifier) return false;
    const bool extend=mods.testFlag(Qt::ShiftModifier);
    auto &doc=s.project.doc;
    if (code==Qt::Key_Up || code==Qt::Key_Down || code==Qt::Key_Home || code==Qt::Key_End) {
        if (execute) {
            int dest=frame+(code==Qt::Key_Up?-1:1);
            if (code==Qt::Key_Home) dest=0;
            if (code==Qt::Key_End) dest=doc.extent()-1;
            selectCell(row,std::clamp(dest,0,doc.extent()-1),extend);
        }
        return true;
    }
    if (extend) return false;
    if (code==Qt::Key_Left || code==Qt::Key_Right) {
        if (execute) {
            const auto columns=drawingTracks(doc);
            const int index=int(columns.indexOf(row))+(code==Qt::Key_Left?-1:1);
            if (!columns.isEmpty())
                selectCell(columns.at(std::clamp(index,0,int(columns.size())-1)),frame,false);
        }
        return true;
    }
    if (code>=Qt::Key_1 && code<=Qt::Key_4) {
        if (execute && !key->isAutoRepeat()) cadence[code-Qt::Key_1]->click();
        return true;
    }
    return false;
}

bool LiveSheet::eventFilter(QObject *obj,QEvent *event) {
    if (obj==grid && (event->type()==QEvent::ShortcutOverride || event->type()==QEvent::KeyPress) &&
        key(static_cast<QKeyEvent *>(event),event->type()==QEvent::KeyPress)) {
        event->accept();
        return true;
    }
    return QWidget::eventFilter(obj,event);
}
} // namespace cel
