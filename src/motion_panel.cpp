#include "motion_panel.h"
#include "pen_value.h"
#include "key_intent.h"
#include "ui_theme.h"
#include "curve_editor.h"
#include "inline_curve.h"
#include "workspace_icons.h"
#include <QtWidgets>
#include <algorithm>

namespace cel {
namespace {
QPushButton *button(QString text, QString help) {
    auto *b = new QPushButton(text);
    b->setToolTip(help);
    b->setAccessibleName(help);
    b->setFocusPolicy(Qt::TabFocus);
    b->setCursor(Qt::PointingHandCursor);
    return b;
}
QLabel *heading(QString label) {
    auto *text = new QLabel(label);
    text->setStyleSheet(ui::style("color:@muted;font-weight:600;font-size:11px;"));
    return text;
}
}
MotionPanel::MotionPanel(Session &session) : s(session) {
    auto *side = new QVBoxLayout(this);
    side->setContentsMargins(13,8,13,10);
    side->setSpacing(3);
    auto *title = new QHBoxLayout;
    kind = heading("LAYER MOTION");
    title->addWidget(kind);
    title->addStretch();
    mini=button("","Show or hide live camera output");
    mini->setObjectName("cameraMini");
    iconButton(mini,Glyph::Preview,{},24);
    mini->setCheckable(true);
    title->addWidget(mini);
    state = heading("");
    title->addWidget(state);
    side->addLayout(title);
    framing=new QLabel;
    framing->setFixedHeight(112);
    framing->setAlignment(Qt::AlignCenter);
    framing->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Fixed);
    framing->setStyleSheet(ui::style("background:@well;border-radius:4px;"));
    framing->setAccessibleName("Live camera output");
    side->addWidget(framing);
    connect(mini,&QPushButton::toggled,this,&MotionPanel::updateImage);
    rows = new QComboBox;
    rows->setAccessibleName("Animation target");
    rows->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    rows->setFocusPolicy(Qt::NoFocus);
    side->addWidget(rows);
    connect(rows,&QComboBox::activated,this,[this](int i){ if (chooseRow) chooseRow(rows->itemData(i).toInt()); });
    parentLink=button("Parent   ·   Stage","Transform parent");
    parentLink->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Fixed);
    parentLink->setStyleSheet(ui::style("text-align:left;color:@muted;"));
    side->addWidget(parentLink);
    connect(parentLink,&QPushButton::clicked,this,[this]{
        if (prepare) prepare();
        if (editParent) editParent();
    });
    auto *keys = new QHBoxLayout;
    autoKey = button("Auto key","Add a key on every changed property");
    autoKey->setStyleSheet(ui::style("QPushButton:checked{background:@selected;color:@onSelected;border:1px solid @edge;}"));
    anchor = button("Anchor first","Preserve the original value at frame 1 on the first automatic edit");
    for (auto *b : {autoKey,anchor}) {
        b->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Fixed);
        b->setCheckable(true);
        b->setChecked(true);
        keys->addWidget(b,1);
        connect(b,&QPushButton::toggled,this,[this]{
            anchor->setEnabled(autoKey->isChecked());
            if (options) options(autoKey->isChecked(), anchor->isChecked());
            sync();
        });
    }
    side->addLayout(keys);
    auto *locks=new QHBoxLayout;
    locks->setSpacing(3);
    side->addLayout(locks);
    auto *axes=new QButtonGroup(this);
    for (const auto &axis:QStringList{"Free","X","Y"}) {
        auto *b=button(axis,axis=="Free"?"Move on both axes":"Move along "+axis+" only");
        b->setObjectName("motionAxis"+axis);
        b->setCheckable(true);
        b->setFixedHeight(36);
        b->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Fixed);
        axes->addButton(b,int(axes->buttons().size()));
        locks->addWidget(b,1);
    }
    axes->button(0)->setChecked(true);
    auto *snap=button("Snap","Constrain movement, snap rotation and path handles to 15°, scale to 5% and pivot to pixels");
    snap->setObjectName("motionSnap");
    snap->setIcon(workspaceIcon(Glyph::Magnet));
    snap->setCheckable(true);
    snap->setFixedHeight(36);
    locks->addWidget(snap);
    auto updateConstraints=[this,axes,snap]{
        if (constraints) constraints(axes->checkedId(),snap->isChecked());
    };
    connect(axes,&QButtonGroup::idClicked,this,updateConstraints);
    connect(snap,&QPushButton::toggled,this,updateConstraints);
    auto *fields = new QGridLayout;
    fields->setSpacing(3);
    fields->setColumnStretch(1,1);
    for (int i=0;i<ChannelCount;++i) {
        auto *label = labels[i] = button(channelName(i),"Select "+channelName(i));
        label->setStyleSheet(ui::style("QPushButton{background:transparent;text-align:left;padding:2px 4px;color:@muted;}"
                             "QPushButton:checked{color:@onSelected;background:@selected;}"));
        label->setCheckable(true);
        label->setFixedWidth(83);
        fields->addWidget(label,i,0);
        auto *field = values[i] = new QDoubleSpinBox;
        field->setObjectName("motionChannel"+QString::number(i));
        field->setRange(channelMin(i),channelMax(i));
        field->setKeyboardTracking(false);
        field->setSuffix(i==Rotation ? "°" : i==ScaleX || i==ScaleY || i==Opacity ? " %" : " px");
        field->setDecimals(2);
        field->setAccessibleName(channelName(i));
        field->setMinimumWidth(106);
        field->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Fixed);
        if (i==PivotX || i==PivotY) field->setToolTip("Pivot offset from canvas center");
        if (i==Opacity) field->setToolTip("Effective layer opacity. Animated edits write at the playhead.");
        field->installEventFilter(this);
        field->setButtonSymbols(QAbstractSpinBox::NoButtons);
        field->setFixedHeight(36);
        penValue(field);
        fields->addWidget(field,i,1);
        auto *key = diamonds[i] = button("","Toggle "+channelName(i)+" key");
        iconButton(key,Glyph::Key,{},36);
        key->setCheckable(true);
        fields->addWidget(key,i,2);
        connect(label,&QPushButton::clicked,this,[this,i]{focusProperty(i);});
        connect(field,&QDoubleSpinBox::valueChanged,this,[this,i](double value){changeValue(i,value);});
        connect(key,&QPushButton::clicked,this,[this,i]{focusProperty(i); toggleKey();});
    }
    side->addLayout(fields);
    intent=button("","Choose an existing key to edit at its own frame");
    intent->setObjectName("motionKeyIntent");
    intent->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Fixed);
    intent->setFixedHeight(24);
    side->addWidget(intent);
    connect(intent,&QPushButton::clicked,this,[this]{
        const auto keys=s.propertyMotion().tracks[current].keys;
        if (keys.isEmpty() || !seek) return;
        QMenu menu;
        menu.addSection("Edit existing · "+channelName(current));
        for(auto it=keys.cbegin();it!=keys.cend();++it) {
            auto *a=menu.addAction(QString("Frame %1    %2").arg(it.key()+1).arg(it->value,0,'f',2));
            a->setData(it.key());
        }
        if(auto *a=menu.exec(intent->mapToGlobal(QPoint(0,intent->height())))) seek(a->data().toInt());
    });
    auto *nav = new QHBoxLayout;
    previous = button("","Previous key on this layer");
    next = button("","Next key on this layer");
    iconButton(previous,Glyph::Previous);
    iconButton(next,Glyph::Next);
    keyAll = button("Key pose","Insert keys for all properties on the current frame");
    keyAll->setIcon(workspaceIcon(Glyph::KeyAll));
    nav->addWidget(previous);
    nav->addWidget(keyAll,1);
    nav->addWidget(next);
    connect(previous,&QPushButton::clicked,this,[this]{jump(-1);});
    connect(next,&QPushButton::clicked,this,[this]{jump(1);});
    connect(keyAll,&QPushButton::clicked,this,&MotionPanel::keyPose);
    side->addLayout(nav);
    auto *path = new QHBoxLayout;
    bend = button("Bézier path","Bend the segment between two position keys");
    bend->setCheckable(true);
    controls = button("","Enter the two Bézier handle offsets in pixels");
    iconButton(controls,Glyph::Sliders);
    bend->setIcon(workspaceIcon(Glyph::Path));
    path->addWidget(bend,1);
    path->addWidget(controls);
    side->addLayout(path);
    connect(bend,&QPushButton::clicked,this,[this](bool enable){
        if (current!=PositionX && current!=PositionY) focusProperty(PositionX);
        edit([&](Motion &m,int frame){m.setPath(frame,enable);});
        if (notice) notice(enable ? "Drag the cyan handles to bend this path. Snap or Shift aligns to 15°."
                                  : "Position X and Y now use separate timing on this segment.");
    });
    connect(controls,&QPushButton::clicked,this,&MotionPanel::editHandles);
    handleBox=new QWidget;
    auto *grid=new QGridLayout(handleBox);
    grid->setContentsMargins(0,0,0,0);
    grid->setSpacing(3);
    for (int i=0;i<4;++i) {
        auto *spin=handles[i]=new QDoubleSpinBox;
        spin->setObjectName("motionHandle"+QString::number(i));
        spin->setPrefix(QString(i<2?"Out ":"In ")+(i%2?"Y  ":"X  "));
        spin->setRange(-HandleLimit,HandleLimit);
        spin->setDecimals(2);
        spin->setKeyboardTracking(false);
        spin->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Fixed);
        spin->setButtonSymbols(QAbstractSpinBox::NoButtons);
        spin->setFixedHeight(38);
        penValue(spin);
        grid->addWidget(spin,i/2,i%2);
        connect(spin,&QDoubleSpinBox::valueChanged,this,[this,i](double v){
            edit([&](Motion &motion,int f){
                const auto path=motion.pathAt(f);
                if (!path.curved) return;
                auto p=i>=2 ? path.incoming : path.outgoing;
                if (i%2) p.setY(v); else p.setX(v);
                motion.setPathHandle(f,i>=2,p);
            });
        });
    }
    side->addWidget(handleBox);
    handleBox->hide();
    interval = heading("");
    interval->setWordWrap(true);
    side->addSpacing(2);
    side->addWidget(interval);
    auto *style = new QHBoxLayout;
    curve = new QComboBox;
    curve->setAccessibleName("Outgoing easing");
    curve->setFocusPolicy(Qt::NoFocus);
    curve->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    for (int i=0;i<int(Ease::Count);++i) curve->addItem(easeName(Ease(i)));
    step = new QSpinBox;
    step->setAccessibleName("Frame step");
    step->setPrefix("Step  ");
    step->setRange(1,MaxFrames);
    step->setKeyboardTracking(false);
    step->installEventFilter(this);
    step->setButtonSymbols(QAbstractSpinBox::NoButtons);
    step->setFixedHeight(36);
    step->setProperty("penRate",.125);
    penValue(step);
    style->addWidget(curve,1);
    style->addWidget(step);
    side->addLayout(style);
    connect(curve,&QComboBox::activated,this,[this](int i){
        if (Ease(i)==Ease::Custom) editCurve();
        else editTiming([i](Key &k){k.ease=Ease(i);});
    });
    connect(step,&QSpinBox::valueChanged,this,[this](int n){
        editTiming([n](Key &k){k.step=n;});
    });
    auto *amounts=new QHBoxLayout;
    auto *spring=new QHBoxLayout;
    side->addLayout(amounts);
    side->addLayout(spring);
    const auto tuning=[this](QHBoxLayout *row,QString label,QString help,double EaseCurve::*member,
                             double min,double max,double scale) {
        auto *field=new QDoubleSpinBox;
        field->setAccessibleName(label);
        field->setToolTip(help);
        field->setPrefix(label+"  ");
        field->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Fixed);
        field->setKeyboardTracking(false);
        field->setDecimals(scale==1 ? 2 : 0);
        field->setRange(min*scale,max*scale);
        field->setSingleStep(.05*scale);
        if (scale==100) field->setSuffix("%");
        field->installEventFilter(this);
        field->setButtonSymbols(QAbstractSpinBox::NoButtons);
        field->setFixedHeight(36);
        penValue(field);
        row->addWidget(field,1);
        connect(field,&QDoubleSpinBox::valueChanged,this,[this,member,scale](double n){
            editTiming([&](Key &k){k.curve.*member=n/scale;});
        });
        return field;
    };
    strength=tuning(amounts,"Strength","Blend from linear timing to the full preset",&EaseCurve::strength,0,1,100);
    resetPreset=button("","Reset easing preset controls");
    iconButton(resetPreset,Glyph::Reset,{},27);
    amounts->addWidget(resetPreset);
    connect(resetPreset,&QPushButton::clicked,this,[this]{
        editTiming([](Key &key){
            const EaseCurve defaults;
            key.curve.strength=defaults.strength;
            key.curve.amplitude=defaults.amplitude;
            key.curve.period=defaults.period;
        });
    });
    amplitude=tuning(spring,"Amplitude","Overshoot or rebound amount",&EaseCurve::amplitude,0,3,100);
    period=tuning(spring,"Period","Fraction of the interval per oscillation",&EaseCurve::period,.05,2,1);
    graph = new QLabel;
    // A wide fallback font must not make the empty curve wider than the drawer.
    graph->setWordWrap(true);
    graph->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Fixed);
    graph->setAlignment(Qt::AlignCenter);
    graph->setFixedHeight(60);
    graph->setStyleSheet(ui::style("background:@well;border:1px solid @line;border-radius:5px;"));
    graph->setToolTip("Click to edit the custom easing curve");
    graph->installEventFilter(this);
    side->addWidget(graph);
    inlineCurve=new InlineCurve(side,"motionInlineCurve");
    for (auto *field:inlineCurve->findChildren<QDoubleSpinBox *>()) {
        field->setFixedHeight(38);
        penValue(field);
    }
    inlineCurve->changed=[this](EaseCurve c){
        editTiming([&](Key &key){key.ease=Ease::Custom;key.curve=c;});
    };
    auto *timing=new QHBoxLayout;
    timing->setSpacing(5);
    custom=button("Curve","Custom easing");
    loop=button("Loop","Property loop");
    for (auto *b : {custom,loop})
        b->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Fixed);
    custom->setIcon(workspaceIcon(Glyph::Curve));
    loop->setIcon(workspaceIcon(Glyph::Loop));
    reset=button("","Set this property to its default value at the playhead");
    iconButton(reset,Glyph::Reset);
    custom->setCheckable(true);
    loop->setCheckable(true);
    timing->addWidget(custom,1);
    timing->addWidget(loop,1);
    timing->addWidget(reset);
    auto *more=button("","Curve and loop options");
    more->setObjectName("motionMore");
    iconButton(more,Glyph::More,{},36);
    auto *menu=new QMenu(more);
    menu->setStyleSheet("QMenu::item{padding:11px 20px;}");
    auto *details=menu->addAction("Curve details",this,&MotionPanel::detailedCurve);
    details->setObjectName("motionCurveDetails");
    auto *compact=menu->addAction("Hide curve values",this,[this]{
        curveDetails=false;
        refreshCurve();
    });
    auto *repeat=menu->addAction("Loop settings",this,&MotionPanel::editLoop);
    repeat->setObjectName("motionLoopSettings");
    connect(menu,&QMenu::aboutToShow,this,[this,details,compact,repeat]{
        details->setEnabled(custom->isEnabled());
        compact->setVisible(curveDetails && inlineCurve->isVisible());
        repeat->setEnabled(loop->isEnabled());
        repeat->setText(loopEditor->isVisible()?"Close loop settings":"Loop settings");
    });
    more->setMenu(menu);
    timing->addWidget(more);
    side->addLayout(timing);
    connect(custom,&QPushButton::clicked,this,&MotionPanel::editCurve);
    custom->setToolTip("Edit inline · More opens numeric controls");
    custom->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(custom,&QWidget::customContextMenuRequested,this,[this]{detailedCurve();});
    connect(loop,&QPushButton::clicked,this,&MotionPanel::editLoop);
    connect(reset,&QPushButton::clicked,this,[this]{changeValue(current,channelDefault(current));});
    loopEditor=new LoopEditor;
    loopEditor->preview=[this](QVector<int> channels,int end,int previous,int frame){
        auto doc=s.project.doc;
        if (frame<0 || frame>=doc.extent()) return QImage{};
        auto &motion=s.propertyMotion(doc);
        motion.loopTogether(channels,end,previous);
        return doc.imageAtSize(frame,doc.outputSize().scaled(216,120,Qt::KeepAspectRatio));
    };
    loopEditor->commit=[this](QVector<int> channels,int end,int previous){
        edit([&](Motion &m,int){
            if (channels.size()==1 && m.tracks[current].keys.contains(end))
                m.setLoop(current,end,previous);
            else m.loopTogether(channels,end,previous);
        });
    };
    side->addWidget(loopEditor);
    side->addStretch();
    sync();
}

bool MotionPanel::eventFilter(QObject *target,QEvent *event) {
    if (event->type()==QEvent::MouseButtonPress && target==graph &&
        static_cast<QMouseEvent*>(event)->button()==Qt::LeftButton && custom->isEnabled()) {
        editCurve();
        return true;
    }
    if (event->type()==QEvent::FocusIn && static_cast<QFocusEvent*>(event)->reason()!=Qt::ActiveWindowFocusReason) {
        if (prepare) prepare();
        for (int i=0;i<ChannelCount;++i) if (target==values[i]) focusProperty(i);
    }
    return QWidget::eventFilter(target,event);
}

void MotionPanel::edit(const std::function<void(Motion &,int)> &change,bool opacity) {
    if (prepare) prepare();
    if (!s.atSource()) {
        if (notice) notice(s.blocked());
        return;
    }
    if (s.targetLocked()) return;
    auto doc = s.project.doc;
    if (opacity) {
        if (s.childTarget()) normalizeOpacity(s.propertyArt(doc));
        else normalizeOpacity(doc.layers[s.target.row]);
    }
    auto &motion = s.propertyMotion(doc);
    change(motion,s.target.frame);
    QString error;
    const bool folded=opacity && (s.childTarget()?s.artwork()->opacity:s.row().opacity)!=1.;
    if ((folded || motion != s.propertyMotion()) && fitsStorage(doc,error)) {
        if (!s.commit(std::move(doc),s.target)) error = "Value outside the supported motion range.";
    }
    if (changed) changed(); else sync();
    if (!error.isEmpty() && notice) notice(error);
}
void MotionPanel::editTiming(const std::function<void(Key &)> &change) {
    const int frame=segment();
    if (frame<0) return;
    edit([&](Motion &m,int){
        change(m.tracks[current].keys[frame]);
        if (current!=PositionX && current!=PositionY) return;
        const auto path=m.pathAt(frame);
        auto &other=m.tracks[current==PositionX ? PositionY : PositionX].keys;
        if (path.curved && path.first==frame && other.contains(frame)) change(other[frame]);
    });
}

void MotionPanel::editCurve() {
    if (prepare) prepare();
    if (!s.atSource()) { if (notice) notice(s.blocked()); return; }
    const auto &track=s.propertyMotion().tracks[current];
    const int first=segment();
    if (s.targetLocked() || track.keys.size()<2 || first<0) {
        if (notice) notice("Select an unlocked property with two keys to edit its easing.");
        refreshCurve();
        return;
    }
    editTiming([](Key &key){key.ease=Ease::Custom;});
    inlineCurve->show();
}

void MotionPanel::detailedCurve() {
    if (!custom->isEnabled()) return;
    curveDetails=true;
    editCurve();
    refreshCurve();
    for (auto *p=parentWidget();p;p=p->parentWidget())
        if (auto *scroll=qobject_cast<QScrollArea *>(p)) {scroll->ensureWidgetVisible(inlineCurve);break;}
}
void MotionPanel::editLoop() {
    if (prepare) prepare();
    if (!s.atSource()) { if (notice) notice(s.blocked()); return; }
    if (s.targetLocked() || s.propertyMotion().tracks[current].keys.size()<2) {
        if (notice) notice("Select an unlocked property with two keys to create a loop.");
        refreshCurve();
        return;
    }
    refreshCurve();
    if (loopEditor->isVisible()) loopEditor->hide();
    else loopEditor->open(s.propertyMotion(),current,s.sourceFrame(),
                          s.childTarget()?s.drawing()->end:s.project.doc.extent(),
                          s.row().camera || s.row().transformOnly);
}

void MotionPanel::loopSelected(int end,int previous,const QVector<int> &channels) {
    if (channels.isEmpty() || !s.atSource() || s.targetLocked() || previous<1) return;
    for (int c:channels) if (c<0 || c>=ChannelCount || !s.propertyMotion().tracks[c].keys.contains(end)) return;
    focusProperty(channels.first());
    loopEditor->open(s.propertyMotion(),current,end,s.childTarget()?s.drawing()->end:s.project.doc.extent(),
                     s.row().camera || s.row().transformOnly,previous,channels);
}

void MotionPanel::editHandles() {
    if (prepare) prepare();
    if (controls->isEnabled()) handleBox->setVisible(handleBox->isHidden());
}

void MotionPanel::changeValue(int index, double v) {
    focusProperty(index);
    edit([&](Motion &m,int f){s.setMotionValue(m,index,f,v,autoKey->isChecked(),anchor->isChecked());},index==Opacity);
}
void MotionPanel::setAutoKey(bool enabled) { autoKey->setChecked(enabled); }
void MotionPanel::setAnchorFirst(bool enabled) { anchor->setChecked(enabled); }
void MotionPanel::insertKey(Motion &motion,int channel,int frame) const {
    if (manualFirst && motion.tracks[channel].keys.isEmpty()) {
        int first=s.childTarget() ? s.drawing()->begin : 0;
        while (first<frame && layerFrame(s.project.doc,s.target.row,first)<0) ++first;
        if (first<frame) motion.setKey(channel,first);
    }
    motion.setKey(channel,frame);
}
void MotionPanel::toggleKey() {
    if ((s.row().camera || s.row().transformOnly) && current==Opacity) return;
    edit([&](Motion &m,int f){if (!m.deleteKey(current,f)) insertKey(m,current,f);},current==Opacity);
}
void MotionPanel::keyPose() {
    const int count=(s.row().camera || s.row().transformOnly) ? Opacity : ChannelCount;
    edit([this,count](Motion &m,int f){for (int i=0;i<count;++i) insertKey(m,i,f);},count>Opacity);
}
void MotionPanel::jump(int direction) {
    const int frame = s.target.frame;
    int target = direction>0 ? MaxFrames : -1;
    for (const auto &track : s.propertyMotion().tracks) {
        const auto &keys = track.keys;
        if (direction>0) {
            const auto next = keys.upperBound(frame);
            if (next!=keys.cend()) target = std::min(target,next.key());
        } else {
            const auto next = keys.lowerBound(frame);
            if (next!=keys.cbegin()) target = std::max(target,std::prev(next).key());
        }
    }
    if (seek && target>=0 && target<MaxFrames) seek(target);
}
void MotionPanel::focusProperty(int index) {
    setProperty(index);
    if (propertySelected) propertySelected(index);
}
void MotionPanel::setProperty(int index) {
    if (index<0 || index>=ChannelCount) return;
    if (current!=index) loopEditor->hide();
    current = index==Opacity && (s.row().camera || s.row().transformOnly) ? PositionX : index;
    for (int i=0;i<ChannelCount;++i) labels[i]->setChecked(i==current);
    refreshCurve();
}

int MotionPanel::segment() const {
    const auto &track=s.propertyMotion().tracks[current];
    const auto &keys=track.keys;
    if (keys.isEmpty()) return -1;
    const int sample=track.sampleFrame(std::max(0,s.sourceFrame()));
    auto right=keys.upperBound(sample);
    if (right!=keys.cbegin() && std::prev(right)->loop) --right;
    if (right==keys.cbegin()) return right.key();
    if (right==keys.cend() && keys.size()>1) return std::prev(right,2).key();
    return std::prev(right).key();
}
void MotionPanel::refreshCurve() {
    const int first = segment();
    const auto &track = s.propertyMotion().tracks[current];
    const QString outcome=!s.atSource()?"Edit original":s.targetLocked()?"Locked":
        keyIntent(s.propertyMotion(),current,s.target.frame,autoKey->isChecked());
    intent->setText(channelName(current)+" · "+outcome+(track.keys.isEmpty()?"":"   ▾"));
    intent->setEnabled(!track.keys.isEmpty());
    const auto right = track.keys.upperBound(first);
    const bool editable = s.atSource() && !s.targetLocked();
    const bool animated = track.keys.size()>1;
    reset->setEnabled(editable);
    const QSignalBlocker blockStep(step);
    curve->setEnabled(editable && first>=0);
    step->setEnabled(editable && first>=0);
    const auto key = track.keys.value(first);
    const int end=loopTarget(track,std::max(0,s.sourceFrame()));
    const int start=track.loopStart(end);
    loop->setEnabled(editable && animated);
    loop->setChecked(start>=0);
    loop->setToolTip(start>=0 ? QString("Repeat frames %1–%2. Click to edit or remove.").arg(start+1).arg(end+1)
                              : "Repeat a range of keys until the next key.");
    custom->setEnabled(editable && animated);
    custom->setChecked(key.ease==Ease::Custom);
    graph->setVisible(!animated || key.ease!=Ease::Custom);
    inlineCurve->setEnabled(editable);
    inlineCurve->showKey(animated?key.ease:Ease::Linear,key.curve,
        animated ? std::clamp(double(s.sourceFrame()-first)/std::max(1,right.key()-first),0.,1.) : 0.);
    if (!curveDetails) {
        for (auto *field:inlineCurve->findChildren<QDoubleSpinBox *>()) field->hide();
    }
    graph->setCursor(custom->isEnabled() ? Qt::PointingHandCursor : Qt::ArrowCursor);
    const bool preset=first>=0 && key.ease!=Ease::Custom && key.ease!=Ease::Linear && key.ease!=Ease::Hold;
    const bool bouncy=key.ease==Ease::Back || key.ease==Ease::Bounce || key.ease==Ease::Elastic;
    const auto showTuning=[&](QDoubleSpinBox *field,bool visible,double value) {
        const QSignalBlocker block(field);
        field->setVisible(visible);
        field->setEnabled(editable);
        field->setValue(value);
    };
    showTuning(strength,preset,100*key.curve.strength);
    resetPreset->setVisible(preset);
    resetPreset->setEnabled(editable && key.curve.tuned());
    amplitude->setPrefix(key.ease==Ease::Elastic ? "Amp  " : key.ease==Ease::Back ? "Overshoot  " : "Bounce  ");
    showTuning(amplitude,preset && bouncy,100*key.curve.amplitude);
    showTuning(period,preset && key.ease==Ease::Elastic,key.curve.period);
    curve->setCurrentIndex(int(key.ease));
    step->setValue(key.step);
    const auto name = channelName(current);
    interval->setText(animated ? QString("%1    ·    %2 → %3").arg(name).arg(first+1).arg(right.key()+1)
                               : name+"    ·    Easing");
    if (!animated) {
        graph->setText(first<0 ? "Add two keys to see the curve." : "Add a second key to animate.");
        return;
    }
    const int span = right.key()-first;
    // Sample smooth presets continuously, even when only two frames apart.
    // Keep stepped timing and the playhead dot on the actual frame clock.
    const int samples=key.step==1 && preset ? 424 : span;
    const int stride=std::max(key.step,(samples+423)/424);
    QPixmap image(448,112);
    image.setDevicePixelRatio(2);
    image.fill(Qt::transparent);
    QPainter p(&image);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(QPen(QColor(ui::line),1,Qt::DotLine));
    const bool overshoot=key.ease==Ease::Custom && key.curve.overshoot;
    double lo=overshoot ? std::min({0.,key.curve.y1,key.curve.y2}) : -.125;
    double hi=overshoot ? std::max({1.,key.curve.y1,key.curve.y2}) : 1.125;
    QVector<QPointF> points;
    if (key.step!=1 || key.ease!=Ease::Custom) {
        for (int f=0;f<samples;f+=stride) {
            const int i=std::min(samples,f+stride);
            const double progress=keyProgress(key,i,samples);
            lo=std::min(lo,progress);
            hi=std::max(hi,progress);
            points.append(QPointF(6+212.*i/samples,progress));
        }
    }
    auto y=[=](double v){ return 50.-44.*(v-lo)/(hi-lo); };
    for (int i=0;i<5;++i) p.drawLine(QPointF(6,y(i*.25)),QPointF(218,y(i*.25)));
    QPainterPath path;
    path.moveTo(6,y(0));
    if (key.step==1 && key.ease==Ease::Custom) {
        // Even a two-frame segment should show the shape of the timing
        // curve. The dot below remains the actually sampled frame.
        const auto &c=key.curve;
        path.cubicTo(6+212*c.x1,y(c.y1),6+212*c.x2,y(c.y2),218,y(1.));
    } else {
        // Show frame stepping and hold jumps. Bound work on long intervals.
        for (const auto &point:std::as_const(points)) {
            if (key.step>1 || key.ease==Ease::Hold) path.lineTo(point.x(),path.currentPosition().y());
            path.lineTo(point.x(),y(point.y()));
        }
    }
    p.setPen(QPen(QColor(ui::accent),2));
    p.drawPath(path);
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(ui::text));
    const int t=std::clamp(track.sampleFrame(std::max(0,s.sourceFrame()))-first,0,span);
    p.drawEllipse(QPointF(6+212.*t/span,y(keyProgress(key,t,span))),3.5,3.5);
    p.end();
    graph->setPixmap(image);
}

void MotionPanel::updateImage() {
    mini->setVisible(s.row().camera && bool(frameImage));
    framing->setVisible(!mini->isHidden() && mini->isChecked());
    if (framing->isHidden()) return;
    const qreal scale=framing->devicePixelRatioF();
    auto preview=frameImage(QSize(212,110)*scale);
    preview.setDevicePixelRatio(scale);
    framing->setPixmap(QPixmap::fromImage(preview));
}

void MotionPanel::sync() {
    updateImage();
    const auto &doc = s.project.doc;
    int count = 0;
    for (int i=0; i<doc.layers.size(); ++i) {
        if (stackHidden(doc.layers,i)) continue;
        const auto &item = doc.layers[i];
        const QString name = QString(item.stack.depth*2,' ')+(item.transformOnly ? "✥  " : item.stack.group ? "▸  " : "")+item.name;
        if (count==rows->count()) rows->addItem(name,i);
        else {
            if (rows->itemText(count)!=name) rows->setItemText(count,name);
            if (rows->itemData(count).toInt()!=i) rows->setItemData(count,i);
        }
        if (i==s.target.row) rows->setCurrentIndex(count);
        ++count;
    }
    while (rows->count()>count) rows->removeItem(count);
    const auto &motion = s.propertyMotion();
    const int frame = std::max(0,s.sourceFrame());
    const bool camera=s.row().camera;
    const bool transform=s.row().transformOnly;
    kind->setText(s.artworkScope ? (s.childTarget() ? kind->fontMetrics().elidedText(
        QString("ARTWORK  ·  ")+s.artwork()->name,Qt::ElideRight,210) : QString("Select an artwork layer")) : camera ? "CAMERA" : transform ? "TRANSFORM LAYER" : !s.row().instance.source.isEmpty() ?
                  "SYMBOL MOTION" : s.row().stack.group ? "GROUP MOTION" : "LAYER MOTION");
    if ((camera || transform) && current==Opacity) focusProperty(PositionX);
    const int parent=transformParent(doc,s.target.row);
    const auto parentName=parent<0 ? QString("Stage") : doc.layers[parent].name;
    const auto descriptor=s.row().parentId==0 && parent>=0 ? "Group" : "Parent";
    const auto label=QString("%1   ·   %2").arg(descriptor,parentName);
    parentLink->setText(parentLink->fontMetrics().elidedText(label,Qt::ElideRight,std::max(156,width()-62))+"   ›");
    parentLink->setToolTip("Transform parent   ·   "+parentName+"\nChange which layer supplies inherited motion.");
    parentLink->setVisible(!camera && !s.childTarget());
    parentLink->setEnabled(!camera && !stackLocked(doc.layers,s.target.row));
    const bool editable = s.atSource() && !s.targetLocked();
    bool before=false,after=false;
    int total=0;
    for (int i=0;i<ChannelCount;++i) {
        const auto &keys=motion.tracks[i].keys;
        const bool keyed=keys.contains(frame);
        if (!keys.isEmpty()) {
            before |= keys.firstKey()<frame;
            after |= keys.lastKey()>frame;
            total += int(keys.size());
        }
        const bool available=(!camera && !transform) || i!=Opacity;
        labels[i]->setChecked(i==current);
        const QSignalBlocker block(values[i]);
        labels[i]->setVisible(available);
        values[i]->setVisible(available);
        diamonds[i]->setVisible(available);
        if (i==ScaleX || i==ScaleY) values[i]->setMinimum(camera ? 1. : channelMin(i));
        const double multiplier=i==Opacity?(s.childTarget()?s.artwork()->opacity:s.row().opacity):1.;
        values[i]->setValue(multiplier*motion.value(i,frame));
        values[i]->setEnabled(available && editable);
        diamonds[i]->setEnabled(available && editable);
        diamonds[i]->setChecked(keyed);
        static const auto filled=workspaceIcon(Glyph::Keyed,QColor(ui::accent));
        static const auto between=workspaceIcon(Glyph::KeyBetween,QColor(ui::accent));
        static const auto empty=workspaceIcon(Glyph::Key);
        diamonds[i]->setIcon(keyed ? filled : keys.isEmpty() ? empty : between);
        diamonds[i]->setToolTip((keyed ? "Remove " : "Add ")+channelName(i)+" key\nValue edit · "+
            keyIntent(motion,i,frame,autoKey->isChecked()));
    }
    const auto path=motion.pathAt(frame);
    const auto range=QString("%1 → %2").arg(path.first+1).arg(path.last+1);
    // Keep long frame numbers from widening the inspector.
    bend->setText(path.valid() && range.size()<=11 ? "Bézier    "+range : "Bézier path");
    bend->setToolTip(!path.valid() ? "Add position keys on two different frames." :
        range+"\n"+(path.curved ? "Remove these handles to edit X and Y independently. Undo restores the curve."
                                 : "Pair X and Y at both keys. The segment will share timing and use two draggable handles."));
    bend->setEnabled(editable && path.valid());
    bend->setChecked(path.curved);
    controls->setEnabled(editable && path.curved);
    if (!controls->isEnabled()) handleBox->hide();
    const double offsets[]={path.outgoing.x(),path.outgoing.y(),path.incoming.x(),path.incoming.y()};
    for (int i=0;i<4;++i) {
        const QSignalBlocker quiet(handles[i]);
        handles[i]->setValue(offsets[i]);
        handles[i]->setAccessibleName(QString("Frame %1 ").arg(1+(i<2?path.first:path.last))+(i%2?"Y":"X"));
    }
    loopEditor->hide();
    keyAll->setEnabled(editable);
    previous->setEnabled(before);
    next->setEnabled(after);
    state->setText(!editable ? "Locked" : total==1 ? "1 key" : QString("%1 keys").arg(total));
    refreshCurve();
}
} // namespace cel
