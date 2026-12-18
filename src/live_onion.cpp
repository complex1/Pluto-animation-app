#include "live_onion.h"
#include "ui_theme.h"
#include "canvas.h"
#include "inline_color.h"
#include "onion_math.h"
#include "workspace_icons.h"
#include <QtWidgets>
#include <algorithm>
#include <array>
#include <cmath>

namespace cel {
namespace {
const QColor handleColor(ui::accent),secondaryHandle(ui::text),dark(ui::well);
enum Mode { Draw, Trace, Assist };
enum Handle { Idle, Translate, Pivot, Rotate, Pin, Bend };

struct Pair {
    OnionPins pins[2];
    bool placed[4]{};
    bool two=false,aligned=false;
    int selected=-1;
    QPointF bend{};
    int mix=-1; // -1 follows the playhead
    int path=-1; // -1 uses the hand-adjusted arc
    QPointF &at(int i) {return i%2 ? pins[i/2].b : pins[i/2].a;}
    QPointF at(int i) const {return i%2 ? pins[i/2].b : pins[i/2].a;}
    int missing() const {
        for (int i=0;i<4;++i)
            if ((two || i%2==0) && !placed[i]) return i;
        return -1;
    }
    bool ready() const {return missing()<0;}
};
struct Setup {
    std::array<OnionPose,2> poses;
    Pair pair;
};
struct Drag {
    Handle handle=Idle;
    Setup saved;
    QPointF start;
    int pin=-1;
};
struct SideWidgets {
    QPushButton *tint,*pin;
    QSpinBox *frame,*count;
    QSlider *opacity;
    QLabel *value;
};

QString number(int f) {return f<0 ? QString("—") : QString::number(f+1).rightJustified(2,'0');}
void badge(QPainter &p,QPointF at,QString text,QColor color) {
    auto font=p.font();font.setPixelSize(11);font.setBold(true);p.setFont(font);
    const QRectF box(at,QSizeF(p.fontMetrics().horizontalAdvance(text)+12,19));
    p.setPen(Qt::NoPen);p.setBrush(color);p.drawRoundedRect(box,5,5);
    p.setPen(color.lightness()>145?dark:QColor(Qt::white));p.drawText(box,Qt::AlignCenter,text);
}
void handle(QPainter &p,QPointF pos,QColor color,bool pivot=false) {
    p.setBrush(pivot?dark:color);
    p.setPen(QPen(dark,4));p.drawEllipse(pos,6,6);
    p.setPen(QPen(pivot?color:QColor(Qt::white),1.5));p.drawEllipse(pos,6,6);
    if (pivot) {
        p.drawLine(pos-QPointF(10,0),pos+QPointF(10,0));
        p.drawLine(pos-QPointF(0,10),pos+QPointF(0,10));
    }
}
bool usable(const Document &doc,int i) {
    const auto &row=doc.layers.at(i);
    return !row.stack.group && !row.special() && stackVisible(doc.layers,i);
}
} // namespace

struct LiveOnion::Panel {
    LiveOnion &ui;
    Session &s;
    Canvas &canvas;
    OnionState &view;
    MotionHandles measures;
    Mode mode=Draw;
    int side=0,colorSide=-1,current=-1,source=-1,held=-1;
    bool busy=false;
    QVector<int> frames[2];
    Setup setup;
    Drag drag;
    QRectF ink[2];
    QScrollArea *scroll;
    QPushButton *eye,*original,*fade,*find,*modeButtons[3],*flips[3],*which[2];
    QPushButton *pinCount[2],*align,*autoMix,*pins[4];
    QComboBox *layers,*countBy,*path;
    SideWidgets controls[2];
    QWidget *traceBox,*assistBox;
    QDoubleSpinBox *fields[4];
    InlineColor *colors;
    QSlider *mix;
    QLabel *percent,*hint;

    Panel(LiveOnion &owner,Session &session,Canvas &widget)
        :ui(owner),s(session),canvas(widget),view(widget.onions) { build(); }
    Ghosts &ghost(int i) const {return i ? canvas.next : canvas.previous;}
    OnionSide &ref(int i) const {return i ? view.after : view.before;}
    QColor color(int i) const {return ghost(i).color.toRgb();}
    int frame(int i) const {return frames[i].value(0,-1);}
    bool haveBoth() const {return frame(0)>=0 && frame(1)>=0;}
    void build();
    void syncView();
    void sync();
    void update(bool focus=false);
    void clearTransforms();
    void clearPins();
    void setMode(Mode m);
    void setPin(int i,int f);
    void painted();
    void updateTransforms();
    void editField(int i,double value);
    void place(int i,QPointF pos);
    void usePath(int i);
    double fraction() const;
    std::optional<OnionAlignment> alignment() const;
    QPointF knob(const QTransform &stage) const;
    void paint(QPainter &p,const QTransform &stage) const;
    bool press(QPointF pos,const QTransform &stage);
    void move(QPointF pos,const QTransform &stage,Qt::KeyboardModifiers mods,bool final);
    bool cancel();
    void flip(int slot);
};

void LiveOnion::Panel::build() {
    ui.setObjectName("onionInspector");
    // Fit the shared inspector width. A scroll area's preferred width must
    // not recenter the canvas as the other inspector tabs change tools.
    ui.setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Preferred);
    auto *layout=new QVBoxLayout(&ui);
    layout->setContentsMargins(0,0,0,0);
    scroll=new QScrollArea;
    scroll->setWidgetResizable(true);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll->setFrameShape(QFrame::NoFrame);
    layout->addWidget(scroll);
    auto *body=new QWidget;
    body->setObjectName("onionBody");
    body->setStyleSheet(ui::style(R"(
        QWidget#onionBody{background:@panel;}
        QLabel{color:@text;background:transparent;font-size:12px;}
        QLabel#heading{color:@muted;font-size:11px;font-weight:600;}
        QComboBox,QSpinBox,QDoubleSpinBox{color:@text;background:@well;border:1px solid @line;
            border-radius:5px;padding:3px;min-height:18px;font-size:12px;}
        QComboBox:disabled,QSpinBox:disabled,QDoubleSpinBox:disabled{color:@dim;}
        QComboBox:focus,QSpinBox:focus,QDoubleSpinBox:focus{border-color:@accent;}
        QPushButton{padding:3px 4px;font-size:12px;}
        QPushButton:checked{background:@selected;color:@onSelected;border:1px solid @edge;border-radius:5px;}
        QScrollBar:vertical{width:7px;background:@panel;}
        QScrollBar::handle:vertical{background:@hover;min-height:25px;border-radius:3px;}
        QScrollBar::add-line:vertical,QScrollBar::sub-line:vertical{height:0;}
    )"));
    scroll->setWidget(body);
    auto *column=new QVBoxLayout(body);
    column->setContentsMargins(11,7,11,9);column->setSpacing(6);
    const auto row=[](QVBoxLayout *box) {
        auto *line=new QHBoxLayout;line->setSpacing(4);box->addLayout(line);return line;
    };
    const auto group=[&](QWidget *&part) {
        part=new QWidget;column->addWidget(part);
        auto *box=new QVBoxLayout(part);
        box->setContentsMargins(0,0,0,0);box->setSpacing(5);return box;
    };
    const auto label=[](QBoxLayout *r,QString title,bool heading=false) {
        auto *l=new QLabel(title);if (heading) l->setObjectName("heading");
        r->addWidget(l);return l;
    };
    const auto tool=[&](QBoxLayout *r,QString id,Glyph icon,QString tip,auto fn) {
        auto *b=new QPushButton;
        b->setObjectName("onion"+id);iconButton(b,icon,tip,26);
        r->addWidget(b);connect(b,&QPushButton::clicked,&ui,fn);return b;
    };
    const auto button=[&](QBoxLayout *r,QString id,QString name,auto fn) {
        auto *b=new QPushButton(name);
        b->setObjectName("onion"+id);
        b->setFocusPolicy(Qt::TabFocus);b->setFixedHeight(27);
        b->setCheckable(true);b->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Fixed);
        r->addWidget(b,1);connect(b,&QPushButton::clicked,&ui,fn);return b;
    };
    const auto combo=[](QBoxLayout *r,QString id,QString name) {
        auto *b=new QComboBox;
        b->setObjectName("onion"+id);b->setAccessibleName(name);b->setToolTip(name);
        b->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Fixed);r->addWidget(b,1);return b;
    };
    const auto slider=[](QBoxLayout *r,QString id,QString name) {
        auto *w=new QSlider(Qt::Horizontal);
        w->setObjectName("onion"+id);w->setRange(0,100);w->setMinimumWidth(38);
        w->setAccessibleName(name);w->setToolTip(name);r->addWidget(w,1);return w;
    };
    auto *top=row(column);
    label(top,"ONION SKIN",true);top->addStretch();
    eye=tool(top,"Eye",Glyph::Eye,"Show or hide onion skins  ·  O",[this]{
        canvas.onion=!canvas.onion;
        if (!canvas.onion) mode=Draw;
        update(true);
    });
    tool(top,"Reset",Glyph::Reset,"Reset both offsets and frame pins",[this]{clearPins();update(true);});
    tool(top,"Close",Glyph::Check,"Return to drawing with these references",[this]{
        if (ui.closeRequested) ui.closeRequested();
    })->setIcon(workspaceIcon(Glyph::Check,handleColor));
    auto *sourceBar=row(column);
    layers=combo(sourceBar,"Layer","Reference layer");
    connect(layers,&QComboBox::activated,&ui,[this](int i){
        view.layerId=layers->itemData(i).toInt();clearPins();canvas.onion=true;update(true);
    });
    find=tool(sourceBar,"Painted",Glyph::KeyBetween,"Pin the nearest painted poses, skipping blank drawings",
        [this]{painted();});
    auto *options=row(column);
    countBy=combo(options,"CountBy","Count references by drawings or frames");
    countBy->addItems({"Distinct drawings","Adjacent frames"});
    connect(countBy,&QComboBox::activated,&ui,[this](int i){canvas.frameMode=i==1;update(true);});
    original=tool(options,"Original",Glyph::Colors,"Use original drawing colors instead of tints",
        [this]{view.original=!view.original;update();});
    original->setCheckable(true);
    fade=tool(options,"Fade",Glyph::Layers,"Fade more distant drawings",
        [this]{view.fade=!view.fade;update();});
    fade->setCheckable(true);
    for (int i=0;i<2;++i) {
        auto *r=row(column);
        const QString id=i?"After":"Before";
        auto &c=controls[i];
        c.tint=tool(r,id+"Color",i?Glyph::Next:Glyph::Previous,id+" tint",[this,i]{
            colorSide=colorSide==i?-1:i;
            if (colorSide>=0) colors->setColor(color(i));
            update();
        });
        c.pin=tool(r,id+"Pin",Glyph::Pin,id+" frame · Pin or unpin",[this,i]{
            setPin(i,ref(i).pinned<0?frame(i):-1);
        });
        c.pin->setCheckable(true);
        c.frame=new QSpinBox;
        c.frame->setObjectName("onion"+id+"Frame");c.frame->setKeyboardTracking(false);
        c.frame->setToolTip(id+" · Choose an exact frame to pin");
        c.frame->setAccessibleName(c.frame->toolTip());c.frame->setFixedWidth(69);
        c.frame->setAlignment(Qt::AlignCenter);r->addWidget(c.frame);
        connect(c.frame,&QSpinBox::valueChanged,&ui,[this,i](int f){if (!busy) setPin(i,f-1);});
        c.count=new QSpinBox;c.count->setRange(0,8);c.count->setPrefix("×");
        c.count->setObjectName("onion"+id+"Count");
        c.count->setToolTip(id+" · Number of references");c.count->setAccessibleName(c.count->toolTip());
        c.count->setFixedWidth(43);r->addWidget(c.count);
        connect(c.count,&QSpinBox::valueChanged,&ui,[this,i](int n){
            if (!busy) {ghost(i).count=n;update();}
        });
        c.opacity=slider(r,id+"Opacity",id+" opacity");
        c.value=label(r,"");c.value->setFixedWidth(34);c.value->setAlignment(Qt::AlignRight|Qt::AlignVCenter);
        connect(c.opacity,&QSlider::valueChanged,&ui,[this,i](int v){
            if (busy) return;
            ghost(i).opacity=v/100.;
            controls[i].value->setText(QString::number(v)+"%");
            canvas.update();
        });
    }
    colors=new InlineColor;
    colors->hide();column->addWidget(colors);
    colors->changed=[this](QColor c,bool){
        if (colorSide<0 || busy) return;
        ghost(colorSide).color=c;view.original=false;update();
    };
    colors->pickRequested=[this]{
        const int slot=colorSide;
        if (slot>=0 && ui.pick) ui.pick([this,slot](QColor c){
            if (c.isValid()) {ghost(slot).color=c;colors->setColor(c);view.original=false;update();}
        });
    };
    auto *flipBar=row(column);
    label(flipBar,"FLIP",true);
    for (int i=0;i<3;++i) {
        auto *b=button(flipBar,QString("Flip%1").arg(i),"",[]{});
        b->setCheckable(false);
        b->setToolTip(QString("Hold for %1  ·  %2").arg(i==0?"previous pose":i==1?"current drawing":"next pose").arg(i+1));
        b->setAccessibleName(b->toolTip());
        connect(b,&QPushButton::pressed,&ui,[this,i]{flip(i);});
        connect(b,&QPushButton::released,&ui,[this]{flip(-1);});
        flips[i]=b;
    }
    auto *switcher=row(column);
    for (int i=0;i<3;++i) {
        const QString name=i==0?"Draw":i==1?"Shift": "Assist";
        modeButtons[i]=button(switcher,name,i==Trace?"Shift && Trace":name,[this,i]{setMode(Mode(i));});
        modeButtons[i]->setToolTip(i==Draw?"Draw over the references":i==Trace?"Shift, rotate and scale one reference":
                                   "Inbetween Assist · Align the previous and next poses");
    }
    auto *trace=group(traceBox);
    auto *targets=row(trace);
    for (int i=0;i<2;++i) which[i]=button(targets,i?"TraceAfter":"TraceBefore","",[this,i]{side=i;update(true);});
    tool(targets,"Home",Glyph::Reset,"Reset this reference",[this]{
        setup.poses[side]={ink[side].center()};
        setup.pair={};updateTransforms();update(true);
    });
    const QString names[]={"X","Y","Angle","Scale"};
    for (int i=0;i<4;i+=2) {
        auto *r=row(trace);
        for (int j=i;j<i+2;++j) {
            label(r,names[j]);
            auto *field=new QDoubleSpinBox;
            field->setRange(j<2?-50000:j==2?-360.:1.,j<2?50000:j==2?360.:10000.);
            field->setDecimals(1);field->setKeyboardTracking(false);
            field->setSuffix(j<2?"":j==2?"°":"%");
            field->setObjectName("onion"+names[j]);field->setAccessibleName("Reference "+names[j]);
            field->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Fixed);
            r->addWidget(field,1);fields[j]=field;
            connect(field,&QDoubleSpinBox::valueChanged,&ui,[this,j](double n){if (!busy) editField(j,n);});
        }
    }
    auto *assist=group(assistBox);
    auto *count=row(assist);
    for (int i=0;i<2;++i) pinCount[i]=button(count,i?"Two":"One",i?"2 points":"1 point",[this,i]{
        auto &pair=setup.pair;pair.two=i;
        pair.aligned=pair.ready();pair.selected=-1;
        updateTransforms();update(true);
    });
    align=button(count,"Align","Align",[this]{
        auto &pair=setup.pair;pair.aligned=!pair.aligned;pair.selected=-1;
        updateTransforms();update(true);
    });
    auto *anchors=row(assist);
    for (int i=0;i<4;++i) pins[i]=button(anchors,QString("Pin%1").arg(i),"",[this,i]{
        auto &pair=setup.pair;pair.selected=i;pair.aligned=false;
        updateTransforms();update(true);
    });
    tool(anchors,"Clear",Glyph::Reset,"Clear guide points and start over",[this]{clearTransforms();update(true);});
    auto *location=row(assist);
    path=combo(location,"Path","Target position · Free arc or a Timing & Spacing path");
    connect(path,&QComboBox::activated,&ui,[this](int i){usePath(i-1);});
    auto *blend=row(assist);
    label(blend,"Mix");
    mix=slider(blend,"Mix","Blend position and angle between the poses");
    percent=label(blend,"");percent->setFixedWidth(37);
    autoMix=tool(blend,"Auto",Glyph::Timeline,"Use the current frame's timing",[this]{
        setup.pair.mix=-1;updateTransforms();update();
    });
    autoMix->setCheckable(true);
    connect(mix,&QSlider::valueChanged,&ui,[this](int v){
        if (busy) return;
        setup.pair.mix=v;updateTransforms();
        percent->setText(QString::number(v)+"%");autoMix->setChecked(false);
        canvas.update();
    });
    hint=label(column,"");
    hint->setWordWrap(true);hint->setStyleSheet(ui::style("font-size:11px;color:@muted;"));
    column->addStretch();
}


void LiveOnion::Panel::clearTransforms() {
    setup={};
    for (int i=0;i<2;++i) {
        setup.poses[i].pivot=ink[i].center();
        ref(i).registration={};
    }
}

void LiveOnion::Panel::clearPins() {
    view.before={};view.after={};
    clearTransforms();
}

void LiveOnion::Panel::syncView() {
    if (canvas.playing) {
        if (held>=0) flip(-1);
        if (ui.framesChanged) ui.framesChanged({},{});
        return;
    }
    const auto &doc=s.project.doc;
    if (view.layerId>=0 && std::none_of(doc.layers.cbegin(),doc.layers.cend(),
            [this](const Layer &l){return l.id==view.layerId;})) view.layerId=-1;
    const int row=canvas.onionRow();
    const int id=row<0?-1:doc.layers.at(row).id;
    if (source!=id) clearPins();
    const int now=s.target.frame;
    if (held>=0 && (current!=now || source!=id)) flip(-1);
    for (int i=0;i<2;++i) {
        int &pin=ref(i).pinned;
        if (pin<0) continue;
        if (row<0 || (i ? pin<=now : pin>=now) || pin>=doc.extent() ||
            !doc.layers.at(row).at(layerFrame(doc,row,pin))) pin=-1;
    }
    if (!canvas.onion) mode=Draw;
    const bool showing=canvas.onion && !canvas.cameraPreview;
    if (!showing && !ui.isVisible()) {
        if (current!=now || source!=id) {
            clearTransforms();
            current=-1;
        }
        if (ui.framesChanged) ui.framesChanged({},{});
        return;
    }
    auto prior=canvas.onionFrames(-1),later=canvas.onionFrames(1);
    const bool changed=source!=id || current!=now ||
        frame(0)!=prior.value(0,-1) || frame(1)!=later.value(0,-1);
    frames[0]=std::move(prior);frames[1]=std::move(later);
    if (changed) {
        current=now;
        source=id;
        drag={};
        for (int i=0;i<2;++i) {
            ink[i]={};
            if (row<0 || frame(i)<0) continue;
            ink[i]=worldTransform(doc,doc.size,row,frame(i)).mapRect(measures.bounds(doc,row,frame(i)));
        }
        clearTransforms();
        if (frame(side)<0) side=1-side;
        if (mode==Assist && !haveBoth()) mode=Draw;
        if (mode==Trace && frame(side)<0) mode=Draw;
    }
    if (setup.pair.path>=doc.spacing.paths.size()) setup.pair.path=-1;
    if (setup.pair.aligned) updateTransforms();
    if (ui.framesChanged) {
        if (showing) ui.framesChanged(frames[0],frames[1]);
        else ui.framesChanged({},{});
    }
}

void LiveOnion::Panel::sync() {
    if (busy || canvas.playing) return;
    QScopedValueRollback guard(busy,true);
    syncView();
    const auto &doc=s.project.doc;
    const auto &g=doc.spacing;
    eye->setIcon(workspaceIcon(canvas.onion?Glyph::Eye:Glyph::EyeOff,canvas.onion?handleColor:QColor(ui::dim)));
    original->setChecked(view.original);
    fade->setChecked(view.fade);
    countBy->setCurrentIndex(canvas.frameMode?1:0);
    if (!layers->view()->isVisible()) {
        if (!layers->count()) layers->addItem("Active drawing layer",-1);
        int item=1;
        for (int i=0;i<doc.layers.size();++i) {
            const auto &l=doc.layers[i];
            if (!usable(doc,i) && view.layerId!=l.id) continue;
            if (item==layers->count()) layers->addItem(l.name,l.id);
            else {
                if (layers->itemText(item)!=l.name) layers->setItemText(item,l.name);
                if (layers->itemData(item).toInt()!=l.id) layers->setItemData(item,l.id);
            }
            ++item;
        }
        while (layers->count()>item) layers->removeItem(item);
        layers->setCurrentIndex(std::max(0,layers->findData(view.layerId)));
    }
    find->setEnabled(source>=0);
    colors->setVisible(colorSide>=0);
    for (int i=0;i<2;++i) {
        auto &w=controls[i];
        const auto &settings=ghost(i);
        const int f=frame(i);
        const int minimum=i ? current+2 : 1;
        const int maximum=i ? doc.extent() : current;
        const bool pinned=ref(i).pinned>=0;
        const auto style=QString("QPushButton{padding:0;background:%1;border-radius:7px;"
            "border:2px solid %2;}").arg(settings.color.name(),i==colorSide?"#ffffff":ui::panel);
        if (w.tint->styleSheet()!=style) w.tint->setStyleSheet(style);
        w.tint->setIcon(workspaceIcon(i?Glyph::Next:Glyph::Previous,settings.color.lightness()<115?Qt::white:dark));
        w.pin->setChecked(pinned);w.pin->setEnabled(pinned || f>=0);
        w.frame->setEnabled(minimum<=maximum && source>=0);
        const bool empty=f<0 && !pinned;
        w.frame->setRange(empty ? minimum-1 : minimum,std::max(minimum,maximum));
        w.frame->setSpecialValueText(empty ? "—" : QString());
        w.frame->setValue((pinned?ref(i).pinned:f)+1);
        w.count->setValue(settings.count);
        w.opacity->setValue(qRound(settings.opacity*100));
        w.value->setText(QString::number(w.opacity->value())+"%");
        which[i]->setText((i?"Next  ":"Previous  ")+number(f));
        which[i]->setEnabled(f>=0);
        which[i]->setChecked(side==i);
    }
    for (int i=0;i<3;++i) {
        const int f=i==1 ? current : frame(i/2);
        flips[i]->setText((i==0?"‹  ":"")+number(f)+(i==2?"  ›":""));
        flips[i]->setEnabled(f>=0);
        modeButtons[i]->setChecked(i==int(mode));
    }
    modeButtons[Trace]->setEnabled(frame(0)>=0 || frame(1)>=0);
    modeButtons[Assist]->setEnabled(haveBoth());
    traceBox->setVisible(mode==Trace);
    assistBox->setVisible(mode==Assist);
    const auto &pose=setup.poses[side];
    const double values[]={pose.shift.x(),pose.shift.y(),pose.angle,pose.scale*100};
    for (int i=0;i<4;++i) fields[i]->setValue(values[i]);
    const auto &pair=setup.pair;
    pinCount[0]->setChecked(!pair.two);pinCount[1]->setChecked(pair.two);
    align->setText(pair.aligned?"Edit pins":"Align");
    align->setEnabled(pair.ready() && bool(alignment()));
    align->setChecked(pair.aligned);
    const int active=pair.selected>=0 ? pair.selected : pair.missing();
    for (int i=0;i<4;++i) {
        pins[i]->setVisible(pair.two || i%2==0);
        pins[i]->setChecked(i==active && !pair.aligned);
        pins[i]->setText(QString("%1 · %2").arg(number(frame(i/2)),i%2?"B":"A"));
        pins[i]->setIcon(workspaceIcon(pair.placed[i]?Glyph::Check:Glyph::Target,color(i/2)));
        pins[i]->setIconSize({13,13});
    }
    if (path->count()!=g.paths.size()+1) {
        path->clear();path->addItem("Free arc");
        for (int i=0;i<g.paths.size();++i) path->addItem(QString("Timing path %1").arg(i+1));
    }
    path->setCurrentIndex(pair.path+1);
    mix->setValue(qRound(100*fraction()));
    percent->setText(QString::number(mix->value())+"%");
    autoMix->setChecked(pair.mix<0);
    QString help;
    if (source<0) help="Choose a visible drawing layer for references.";
    else if (!canvas.onion) help="Press O to show references.";
    else if (mode==Trace) help="Drag to shift. Move the crosshair to set the pivot. Pull the round handle to rotate and scale.";
    else if (mode==Assist) {
        if (active>=0) help=QString("Place %1 on frame %2.").arg(active%2?"B":"A",number(frame(active/2)));
        else if (!alignment()) help="Separate A and B on both poses.";
        else if (!pair.aligned) help="Adjust the points, then choose Align.";
        else help=pair.path>=0?"Aligned to the timing path. Choose Draw to trace.":"Drag the middle handle to bend the arc. Choose Draw to trace.";
    } else if (!haveBoth()) help="Find a drawing on each side to use Assist. Option/Alt-click the ruler to pin one.";
    else help="Hold 1, 2 or 3 on the canvas to flip. Option/Alt-click the ruler to pin a frame.";
    hint->setText(help);
}

void LiveOnion::Panel::update(bool focus) {
    sync();
    if (focus) canvas.setFocus();
    if (ui.controlsChanged) ui.controlsChanged();
    canvas.updateCursor();
    canvas.update();
}

void LiveOnion::Panel::setMode(Mode m) {
    if (m!=Draw && ui.prepare) ui.prepare();
    canvas.onion=true;
    if (m==Assist && mode!=Assist && !setup.pair.aligned) clearTransforms();
    if (m==Trace && frame(side)<0) side=1-side;
    mode=m;
    colorSide=-1;
    update(true);
    if (m!=Draw) scroll->ensureWidgetVisible(m==Trace ? traceBox : assistBox,2,2);
}

void LiveOnion::Panel::setPin(int i,int f) {
    if (ui.prepare) ui.prepare();
    const auto &doc=s.project.doc;
    const int row=canvas.onionRow();
    if (f>=0 && (row<0 || (i ? f<=s.target.frame : f>=s.target.frame) || f>=doc.extent() ||
        !doc.layers.at(row).at(layerFrame(doc,row,f)))) {
        if (ui.notice) ui.notice("Choose a frame with a drawing on the reference layer.");
    } else {
        ref(i).pinned=f;
        if (f>=0) ghost(i).count=std::max(1,ghost(i).count);
        canvas.onion=true;
    }
    update(true);
}

// Quickly find the bookending drawings around a run of blank inbetweens.
void LiveOnion::Panel::painted() {
    if (ui.prepare) ui.prepare();
    const int row=canvas.onionRow();
    if (row<0) return;
    const auto &doc=s.project.doc;
    const auto &layer=doc.layers.at(row);
    const int now=s.target.frame;
    const int extent=doc.extent();
    bool cycle=false;
    for (int i=stackParent(doc.layers,row);i>=0;i=stackParent(doc.layers,i))
        cycle|=doc.layers[i].playback.has_value();
    QHash<int,bool> hasPaint;
    const auto *present=layer.at(layerFrame(doc,row,now));
    const auto findDrawing=[&](int direction){
        for (int f=now+direction;f>=0 && f<extent;f+=direction) {
            const auto *d=layer.at(layerFrame(doc,row,f));
            if (!d) continue;
            if (d!=present && !hasPaint.contains(d->id)) {
                bool painted=false;
                for (int j=0;j<d->artwork.size() && !painted;++j)
                    painted=stackVisible(d->artwork,j) && d->artwork[j].opacity>0 &&
                        !measures.ink(d->artwork[j].pixels).isEmpty();
                hasPaint.insert(d->id,painted);
            }
            if (d!=present && hasPaint.value(d->id)) return f;
            if (!cycle) f=direction<0 ? d->begin : d->end-1;
        }
        return -1;
    };
    const int before=findDrawing(-1),after=findDrawing(1);
    if (before<0 && after<0) {
        if (ui.notice) ui.notice("No neighboring painted exposures on this layer.");
        return;
    }
    clearPins();
    view.before.pinned=before;view.after.pinned=after;
    if (before>=0) canvas.previous.count=std::max(1,canvas.previous.count);
    if (after>=0) canvas.next.count=std::max(1,canvas.next.count);
    canvas.onion=true;
    update(true);
}


double LiveOnion::Panel::fraction() const {
    if (setup.pair.mix>=0) return setup.pair.mix/100.;
    if (!haveBoth()) return .5;
    return double(current-frame(0))/(frame(1)-frame(0));
}

std::optional<OnionAlignment> LiveOnion::Panel::alignment() const {
    const auto &pair=setup.pair;
    if (!pair.ready() || !haveBoth()) return {};
    const auto &paths=s.project.doc.spacing.paths;
    std::optional<QPointF> target;
    if (pair.path>=0) {
        if (pair.path>=paths.size()) return {};
        target=onionPathPosition(paths[pair.path],current);
        if (!target) return {};
    }
    return alignOnions(pair.pins[0],pair.pins[1],pair.two,fraction(),pair.bend,target);
}

void LiveOnion::Panel::updateTransforms() {
    auto &pair=setup.pair;
    if (pair.aligned) {
        if (const auto result=alignment()) {
            setup.poses[0]=result->before;
            setup.poses[1]=result->after;
        } else pair.aligned=false;
    }
    for (int i=0;i<2;++i) {
        if (mode==Assist && !pair.aligned) setup.poses[i]={ink[i].center()};
        ref(i).registration=setup.poses[i].matrix();
    }
}

void LiveOnion::Panel::editField(int i,double value) {
    if (mode!=Trace || frame(side)<0) return;
    auto &pose=setup.poses[side];
    if (i==0) pose.shift.setX(value);
    if (i==1) pose.shift.setY(value);
    if (i==2) pose.angle=value;
    if (i==3) pose.scale=value/100.;
    setup.pair={};
    updateTransforms();
    update();
}

void LiveOnion::Panel::place(int i,QPointF pos) {
    auto &pair=setup.pair;
    pair.at(i)=pos;
    pair.placed[i]=true;
    pair.selected=-1;
}

void LiveOnion::Panel::usePath(int index) {
    if (!haveBoth() || mode!=Assist) return;
    auto &pair=setup.pair;
    const auto &paths=s.project.doc.spacing.paths;
    if (index>=0 && index<paths.size()) {
        const auto &guide=paths[index];
        if (!onionPathPosition(guide,current)) {
            if (ui.notice) ui.notice("Choose a path with a timing point at the current frame.");
            update();return;
        }
        for (int i=0;i<2;++i)
            if (!pair.placed[2*i])
                if (auto a=onionPathPosition(guide,frame(i))) place(2*i,*a);
    }
    pair.path=index;pair.aligned=pair.ready();
    updateTransforms();update(true);
}

QPointF LiveOnion::Panel::knob(const QTransform &stage) const {
    const auto &pose=setup.poses[side];
    const auto map=pose.matrix()*stage;
    const QPointF origin=map.map(pose.pivot);
    const auto v=map.map(pose.pivot+QPointF(1,0))-origin;
    return origin+v*(std::clamp(ink[side].width()*std::hypot(v.x(),v.y())*.55+14,54.,135.)/
                     std::max(.00001,std::hypot(v.x(),v.y())));
}

void LiveOnion::Panel::paint(QPainter &p,const QTransform &stage) const {
    if (!canvas.onion || mode==Draw || view.flipFrame>=0) return;
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    if (mode==Trace && frame(side)>=0) {
        const auto &pose=setup.poses[side];
        const auto map=pose.matrix()*stage;
        const auto pivot=map.map(pose.pivot),control=knob(stage);
        const auto box=map.map(QPolygonF(ink[side]));
        const auto tone=color(side);
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(ui::alpha(dark,165),3));p.drawPolygon(box);p.drawLine(pivot,control);
        p.setPen(QPen(tone,1.4,Qt::DashLine));p.drawPolygon(box);
        p.setPen(QPen(tone,1.5));p.drawLine(pivot,control);
        handle(p,control,tone);handle(p,pivot,tone,true);
        badge(p,box.boundingRect().topLeft()-QPointF(0,25),number(frame(side)),tone);
    }
    if (mode==Assist && haveBoth()) {
        const auto &pair=setup.pair;
        for (int i=0;i<2;++i) {
            const auto tone=color(i);
            if (!pair.aligned) {
                const auto rect=stage.mapRect(ink[i]);
                p.setBrush(Qt::NoBrush);p.setPen(QPen(tone,1.4,Qt::DashLine));
                p.drawRoundedRect(rect.adjusted(-3,-3,3,3),5,5);
                badge(p,rect.topLeft()-QPointF(3,27),number(frame(i)),tone);
            }
            if (pair.two && pair.placed[i*2] && pair.placed[i*2+1]) {
                p.setPen(QPen(tone,1.5));p.drawLine(stage.map(pair.pins[i].a),stage.map(pair.pins[i].b));
            }
            for (int j=0;j<(pair.two?2:1);++j) if (pair.placed[i*2+j]) {
                auto pos=stage.map(pair.at(i*2+j));
                handle(p,pos,tone,true);
                badge(p,pos+QPointF(9,8),j?"B":"A",tone);
            }
        }
        if (pair.aligned) if (auto target=alignment()) {
            auto a=stage.map(pair.at(0)),b=stage.map(pair.at(2)),mid=stage.map(target->target);
            if (pair.path<0) {
                // Draw the arc through the draggable target, including biased timing.
                const double f=std::clamp(fraction(),.06,.94);
                const auto control=(mid-(1-f)*(1-f)*a-f*f*b)/(2*(1-f)*f);
                QPainterPath arc(a);arc.quadTo(control,b);
                p.setBrush(Qt::NoBrush);
                p.setPen(QPen(ui::alpha(dark,180),3));p.drawPath(arc);
                p.setPen(QPen(handleColor,1.6,Qt::DashLine));p.drawPath(arc);
            }
            handle(p,mid,handleColor);
            if (pair.two) handle(p,stage.map(target->before.matrix().map(pair.at(1))),secondaryHandle);
        }
    }
    p.restore();
}

bool LiveOnion::Panel::press(QPointF pos,const QTransform &stage) {
    if (mode==Draw || !canvas.onion || held>=0 || drag.handle!=Idle) return false;
    if (ui.prepare) ui.prepare();
    drag.saved=setup;
    drag.start=stage.inverted().map(pos);
    if (mode==Trace && frame(side)>=0) {
        const auto pivot=stage.map(setup.poses[side].pivot+setup.poses[side].shift);
        drag.handle=QLineF(pos,pivot).length()<=10 ? Pivot :
            QLineF(pos,knob(stage)).length()<=13 ? Rotate : Translate;
        return true;
    }
    if (mode==Assist && haveBoth()) {
        auto &pair=setup.pair;
        if (pair.aligned) {
            if (pair.path>=0) {
                if (ui.notice) ui.notice("Choose Free arc to adjust this position.");
                return false;
            }
            drag.handle=Bend;
            return true;
        }
        // A stationary feature may occupy the same pixel on both poses.
        // Complete the indicated pin first, then allow picking by proximity.
        drag.pin=pair.selected>=0 ? pair.selected : pair.missing();
        if (drag.pin<0) {
            double best=11;
            for (int i=0;i<4;++i) if (pair.placed[i] && (pair.two || i%2==0)) {
                const double d=QLineF(pos,stage.map(pair.at(i))).length();
                if (d<best) {best=d;drag.pin=i;}
            }
        }
        if (drag.pin<0) return false;
        drag.handle=Pin;
        place(drag.pin,drag.start);
        return true;
    }
    return false;
}

void LiveOnion::Panel::move(QPointF pos,const QTransform &stage,Qt::KeyboardModifiers mods,bool final) {
    if (drag.handle==Idle) return;
    const auto v=stage.inverted().map(pos);
    const auto delta=v-drag.start;
    auto &pair=setup.pair;
    if (drag.handle==Pin) {
        place(drag.pin,v);
        if (final && pair.ready()) pair.aligned=true;
    } else if (drag.handle==Bend) {
        const auto base=pair.at(0)*(1.-fraction())+pair.at(2)*fraction();
        pair.bend=v-base;
    } else {
        auto &pose=setup.poses[side];
        const auto &saved=drag.saved.poses[side];
        pose=saved;
        if (drag.handle==Translate) {
            pose.shift+=delta;
        } else if (drag.handle==Pivot) {
            pose.pivot=saved.matrix().inverted().map(v);
            pose.shift=v-pose.pivot;
        } else {
            const auto center=saved.pivot+saved.shift;
            const auto u=drag.start-center,w=v-center;
            const double change=std::atan2(w.y(),w.x())-std::atan2(u.y(),u.x());
            pose.angle=std::remainder(saved.angle+qRadiansToDegrees(change),360.);
            if (mods.testFlag(Qt::ShiftModifier)) pose.angle=15.*qRound(pose.angle/15.);
            pose.scale=std::clamp(saved.scale*std::hypot(w.x(),w.y())/
                std::max(.00001,std::hypot(u.x(),u.y())),.01,100.);
        }
        pair={};
    }
    updateTransforms();
    if (final) {drag={};update(true);}
    else if (mode==Trace) {
        QScopedValueRollback guard(busy,true);
        const auto &pose=setup.poses[side];
        fields[0]->setValue(pose.shift.x());fields[1]->setValue(pose.shift.y());
        fields[2]->setValue(pose.angle);fields[3]->setValue(pose.scale*100);
    }
}

bool LiveOnion::Panel::cancel() {
    if (held>=0) {flip(-1);return true;}
    if (drag.handle!=Idle) {
        setup=drag.saved;drag={};
        updateTransforms();update();
        return true;
    }
    if (colors->dragging() && colorSide>=0) {
        colors->cancel();ghost(colorSide).color=colors->color();update();
        return true;
    }
    return false;
}

void LiveOnion::Panel::flip(int slot) {
    const bool wasFlipping=view.flipFrame>=0;
    if (slot<0) {
        held=-1;view.flipFrame=-1;
    } else {
        if (!canvas.canFlip() || drag.handle!=Idle || slot>2) return;
        const int target=slot==1?current:frame(slot/2);
        if (target<0) return;
        held=slot;view.flipFrame=target;
    }
    if (wasFlipping!=(view.flipFrame>=0) && ui.flipChanged) ui.flipChanged();
    canvas.update();
}

LiveOnion::LiveOnion(Session &s,Canvas &canvas)
    :panel(std::make_unique<Panel>(*this,s,canvas)) {
    canvas.installEventFilter(this);
}
LiveOnion::~LiveOnion()=default;

void LiveOnion::resetScene() {
    auto &p=*panel;
    p.flip(-1);p.drag={};p.source=p.current=-1;
    p.view.layerId=-1;
    p.mode=Draw;p.colorSide=-1;p.clearPins();
    for (auto &frames:p.frames) frames.clear();
}

void LiveOnion::open() {
    auto &p=*panel;
    p.mode=Draw;p.canvas.onion=true;p.colorSide=-1;
    p.update(true);
}

void LiveOnion::pin(int f) {
    auto &p=*panel;
    if (f==p.s.target.frame) {
        p.clearPins();p.update(true);
    } else {
        const int i=int(f>p.s.target.frame);
        p.setPin(i,p.ref(i).pinned==f?-1:f);
    }
}
void LiveOnion::flip(int slot) {panel->flip(slot);}
void LiveOnion::syncView() {panel->syncView();}
void LiveOnion::sync() {panel->sync();}
bool LiveOnion::allowsDrawing() const {return panel->mode==Draw;}
void LiveOnion::overlay(QPainter &p,const QTransform &stage) const {panel->paint(p,stage);}
bool LiveOnion::press(QPointF pos,const QTransform &stage,Qt::KeyboardModifiers) {return panel->press(pos,stage);}
void LiveOnion::move(QPointF pos,const QTransform &stage,Qt::KeyboardModifiers mods,bool final) {
    panel->move(pos,stage,mods,final);
}
bool LiveOnion::cancel() {return panel->cancel();}
Qt::CursorShape LiveOnion::cursorAt(QPointF,const QTransform &) const {
    return panel->mode==Trace ? Qt::OpenHandCursor : Qt::CrossCursor;
}
void LiveOnion::hideEvent(QHideEvent *event) {
    panel->flip(-1);
    QWidget::hideEvent(event);
}
bool LiveOnion::eventFilter(QObject *receiver,QEvent *event) {
    if (receiver==&panel->canvas) {
        if (event->type()==QEvent::FocusOut || event->type()==QEvent::WindowDeactivate ||
            event->type()==QEvent::Hide) panel->flip(-1);
        if (isVisible() && !panel->canvas.editingShape() &&
            (event->type()==QEvent::KeyPress || event->type()==QEvent::KeyRelease ||
             event->type()==QEvent::ShortcutOverride)) {
            auto *key=static_cast<QKeyEvent *>(event);
            const int slot=key->key()-Qt::Key_1;
            if (slot>=0 && slot<3 && (!key->modifiers() || event->type()==QEvent::KeyRelease)) {
                key->accept();
                if (!key->isAutoRepeat()) {
                    if (event->type()==QEvent::KeyPress) panel->flip(slot);
                    else if (event->type()==QEvent::KeyRelease && panel->held==slot) panel->flip(-1);
                }
                return true;
            }
        }
    }
    return QWidget::eventFilter(receiver,event);
}
} // namespace cel
