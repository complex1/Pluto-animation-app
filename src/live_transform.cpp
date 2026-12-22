#include "live_transform.h"
#include "canvas.h"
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
    body->addWidget(label("Move"));
    auto *position=row();
    x=field(position,"X","Move X","X  "," px",-99999,99999);
    y=field(position,"Y","Move Y","Y  "," px",-99999,99999);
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
    snap=icon(options,"Snap",Glyph::Magnet,"Snap drags to pixels, 15° angles and 5% scale steps");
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
        buttons->addWidget(b,1);
    }
    applyButton->setEnabled(false);
    connect(discard,&QPushButton::clicked,this,&LiveTransform::dismiss);
    connect(applyButton,&QPushButton::clicked,this,&LiveTransform::apply);
    connect(zoom,&QPushButton::clicked,this,&LiveTransform::focusSource);
    connect(reset,&QPushButton::clicked,this,[this] {
        if (!active()) return;
        handles.reset(bounds());
        rebuild();
        canvas.setFocus();
    });
    connect(x,&QDoubleSpinBox::valueChanged,this,[this](double n){handles.pose.offset.setX(n);rebuild();});
    connect(y,&QDoubleSpinBox::valueChanged,this,[this](double n){handles.pose.offset.setY(n);rebuild();});
    connect(angle,&QDoubleSpinBox::valueChanged,this,[this](double n){handles.pose.rotation=n;rebuild();});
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
    for (auto *dimension : {widthPercent,heightPercent}) {
        connect(dimension,&QDoubleSpinBox::valueChanged,this,[this,dimension](double percent) {
            auto &pose=handles.pose;
            auto &size=dimension==widthPercent ? pose.scaleX : pose.scaleY;
            auto &other=dimension==widthPercent ? pose.scaleY : pose.scaleX;
            double factor=percent/(100*std::abs(size));
            if (handles.mode==TransformMode::Normal) {
                factor=std::clamp(factor,.01/std::abs(other),10./std::abs(other));
                other*=factor;
            }
            size*=factor;
            rebuild();
        });
    }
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
    return s.artwork() && s.blocked().isEmpty();
}

bool LiveTransform::open() {
    canvas.finish();
    closeTool();
    const bool folder=s.row().stack.group || (s.artwork() && s.artwork()->stack.group);
    if (!s.row().stack.group && !canvas.canEditPixels(canvas.rect().center())) return false;
    if (folder) group=GroupTransform::from(s);
    else if (s.blocked().isEmpty()) lift=PixelLift::from(s,canvas.pixelSelection());
    if (!active()) return false;
    source=current();
    sampledMatrix.reset();
    setAccessibleName(folder ? "Transform group" : "Transform pixels");
    samplingLabel->setVisible(!timelineGroup());
    sampling->setVisible(!timelineGroup());
    auto *perspective=modes->button(static_cast<int>(TransformMode::Perspective));
    const auto &doc=s.project.doc;
    perspective->setEnabled(!timelineGroup() || (!canvas.bypassEffects && doc.cameraRow()<0 &&
        !doc.expanded() && s.row().effects.size()<MaxEffects));
    perspective->setToolTip(perspective->isEnabled() ? "Drag one corner to change perspective. The other three stay fixed." :
        "Group perspective needs an available effect slot, enabled effects and a fixed canvas without a camera.");
    modes->button(static_cast<int>(TransformMode::Normal))->setChecked(true);
    handles.reset(bounds());
    const auto names=timelineGroup() ? s.row().name : s.row().name+"  /  "+s.artwork()->name;
    target->setToolTip(names);
    target->setText(target->fontMetrics().elidedText(names,Qt::ElideMiddle,std::max(185,width()-96)));
    if (timelineGroup()) frames->setText("Group  ·  All frames");
    else {
        const auto *d=s.drawing();
        const QString span=d->begin+1==d->end ? QString("Frame %1").arg(d->end) :
                           QString("Frames %1–%2").arg(d->begin+1).arg(d->end);
        frames->setText((folder ? "Artwork group  ·  " : canvas.hasSelection() ?
                         "Selected pixels  ·  " : "All pixels  ·  ")+span);
    }
    rebuild();
    canvas.setFocus();
    return true;
}

void LiveTransform::closeTool() {
    if (!active()) return;
    held=TransformActions::None;
    handles.cancel();
    lift.reset();
    group.reset();
    draft.reset();
    applyButton->setEnabled(false);
    if (preview) preview(nullptr);
}

void LiveTransform::dismiss() {
    closeTool();
    if (closeRequested) closeRequested();
}

void LiveTransform::sync() {
    // A draft never follows the playhead to another drawing or a new selection.
    if (active() && !matches()) dismiss();
}

void LiveTransform::rebuild() {
    if (!matches()) return;
    const auto &pose=handles.pose;
    const auto matrix=pose.matrix();
    const bool changed=!matrix.isIdentity();
    // A release at the last pointer position or a pivot-only edit can
    // reuse the existing preview, even on a large, feathered selection.
    const bool bilinear=sampling->currentIndex()==0;
    if (sampledMatrix!=matrix || bilinear!=sampledBilinear) {
        sampledMatrix=matrix;
        sampledBilinear=bilinear;
        if (!changed) draft.reset();
        else if (group) draft=group->preview(s,pose,bilinear,canvas.bypassEffects);
        else draft=lift->preview(s,matrix,bilinear);
        if (preview) preview(draft ? &*draft : nullptr);
    }
    auto set=[](QDoubleSpinBox *box,double n) {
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
    const bool clipped=!timelineGroup() && !QRectF({},s.project.doc.size).contains(matrix.mapRect(bounds()));
    message->setText(timelineGroup() && changed && !draft ? "Outside the group's transform range. Try a smaller change." :
                     timelineGroup() && !matrix.isAffine() ? "Perspective will be added as an editable group effect." :
                     group && changed && !draft ? "Keep part of every artwork layer on the canvas." :
                     changed && !draft ? "No pixels would remain on the canvas." :
                     clipped ? "Pixels outside the canvas will be trimmed." : "");
    message->setVisible(!message->text().isEmpty());
    applyButton->setEnabled(draft.has_value());
    canvas.update();
}

bool LiveTransform::apply() {
    if (!matches() || !draft || handles.dragging() || held!=TransformActions::None ||
        (!timelineGroup() && !canvas.canEditPixels(canvas.rect().center()))) return false;
    QString error;
    if (!fitsStorage(*draft,error)) {
        message->setText(error);
        message->show();
        return false;
    }
    auto mask=group ? canvas.pixelSelection() :
        lift->clip.mappedSelection(s.project.doc.size,handles.pose.matrix(),sampling->currentIndex()==0);
    if (!canvas.commitPixelTransform(*draft,std::move(mask))) {
        message->setText("Could not apply the transform. Try a smaller change.");
        message->show();
        return false;
    }
    dismiss();
    return true;
}

void LiveTransform::focusSource() {
    if (!matches() || !canvas.acceptsNavigation()) return;
    const auto transform=handles.pose.matrix()*canvas.artworkTransform();
    const auto frame=transform.mapRect(bounds());
    if (frame.isEmpty()) return;
    const auto point=canvas.sceneTransform().inverted().map(frame.center());
    canvas.setViewScale(canvas.viewScale()*std::min((canvas.width()-96)/frame.width(),
                                                   (canvas.height()-96)/frame.height()));
    canvas.centerOnStage(point);
    canvas.setFocus();
}

TransformActions LiveTransform::actionBox() const {
    return handles.actions(canvas.artworkTransform(),actionViewport ? actionViewport() : canvas.rect());
}

void LiveTransform::overlay(QPainter &p,const QTransform &) const {
    if (!active()) return;
    const auto view=canvas.artworkTransform();
    if (lift && canvas.hasSelection()) {
        p.save();
        p.setTransform(handles.pose.matrix()*view);
        canvas.pixelSelection().paintOverlay(p,Qt::black,false);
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
    return handles.press(point,canvas.artworkTransform(),mods);
}

void LiveTransform::move(QPointF point,const QTransform &,Qt::KeyboardModifiers mods,bool final) {
    if (!matches()) return;
    if (held!=TransformActions::None) {
        pressing=actionBox().hit(point)==held;
        if (!final) return;
        const auto clicked=std::exchange(held,TransformActions::None);
        if (pressing && clicked==TransformActions::Cancel) dismiss();
        else if (pressing && clicked==TransformActions::Apply && applyButton->isEnabled()) apply();
        return;
    }
    handles.move(point,canvas.artworkTransform(),mods,final);
    rebuild();
}

bool LiveTransform::cancel() {
    if (held!=TransformActions::None) {
        held=TransformActions::None;
        canvas.update();
        return true;
    }
    if (!handles.cancel()) return false;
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
    handles.pose.offset+=delta*(mods.testFlag(Qt::ShiftModifier)?10:1);
    rebuild();
    return true;
}

Qt::CursorShape LiveTransform::cursorAt(QPointF point,const QTransform &) const {
    if (!active()) return Qt::ArrowCursor;
    if (!handles.dragging()) {
        const auto action=actionBox().hit(point);
        if (action==TransformActions::Cancel || (action==TransformActions::Apply && applyButton->isEnabled()))
            return Qt::PointingHandCursor;
        if (action!=TransformActions::None) return Qt::ArrowCursor;
    }
    return handles.cursorAt(point,canvas.artworkTransform());
}
} // namespace cel
