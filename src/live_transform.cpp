#include "live_transform.h"
#include "canvas.h"
#include "composite.h"
#include "effect_preview.h"
#include "pixel_lift.h"
#include "pen_value.h"
#include "ui_theme.h"
#include "workspace_icons.h"
#include <QtWidgets>
#include <algorithm>
#include <cmath>

namespace cel {
LiveTransform::LiveTransform(Session &session,Canvas &surface,QWidget *parent)
    : CanvasInspector(parent),s(session),canvas(surface) {
    setObjectName("liveTransform");
    setAccessibleName("Transform pixels");
    setMinimumWidth(285);
    auto *body=new QVBoxLayout(this);
    body->setContentsMargins(12,10,12,12);
    body->setSpacing(6);
    auto row=[body] {
        auto *box=new QHBoxLayout;
        box->setSpacing(6);
        body->addLayout(box);
        return box;
    };
    auto label=[](QString text,bool title=false) {
        auto *l=new QLabel(text);
        l->setTextFormat(Qt::PlainText);
        l->setStyleSheet(ui::style(title ? "font-size:13px;font-weight:600;" : "color:@muted;"));
        return l;
    };
    auto divider=[body] {
        auto *line=new QWidget;
        line->setFixedHeight(1);
        line->setStyleSheet(ui::style("background:@line;"));
        body->addWidget(line);
    };
    auto icon=[](QBoxLayout *box,const char *id,Glyph glyph,QString hint) {
        auto *b=new QPushButton;
        b->setObjectName("transform"+QString::fromLatin1(id));
        iconButton(b,glyph,hint,28);
        box->addWidget(b);
        return b;
    };
    auto *head=row();
    target=label({},true);
    target->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Fixed);
    head->addWidget(target,1);
    auto *zoom=icon(head,"Zoom",Glyph::Fit,"Zoom to the transformed artwork");
    auto *reset=icon(head,"Reset",Glyph::Reset,"Reset transform");
    frames=label({});
    frames->setStyleSheet(ui::style("color:@muted;font-size:11px;"));
    body->addWidget(frames);
    divider();

    modes=new QButtonGroup(this);
    auto *tabs=row();
    tabs->setSpacing(3);
    auto mode=[this,tabs](TransformMode kind,QString name,QString description) {
        auto *b=new QPushButton(name);
        b->setObjectName("transform"+name);
        b->setAccessibleName(name+" transform");
        b->setToolTip(description);
        b->setCheckable(true);
        b->setAutoDefault(false);
        b->setCursor(Qt::PointingHandCursor);
        b->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Fixed);
        b->setStyleSheet(ui::style(R"(
            QPushButton{padding:4px 1px;font-size:12px;min-height:18px;}
            QPushButton:checked{color:@onSelected;background:@selected;border:1px solid @accent;}
        )"));
        modes->addButton(b,static_cast<int>(kind));
        tabs->addWidget(b,b->fontMetrics().horizontalAdvance(name)+14);
    };
    mode(TransformMode::Normal,"Normal","Drag a corner to resize proportionally.");
    mode(TransformMode::Free,"Free","Drag a side or corner to resize width and height independently.");
    mode(TransformMode::Skew,"Skew","Slide a diamond along its edge to skew. The opposite edge stays fixed.");
    mode(TransformMode::Perspective,"Perspective","Drag one corner to change perspective. The other three stay fixed.");

    auto field=[this](QHBoxLayout *box,const char *id,QString hint,QString prefix,
                      QString suffix,double low,double high) {
        auto *n=new QDoubleSpinBox;
        n->setObjectName("transform"+QString::fromLatin1(id));
        n->setAccessibleName(hint);
        n->setToolTip(hint);
        n->setButtonSymbols(QAbstractSpinBox::NoButtons);
        n->setKeyboardTracking(false);
        n->setRange(low,high);
        n->setDecimals(2);
        n->setPrefix(prefix);
        n->setSuffix(suffix);
        n->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Fixed);
        n->setMinimumHeight(28);
        n->setAlignment(Qt::AlignCenter);
        box->addWidget(n,1);
        n->installEventFilter(this);
        return n;
    };
    auto *moveTools=row();
    moveTools->setSpacing(4);
    auto nudge=[&](const char *id,Glyph glyph,int key,QString direction) {
        auto *button=icon(moveTools,id,glyph,"Nudge "+direction+" by 1 px");
        button->setFixedSize(36,36);
        connect(button,&QPushButton::clicked,this,[this,key] {
            keyPress(key,{});
            canvas.setFocus();
        });
        return button;
    };
    auto *left=nudge("NudgeLeft",Glyph::Left,Qt::Key_Left,"left");
    auto *right=nudge("NudgeRight",Glyph::Right,Qt::Key_Right,"right");
    auto *up=nudge("NudgeUp",Glyph::Up,Qt::Key_Up,"up");
    auto *down=nudge("NudgeDown",Glyph::Down,Qt::Key_Down,"down");
    moveTools->addStretch();
    auto *position=row();
    x=field(position,"X","Move X","X  "," px",-99999,99999);
    y=field(position,"Y","Move Y","Y  "," px",-99999,99999);
    auto axisLock=[&](const char *id,QString axis,QDoubleSpinBox *field,QPushButton *a,QPushButton *b) {
        auto *button=icon(moveTools,id,Glyph::Unlock,"Lock "+axis+" position");
        button->setFixedSize(46,36);
        button->setText(axis);
        button->setCheckable(true);
        button->setStyleSheet(ui::style("QPushButton{padding:0;}QPushButton:checked{background:@selected;}"));
        connect(button,&QPushButton::toggled,this,[this,button,axis,field,a,b](bool locked) {
            if (handles.dragging()) canvas.cancelInspectorGesture();
            (field==x ? handles.lockX : handles.lockY)=locked;
            field->setEnabled(!locked);
            a->setEnabled(!locked);
            b->setEnabled(!locked);
            button->setIcon(workspaceIcon(locked?Glyph::Lock:Glyph::Unlock,QColor(ui::text)));
            button->setToolTip((locked?"Unlock ":"Lock ")+axis+" position");
            button->setAccessibleName(button->toolTip());
            canvas.setFocus();
        });
    };
    axisLock("LockX","X",x,left,right);
    axisLock("LockY","Y",y,up,down);
    body->addWidget(label("Scale"));
    auto *dimensions=row();
    widthPercent=field(dimensions,"Width","Width","W  ","%",1,1000);
    heightPercent=field(dimensions,"Height","Height","H  ","%",1,1000);
    auto *rotation=row();
    rotation->addWidget(label("Rotate"));
    angle=field(rotation,"Angle","Rotation",{},"°",-360,360);
    flipX=icon(rotation,"FlipX",Glyph::MirrorX,"Flip horizontally");
    flipY=icon(rotation,"FlipY",Glyph::MirrorY,"Flip vertically");
    divider();
    auto *options=row();
    samplingLabel=label("Sampling");
    options->addWidget(samplingLabel);
    sampling=new QComboBox;
    sampling->setObjectName("transformSampling");
    sampling->setAccessibleName("Sampling");
    sampling->addItems({"Bilinear","Nearest"});
    sampling->setToolTip("Bilinear smooths edges. Nearest preserves hard pixel edges.");
    options->addWidget(sampling,1);
    snap=icon(options,"Snap",Glyph::Magnet,"Snap moves to canvas and layer edges, centers and pixels. Snap rotation to 15° and scale to 5% steps.");
    snap->setCheckable(true);
    auto *hint=label({});
    hint->setWordWrap(true);
    hint->setStyleSheet(ui::style("font-size:11px;color:@muted;"));
    body->addWidget(hint);
    body->addStretch();
    message=label({});
    message->setObjectName("transformStatus");
    message->setStyleSheet(ui::style("color:@playhead;"));
    message->setWordWrap(true);
    body->addWidget(message);
    auto *buttons=row();
    auto *discard=new QPushButton("Cancel");
    discard->setObjectName("transformCancel");
    discard->setToolTip("Discard transform  ·  Esc");
    applyButton=new QPushButton("Apply");
    applyButton->setObjectName("transformApply");
    applyButton->setToolTip("Apply transform  ·  Return");
    applyButton->setStyleSheet(ui::style(R"(
        QPushButton:enabled{color:@well;background:@accent;font-weight:600;}
        QPushButton:hover:enabled{background:#B2D3F6;}
    )"));
    for (auto *b:{discard,applyButton}) {
        b->setAutoDefault(false);
        b->setCursor(Qt::PointingHandCursor);
        // The canvas already owns the primary pair of actions.
        b->hide();
        b->setParent(this);
    }
    auto *selectInk=new QPushButton("Select all ink");
    selectInk->setObjectName("transformQuickSelect");
    selectInk->setToolTip("Select all painted pixels · Press Transform again");
    buttons->addWidget(selectInk);
    connect(selectInk,&QPushButton::clicked,this,&LiveTransform::quickSelect);
    auto *motion=new QPushButton("Animate");
    motion->setToolTip("Switch to keyframed motion at the current layer scope");
    buttons->addWidget(motion);
    connect(motion,&QPushButton::clicked,this,[this]{
        if (!resolvePreview()) return;
        if (animate) animate();
    });
    applyButton->setEnabled(false);
    connect(discard,&QPushButton::clicked,this,&LiveTransform::dismiss);
    connect(applyButton,&QPushButton::clicked,this,&LiveTransform::apply);
    connect(zoom,&QPushButton::clicked,this,&LiveTransform::focusSource);
    connect(reset,&QPushButton::clicked,this,[this] {
        if (!active()) return;
        resetPose();
        rebuild();
        canvas.setFocus();
    });
    for (auto *box : {x,y,widthPercent,heightPercent,angle}) {
        penValue(box);
        penPreview(box,[this,box](double n) {
            if (!matches() || step<0 || handles.dragging() || held!=TransformActions::None ||
                (previewField && previewField!=box)) return;
            previewField=box;
            // Always scale from the last committed pose. Scrubbing through a
            // clamped size must not accumulate rounding error or alter redo.
            handles.pose=steps.at(step).pose;
            setField(box,n);
        },[this,box] {
            if (previewField==box) restoreField();
        });
        connect(box,&QDoubleSpinBox::valueChanged,this,[this,box](double n){setField(box,n);});
    }
    connect(modes,&QButtonGroup::idToggled,this,[this,hint](int id,bool checked) {
        if (!checked) return;
        if (handles.dragging()) canvas.cancelInspectorGesture();
        handles.mode=static_cast<TransformMode>(id);
        hint->setText(modes->button(id)->toolTip());
        // Only the controls change. Keep the current pose and original lifted pixels.
        canvas.update();
    });
    connect(modes,&QButtonGroup::idClicked,this,[this]{canvas.setFocus();});
    connect(snap,&QPushButton::toggled,this,[this](bool enabled){
        handles.snap=enabled;
        canvas.setFocus();
    });
    for (auto *b : {flipX,flipY}) {
        b->setCheckable(true);
        connect(b,&QPushButton::clicked,this,[this,b] {
            (b==flipX ? handles.pose.scaleX : handles.pose.scaleY)*=-1;
            rebuild();
            canvas.setFocus();
        });
    }
    connect(sampling,&QComboBox::currentIndexChanged,this,[this]{rebuild();canvas.setFocus();});
}

void LiveTransform::setField(QDoubleSpinBox *box,double n) {
    if (!matches()) return;
    auto &pose=handles.pose;
    if (box==x) pose.offset.setX(n);
    else if (box==y) pose.offset.setY(n);
    else if (box==angle) pose.rotation=n;
    else {
        auto &size=box==widthPercent ? pose.scaleX : pose.scaleY;
        auto &other=box==widthPercent ? pose.scaleY : pose.scaleX;
        double factor=n/(100*std::abs(size));
        if (handles.mode==TransformMode::Normal) {
            factor=std::clamp(factor,.01/std::abs(other),10./std::abs(other));
            other*=factor;
        }
        size*=factor;
    }
    rebuild();
}

void LiveTransform::restoreField() {
    previewField=nullptr;
    if (step<0) return;
    handles.pose=steps.at(step).pose;
    rebuild();
}

bool LiveTransform::eventFilter(QObject *object,QEvent *event) {
    // Keep Return and Escape local until the numeric edit has ended.
    if (event->type()==QEvent::ShortcutOverride || event->type()==QEvent::KeyPress) {
        const auto *press=static_cast<QKeyEvent *>(event);
        const int key=press->key();
        if (key==Qt::Key_Escape || key==Qt::Key_Return || key==Qt::Key_Enter) {
            event->accept();
            if (event->type()==QEvent::KeyPress && !press->isAutoRepeat()) {
                auto *box=static_cast<QDoubleSpinBox *>(object);
                if (key==Qt::Key_Escape) box->setValue(box->value());
                else box->interpretText();
                canvas.setFocus();
            }
            return true;
        }
    }
    return CanvasInspector::eventFilter(object,event);
}

LiveTransform::Source LiveTransform::current() const {
    const auto *drawing=s.drawing();
    return {s.version,s.project.doc.activeScene,s.row().id,drawing ? drawing->id : -1,
            s.target.art,s.target.frame,canvas.selectionMask().cacheKey()};
}

bool LiveTransform::matches() const {
    if (!active() || canvas.cameraPreview || canvas.playing || source!=current()) return false;
    if (group) return canTransformGroup(s,!group->timeline,group->timeline ? s.target.row : s.target.art);
    return (s.artwork() || (paste && !s.drawing())) && s.blocked().isEmpty();
}

bool LiveTransform::open() {
    canvas.finish();
    closeTool();
    const bool folder=s.row().stack.group || (s.artwork() && s.artwork()->stack.group);
    if (!s.row().stack.group && !canvas.canEditPixels(canvas.rect().center())) return false;
    if (folder) group=GroupTransform::from(s,canvas.bypassEffects);
    else if (s.blocked().isEmpty()) lift=PixelLift::from(s,canvas.pixelSelection());
    return begin();
}

bool LiveTransform::openDuplicate() {
    canvas.finish();
    closeTool();
    if (!canvas.hasSelection() || !s.blocked().isEmpty() ||
        !canvas.canEditPixels(canvas.rect().center())) return false;
    auto copy=PixelLift::from(s,canvas.pixelSelection());
    return copy && startPaste(std::move(copy->clip),false,true);
}

bool LiveTransform::openPaste(const PixelClip &clip,bool merge) {
    // Retain a copy before ending any prior gesture that owns the clipboard.
    auto original=clip;
    canvas.finish();
    closeTool();
    return canvas.canEditPixels(canvas.rect().center()) && startPaste(std::move(original),merge,false);
}

bool LiveTransform::startPaste(PixelClip clip,bool merge,bool duplicate) {
    paste=PastePlan::prepare(s,clip,merge,duplicate);
    if (!paste) return false;
    lift=PixelLift{std::move(clip),{}};
    return begin(duplicate ? "Duplicate & Move" : merge && s.drawing() ? "Paste and merge" : "Paste as artwork");
}

QTransform LiveTransform::viewTransform() const {
    return paste ? canvas.artworkTransform(paste->base,paste->destination) : canvas.artworkTransform();
}

void LiveTransform::resetPose() {
    handles.reset(bounds());
    if (paste) handles.pose.offset=paste->offset;
}

bool LiveTransform::begin(QString operation) {
    if (!active()) return false;
    const bool folder=group.has_value();
    source=current();
    findChild<QPushButton *>("transformQuickSelect")->setEnabled(!folder && !paste);
    sampledMatrix.reset();
    setAccessibleName(paste ? operation : folder ? "Transform group" : "Transform pixels");
    samplingLabel->setVisible(!effectGroup());
    sampling->setVisible(!effectGroup());
    updatePerspective();
    modes->button(static_cast<int>(TransformMode::Normal))->setChecked(true);
    resetPose();
    ink=bounds();
    if (lift && !lift->clip.selection.mask.isNull()) {
        const auto content=pixel_lift::coverage(lift->clip.pixels);
        if (!content.isEmpty()) ink=content.translated(lift->clip.bounds.topLeft()-QPoint(1,1));
    }
    const auto *drawing=paste ? paste->base.layers.at(paste->destination.row).at(paste->destination.frame) : s.drawing();
    const auto names=timelineGroup() ? s.row().name : s.row().name+"  /  "+
        drawing->artwork.at(paste ? paste->destination.art : s.target.art).name;
    target->setToolTip(names);
    target->setText(target->fontMetrics().elidedText(names,Qt::ElideMiddle,std::max(185,width()-96)));
    if (timelineGroup()) frames->setText("Group  ·  All frames");
    else {
        const auto *d=drawing;
        const QString span=d->begin+1==d->end ? QString("Frame %1").arg(d->end) :
                           QString("Frames %1–%2").arg(d->begin+1).arg(d->end);
        frames->setText((paste ? operation+"  ·  " : folder ? "Artwork group  ·  " : canvas.hasSelection() ?
                         "Selected pixels  ·  " : "All pixels  ·  ")+span);
    }
    rebuild();
    canvas.setFocus();
    return true;
}

void LiveTransform::closeTool() {
    if (!active()) return;
    if (previewField) {
        previewField=nullptr;
        cancelPenEdit();
    }
    held=TransformActions::None;
    handles.cancel();
    lift.reset();
    group.reset();
    paste.reset();
    draft.reset();
    steps.clear();
    step=-1;
    applyButton->setEnabled(false);
    if (preview) preview(nullptr);
    if (historyChanged) historyChanged();
}

void LiveTransform::dismiss() {
    closeTool();
    if (closeRequested) closeRequested();
}

void LiveTransform::updatePerspective() {
    auto *perspective=modes->button(static_cast<int>(TransformMode::Perspective));
    const auto count=group && group->editable ? s.artwork()->effects.size() : s.row().effects.size();
    perspective->setEnabled(!effectGroup() || (!canvas.bypassEffects && count<MaxEffects));
    perspective->setToolTip(perspective->isEnabled() ? "Drag one corner to change perspective. The other three stay fixed." :
        canvas.bypassEffects ? "Enable effects to use group perspective." :
        "Remove a group effect to make room for Perspective.");
    if (!perspective->isEnabled() && perspective->isChecked())
        modes->button(static_cast<int>(TransformMode::Normal))->setChecked(true);
}

void LiveTransform::sync() {
    // A draft never follows the playhead to another drawing or a new selection.
    if (active() && !matches()) dismiss();
    else if (effectGroup()) {
        auto *perspective=modes->button(static_cast<int>(TransformMode::Perspective));
        const bool enabled=perspective->isEnabled();
        updatePerspective();
        if (enabled!=perspective->isEnabled()) {
            sampledMatrix.reset();
            rebuild();
        }
    }
}

void LiveTransform::recordStep() {
    if (handles.dragging() || previewField) return;
    const auto &pose=handles.pose;
    const int filter=sampling->currentIndex();
    if (step>=0) {
        const auto &last=steps.at(step);
        const auto &old=last.pose;
        // A pivot move matters for the next edit even if the matrix is unchanged.
        if (old.pivot==pose.pivot && old.offset==pose.offset && old.rotation==pose.rotation &&
            old.scaleX==pose.scaleX && old.scaleY==pose.scaleY && old.warp==pose.warp &&
            last.sampling==filter) return;
    }
    steps.resize(step+1);
    steps.append(Step{pose,filter});
    if (steps.size()>101) steps.removeFirst(); // current pose plus 100 undo steps
    step=steps.size()-1;
    if (historyChanged) historyChanged();
}

void LiveTransform::history(bool back) {
    if (!matches()) return;
    if (previewField) {cancelPenEdit();return;}
    if (handles.dragging() || held!=TransformActions::None) {
        canvas.cancelInspectorGesture();
        return;
    }
    if (back ? !canUndo() : !canRedo()) return;
    step+=back ? -1 : 1;
    const auto &restored=steps.at(step);
    handles.pose=restored.pose;
    {
        const QSignalBlocker guard(sampling);
        sampling->setCurrentIndex(restored.sampling);
    }
    rebuild();
    if (historyChanged) historyChanged();
    canvas.setFocus();
}

void LiveTransform::rebuild() {
    if (!matches()) return;
    const auto &pose=handles.pose;
    const auto matrix=pose.matrix();
    const bool changed=paste || !matrix.isIdentity();
    // A release at the last pointer position or a pivot-only edit can
    // reuse the existing preview, even on a large, feathered selection.
    const bool bilinear=sampling->currentIndex()==0;
    if (sampledMatrix!=matrix || bilinear!=sampledBilinear || (paste && step<0)) {
        sampledMatrix=matrix;
        sampledBilinear=bilinear;
        if (!changed) draft.reset();
        else if (paste) draft=paste->preview(lift->clip,matrix,bilinear);
        else if (group) draft=group->preview(s,pose,bilinear,canvas.bypassEffects);
        else draft=lift->preview(s,matrix,bilinear);
        if (preview) preview(draft ? &*draft : nullptr);
    }
    auto set=[this](QDoubleSpinBox *box,double n) {
        if (box==previewField) return;
        const QSignalBlocker guard(box);
        box->setValue(n);
    };
    set(x,pose.offset.x());
    set(y,pose.offset.y());
    set(angle,pose.rotation);
    set(widthPercent,std::abs(pose.scaleX)*100);
    set(heightPercent,std::abs(pose.scaleY)*100);
    flipX->setChecked(pose.scaleX<0);
    flipY->setChecked(pose.scaleY<0);
    clipped=!effectGroup() && !QRectF({},s.project.doc.size).contains(matrix.mapRect(ink));
    message->setText(effectGroup() && !matrix.isAffine() && canvas.bypassEffects ? "Enable effects to preview group perspective." :
                     group && group->editable && changed && !draft &&
                     !modes->button(static_cast<int>(TransformMode::Perspective))->isEnabled() ?
                        "This edit needs enabled effects and a free group effect slot." :
                     effectGroup() && changed && !draft ? "Outside the group's transform range. Try a smaller change." :
                     effectGroup() && !matrix.isAffine() ? "Perspective will be added as an editable group effect." :
                     group && changed && !draft ? "Keep part of every artwork layer on the canvas." :
                     changed && !draft ? "No pixels would remain on the canvas." :
                     clipped ? "Pixels outside the canvas will be trimmed." : "");
    message->setVisible(!message->text().isEmpty());
    applyButton->setEnabled(draft.has_value() && !previewField);
    recordStep();
    canvas.update();
}

bool LiveTransform::apply() {
    if (!matches() || !draft || previewField || handles.dragging() || held!=TransformActions::None ||
        (effectGroup() && !handles.pose.matrix().isAffine() && canvas.bypassEffects) ||
        (!timelineGroup() && !canvas.canEditPixels(canvas.rect().center()))) return false;
    QString error;
    if (!fitsStorage(*draft,error)) {
        message->setText(error);
        message->show();
        return false;
    }
    auto mask=group ? canvas.pixelSelection() :
        lift->clip.mappedSelection(s.project.doc.size,handles.pose.matrix(),sampling->currentIndex()==0);
    if (!canvas.commitPixelTransform(*draft,std::move(mask),paste ? paste->destination : s.target)) {
        message->setText("Could not apply the transform. Try a smaller change.");
        message->show();
        return false;
    }
    dismiss();
    return true;
}

bool LiveTransform::resolvePreview() {
    if (previewField) cancelPenEdit();
    if (!active() || (!draft && !canUndo())) return true;
    QMessageBox box(QMessageBox::Question,"Transform","Apply the current transform before switching?",
                    QMessageBox::Apply|QMessageBox::Discard|QMessageBox::Cancel,this);
    box.button(QMessageBox::Cancel)->setText("Stay");
    box.button(QMessageBox::Apply)->setEnabled(draft.has_value());
    box.setDefaultButton(QMessageBox::Cancel);
    const int answer=box.exec();
    if (answer==QMessageBox::Apply) return apply();
    if (answer!=QMessageBox::Discard) return false;
    dismiss();
    return true;
}

void LiveTransform::quickSelect() {
    if (group || paste || !active() || !matches()) return;
    if (!resolvePreview()) return;
    if (!s.artwork()) return;
    const auto &pixels=s.artwork()->pixels;
    QImage mask(pixels.size,QImage::Format_Alpha8);
    if (mask.isNull()) return;
    mask.fill(0);
    for (auto i=pixels.tiles.cbegin();i!=pixels.tiles.cend();++i) {
        const auto tile=pixels.tileRect(i.key());
        for (int y=0;y<tile.height();++y) {
            auto *dest=mask.scanLine(tile.top()+y)+tile.left();
            const auto *src=reinterpret_cast<const QRgb *>(i->constScanLine(y));
            for (int x=0;x<tile.width();++x) dest[x]=qAlpha(src[x])?255:0;
        }
    }
    closeTool();
    auto state=canvas.viewState();
    state.selection={{},mask};
    canvas.restoreView(state);
    if (reopen) reopen();
}

void LiveTransform::focusSource() {
    if (!matches() || !canvas.acceptsNavigation()) return;
    const auto transform=handles.pose.matrix()*viewTransform();
    const auto frame=transform.mapRect(bounds());
    if (frame.isEmpty()) return;
    const auto point=canvas.sceneTransform().inverted().map(frame.center());
    canvas.setViewScale(canvas.viewScale()*std::min((canvas.width()-96)/frame.width(),
                                                   (canvas.height()-96)/frame.height()));
    canvas.centerOnStage(point);
    canvas.setFocus();
}

TransformActions LiveTransform::actionBox() const {
    return handles.actions(viewTransform(),actionViewport ? actionViewport() : canvas.rect(),clipped);
}

void LiveTransform::showModes() {
    auto *menu=new QMenu(&canvas);
    menu->setObjectName("transformModeMenu");
    menu->setAttribute(Qt::WA_DeleteOnClose);
    for (auto *button:modes->buttons()) {
        auto *action=menu->addAction(button->text());
        action->setCheckable(true);
        action->setChecked(button->isChecked());
        action->setEnabled(button->isEnabled());
        action->setToolTip(button->toolTip());
        connect(action,&QAction::triggered,button,&QAbstractButton::click);
    }
    menu->popup(canvas.mapToGlobal(actionBox().mode.bottomLeft().toPoint()));
}

void LiveTransform::overlay(QPainter &p,const QTransform &) const {
    if (!active()) return;
    const auto view=viewTransform();
    if (clipped) {
        QPainterPath content,page;
        content.addRect(ink);
        page.addRect(QRectF({},s.project.doc.size));
        const auto trimmed=handles.pose.matrix().map(content).subtracted(page);
        p.save();
        p.resetTransform();
        p.setClipping(false);
        p.fillPath(view.map(trimmed),QBrush(ui::alpha(QColor(ui::playhead),195),Qt::BDiagPattern));
        p.restore();
    }
    if (lift && !lift->clip.selection.mask.isNull()) {
        p.save();
        p.setTransform(handles.pose.matrix()*view);
        lift->clip.selection.paintOverlay(p,Qt::black,false);
        p.restore();
    }
    if (handles.dragging() && handles.snap && !guides.isEmpty()) {
        p.save();
        p.resetTransform();
        p.setPen(QPen(QColor(ui::accent),1,Qt::DashLine));
        for (const auto &guide:guides) p.drawLine(canvas.sceneTransform().map(guide));
        p.restore();
    }
    handles.paint(p,view);
    actionBox().paint(p,applyButton->isEnabled(),pressing ? held : TransformActions::None);
}

bool LiveTransform::press(QPointF point,const QTransform &,Qt::KeyboardModifiers mods) {
    if (!matches() || (!timelineGroup() && !canvas.canEditPixels(point))) return false;
    canvas.setFocus();
    held=actionBox().hit(point);
    if (held!=TransformActions::None) {
        pressing=true;
        return true;
    }
    guides.clear();
    targets.clear();
    const bool accepted=handles.press(point,viewTransform(),mods);
    if (accepted && handles.moving() && handles.snap) {
        pressOffset=handles.pose.offset;
        targets=canvas.alignmentTargets();
        movingInk={};
        if (group || (!paste && !canvas.hasSelection())) {
            const auto &doc=draft ? *draft : s.project.doc;
            movingInk=renderedLayerBounds(canvas.bypassEffects ? withoutEffects(doc) : doc,
                s.target.row,s.target.frame,timelineGroup() ? -1 : s.target.art);
        }
    }
    return accepted;
}

void LiveTransform::alignEdges(Qt::KeyboardModifiers mods) {
    guides.clear();
    if (targets.isEmpty() || !handles.snap || handles.pose.offset==pressOffset) return;
    const auto stage=canvas.sceneTransform();
    if (!stage.isInvertible()) return;
    const auto local=viewTransform()*stage.inverted();
    if (!local.isAffine() || !local.isInvertible()) return;
    // Measure distances in screen pixels, even in a zoomed, mirrored or
    // rotated viewport. A Shift drag must keep its locked local axis.
    const auto from=handles.pose.offset-pressOffset;
    const bool constrained=handles.lockX || handles.lockY || mods.testFlag(Qt::ShiftModifier);
    const auto delta=local.map(from)-local.map(QPointF{});
    if (constrained && std::abs(delta.x())>1.e-7 && std::abs(delta.y())>1.e-7) return;
    const auto box=movingInk.isEmpty() ? (handles.pose.matrix()*local).mapRect(bounds()) :
                                         movingInk.translated(delta);
    const double tolerance=6./std::max(.0001,std::hypot(stage.m11(),stage.m12()));
    QPointF correction;
    for (int axis=0;axis<2;++axis) {
        if (std::abs(axis ? delta.y() : delta.x())<1.e-7) continue;
        auto coords=[axis](QRectF rect) {
            return axis ? std::array{rect.top(),rect.center().y(),rect.bottom()} :
                          std::array{rect.left(),rect.center().x(),rect.right()};
        };
        const auto moving=coords(box);
        double nearest=tolerance,offset=0,line=0;
        QRectF match;
        for (const auto &target:targets) {
            const auto fixed=coords(target);
            for (int i=0;i<3;++i) for (int j=0;j<3;++j) {
                if ((i==1)!=(j==1)) continue;
                const auto gap=fixed[j]-moving[i];
                if (std::abs(gap)>=nearest) continue;
                nearest=std::abs(gap);offset=gap;line=fixed[j];match=target;
            }
        }
        if (match.isEmpty()) continue;
        const auto span=box.united(match).adjusted(-tolerance,-tolerance,tolerance,tolerance);
        if (axis) {
            correction.setY(offset);
            guides.append(QLineF(span.left(),line,span.right(),line));
        } else {
            correction.setX(offset);
            guides.append(QLineF(line,span.top(),line,span.bottom()));
        }
    }
    const auto inverse=local.inverted();
    handles.pose.offset+=inverse.map(correction)-inverse.map(QPointF{});
    if (handles.lockX) handles.pose.offset.setX(pressOffset.x());
    if (handles.lockY) handles.pose.offset.setY(pressOffset.y());
}

void LiveTransform::move(QPointF point,const QTransform &,Qt::KeyboardModifiers mods,bool final) {
    if (!matches()) return;
    if (held!=TransformActions::None) {
        pressing=actionBox().hit(point)==held;
        if (!final) return;
        const auto clicked=std::exchange(held,TransformActions::None);
        if (pressing && clicked==TransformActions::Cancel) dismiss();
        else if (pressing && clicked==TransformActions::Mode) showModes();
        else if (pressing && clicked==TransformActions::Apply && applyButton->isEnabled()) apply();
        return;
    }
    const bool translate=handles.moving();
    handles.move(point,viewTransform(),mods,final);
    if (translate) alignEdges(mods);
    if (final) {targets.clear();guides.clear();}
    rebuild();
}

bool LiveTransform::cancel() {
    if (previewField) {cancelPenEdit();return true;}
    if (held!=TransformActions::None) {
        held=TransformActions::None;
        canvas.update();
        return true;
    }
    if (!handles.cancel()) return false;
    targets.clear();guides.clear();
    rebuild();
    return true;
}

bool LiveTransform::keyPress(int key,Qt::KeyboardModifiers mods) {
    if (!active() || (mods & (Qt::ControlModifier|Qt::AltModifier|Qt::MetaModifier))) return false;
    if (key==Qt::Key_Escape) {
        if (!cancel()) dismiss();
        return true;
    }
    if (key==Qt::Key_Return || key==Qt::Key_Enter) {
        apply();
        return true;
    }
    if (!matches() || handles.dragging() || held!=TransformActions::None) return false;
    QPointF delta;
    switch (key) {
    case Qt::Key_Left: delta={-1,0};break;
    case Qt::Key_Right: delta={1,0};break;
    case Qt::Key_Up: delta={0,-1};break;
    case Qt::Key_Down: delta={0,1};break;
    default: return false;
    }
    if ((handles.lockX && delta.x()!=0) || (handles.lockY && delta.y()!=0)) return true;
    handles.pose.offset+=delta*(mods.testFlag(Qt::ShiftModifier)?10:1);
    rebuild();
    return true;
}

Qt::CursorShape LiveTransform::cursorAt(QPointF point,const QTransform &) const {
    if (!active()) return Qt::ArrowCursor;
    if (!handles.dragging()) {
        const auto action=actionBox().hit(point);
        if (action==TransformActions::Mode || action==TransformActions::Cancel ||
            (action==TransformActions::Apply && applyButton->isEnabled()))
            return Qt::PointingHandCursor;
        if (action!=TransformActions::None) return Qt::ArrowCursor;
    }
    return handles.cursorAt(point,viewTransform());
}
} // namespace cel
