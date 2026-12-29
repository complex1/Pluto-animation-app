#include "live_puppet.h"
#include "canvas.h"
#include "puppet_render.h"
#include "puppet_keys.h"
#include "pen_value.h"
#include <QtWidgets>
#include <QFutureWatcher>
#include <QPromise>
#include <QThreadPool>
#include <algorithm>
#include <cmath>
#include <memory>
#include <numbers>

namespace cel {
namespace {
constexpr double ringRadius=23;
double bearing(QPointF p) {return std::atan2(p.y(),p.x())*180/std::numbers::pi;}
double wrapped(double angle) {return std::remainder(angle,360.0);}
bool moved(const PuppetPin &pin) {return pin.rest!=pin.position || !qFuzzyIsNull(pin.angle);}

QLabel *label(QString text={}) {
    auto *l=new QLabel(text);
    l->setTextFormat(Qt::PlainText);
    l->setStyleSheet(ui::style("color:@muted;"));
    return l;
}
}

LivePuppet::LivePuppet(Session &session,Canvas &view,QWidget *parent)
    :CanvasInspector(parent),s(session),canvas(view) {
    setObjectName("livePuppet");
    setAccessibleName("Puppet Warp");
    setMinimumWidth(280);
    auto *body=new QVBoxLayout(this);
    body->setContentsMargins(12,10,12,12);
    body->setSpacing(7);
    auto *group=body;
    auto row=[&group] {
        auto *r=new QHBoxLayout;
        r->setSpacing(5);
        group->addLayout(r);
        return r;
    };
    auto divider=[&group] {
        auto *rule=new QWidget;
        rule->setFixedHeight(1);
        rule->setStyleSheet(ui::style("background:@line;"));
        group->addWidget(rule);
    };
    auto button=[](QBoxLayout *r,QString id,QString text,QString tooltip,bool toggle=false) {
        auto *b=new QPushButton(text);
        b->setObjectName("puppet"+id);
        b->setCheckable(toggle);
        b->setAutoDefault(false);
        b->setToolTip(tooltip);
        b->setCursor(Qt::PointingHandCursor);
        b->setFocusPolicy(Qt::NoFocus);
        b->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Fixed);
        r->addWidget(b,1);
        return b;
    };
    auto icon=[](QBoxLayout *r,QString id,Glyph glyph,QString tooltip) {
        auto *b=new QPushButton;
        b->setObjectName("puppet"+id);
        iconButton(b,glyph,tooltip,27);
        b->setFocusPolicy(Qt::NoFocus);
        r->addWidget(b);
        return b;
    };
    auto *head=row();
    target=new QComboBox;
    target->setObjectName("puppetArtwork");
    target->setAccessibleName("Puppet artwork layer");
    target->setFixedHeight(26);
    target->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Fixed);
    target->setFocusPolicy(Qt::StrongFocus);
    connect(target,&QComboBox::currentIndexChanged,this,[this](int index) {
        if (!animating() || !matches() || index<0 || !chooseArtwork) return;
        if (target->model()->flags(target->model()->index(index,0))&Qt::ItemIsEnabled)
            chooseArtwork(index);
        if (target->currentIndex()!=s.target.art) {
            const QSignalBlocker guard(target);
            target->setCurrentIndex(s.target.art);
        }
    });
    head->addWidget(target,1);
    auto *fit=icon(head,"Fit",Glyph::Fit,"Fit the mesh beside the drawer");
    connect(fit,&QPushButton::clicked,this,&LivePuppet::fitMesh);
    compare=icon(head,"Original",Glyph::Eye,"Hold to compare with the original");
    showMesh=icon(head,"Mesh",Glyph::Grid,"Show or hide the mesh");
    showMesh->setCheckable(true);
    showMesh->setChecked(true);
    connect(showMesh,&QPushButton::clicked,this,[this]{canvas.update();canvas.setFocus();});
    auto *options=icon(head,"Settings",Glyph::Sliders,"Mesh shape, density and coverage");
    options->setCheckable(true);
    // The output mode must be visible before the first pin locks it in.
    auto *modes=row();
    animateMode=button(modes,"Animate","Animate","Keep pins editable on this drawing  ·  Return keys the pose",true);
    pixelsMode=button(modes,"Pixels","Pixels","Return applies the pose to pixels  ·  Esc cancels",true);
    settings=new QWidget;
    settings->setVisible(false);
    group=new QVBoxLayout(settings);
    group->setContentsMargins(0,0,0,0);
    group->setSpacing(6);
    body->addWidget(settings);
    connect(options,&QPushButton::toggled,settings,&QWidget::setVisible);
    for (auto *b:{animateMode,pixelsMode}) connect(b,&QPushButton::clicked,this,[this,b] {
        if (!matches() || drag || !state.pins.isEmpty() || animated==(b==animateMode)) {
            syncMode();
            return;
        }
        animated=b==animateMode;
        before.clear();
        after.clear();
        render();
        if (modeChanged) modeChanged();
        canvas.setFocus();
    });
    auto *scope=row();
    selectedArea=button(scope,"Selection","Selection","Warp only selected pixels",true);
    whole=button(scope,"Layer","Whole layer","Warp all pixels on this artwork layer",true);
    // Keep the destructive reset within settings.
    reset=icon(scope,"Reset",Glyph::Reset,"Remove all pins and reset the pose");
    for (auto *b:{selectedArea,whole}) connect(b,&QPushButton::clicked,this,[this,b] {
        auto next=state;
        if (next.selection!=(b==selectedArea)) {
            next.selection=!next.selection;
            next.pins.clear();
            next.selected.clear();
            setParameters(std::move(next));
        } else updateControls();
    });
    divider();
    auto *grid=row();
    triangles=button(grid,"Triangles","Triangles","Staggered triangular mesh",true);
    rectangles=button(grid,"Rectangles","Rectangles","Rectangular mesh",true);
    for (auto *b:{triangles,rectangles}) connect(b,&QPushButton::clicked,this,[this,b] {
        auto next=state;
        next.grid=b==triangles?PuppetGrid::Triangles:PuppetGrid::Rectangles;
        setParameters(std::move(next));
    });
    auto field=[&](QString title,int low,int high,QString suffix) {
        auto *r=row();
        auto *slide=new QSlider(Qt::Horizontal);
        slide->setRange(low,high);
        slide->setTracking(false);
        slide->setAccessibleName(title);
        slide->setObjectName("puppet"+title+"Slider");
        slide->setFocusPolicy(Qt::NoFocus);
        auto *n=new QSpinBox;
        n->setObjectName("puppet"+title);
        n->setAccessibleName(title);
        n->setButtonSymbols(QAbstractSpinBox::NoButtons);
        n->setKeyboardTracking(false);
        n->setAlignment(Qt::AlignCenter);
        n->setRange(low,high);
        n->setSuffix(suffix);
        n->installEventFilter(this);
        r->addWidget(penRow(title,n,slide));
        connect(slide,&QSlider::valueChanged,n,&QSpinBox::setValue);
        connect(n,&QSpinBox::valueChanged,slide,&QSlider::setValue);
        connect(slide,&QSlider::sliderReleased,this,[this]{canvas.setFocus();});
        return n;
    };
    density=field("Density",4,48,{});
    expansion=field("Expansion",0,64," px");
    for (auto *n:{density,expansion}) connect(n,&QSpinBox::valueChanged,this,[this]{
        auto next=state;
        next.density=density->value();
        next.expansion=expansion->value();
        setParameters(std::move(next));
    });
    group=body;
    divider();
    auto *pins=pixelPins=row();
    pinCount=label();
    pinCount->setObjectName("puppetPinCount");
    pins->addWidget(pinCount,1);
    pinActions=new QWidget;
    pinActions->setFixedSize(122,30);
    pins->addWidget(pinActions);
    auto *tools=new QHBoxLayout(pinActions);
    tools->setContentsMargins(0,0,0,0);
    tools->setSpacing(5);
    selectPins=button(tools,"Select","Select","Tap pins to toggle. Tap empty space to clear. Done keeps the selection.",true);
    selectPins->setSizePolicy(QSizePolicy::Fixed,QSizePolicy::Fixed);
    selectPins->setFixedSize(58,30);
    selectPins->setStyleSheet("padding:0;");
    connect(selectPins,&QPushButton::toggled,this,[this](bool on){
        selectPins->setText(on?"Done":"Select");
        canvas.update();
    });
    resetPin=icon(tools,"RestorePin",Glyph::Back,"Restore selected pins to their original positions");
    remove=icon(tools,"Delete",Glyph::Trash,"Delete selected pins  ·  Backspace");
    connect(remove,&QPushButton::clicked,this,&LivePuppet::removeSelected);
    connect(resetPin,&QPushButton::clicked,this,[this]{
        auto old=state;
        for (int i:std::as_const(state.selected)) {
            auto &pin=state.pins[i];
            pin.position=pin.rest;
            pin.angle=0;
        }
        record(std::move(old));
        pose();
        canvas.setFocus();
    });
    pixelRotation=new QWidget;
    body->addWidget(pixelRotation);
    auto *rotation=new QHBoxLayout(pixelRotation);
    rotation->setContentsMargins(0,0,0,0);
    rotation->addWidget(label("Rotation"));
    rotation->addStretch();
    angle=new QDoubleSpinBox;
    angle->setObjectName("puppetAngle");
    angle->setAccessibleName("Pin rotation");
    angle->setSuffix("°");
    angle->setRange(-180,180);
    angle->setDecimals(1);
    angle->setKeyboardTracking(false);
    angle->setFixedSize(102,27);
    angle->installEventFilter(this);
    penValue(angle);
    rotation->addWidget(angle);
    connect(angle,&QDoubleSpinBox::valueChanged,this,&LivePuppet::rotatePin);
    connect(reset,&QPushButton::clicked,this,[this]{
        auto next=state;
        next.pins.clear();
        next.selected.clear();
        setParameters(std::move(next));
    });
    connect(compare,&QPushButton::pressed,this,[this]{
        if (!matches()) return;
        comparing=true;
        if (animated) display(s.artwork()->pixels);
        else if (preview) preview(nullptr);
        canvas.update();
    });
    connect(compare,&QPushButton::released,this,[this]{
        comparing=false;
        render();
        canvas.setFocus();
    });
    keys=new PuppetKeys(this);
    for (auto *box:keys->findChildren<QDoubleSpinBox *>()) box->installEventFilter(this);
    keys->seek=[this](int frame){if (seek && !drag) seek(frame);};
    animatedPins=keys->findChild<QHBoxLayout *>("puppetPinRow");
    keys->propertySelected=[this](int){if (focusChanged) focusChanged();};
    keys->pinSelected=[this](int pin) {
        focusProperty(pin,keys->property());
        canvas.setFocus();
    };
    keys->autoKeyChanged=[this](bool on){if (autoKeyChanged) autoKeyChanged(on);};
    keys->keyAll=[this]{keyPose();};
    keys->valueChanged=[this](int channel,double value) {
        const int index=state.single();
        if (!animating() || !matches() || drag || index<0) return;
        auto old=state;
        auto &pin=state.pins[index];
        if (channel==PositionX) pin.position.setX(value);
        else if (channel==PositionY) pin.position.setY(value);
        else pin.angle=value;
        record(std::move(old));
        pose();
    };
    keys->preview=[this](const PuppetAnimation &next) {
        if (!animated || !matches() || drag || comparing) return;
        auto pins=puppetPose(next,s.target.frame);
        if (!posePuppet(surface,pins)) return;
        curveDraft=true;
        state.pins=std::move(pins);
        if (state.single()>=0) keys->showPose(state.pins.at(state.single()));
        auto doc=s.project.doc;
        auto &row=doc.layers[s.target.row];
        row.drawings[row.indexAt(s.target.frame)].artwork[s.target.art].puppet=next;
        if (preview) preview(&doc);
        canvas.update();
    };
    keys->changed=[this](PuppetAnimation next){
        if (!animated || !matches() || drag) return;
        const bool temporary=std::exchange(curveDraft,false);
        if (!saveAnimation(std::move(next)) && temporary) updateAnimation();
    };
    body->addWidget(keys);
    message=label();
    message->setWordWrap(true);
    message->setObjectName("puppetStatus");
    message->setStyleSheet(ui::style("font-size:11px;color:@muted;"));
    body->addWidget(message);
    body->addStretch();
    auto *actions=row();
    discard=button(actions,"Cancel","Cancel","Discard the warp  ·  Esc");
    applyButton=button(actions,"Apply","Apply","Apply the warp  ·  Return");
    applyButton->setStyleSheet(ui::style(
        "QPushButton:enabled{color:@well;background:@accent;font-weight:600;}"
        "QPushButton:hover:enabled{background:#B2D3F6;}"));
    connect(discard,&QPushButton::clicked,this,&LivePuppet::dismiss);
    connect(applyButton,&QPushButton::clicked,this,&LivePuppet::apply);
    renderTimer.setSingleShot(true);
    renderTimer.setInterval(12);
    connect(&renderTimer,&QTimer::timeout,this,&LivePuppet::previewDrag);
}

LivePuppet::Source LivePuppet::current() const {
    const auto *drawing=s.drawing();
    return {s.version,s.project.doc.activeScene,s.row().id,drawing?drawing->id:-1,
            s.target.art,s.target.frame,canvas.selectionMask().cacheKey(),canvas.restArtwork};
}

bool LivePuppet::matches() const {
    return active() && source==current() && !canvas.playing && !canvas.cameraPreview &&
           s.artwork() && s.blocked().isEmpty();
}

bool LivePuppet::open() {
    canvas.finish();
    closeTool();
    animated=true;
    selectionDrawing=s.drawing()?s.drawing()->id:-1;
    selectionArtwork=s.target.art;
    if (!bind()) return false;
    canvas.setFocus();
    return true;
}

void LivePuppet::closeTool() {
    if (!active() && coverage.isNull()) return;
    selectPins->setChecked(false);
    ++generation;
    queued=false;
    renderTimer.stop();
    lift.reset();
    drag.reset();
    before.clear();
    after.clear();
    coverage={};
    surface={};
    animation={};
    keys->sync({}, {},0,0,1,false);
    held=TransformActions::None;
    curveDraft=comparing=valid=false;
    if (preview) preview(nullptr);
}

void LivePuppet::dismiss() {
    closeTool();
    if (closeRequested) closeRequested();
}

void LivePuppet::sync() {
    if (!active()) return;
    if (!animated) {if (!matches()) dismiss();return;}
    if (canvas.playing) {
        // The compositor samples the document while playing. No draft,
        // mesh rebuilding or storage writes are needed on a playback tick.
        updateControls();
        return;
    }
    const auto now=current();
    if (!s.artwork() || !s.blocked().isEmpty() || canvas.cameraPreview ||
        now.scene!=source.scene) {dismiss();return;}
    const bool same=now.layer==source.layer && now.drawing==source.drawing && now.art==source.art;
    if (!committing && (!same || now.version!=source.version || now.mask!=source.mask ||
                        now.rest!=source.rest)) {
        if (!bind(same)) dismiss();
        return;
    }
    if (now.frame!=source.frame || committing) {
        source=now;
        updateAnimation();
    } else updateControls();
}

// Never resample a preview. Even after many edits the mesh maps to one lift
// of the original drawing. A mask can include blank areas between ink strokes.
bool LivePuppet::rebuild(State next) {
    auto input=lift;
    auto alpha=coverage;
    if (!input || state.selection!=next.selection) {
        auto selection=next.selection?canvas.pixelSelection():PixelSelection{};
        if (next.selection && animated && !animation.mask.isNull())
            selection=PixelSelection{{},animation.mask};
        input=PixelLift::from(s,selection);
        if (!input) return false;
        const auto &clip=input->clip;
        alpha=next.selection?clip.selection.mask.copy(clip.bounds.adjusted(-1,-1,1,1)):clip.pixels;
        if (alpha.isNull()) return false;
    }
    const auto origin=input->clip.bounds.topLeft()-QPoint(1,1);
    auto nextSurface=animated ?
        solveAnimatedPuppet(alpha,origin,next.grid,next.density,next.expansion,next.pins) :
        solvePuppet(alpha,origin,next.grid,next.density,next.expansion,next.pins,next.basis);
    if (nextSurface.mesh.triangles.isEmpty()) return false;
    state=std::move(next);
    surface=std::move(nextSurface);
    lift=std::move(input);
    coverage=std::move(alpha);
    return true;
}

void LivePuppet::setParameters(State next) {
    if (!matches() || drag) return;
    if (next.grid==state.grid && next.density==state.density && next.expansion==state.expansion &&
        next.selection==state.selection && next.pins==state.pins) {updateControls();return;}
    next.basis={};
    auto old=state;
    if (rebuild(std::move(next))) {
        record(std::move(old));
        render();
    } else {
        updateControls();
        message->setText("Keep the pins inside the mesh or increase Expansion.");
    }
    canvas.setFocus();
}

void LivePuppet::record(State original) {
    if (original.pins==state.pins && original.grid==state.grid && original.density==state.density &&
        original.expansion==state.expansion && original.selection==state.selection) return;
    if (animated) {recordKeys();return;}
    before.append(std::move(original));
    if (before.size()>100) before.removeFirst();
    after.clear();
    if (historyChanged) historyChanged();
}

void LivePuppet::history(bool back) {
    if (!matches()) return;
    if (drag) {canvas.cancelInspectorGesture();return;}
    auto &from=back?before:after;
    auto &to=back?after:before;
    auto old=state;
    if (from.isEmpty() || !rebuild(from.last())) return;
    from.removeLast();
    to.append(std::move(old));
    render();
    if (historyChanged) historyChanged();
    canvas.setFocus();
}

void LivePuppet::updateControls() {
    if (!active()) return;
    syncMode();
    selectedArea->setChecked(state.selection);
    whole->setChecked(!state.selection);
    triangles->setChecked(state.grid==PuppetGrid::Triangles);
    rectangles->setChecked(state.grid==PuppetGrid::Rectangles);
    const auto setNumber=[this](QSpinBox *field,int value) {
        const QSignalBlocker guard(field);
        field->setValue(value);
        auto *slider=findChild<QSlider *>(field->objectName()+"Slider");
        const QSignalBlocker block(slider);
        slider->setValue(value);
    };
    setNumber(density,state.density);
    setNumber(expansion,state.expansion);
    selectPins->setEnabled(!canvas.playing && !state.pins.isEmpty());
    if (!selectPins->isEnabled()) selectPins->setChecked(false);
    pinCount->setText(state.pins.size()==1 ? "1 pin" : QString("%1 pins").arg(state.pins.size()));
    const int index=state.single();
    const QSignalBlocker block(angle);
    angle->setEnabled(!animated && index>=0 && !canvas.playing);
    if (!animated) angle->setValue(index>=0?state.pins[index].angle:0);
    remove->setEnabled(!canvas.playing && !state.selected.isEmpty());
    resetPin->setEnabled(!canvas.playing && std::any_of(state.selected.cbegin(),state.selected.cend(),
        [this](int i){return moved(state.pins[i]);}));
    reset->setEnabled(!canvas.playing && !state.pins.isEmpty());
    compare->setEnabled(!canvas.playing && valid);
    applyButton->setEnabled(valid);
}

void LivePuppet::pose(bool defer) {
    if (!matches()) return;
    if (!posePuppet(surface,state.pins)) {
        valid=false;
        ++generation;
        queued=false;
        renderTimer.stop();
        updateControls();
        message->setText("Try a smaller change.");
        if (preview) preview(nullptr);
        return;
    }
    if (!defer) render();
    else if (busy) queued=true;
    else if (!renderTimer.isActive()) renderTimer.start();
    canvas.update();
}

// The worker owns only immutable snapshots. Keep at most one raster pass in
// flight and coalesce faster mouse/tablet updates to the latest pin pose.
// Release, Undo or a different drawing invalidates every older preview.
void LivePuppet::previewDrag() {
    if (!drag || !matches() || comparing) return;
    if (qint64(coverage.width())*coverage.height()<250000 ||
        surface.posed==surface.mesh.vertices) {render();return;}
    if (busy) {queued=true;return;}
    busy=true;
    queued=false;
    using Result=std::optional<PuppetResult>;
    auto *watch=new QFutureWatcher<Result>(this);
    connect(watch,&QFutureWatcher<Result>::finished,this,[this,watch,epoch=generation]{
        watch->deleteLater();
        busy=false;
        if (!drag || !matches() || comparing) return;
        if (epoch==generation) {
            auto result=watch->result();
            if (result) display(std::move(result->pixels));
        }
        if (queued) previewDrag();
    });
    auto job=std::make_shared<QPromise<Result>>();
    watch->setFuture(job->future());
    QThreadPool::globalInstance()->start([job,input=*lift,live=animated,
                                         mesh=surface.mesh,posed=surface.posed] {
        job->start();
        job->addResult(renderPuppet(input,mesh,posed,false,live));
        job->finish();
    });
}

void LivePuppet::display(Surface pixels) {
    if (!preview) return;
    auto next=s.project.doc;
    auto &row=next.layers[s.target.row];
    auto &art=row.drawings[row.indexAt(s.target.frame)].artwork[s.target.art];
    art.puppet.reset(); // Temporary pixels already contain the deformation.
    art.pixels=std::move(pixels);
    preview(&next);
}

void LivePuppet::render() {
    ++generation;
    queued=false;
    renderTimer.stop();
    if (!matches() || comparing) return;
    const bool changed=std::any_of(state.pins.cbegin(),state.pins.cend(),moved);
    if (animated && !drag) {
        valid=changed;
        if (preview) preview(nullptr);
        updateControls();
        if (state.pins.isEmpty()) message->setText("Add pins, move the playhead, then drag a pin.");
        else if (end-begin==1) message->setText("Extend this drawing to animate across more frames.");
        else message->clear();
        canvas.update();
        return;
    }
    auto result=(animated || changed)?renderPuppet(*lift,surface.mesh,surface.posed,false,animated):std::nullopt;
    valid=result.has_value();
    if (result) display(std::move(result->pixels));
    else if (preview) preview(nullptr);
    updateControls();
    if (changed && !valid) message->setText("Keep part of the artwork on the canvas.");
    else if (result && result->clipped) message->setText("Pixels outside the canvas will be trimmed.");
    else if (state.pins.isEmpty()) message->setText("Click to pin a joint. Add another pin and drag it to bend.");
    else if (state.pins.size()==1) message->setText("Add a second pin to hold the first one in place.");
    else message->setText("Drag the outer grip to rotate. Use Select to pick several pins.");
    canvas.update();
}

bool LivePuppet::apply() {
    if (animated || !valid || !matches() || drag || held!=TransformActions::None || comparing ||
        !canvas.canEditPixels(canvas.rect().center())) return false;
    auto result=renderPuppet(*lift,surface.mesh,surface.posed,state.selection);
    if (!result) return false;
    auto next=s.project.doc;
    auto &row=next.layers[s.target.row];
    row.drawings[row.indexAt(s.target.frame)].artwork[s.target.art].pixels=std::move(result->pixels);
    QString error;
    if (!fitsStorage(next,error)) {message->setText(error);return false;}
    if (!canvas.commitPixelTransform(std::move(next),state.selection?std::move(result->selection):canvas.pixelSelection())) {
        message->setText("Could not apply the warp.");
        return false;
    }
    dismiss();
    return true;
}

void LivePuppet::removeSelected() {
    if (!matches() || drag || state.selected.isEmpty()) return;
    auto next=state;
    for (int i=next.pins.size()-1;i>=0;--i)
        if (next.selected.contains(i)) next.pins.removeAt(i);
    next.selected.clear();
    setParameters(std::move(next));
}

void LivePuppet::rotatePin(double value) {
    const int index=state.single();
    if (index<0 || !matches() || drag) return;
    auto old=state;
    state.pins[index].angle=value;
    record(std::move(old));
    pose();
}

void LivePuppet::fitMesh() {
    if (!matches() || !canvas.acceptsNavigation()) return;
    const auto area=(actionViewport?actionViewport():canvas.rect()).adjusted(22,24,-22,-62);
    const auto bounds=canvas.artworkTransform().map(QPolygonF(surface.posed)).boundingRect();
    if (bounds.isEmpty() || area.isEmpty()) return;
    const auto center=canvas.sceneTransform().inverted().map(bounds.center());
    canvas.setViewScale(canvas.viewScale()*std::min(area.width()/bounds.width(),area.height()/bounds.height()));
    const auto scene=canvas.sceneTransform();
    const auto delta=QRectF(canvas.rect()).center()-QRectF(area).center();
    canvas.centerOnStage(scene.inverted().map(scene.map(center)+delta));
    canvas.setFocus();
}

int LivePuppet::pinAt(QPointF point) const {
    const auto view=canvas.artworkTransform();
    double best=12.;
    int index=-1;
    for (int i=0;i<state.pins.size();++i) {
        const double distance=QLineF(view.map(state.pins[i].position),point).length();
        if (distance<=best) {index=i;best=distance;}
    }
    return index;
}

QPointF LivePuppet::rotationGrip() const {
    const int i=state.single();
    if (i<0) return {};
    const auto view=canvas.artworkTransform();
    const auto &pin=state.pins.at(i);
    const auto center=view.map(pin.position);
    const double angle=(pin.angle-90)*std::numbers::pi/180.;
    const auto tick=view.map(pin.position+QPointF(std::cos(angle),std::sin(angle)))-center;
    QLineF ray(center,center+tick);
    ray.setLength(ringRadius);
    // Keep the rotation target away from other pins and the drawer, even
    // when several pins are much closer than the diameter of the ring.
    const auto area=(actionViewport?actionViewport():canvas.rect()).adjusted(9,9,-9,-9);
    const auto start=ray.angle();
    for (int k=0;k<12;++k) {
        ray.setAngle(start+30.*(k%2 ? (k+1)/2 : -k/2));
        if (!area.contains(ray.p2().toPoint())) continue;
        if (std::none_of(state.pins.cbegin(),state.pins.cend(),[&](const PuppetPin &other) {
            return QLineF(view.map(other.position),ray.p2()).length()<21.;
        })) return ray.p2();
    }
    ray.setAngle(start);
    return ray.p2();
}

bool LivePuppet::onRing(QPointF point) const {
    const int i=state.single();
    if (i<0 || selectPins->isChecked()) return false;
    const auto center=canvas.artworkTransform().map(state.pins.at(i).position);
    return std::abs(QLineF(center,point).length()-ringRadius)<=4. || QLineF(rotationGrip(),point).length()<=10.;
}

TransformActions LivePuppet::actionBox() const {
    const auto view=canvas.artworkTransform();
    const auto box=QPolygonF(view.map(QPolygonF(surface.posed)).boundingRect());
    const auto viewport=actionViewport?actionViewport():canvas.rect();
    const auto base=box.boundingRect().bottomLeft();
    TransformActions actions(box,base,base,viewport);
    // A clipped mesh can extend below the screen. Keep every pin reachable.
    for (int pass=0;pass<2;++pass) {
        const auto area=actions.panel.adjusted(-11,-11,11,11);
        const bool overlap=std::any_of(state.pins.cbegin(),state.pins.cend(),
            [&](const PuppetPin &pin){return area.contains(view.map(pin.position));});
        if (!overlap) break;
        const auto to=pass ? viewport.topRight()-QPointF(actions.panel.width()+6,-6) :
                             viewport.topLeft()+QPointF(6,6);
        const QPointF delta=to-actions.panel.topLeft();
        actions.panel.translate(delta);
        actions.cancel.translate(delta);
        actions.apply.translate(delta);
    }
    return actions;
}

void LivePuppet::overlay(QPainter &p,const QTransform &) const {
    if (!active() || comparing) return;
    const auto view=canvas.artworkTransform();
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    if (showMesh->isChecked()) {
        QVector<QLineF> lines;
        lines.reserve(surface.edges.size());
        for (const auto &[i,j]:surface.edges)
            lines.append(QLineF(view.map(surface.posed[i]),view.map(surface.posed[j])));
        p.setPen(QPen(QColor(10,22,37,98),1.65));
        p.drawLines(lines);
        p.setPen(QPen(QColor(185,224,255,167),.8));
        p.drawLines(lines);
    }
    for (int i=0;i<state.pins.size();++i) {
        const auto &pin=state.pins[i];
        const QPointF center=view.map(pin.position);
        const bool selected=state.selected.contains(i);
        const QColor color(selected?ui::playhead:ui::text);
        if (i==state.single() && !selectPins->isChecked()) {
            p.setBrush(Qt::NoBrush);
            p.setPen(QPen(QColor(22,27,32,175),3.5));
            p.drawEllipse(center,ringRadius,ringRadius);
            p.setPen(QPen(color,1.6));
            p.drawEllipse(center,ringRadius,ringRadius);
            p.setPen(QPen(QColor(ui::well),1.5));
            p.setBrush(color);
            p.drawEllipse(rotationGrip(),7.,7.);
        }
        p.setBrush(color);
        p.setPen(QPen(QColor(ui::well),1.8));
        p.drawEllipse(center,7.,7.);
        p.setBrush(QColor(ui::well));
        p.setPen(Qt::NoPen);
        p.drawEllipse(center,2.6,2.6);
    }
    const int index=state.single();
    if (index>=0 && !canvas.playing) {
        QString text=QString("Pin %1").arg(index+1);
        if (animated && index<animation.pins.size()) {
            const auto &track=animation.pins.at(index);
            text+=track.x.keys.contains(s.target.frame)?"   X ◆":"   X ◇";
            text+=track.y.keys.contains(s.target.frame)?"   Y ◆":"   Y ◇";
            text+=track.rotation.keys.contains(s.target.frame)?"   R ◆":"   R ◇";
        }
        const auto area=(actionViewport?actionViewport():canvas.rect()).adjusted(4,4,-4,-4);
        const auto at=view.map(state.pins.at(index).position).toPoint();
        const int width=p.fontMetrics().horizontalAdvance(text)+16;
        if (area.contains(at) && width<=area.width()) {
            QRect tag(0,0,width,24);
            tag.moveLeft(std::clamp(at.x()-width/2,area.left(),area.right()-width+1));
            tag.moveTop(at.y()+60<=area.bottom()?at.y()+36:at.y()-60);
            p.setBrush(ui::alpha(QColor(ui::well),220));
            p.drawRoundedRect(tag,5,5);
            p.setPen(QColor(ui::text));
            p.drawText(tag,Qt::AlignCenter,text);
        }
    }
    p.restore();
    if (!animated) actionBox().paint(p,valid,pressing?held:TransformActions::None);
}

bool LivePuppet::press(QPointF point,const QTransform &,Qt::KeyboardModifiers mods) {
    if (!matches() || comparing || drag || !canvas.canEditPixels(point,animated)) return false;
    if (animated && canvasPressed) canvasPressed();
    canvas.setFocus();
    int index=pinAt(point);
    const bool rotate=index<0 && onRing(point);
    if (!animated && index<0 && !rotate) {
        held=actionBox().hit(point);
        if (held!=TransformActions::None) {pressing=true;return true;}
    }
    if (selectPins->isChecked()) {
        if (index<0) state.selected.clear();
        else if (!state.selected.remove(index)) state.selected.insert(index);
        updateControls();
        canvas.update();
        return true;
    }
    if (index>=0 && mods.testFlag(Qt::AltModifier)) {
        state.selected={index};
        removeSelected();
        return true;
    }
    const auto at=canvas.artworkTransform().inverted().map(point);
    auto original=state;
    const bool add=index<0 && !rotate;
    if (rotate) index=state.single();
    else if (add) {
        const auto rest=puppetRestAt(surface,at);
        if (!rest) {
            state.selected.clear();
            updateControls();
            message->setText("Place a pin inside the mesh. Increase Expansion to reach an edge.");
            return true;
        }
        if (state.pins.size()>=MaxPuppetPins) {
            message->setText(QString("Use up to %1 pins. Remove a pin to add another.").arg(MaxPuppetPins));
            return true;
        }
        State next=state;
        index=next.pins.size();
        next.pins.append({*rest,surface.posed==surface.mesh.vertices?*rest:at,0});
        if (!animated) next.basis=puppetBasis(surface,next.pins);
        if (!mods.testFlag(Qt::ShiftModifier)) next.selected.clear();
        next.selected.insert(index);
        if (!rebuild(std::move(next))) {
            message->setText("Try a point farther from the existing pins.");
            return true;
        }
        render();
    } else if (mods.testFlag(Qt::ShiftModifier)) {
        if (state.selected.remove(index)) {updateControls();return true;}
        state.selected.insert(index);
    } else if (!state.selected.contains(index)) state.selected={index};
    if (animated && rotate) keys->setProperty(Rotation);
    drag=Gesture{std::move(original),at,index,rotate,add};
    updateControls();
    return true;
}

void LivePuppet::move(QPointF point,const QTransform &,Qt::KeyboardModifiers mods,bool final) {
    if (!matches()) return;
    if (held!=TransformActions::None) {
        pressing=actionBox().hit(point)==held;
        if (!final) return;
        const auto action=std::exchange(held,TransformActions::None);
        if (pressing && action==TransformActions::Cancel) dismiss();
        else if (pressing && action==TransformActions::Apply) apply();
        return;
    }
    if (!drag) return;
    const auto &g=*drag;
    if (!g.added && !g.rotate && QLineF(canvas.artworkTransform().map(g.start),point).length()<2.)
        point=canvas.artworkTransform().map(g.start);
    const auto at=canvas.artworkTransform().inverted().map(point);
    if (g.rotate) {
        const auto &start=g.original.pins[g.index];
        const auto v=at-start.position;
        if (v.manhattanLength()>1.e-6) {
            double degrees=start.angle+bearing(v)-bearing(g.start-start.position);
            if (animated) {
                const double current=state.pins[g.index].angle;
                degrees=current+wrapped(degrees-current);
            }
            if (mods.testFlag(Qt::ShiftModifier)) degrees=std::round(degrees/15.)*15.;
            state.pins[g.index].angle=animated?std::clamp(degrees,-36000.,36000.):wrapped(degrees);
        }
    } else {
        for (int i:std::as_const(state.selected)) {
            const auto start=g.added && i==g.index?g.start:g.original.pins[i].position;
            state.pins[i].position=start+(at-g.start);
        }
    }
    if (animated && !final && state.single()>=0) keys->showPose(state.pins.at(state.single()));
    if (final) {
        if (animated && !g.rotate && (at-g.start).manhattanLength()>1.e-6)
            keys->setProperty(std::abs(at.y()-g.start.y())>std::abs(at.x()-g.start.x())?PositionY:PositionX);
        auto old=std::move(drag->original);
        drag.reset();
        record(std::move(old));
    }
    pose(!final);
}

bool LivePuppet::cancel() {
    if (animated && active() && (keys->cancelPreview() || curveDraft)) {
        curveDraft=false;
        if (matches()) updateAnimation();
        return true;
    }
    if (held!=TransformActions::None) {
        held=TransformActions::None;
        canvas.update();
        return true;
    }
    if (!drag) return false;
    auto old=std::move(drag->original);
    drag.reset();
    if (matches() && rebuild(std::move(old))) render();
    return true;
}

bool LivePuppet::keyPress(int key,Qt::KeyboardModifiers mods) {
    if (!matches() || (mods & (Qt::ControlModifier|Qt::AltModifier|Qt::MetaModifier))) return false;
    if (key==Qt::Key_Escape) {
        if (!cancel()) dismiss();
        return true;
    }
    if (key==Qt::Key_Return || key==Qt::Key_Enter) {if (animated) keyPose();else apply();return true;}
    if (drag || held!=TransformActions::None) return false;
    if (key==Qt::Key_Delete || key==Qt::Key_Backspace) {removeSelected();return true;}
    QPoint delta;
    switch (key) {
    case Qt::Key_Left: delta={-1,0};break;
    case Qt::Key_Right: delta={1,0};break;
    case Qt::Key_Up: delta={0,-1};break;
    case Qt::Key_Down: delta={0,1};break;
    default: return false;
    }
    if (state.selected.isEmpty()) return true;
    auto old=state;
    for (int i:std::as_const(state.selected))
        state.pins[i].position+=delta*(mods.testFlag(Qt::ShiftModifier)?10:1);
    record(std::move(old));
    pose();
    return true;
}

Qt::CursorShape LivePuppet::cursorAt(QPointF point,const QTransform &) const {
    if (!active()) return Qt::ArrowCursor;
    if (drag) return Qt::ClosedHandCursor;
    if (pinAt(point)>=0 || onRing(point)) return Qt::OpenHandCursor;
    if (!animated && actionBox().hit(point)!=TransformActions::None) return Qt::PointingHandCursor;
    return Qt::CrossCursor;
}

bool LivePuppet::eventFilter(QObject *object,QEvent *event) {
    if (event->type()==QEvent::ShortcutOverride || event->type()==QEvent::KeyPress) {
        const auto *press=static_cast<QKeyEvent *>(event);
        if (press->key()==Qt::Key_Escape || press->key()==Qt::Key_Return || press->key()==Qt::Key_Enter) {
            event->accept();
            if (event->type()==QEvent::KeyPress && !press->isAutoRepeat()) {
                auto *box=static_cast<QAbstractSpinBox *>(object);
                if (press->key()==Qt::Key_Escape) {
                    if (auto *n=qobject_cast<QDoubleSpinBox *>(box)) n->setValue(n->value());
                    else {
                        auto *integer=static_cast<QSpinBox *>(box);
                        integer->setValue(integer->value());
                    }
                } else box->interpretText();
                canvas.setFocus();
            }
            return true;
        }
    }
    return CanvasInspector::eventFilter(object,event);
}
}
