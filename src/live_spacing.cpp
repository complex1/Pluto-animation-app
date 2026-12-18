#include "live_spacing.h"
#include "ui_theme.h"
#include "spacing_paint.h"
#include "workspace_icons.h"
#include <QtWidgets>
#include <algorithm>
#include <cmath>

namespace cel {
namespace {
const QColor tints[]={QColor("#55e3d0"),QColor("#ff98bc"),QColor("#86baff"),QColor("#ffd17b"),QColor("#f3f3ff")};
constexpr int manual=4;
int heldUntil(const SpacingPath &p,int i) {
    return i+1<p.points.size()?p.points.at(i+1).frame-1:p.last;
}
}

LiveSpacing::LiveSpacing(Session &session) : s(session) {
    setObjectName("spacingInspector");
    auto *layout=new QVBoxLayout(this);
    layout->setContentsMargins(0,0,0,0);
    auto *scroll=new QScrollArea;
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setWidgetResizable(true);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    layout->addWidget(scroll);
    auto *body=new QWidget;
    body->setObjectName("spacingBody");
    body->setStyleSheet(ui::style(R"(
        QWidget#spacingBody{background:@panel;}
        QLabel{background:transparent;color:@text;font-size:12px;}
        QLabel#heading{font-size:11px;font-weight:600;color:@muted;}
        QComboBox,QSpinBox{background:@well;color:@text;padding:3px 4px;border:1px solid @line;border-radius:5px;}
        QSpinBox:focus,QComboBox:focus{border-color:@accent;}
        QSpinBox:disabled,QComboBox:disabled{color:@dim;}
        QPushButton:checked{background:@selected;color:@onSelected;border:1px solid @edge;}
    )"));
    scroll->setWidget(body);
    auto *column=new QVBoxLayout(body);
    column->setContentsMargins(12,9,12,10);
    column->setSpacing(7);
    auto row=[](QVBoxLayout *box) {
        auto *r=new QHBoxLayout;
        r->setSpacing(5);box->addLayout(r);return r;
    };
    auto section=[&](QWidget *&widget) {
        widget=new QWidget;
        auto *box=new QVBoxLayout(widget);
        box->setContentsMargins(0,0,0,0);box->setSpacing(6);
        column->addWidget(widget);
        return box;
    };
    auto text=[](QBoxLayout *r,QString title,bool heading=false) {
        auto *l=new QLabel(title);
        if (heading) l->setObjectName("heading");
        r->addWidget(l);return l;
    };
    auto tool=[this](QBoxLayout *r,QString name,Glyph glyph,QString hint,auto fn) {
        auto *b=new QPushButton;
        b->setObjectName("spacing"+name);
        iconButton(b,glyph,hint,27);
        r->addWidget(b);
        connect(b,&QPushButton::clicked,this,fn);
        return b;
    };
    auto spin=[](QBoxLayout *r,QString name,QString help) {
        auto *box=new QSpinBox;
        box->setObjectName("spacing"+name);
        box->setRange(1,MaxFrames);
        box->setAlignment(Qt::AlignCenter);
        box->setMinimumWidth(58);
        box->setKeyboardTracking(false);
        box->setToolTip(help);box->setAccessibleName(help);
        r->addWidget(box,1);
        return box;
    };
    auto *top=row(column);
    text(top,"TIMING & SPACING",true);
    top->addStretch();
    visibility=tool(top,"Visible",Glyph::Eye,"Show or hide all timing guides",[this]{
        change([](auto &g){g.visible=!g.visible;});
    });
    lock=tool(top,"Lock",Glyph::Unlock,"Lock or unlock paths and timing points",[this]{
        change([](auto &g){g.locked=!g.locked;});
    });
    auto *done=tool(top,"Done",Glyph::Check,"Finish planning and return to drawing",[this]{
        if (closeRequested) closeRequested();
    });
    done->setIcon(workspaceIcon(Glyph::Check,QColor(ui::accent)));
    auto *pathBar=row(column);
    paths=new QComboBox;
    paths->setObjectName("spacingPaths");paths->setAccessibleName("Timing path");
    pathBar->addWidget(paths,1);
    connect(paths,&QComboBox::activated,this,[this](int i){selectPath(i);});
    addPath=tool(pathBar,"New",Glyph::Plus,"Start another path on this layer",[this]{if (!guide().locked) newPath();});
    erasePath=tool(pathBar,"Delete",Glyph::Trash,"Delete this path and its timing points",[this]{
        if (!path() || guide().locked) return;
        change([this](auto &g){g.paths.removeAt(index);});
    });
    auto *tools=row(column);
    const Glyph glyphs[]={Glyph::Pen,Glyph::SpacingLine,Glyph::Spacing,Glyph::Move};
    const QString names[]={"Freehand","Line","Points","Move"};
    const QString tips[]={"Draw a freehand path","Draw a straight path",
        "Add or drag a timing point. Option/Alt frees it from the line.","Move the entire path"};
    for (int i=0;i<4;++i) {
        modes[i]=tool(tools,names[i],glyphs[i],tips[i],[this,i]{
            if (i<2 && !creating) newPath();
            setMode(Mode(i));
        });
        modes[i]->setCheckable(true);
        modes[i]->setFixedSize(36,30);
    }
    tools->addStretch();
    labels=new QPushButton("123");
    labels->setFixedSize(40,28);labels->setObjectName("spacingLabels");labels->setCheckable(true);
    labels->setToolTip("Frame numbers and hold ranges");labels->setAccessibleName(labels->toolTip());
    tools->addWidget(labels);
    connect(labels,&QPushButton::clicked,this,[this]{change([](auto &g){g.labels=!g.labels;});});
    auto *appearance=row(column);
    for (int i=0;i<5;++i) {
        auto *swatch=new QPushButton;
        swatch->setFixedSize(18,18);swatch->setCheckable(true);
        swatch->setStyleSheet(ui::style(QString("QPushButton{background:%1;border-radius:9px;border:2px solid @panel;"
            "padding:0;}QPushButton:checked{border-color:white;}").arg(tints[i].name())));
        swatch->setToolTip("Guide color "+tints[i].name());
        swatch->setAccessibleName(swatch->toolTip());appearance->addWidget(swatch);
        colors[i]=swatch;
        connect(swatch,&QPushButton::clicked,this,[this,i]{change([=](auto &g){g.color=tints[i];});});
    }
    opacity=new QSlider(Qt::Horizontal);
    opacity->setRange(0,100);opacity->setObjectName("spacingOpacity");
    opacity->setAccessibleName("Timing guide opacity");opacity->setToolTip(opacity->accessibleName());
    appearance->addWidget(opacity,1);
    alpha=text(appearance,"85%");alpha->setFixedWidth(36);alpha->setAlignment(Qt::AlignRight|Qt::AlignVCenter);
    connect(opacity,&QSlider::sliderPressed,this,[this]{startDrag(Drag::Opacity);});
    connect(opacity,&QSlider::valueChanged,this,[this](int value){
        if (busy) return;
        alpha->setText(QString::number(value)+"%");
        if (drag==Drag::Opacity) {
            draft.opacity=value;
            if (repaintCanvas) repaintCanvas();
        } else change([=](auto &g){g.opacity=value;});
    });
    connect(opacity,&QSlider::sliderReleased,this,[this]{if (drag==Drag::Opacity) finishDrag();});
    auto *range=section(rangePane);
    auto *rangeTitle=row(range);
    text(rangeTitle,"FRAME RANGE",true); rangeTitle->addStretch();
    counter=text(rangeTitle,"");
    auto *rangeBar=row(range);
    first=spin(rangeBar,"First","First frame");
    text(rangeBar,"–");
    last=spin(rangeBar,"Last","Last frame, inclusive");
    auto *second=new QPushButton("1 s");
    second->setObjectName("spacingSecond");second->setFixedSize(42,26);
    second->setToolTip("One second at the project frame rate");
    rangeBar->addWidget(second);
    connect(second,&QPushButton::clicked,this,[this]{
        last->setValue(std::min(MaxFrames,first->value()+s.project.doc.fps-1));
    });
    connect(first,&QSpinBox::valueChanged,this,[this]{if (!busy) setRange(true);});
    connect(last,&QSpinBox::valueChanged,this,[this]{if (!busy) setRange(false);});
    auto *distribution=row(range);
    text(distribution,"Step");
    step=spin(distribution,"Step","Frames per drawing. Set 2 to draw on twos.");
    step->setMaximumWidth(64);
    ease=new QComboBox;
    ease->setObjectName("spacingEase");ease->setAccessibleName("Point distribution");
    ease->addItems({"Even","Slow start","Slow end","Ease both","Manual"});
    distribution->addWidget(ease,2);
    regenerate=tool(distribution,"Space",Glyph::Reset,"Replace points using this step and spacing",[this]{
        if (!path() || guide().locked || ease->currentIndex()==manual) return;
        auto g=guide();
        if (generate(g.paths[index])) write(std::move(g));
    });
    connect(ease,&QComboBox::currentIndexChanged,this,[this]{if (!busy) refresh();});
    connect(step,&QSpinBox::valueChanged,this,[this]{if (!busy) refresh();});
    auto *details=section(markPane);
    auto *pointBar=row(details);
    text(pointBar,"POINT",true);pointBar->addStretch();
    previous=tool(pointBar,"Previous",Glyph::Previous,"Previous point",[this]{choose(mark-1);});
    next=tool(pointBar,"Next",Glyph::Next,"Next point",[this]{choose(mark+1);});
    add=tool(pointBar,"Add",Glyph::Plus,"Insert a point at the playhead",[this]{
        if (!path() || guide().locked) return;
        const auto &p=*path();
        const double t=double(s.target.frame-p.first)/std::max(1,p.last-p.first);
        setPoint(SpacingCurve(p.line).at(std::clamp(t,0.,1.)));
    });
    remove=tool(pointBar,"Remove",Glyph::Minus,"Remove this point",[this]{removeMark();});
    auto *values=row(details);
    text(values,"Frame");when=spin(values,"Frame","Point frame");
    text(values,"Hold");hold=spin(values,"Hold","Hold frames. Later points shift with this change.");
    connect(when,&QSpinBox::valueChanged,this,[this](int f){if (!busy) setFrame(f-1);});
    connect(hold,&QSpinBox::valueChanged,this,[this](int n){if (!busy) setHold(n);});
    auto *types=row(details);
    const char *kindNames[]={"Key","Breakdown","Between"};
    const char *kindTips[]={"Key pose","Breakdown pose","Inbetween drawing"};
    for (int i=0;i<3;++i) {
        kinds[i]=new QPushButton(kindNames[i]);
        kinds[i]->setObjectName("spacing"+QString(kindNames[i]));
        kinds[i]->setCheckable(true);kinds[i]->setFixedHeight(27);
        kinds[i]->setToolTip(kindTips[i]);
        kinds[i]->setStyleSheet("QPushButton{padding:2px 4px;font-size:11px;}"
            "QPushButton:checked{font-weight:600;}");
        types->addWidget(kinds[i],1);
        connect(kinds[i],&QPushButton::clicked,this,[this,i]{
            if (mark>=0 && path() && !guide().locked)
                change([=,this](auto &g){g.paths[index].points[mark].kind=SpacingKind(i);});
        });
    }
    create=new QPushButton("Create timed drawings");
    create->setObjectName("spacingCreate");
    create->setIcon(workspaceIcon(Glyph::Drawing));
    create->setToolTip("Add a new drawing layer with a blank exposure for each point and its hold. Existing artwork stays in place.");
    create->setFixedHeight(30);
    create->setStyleSheet(ui::style("QPushButton{background:@selected;border:1px solid @edge;"
                          "color:@onSelected;font-weight:600;border-radius:6px;}"
                          "QPushButton:hover{background:@hover;}QPushButton:disabled{color:@dim;}"));
    details->addWidget(create);
    connect(create,&QPushButton::clicked,this,[this]{
        if (createDrawings && path() && !path()->points.isEmpty()) createDrawings(index);
    });
    hint=text(column,"");
    hint->setWordWrap(true);hint->setStyleSheet(ui::style("color:@muted;font-size:11px;"));
    column->addStretch();
    newPath();
}

const SpacingPath *LiveSpacing::path() const {
    return !creating && index>=0 && index<guide().paths.size() ? &guide().paths[index] : nullptr;
}

void LiveSpacing::newPath() {
    creating=true;
    mode=Mode::Freehand;
    index=-1;
    busy=true;
    first->setValue(s.target.frame+1);
    last->setValue(std::min(MaxFrames,s.target.frame+s.project.doc.fps));
    busy=false;
    refresh();
}

void LiveSpacing::open(int i,int point) {
    cancel();
    const bool switched=scene!=s.project.doc.activeScene;
    scene=s.project.doc.activeScene;
    if (guide().paths.isEmpty()) {newPath();return;}
    selectPath(i<0 ? (switched?0:std::max(0,index)) : i);
    if (path() && point>=0) choose(point);
}

void LiveSpacing::selectPath(int i) {
    if (i<0 || i>=guide().paths.size()) return;
    creating=false;
    index=i;
    mode=Mode::Points;
    refresh();
}

void LiveSpacing::choose(int point) {
    if (!path() || point<0 || point>=path()->points.size()) return;
    if (seek) seek(path()->points.at(point).frame);
    refresh();
}

void LiveSpacing::setMode(Mode nextMode) {
    mode=nextMode;
    refresh();
}

void LiveSpacing::refresh() {
    sync();
    if (focusPath) focusPath(index);
    if (repaintCanvas) repaintCanvas();
}

void LiveSpacing::sync() {
    if (drag!=Drag::None && (s.version!=version || scene!=s.project.doc.activeScene)) cancel();
    if (drag!=Drag::None) return;
    const auto &g=guide();
    if (scene!=s.project.doc.activeScene || (!creating && g.paths.isEmpty()) ||
        (creating && !lastCount && !g.paths.isEmpty())) {
        scene=s.project.doc.activeScene;
        index=g.paths.isEmpty()?-1:0;
        creating=g.paths.isEmpty();
        mode=creating?Mode::Freehand:Mode::Points;
        busy=true;
        first->setValue(s.target.frame+1);
        last->setValue(std::min(MaxFrames,s.target.frame+s.project.doc.fps));
        busy=false;
    }
    lastCount=int(g.paths.size());
    if (!creating) index=std::min(index,int(g.paths.size())-1);
    QScopedValueRollback guard(busy,true);
    const auto *p=path();
    const bool editable=!g.locked;
    visibility->setIcon(workspaceIcon(g.visible?Glyph::Eye:Glyph::EyeOff));
    lock->setIcon(workspaceIcon(g.locked?Glyph::Lock:Glyph::Unlock));
    labels->setChecked(g.labels);
    alpha->setText(QString::number(g.opacity)+"%");
    opacity->setValue(g.opacity);
    for (int i=0;i<5;++i) colors[i]->setChecked(g.color==tints[i]);
    if (paths->count()!=g.paths.size()+int(creating) ||
        (creating && paths->itemText(paths->count()-1)!="New path") ||
        (!creating && paths->itemText(paths->count()-1)=="New path")) {
        paths->clear();
        for (int i=0;i<g.paths.size();++i) paths->addItem(QString("Path %1").arg(i+1));
        if (creating) paths->addItem("New path");
    }
    paths->setCurrentIndex(creating?int(g.paths.size()):index);
    erasePath->setEnabled(p && editable);
    addPath->setEnabled(editable && g.paths.size()<MaxSpacingPaths);
    create->setEnabled(p && !p->points.isEmpty());
    for (int i=0;i<4;++i) {
        modes[i]->setChecked(i==int(mode));
        modes[i]->setEnabled(editable && (i<2?g.paths.size()<MaxSpacingPaths:bool(p)));
    }
    rangePane->setEnabled(editable);
    if (p) {first->setValue(p->first+1);last->setValue(p->last+1);}
    const int span=last->value()-first->value()+1;
    const bool automatic=ease->currentIndex()!=manual;
    step->setEnabled(automatic);
    regenerate->setEnabled(p && automatic);
    counter->setText(QString("%1 pts · %2 s").arg(p?p->points.size():automatic?1+(span-1)/step->value():0)
                     .arg(double(span)/s.project.doc.fps,0,'f',2));
    mark=(!p?-1:spacingIndexAt(*p,s.target.frame));
    markPane->setVisible(bool(p));
    if (p) {
        const bool active=mark>=0;
        previous->setEnabled(mark>0);
        next->setEnabled(mark+1<p->points.size());
        remove->setEnabled(editable && active);
        add->setEnabled(editable && p->points.size()<MaxSpacingPoints &&
                        (!active || p->points[mark].frame!=s.target.frame));
        when->setEnabled(active && editable);hold->setEnabled(active && editable);
        if (active) {
            const auto &pt=p->points.at(mark);
            when->setRange(mark?p->points[mark-1].frame+2:p->first+1,heldUntil(*p,mark)+1);
            when->setValue(pt.frame+1);
            const int count=heldUntil(*p,mark)-pt.frame+1;
            hold->setRange(1,MaxFrames-p->last-1+count);
            hold->setValue(count);
        } else {when->setRange(1,MaxFrames);when->setValue(s.target.frame+1);hold->setValue(1);}
        for (int i=0;i<3;++i) {
            kinds[i]->setEnabled(active && editable);
            kinds[i]->setChecked(active && int(p->points[mark].kind)==i);
        }
    }
    hint->setText(g.locked?"Unlock the layer to edit points.":
        !g.visible || !g.opacity?"Show the layer and raise its opacity to edit.":
        creating? (automatic?"Drag a path on the canvas. Points follow the selected step.":"Draw a path, then tap to place points at the playhead.") :
        mode==Mode::Move?"Drag to move the entire path.":
        "Tap to place. Drag to slide. Option/Alt-drag to move freely.");
}

bool LiveSpacing::write(SpacingGuide g) {
    if (guide()==g) {refresh();return false;}
    auto doc=s.project.doc;
    doc.spacing=std::move(g);
    const bool accepted=commit && commit(std::move(doc));
    refresh();
    return accepted;
}

void LiveSpacing::change(std::function<void(SpacingGuide &)> fn) {
    if (busy || drag!=Drag::None) return;
    if (prepare) prepare();
    auto g=guide();
    fn(g);
    write(std::move(g));
}

bool LiveSpacing::generate(SpacingPath &p) {
    if (ease->currentIndex()==manual) return true;
    auto points=spaceEvenly(p.first,p.last,step->value(),SpacingEase(ease->currentIndex()));
    if (points.isEmpty()) {
        if (notice) notice("Increase the step or shorten the range. A path can have 4,096 points.");
        return false;
    }
    p.points=std::move(points);
    return true;
}

void LiveSpacing::setRange(bool fromStart) {
    const QSignalBlocker a(first),b(last);
    if (fromStart && first->value()>last->value()) last->setValue(first->value());
    if (!fromStart && last->value()<first->value()) first->setValue(last->value());
    if (!path()) {refresh();return;}
    if (guide().locked) return;
    const int begin=first->value()-1,end=last->value()-1;
    if (end-begin+1<path()->points.size()) {
        if (notice) notice("Use a wider range or remove points before shortening this path.");
        refresh();return;
    }
    change([=,this](auto &g) {
        auto &p=g.paths[index];
        const double rate=double(end-begin)/std::max(1,p.last-p.first);
        int low=begin;
        for (int i=0;i<p.points.size();++i) {
            auto &pt=p.points[i];
            pt.frame=std::clamp(begin+qRound((pt.frame-p.first)*rate),low,end-int(p.points.size())+i+1);
            low=pt.frame+1;
        }
        p.first=begin;p.last=end;
    });
}

void LiveSpacing::setFrame(int frame) {
    if (!path() || mark<0 || guide().locked) return;
    change([=,this](auto &g){g.paths[index].points[mark].frame=frame;});
    if (seek) seek(frame);
}

void LiveSpacing::setHold(int count) {
    if (!path() || mark<0 || guide().locked) return;
    const int frame=path()->points.at(mark).frame;
    const int delta=frame+count-1-heldUntil(*path(),mark);
    change([=,this](auto &g){
        auto &p=g.paths[index];
        for (int i=mark+1;i<p.points.size();++i) p.points[i].frame+=delta;
        p.last+=delta;
    });
    if (seek) seek(frame);
}

void LiveSpacing::removeMark() {
    if (path() && mark>=0 && !guide().locked)
        change([this](auto &g){g.paths[index].points.removeAt(mark);});
}

void LiveSpacing::setPoint(QPointF pos) {
    if (!path() || guide().locked) return;
    const int frame=s.target.frame;
    change([=,this](auto &g){
        auto &p=g.paths[index];
        const SpacingCurve curve(p.line);
        auto it=std::lower_bound(p.points.begin(),p.points.end(),frame,
            [](const SpacingPoint &p,int f){return p.frame<f;});
        if (it==p.points.end() || it->frame!=frame) {
            if (p.points.size()>=MaxSpacingPoints) {
                if (notice) notice("A path can have 4,096 points.");
                return;
            }
            it=p.points.insert(it,SpacingPoint{frame,0,p.points.isEmpty()?SpacingKind::Key:SpacingKind::Inbetween});
        }
        it->distance=curve.nearest(pos);
        it->offset={};
        p.first=std::min(p.first,frame);
        p.last=std::max(p.last,frame);
    });
}

int LiveSpacing::hit(QPointF at,const QTransform &stage) const {
    if (!path()) return -1;
    const SpacingCurve curve(path()->line);
    int best=-1;
    double limit=10;
    for (int i=0;i<path()->points.size();++i) {
        const double d=QLineF(stage.map(curve.position(path()->points[i])),at).length();
        if (d<limit || (i==mark && d==limit)) {best=i;limit=d;}
    }
    return best;
}

void LiveSpacing::startDrag(Drag kind) {
    if (prepare) prepare();
    version=s.version;
    draft=guide();
    drag=kind;
}

void LiveSpacing::finishDrag() {
    const bool drawing=drag==Drag::Draw;
    drag=Drag::None;
    if (s.version!=version || scene!=s.project.doc.activeScene) {draft={};refresh();return;}
    if (drawing) {
        creating=false;
        index=int(draft.paths.size())-1;
        mode=Mode::Points;
    }
    if (!write(std::exchange(draft,{})) && drawing) newPath();
}

bool LiveSpacing::press(QPointF pos,const QTransform &stage,Qt::KeyboardModifiers mods) {
    if (drag!=Drag::None || guide().locked || !guide().visible || !guide().opacity) return false;
    start=stage.inverted().map(pos);
    const QRectF paper({},s.project.doc.size);
    if (!paper.contains(start)) return false;
    if (mode==Mode::Freehand || mode==Mode::Line) {
        if (guide().paths.size()>=MaxSpacingPaths) {
            if (notice) notice("A timing layer can contain 32 paths.");
            return false;
        }
        SpacingPath p{first->value()-1,last->value()-1,{start,start},{}};
        if (!generate(p)) return false;
        startDrag(Drag::Draw);
        draft.paths.append(p);
        return true;
    }
    if (!path()) return false;
    if (mode==Mode::Move) {startDrag(Drag::Path);return true;}
    const int target=mods.testFlag(Qt::ShiftModifier)?-1:hit(pos,stage);
    if (target>=0) {
        const int frame=path()->points[target].frame;
        if (seek && frame!=s.target.frame) seek(frame);
        if (!path() || target>=path()->points.size()) return false;
        startDrag(Drag::Point);
        mark=target;
        grab=SpacingCurve(path()->line).position(path()->points[target])-start;
    } else {
        const int frame=s.target.frame;
        const bool inserting=mark<0 || path()->points[mark].frame!=frame;
        if (inserting && path()->points.size()>=MaxSpacingPoints) {
            if (notice) notice("A path can have 4,096 points.");
            return false;
        }
        startDrag(Drag::Point);
        auto &p=draft.paths[index];
        if (inserting) {
            ++mark;
            if (frame>p.last) mark=int(p.points.size());
            p.points.insert(mark,SpacingPoint{frame,0,p.points.isEmpty()?SpacingKind::Key:SpacingKind::Inbetween});
            p.first=std::min(p.first,frame);
            p.last=std::max(p.last,frame);
        }
        auto &pt=p.points[mark];
        pt.distance=SpacingCurve(p.line).nearest(start);
        pt.offset={};
        grab={};
    }
    return true;
}

void LiveSpacing::move(QPointF pos,const QTransform &stage,Qt::KeyboardModifiers mods,bool final) {
    if (drag==Drag::None || drag==Drag::Opacity) return;
    if (version!=s.version || scene!=s.project.doc.activeScene) {cancel();return;}
    auto v=stage.inverted().map(pos);
    const auto size=s.project.doc.size;
    v={std::clamp(v.x(),0.,double(size.width())),std::clamp(v.y(),0.,double(size.height()))};
    if (drag==Drag::Draw) {
        auto &line=draft.paths.last().line;
        if (mode==Mode::Line) line.last()=v;
        else if (final || QLineF(stage.map(line.last()),pos).length()>=1.) {
            if (line.size()>=MaxSpacingVertices*2) line=simplifySpacingLine(line,.5);
            line.append(v);
        }
        if (final) {
            const double scale=std::hypot(stage.m11(),stage.m12());
            if (mode==Mode::Freehand) line=simplifySpacingLine(line,.65/std::max(.001,scale));
            if (SpacingCurve(line).length()*scale<5) {cancel();return;}
        }
    } else if (drag==Drag::Path) {
        auto &line=draft.paths[index].line;
        for (int i=0;i<line.size();++i) line[i]=path()->line.at(i)+v-start;
    } else {
        auto &p=draft.paths[index];
        auto &pt=p.points[mark];
        const SpacingCurve curve(p.line);
        if (mods.testFlag(Qt::AltModifier)) pt.offset=v+grab-curve.at(pt.distance);
        else if (v!=start) {
            pt.distance=curve.nearest(v+grab);
            pt.offset={};
        }
    }
    if (final) finishDrag();
}

bool LiveSpacing::cancel() {
    if (drag==Drag::None) return false;
    drag=Drag::None;
    draft={};
    if (opacity->isSliderDown()) {
        QSignalBlocker guard(opacity);
        opacity->setSliderDown(false);
    }
    refresh();
    return true;
}

void LiveSpacing::overlay(QPainter &p,const QTransform &stage) const {
    const auto &g=drag==Drag::None?guide():draft;
    const int selected=drag==Drag::Draw?int(g.paths.size())-1:index;
    paintSpacing(p,g,s.target.frame,stage,selected,mark);
}

Qt::CursorShape LiveSpacing::cursorAt(QPointF pos,const QTransform &stage) const {
    if (guide().locked || !guide().visible || !guide().opacity) return Qt::ForbiddenCursor;
    if (mode==Mode::Move) return Qt::SizeAllCursor;
    if (mode==Mode::Points && hit(pos,stage)>=0) return Qt::OpenHandCursor;
    return Qt::CrossCursor;
}
} // namespace cel
