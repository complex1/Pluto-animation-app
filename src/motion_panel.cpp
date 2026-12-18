#include "motion_panel.h"
#include "ui_theme.h"
#include "curve_editor.h"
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
    side->setSpacing(5);
    auto *title = new QHBoxLayout;
    kind = heading("LAYER MOTION");
    title->addWidget(kind);
    title->addStretch();
    state = heading("");
    title->addWidget(state);
    side->addLayout(title);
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
        field->setRange(channelMin(i),channelMax(i));
        field->setKeyboardTracking(false);
        field->setSuffix(i==Rotation ? "°" : i==ScaleX || i==ScaleY || i==Opacity ? " %" : " px");
        field->setDecimals(2);
        field->setAccessibleName(channelName(i));
        field->setMinimumWidth(106);
        field->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Fixed);
        if (i==PivotX || i==PivotY) field->setToolTip("Pivot offset from canvas center");
        if (i==Opacity) field->setToolTip("Multiplies the layer opacity");
        field->installEventFilter(this);
        fields->addWidget(field,i,1);
        auto *key = diamonds[i] = button("","Toggle "+channelName(i)+" key");
        iconButton(key,Glyph::Key,{},27);
        key->setCheckable(true);
        fields->addWidget(key,i,2);
        connect(label,&QPushButton::clicked,this,[this,i]{focusProperty(i);});
        connect(field,&QDoubleSpinBox::valueChanged,this,[this,i](double value){changeValue(i,value);});
        connect(key,&QPushButton::clicked,this,[this,i]{focusProperty(i); toggleKey();});
    }
    side->addLayout(fields);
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
        if (notice) notice(enable ? "Drag the cyan handles to bend this path. Shift snaps to 15°."
                                  : "Position X and Y now use separate timing on this segment.");
    });
    connect(controls,&QPushButton::clicked,this,&MotionPanel::editHandles);
    interval = heading("");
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
    graph = new QLabel;
    graph->setAlignment(Qt::AlignCenter);
    graph->setFixedHeight(78);
    graph->setStyleSheet(ui::style("background:@well;border:1px solid @line;border-radius:5px;"));
    graph->setToolTip("Click to edit the custom easing curve");
    graph->installEventFilter(this);
    side->addWidget(graph);
    auto *timing=new QHBoxLayout;
    timing->setSpacing(5);
    custom=button("Curve","Custom easing");
    loop=button("Loop","Property loop");
    custom->setIcon(workspaceIcon(Glyph::Curve));
    loop->setIcon(workspaceIcon(Glyph::Loop));
    reset=button("","Set this property to its default value at the playhead");
    iconButton(reset,Glyph::Reset);
    custom->setCheckable(true);
    loop->setCheckable(true);
    timing->addWidget(custom,1);
    timing->addWidget(loop,1);
    timing->addWidget(reset);
    side->addLayout(timing);
    connect(custom,&QPushButton::clicked,this,&MotionPanel::editCurve);
    connect(loop,&QPushButton::clicked,this,&MotionPanel::editLoop);
    connect(reset,&QPushButton::clicked,this,[this]{changeValue(current,channelDefault(current));});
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

void MotionPanel::edit(const std::function<void(Motion &,int)> &change) {
    if (prepare) prepare();
    if (!s.atSource()) {
        if (notice) notice(s.blocked());
        return;
    }
    if (stackLocked(s.project.doc.layers,s.target.row)) return;
    auto doc = s.project.doc;
    auto &motion = doc.layers[s.target.row].motion;
    change(motion,s.target.frame);
    QString error;
    if (motion != s.row().motion && fitsStorage(doc,error)) {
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
    const auto &track=s.row().motion.tracks[current];
    const int first=segment();
    if (stackLocked(s.project.doc.layers,s.target.row) || track.keys.size()<2 || first<0) {
        if (notice) notice("Select an unlocked property with two keys to edit its easing.");
        refreshCurve();
        return;
    }
    const int last=track.keys.upperBound(first).key();
    const auto value=easingDialog(this,track.keys.value(first),current,first,last,curveClipboard);
    if (!value) return refreshCurve();
    editTiming([&](Key &key){ key.ease=Ease::Custom; key.curve=*value; });
}

void MotionPanel::editLoop() {
    if (prepare) prepare();
    if (!s.atSource()) { if (notice) notice(s.blocked()); return; }
    if (stackLocked(s.project.doc.layers,s.target.row) || s.row().motion.tracks[current].keys.size()<2) {
        if (notice) notice("Select an unlocked property with two keys to create a loop.");
        refreshCurve();
        return;
    }
    const auto options=loopDialog(this,s.row().motion,current,s.target.frame,s.project.doc.extent(),
                                  s.row().camera || s.row().transformOnly);
    if (!options) return refreshCurve();
    edit([&](Motion &m,int) {
        const auto &channels=options->channels;
        if (channels.size()==1 && m.tracks[current].keys.contains(options->end))
            m.setLoop(current,options->end,options->previous);
        else m.loopTogether(channels,options->end,options->previous);
    });
}

void MotionPanel::editHandles() {
    if (prepare) prepare();
    const auto path=s.row().motion.pathAt(s.target.frame);
    if (!path.curved || stackLocked(s.project.doc.layers,s.target.row)) return;
    QDialog dialog(this);
    dialog.setWindowTitle("Bézier path");
    auto *layout=new QVBoxLayout(&dialog);
    layout->addWidget(new QLabel("Control offsets from the two position keys"));
    auto *grid=new QGridLayout;
    grid->addWidget(heading("KEY"),0,0);
    grid->addWidget(heading("X"),0,1);
    grid->addWidget(heading("Y"),0,2);
    std::array<QDoubleSpinBox *,4> inputs;
    double values[]={path.outgoing.x(),path.outgoing.y(),path.incoming.x(),path.incoming.y()};
    for (int i=0;i<4;++i) {
        const auto name=QString("Frame %1").arg((i<2 ? path.first : path.last)+1);
        if (!(i%2)) grid->addWidget(new QLabel(name),1+i/2,0);
        auto *spin=inputs[i]=new QDoubleSpinBox;
        spin->setAccessibleName(name+(i%2 ? " Y" : " X"));
        spin->setDecimals(2);
        spin->setRange(-HandleLimit,HandleLimit);
        spin->setSuffix(" px");
        spin->setValue(values[i]);
        grid->addWidget(spin,1+i/2,1+i%2);
    }
    layout->addLayout(grid);
    auto *buttons=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel);
    connect(buttons,&QDialogButtonBox::accepted,&dialog,&QDialog::accept);
    connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
    layout->addWidget(buttons);
    if (!dialog.exec()) return;
    edit([&](Motion &m,int frame){
        // Preserve unedited subpixel precision when typing just one component.
        for (int i=0;i<4;++i)
            if (inputs[i]->value()!=std::round(values[i]*100.)/100.) values[i]=inputs[i]->value();
        m.setPathHandle(frame,false,{values[0],values[1]});
        m.setPathHandle(frame,true,{values[2],values[3]});
    });
}

void MotionPanel::changeValue(int index, double v) {
    focusProperty(index);
    edit([&](Motion &m,int f){m.setValue(index,f,v,autoKey->isChecked(),anchor->isChecked());});
}
void MotionPanel::setAutoKey(bool enabled) { autoKey->setChecked(enabled); }
void MotionPanel::toggleKey() {
    if ((s.row().camera || s.row().transformOnly) && current==Opacity) return;
    edit([&](Motion &m,int f){if (!m.deleteKey(current,f)) m.setKey(current,f);});
}
void MotionPanel::keyPose() {
    const int count=(s.row().camera || s.row().transformOnly) ? Opacity : ChannelCount;
    edit([count](Motion &m,int f){for (int i=0;i<count;++i) m.setKey(i,f);});
}
void MotionPanel::jump(int direction) {
    const int frame = s.target.frame;
    int target = direction>0 ? MaxFrames : -1;
    for (const auto &track : s.row().motion.tracks) {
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
    current = index==Opacity && (s.row().camera || s.row().transformOnly) ? PositionX : index;
    for (int i=0;i<ChannelCount;++i) labels[i]->setChecked(i==current);
    refreshCurve();
}

int MotionPanel::segment() const {
    const auto &track=s.row().motion.tracks[current];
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
    const auto &track = s.row().motion.tracks[current];
    const auto right = track.keys.upperBound(first);
    const bool editable = s.atSource() && !stackLocked(s.project.doc.layers,s.target.row);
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
    graph->setCursor(custom->isEnabled() ? Qt::PointingHandCursor : Qt::ArrowCursor);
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
    Track unit;
    Key startKey{0,key.ease,key.step};
    startKey.curve=key.curve;
    unit.keys.insert(0,startKey);
    unit.keys.insert(span,{1});
    QPixmap image(448,144);
    image.setDevicePixelRatio(2);
    image.fill(Qt::transparent);
    QPainter p(&image);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(QPen(QColor(ui::line),1,Qt::DotLine));
    const bool overshoot=key.ease==Ease::Custom && key.curve.overshoot;
    const double lo=overshoot ? std::min({0.,key.curve.y1,key.curve.y2}) : -.125;
    const double hi=overshoot ? std::max({1.,key.curve.y1,key.curve.y2}) : 1.125;
    auto y=[=](double v){ return 66.-60.*(v-lo)/(hi-lo); };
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
        const int stride=std::max(key.step,(span+423)/424);
        for (int f=0; f<span; f+=stride) {
            const int i=std::min(span,f+stride);
            const double x=6+212.*i/span;
            if (key.step>1 || key.ease==Ease::Hold) path.lineTo(x,path.currentPosition().y());
            path.lineTo(x,y(unit.value(i)));
        }
    }
    p.setPen(QPen(QColor(ui::accent),2));
    p.drawPath(path);
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(ui::text));
    const int t=std::clamp(track.sampleFrame(std::max(0,s.sourceFrame()))-first,0,span);
    p.drawEllipse(QPointF(6+212.*t/span,y(unit.value(t))),3.5,3.5);
    p.end();
    graph->setPixmap(image);
}

void MotionPanel::sync() {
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
    const auto &motion = s.row().motion;
    const int frame = std::max(0,s.sourceFrame());
    const bool camera=s.row().camera;
    const bool transform=s.row().transformOnly;
    kind->setText(camera ? "CAMERA   ·   50% = 2×" : transform ? "TRANSFORM LAYER" : !s.row().instance.source.isEmpty() ?
                  "SYMBOL MOTION" : s.row().stack.group ? "GROUP MOTION" : "LAYER MOTION");
    if ((camera || transform) && current==Opacity) focusProperty(PositionX);
    const int parent=transformParent(doc,s.target.row);
    const auto parentName=parent<0 ? QString("Stage") : doc.layers[parent].name;
    const auto descriptor=s.row().parentId==0 && parent>=0 ? "Group" : "Parent";
    const auto label=QString("%1   ·   %2").arg(descriptor,parentName);
    parentLink->setText(parentLink->fontMetrics().elidedText(label,Qt::ElideRight,std::max(156,width()-62))+"   ›");
    parentLink->setToolTip("Transform parent   ·   "+parentName+"\nChange which layer supplies inherited motion.");
    parentLink->setVisible(!camera);
    parentLink->setEnabled(!camera && !stackLocked(doc.layers,s.target.row));
    const bool editable = s.atSource() && !stackLocked(doc.layers,s.target.row);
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
        values[i]->setValue(motion.value(i,frame));
        values[i]->setEnabled(available && editable);
        diamonds[i]->setEnabled(available && editable);
        diamonds[i]->setChecked(keyed);
        static const auto filled=workspaceIcon(Glyph::Keyed,QColor(ui::accent));
        static const auto between=workspaceIcon(Glyph::KeyBetween,QColor(ui::accent));
        static const auto empty=workspaceIcon(Glyph::Key);
        diamonds[i]->setIcon(keyed ? filled : keys.isEmpty() ? empty : between);
        diamonds[i]->setToolTip((keyed ? "Remove " : "Add ")+channelName(i)+" key");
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
    keyAll->setEnabled(editable);
    previous->setEnabled(before);
    next->setEnabled(after);
    state->setText(!editable ? "Locked" : total==1 ? "1 key" : QString("%1 keys").arg(total));
    refreshCurve();
}
} // namespace cel
