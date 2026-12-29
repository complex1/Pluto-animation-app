#include "pen_value.h"
#include "slider_style.h"
#include "live_spacing.h"
#include "ui_theme.h"
#include "inline_curve.h"
#include "spacing_paint.h"
#include "workspace_icons.h"
#include <QtWidgets>
#include <algorithm>
#include <cmath>

namespace cel {
namespace {
const QColor tints[]={QColor("#55e3d0"),QColor("#ff98bc"),QColor("#86baff"),QColor("#ffd17b"),QColor("#f3f3ff")};
constexpr int manual=int(SpacingEase::Manual),custom=int(SpacingEase::Custom);
const QStringList options{"Linear","Ease In","Ease Out","Ease In Out","Manual","Custom"};
// Changing the curve preserves poses, frame assignments and holds. Only the
// explicit reset command and changing the drawing interval replace the marks.
void redistribute(SpacingPath &p) {
    if (p.ease==SpacingEase::Manual || p.points.isEmpty()) return;
    const auto layout=spaceEvenly(0,int(p.points.size())-1,1,p.ease,p.curve);
    if (layout.size()!=p.points.size()) return;
    for (int i=0;i<p.points.size();++i) {
        p.points[i].distance=layout[i].distance;
        p.points[i].offset={};
    }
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
        box->setProperty("penRate",.125);
        penValue(box);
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
    auto *tools=pathBar;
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
    text(appearance,"Opacity");
    opacity=makePropertySlider();
    opacity->setRange(0,100);opacity->setObjectName("spacingOpacity");
    opacity->setAccessibleName("Timing guide opacity");opacity->setToolTip(opacity->accessibleName());
    appearance->addWidget(opacity,1);
    auto *alpha=percentageReadout(opacity);
    penValue(alpha);
    appearance->addWidget(alpha);
    connect(opacity,&QSlider::sliderPressed,this,[this]{startDrag(Drag::Opacity);});
    connect(opacity,&QSlider::valueChanged,this,[this](int value){
        if (busy) return;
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
    ease->addItems(options);
    distribution->addWidget(ease,2);
    regenerate=tool(distribution,"Space",Glyph::Reset,"Replace points using this step and spacing",[this]{
        if (!path() || guide().locked || ease->currentIndex()==manual) return;
        auto g=guide();
        if (generate(g.paths[index])) {clearPoints();write(std::move(g));}
    });
    connect(ease,&QComboBox::currentIndexChanged,this,[this](int i){if (!busy) distribute(i);});
    connect(step,&QSpinBox::valueChanged,this,[this]{
        if (busy) return;
        if (!path() || ease->currentIndex()==manual) {refresh();return;}
        if (prepare) prepare();
        auto g=guide();
        const auto old=g.paths.at(index);
        if (!generate(g.paths[index])) {refresh();return;}
        if (!old.points.isEmpty() && g.paths.at(index).points!=old.points) {
            const auto rev=s.version;
            const int target=index;
            QMenu menu;
            menu.setObjectName("stepPreview");
            menu.addSection(QString("%1 marks → %2 · Manual positions will reset")
                            .arg(old.points.size()).arg(g.paths.at(index).points.size()));
            auto *replace=menu.addAction("Replace marks");
            menu.setDefaultAction(menu.addAction("Cancel"));
            if (menu.exec(step->mapToGlobal(QPoint(0,step->height())))!=replace ||
                s.version!=rev || index!=target || !path() || *path()!=old) {refresh();return;}
        }
        clearPoints();write(std::move(g));
    });
    graph=new CurveGraph;
    graph->setObjectName("spacingCurve");
    graph->setAccessibleName("Spacing curve");
    graph->adjust=[this](EaseCurve curve,bool final){
        if (!path() || guide().locked) return;
        if (drag==Drag::None) startDrag(Drag::Curve);
        if (drag!=Drag::Curve) return;
        auto &p=draft.paths[index];
        p.curve=curve;
        redistribute(p);
        if (final) finishDrag();
        else if (repaintCanvas) repaintCanvas();
    };
    range->addWidget(graph);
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
                change([=,this](auto &g){
                    auto &points=g.paths[index].points;
                    if (selected.isEmpty()) points[mark].kind=SpacingKind(i);
                    else for (int j:selected) points[j].kind=SpacingKind(i);
                });
        });
    }
    create=new QPushButton("Create timed drawings");
    create->setObjectName("spacingCreate");
    create->setIcon(workspaceIcon(Glyph::Drawing));
    create->setToolTip("Add a new drawing layer with one blank exposure per distinct frame and its hold. Existing artwork stays in place.");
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

void LiveSpacing::attach(QWidget *canvas) {
    bar=new QWidget(canvas);
    bar->setObjectName("spacingBar");
    bar->setAttribute(Qt::WA_StyledBackground);
    bar->hide();
    bar->setStyleSheet(ui::style(R"(
        QWidget#spacingBar {background:@panel;border:1px solid @line;border-radius:9px;}
        QComboBox,QSpinBox {background:@well;color:@text;border-radius:4px;border:1px solid @line;padding:2px;}
    )"));
    auto *row=new QHBoxLayout(bar);
    row->setContentsMargins(5,4,5,4);
    row->setSpacing(3);
    auto button=[&](QString id,Glyph icon,QString tip,auto fn) {
        auto *b=new QPushButton;
        b->setObjectName("spacing"+id);
        iconButton(b,icon,tip,29);
        row->addWidget(b);
        connect(b,&QPushButton::clicked,this,fn);
        return b;
    };
    drawButton=button("Draw",Glyph::Pen,"Draw a new path",[this]{if (!creating) newPath();else refresh();});
    editButton=button("Edit",Glyph::Edit,"Move points or drag a box around them",[this]{
        selectPath(std::clamp(index,0,std::max(0,int(guide().paths.size())-1)));
    });
    for (auto *button:{drawButton,editButton}) {
        button->setCheckable(true);
        button->setText(button==drawButton?"Draw":"Edit");
        button->setFixedWidth(68);
    }
    lineButton=button("Line",Glyph::SpacingLine,"Straight line",[this](bool on){straight=on;});
    lineButton->setCheckable(true);
    quickEase=new QComboBox;
    quickEase->setObjectName("spacingQuickEase");
    quickEase->setAccessibleName("Point distribution");
    quickEase->addItems(options);
    quickEase->setFixedSize(110,28);
    row->addWidget(quickEase);
    connect(quickEase,&QComboBox::activated,ease,&QComboBox::setCurrentIndex);
    barFrame=new QSpinBox;
    barFrame->setProperty("penRate",.125);
    penValue(barFrame);
    barFrame->setObjectName("spacingGroupFrame");
    barFrame->setRange(1,MaxFrames);
    barFrame->setFixedSize(86,28);
    barFrame->setPrefix("F ");
    barFrame->setKeyboardTracking(false);
    barFrame->setToolTip("Assign the selected points to one frame");
    barFrame->setAccessibleName(barFrame->toolTip());
    row->addWidget(barFrame);
    connect(barFrame,&QSpinBox::valueChanged,this,[this](int f){if (!busy) setFrame(f-1);});
    assign=button("Assign",Glyph::KeyAll,"Put selected points on the playhead frame",[this]{setFrame(s.target.frame);});
    deletePoints=button("DeletePoints",Glyph::Trash,"Remove selected points",[this]{removeMark();});
    overflow=button("More",Glyph::More,"More spacing actions",[this]{
        QMenu menu;
        menu.setObjectName("spacingOverflow");
        for (int i=0;i<options.size();++i) {
            auto *a=menu.addAction(options[i],this,[this,i]{ease->setCurrentIndex(i);});
            a->setCheckable(true);a->setChecked(i==ease->currentIndex());
        }
        if (!selected.isEmpty()) {
            menu.addSeparator();
            menu.addAction("Set to playhead frame",this,[this]{setFrame(s.target.frame);});
            menu.addAction("Remove selected points",this,[this]{removeMark();});
        }
        menu.exec(overflow->mapToGlobal(QPoint(0,0)));
    });
    canvas->installEventFilter(this);
    sync();
}

bool LiveSpacing::eventFilter(QObject *object,QEvent *event) {
    if (bar && object==bar->parentWidget() && event->type()==QEvent::Resize) layoutBar();
    return CanvasInspector::eventFilter(object,event);
}

void LiveSpacing::showBar(bool visible) {
    if (!bar || visible==!bar->isHidden()) return;
    bar->setVisible(visible);
    if (visible) {layoutBar();bar->raise();}
}

void LiveSpacing::layoutBar() {
    if (!bar) return;
    const auto *canvas=bar->parentWidget();
    const int width=canvas->width();
    const bool editing=mode==Mode::Edit;
    const bool picked=editing && !selected.isEmpty();
    drawButton->setChecked(!editing);
    editButton->setChecked(editing);
    drawButton->setEnabled(guide().paths.size()<MaxSpacingPaths);
    editButton->setEnabled(!guide().paths.isEmpty());
    lineButton->setVisible(!editing);
    lineButton->setChecked(straight);
    const bool full=width>=(picked?438:315);
    quickEase->setVisible(full);
    overflow->setVisible(!full);
    for(auto *b:{drawButton,editButton}) {
        b->setText(width>=350?(b==drawButton?"Draw":"Edit"):"");
        b->setFixedWidth(width>=350?68:30);
    }
    quickEase->setCurrentIndex(ease->currentIndex());
    assign->setVisible(picked && selected.size()>1 && width>=205);
    deletePoints->setVisible(picked && width>=328);
    barFrame->setVisible(picked && width>=285);
    if (picked) {
        const QSignalBlocker block(barFrame);
        barFrame->setValue(when->value());
    }
    bar->setEnabled(!guide().locked && guide().visible && guide().opacity);
    bar->adjustSize();
    bar->move(std::max(0,(width-bar->width())/2),std::max(0,canvas->height()-bar->height()-12));
}

void LiveSpacing::distribute(int choice) {
    if (!path() || guide().locked) {refresh();return;}
    auto g=guide();
    auto &p=g.paths[index];
    p.ease=SpacingEase(choice);
    if (p.points.isEmpty() && choice!=manual) {
        if (!generate(p)) {refresh();return;}
    } else redistribute(p);
    write(std::move(g));
}

const SpacingPath *LiveSpacing::path() const {
    return !creating && index>=0 && index<guide().paths.size() ? &guide().paths[index] : nullptr;
}

void LiveSpacing::clearPoints() {
    selected.clear();
    selectedFrame=-1;
    mark=-1;
}

void LiveSpacing::selectPoints(QSet<int> points,int primary) {
    selected=std::move(points);
    mark=primary;
    selectedFrame=s.target.frame;
}

void LiveSpacing::newPath() {
    clearPoints();
    creating=true;
    mode=Mode::Draw;
    straight=false;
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
    selectPath(std::clamp(i<0 ? (switched?0:index) : i,0,int(guide().paths.size())-1));
    if (path() && point>=0) choose(point);
}

void LiveSpacing::selectPath(int i) {
    if (i<0 || i>=guide().paths.size()) return;
    clearPoints();
    creating=false;
    index=i;
    mode=Mode::Edit;
    refresh();
}

void LiveSpacing::choose(int point) {
    if (!path() || point<0 || point>=path()->points.size()) return;
    if (seek) seek(path()->points.at(point).frame);
    selectPoints({point},point);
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
        mode=creating?Mode::Draw:Mode::Edit;
        clearPoints();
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
    rangePane->setEnabled(editable);
    if (p) {
        first->setValue(p->first+1);last->setValue(p->last+1);
        step->setValue(p->step);
        ease->setCurrentIndex(int(p->ease));
        graph->sync(p->curve,std::clamp(double(s.target.frame-p->first)/std::max(1,p->last-p->first),0.,1.));
    }
    graph->setVisible(ease->currentIndex()==custom);
    const int span=last->value()-first->value()+1;
    const bool automatic=ease->currentIndex()!=manual;
    step->setEnabled(automatic);
    regenerate->setEnabled(p && automatic);
    counter->setText(QString("%1 pts · %2 s").arg(p?p->points.size():automatic?1+(span-1)/step->value():0)
                     .arg(double(span)/s.project.doc.fps,0,'f',2));
    if (!p || (selected.size()<2 && selectedFrame!=s.target.frame) ||
        std::any_of(selected.cbegin(),selected.cend(),[&](int i){return i<0 || i>=p->points.size();}))
        clearPoints();
    if (selected.isEmpty()) mark=(!p?-1:spacingIndexAt(*p,s.target.frame));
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
            when->setRange(1,MaxFrames);
            when->setValue(pt.frame+1);
            const int count=spacingHoldEnd(*p,mark)-pt.frame+1;
            hold->setRange(1,MaxFrames-p->last-1+count);
            hold->setValue(count);
        } else {when->setRange(1,MaxFrames);when->setValue(s.target.frame+1);hold->setValue(1);}
        for (int i=0;i<3;++i) {
            kinds[i]->setEnabled(active && editable);
            kinds[i]->setChecked(active && int(p->points[mark].kind)==i);
        }
    }
    layoutBar();
    hint->setText(g.locked?"Unlock the layer to edit points.":
        !g.visible || !g.opacity?"Show the layer and raise its opacity to edit.":
        creating?"Draw a path. Hold Shift for a straight line.":
        selected.size()>1?QString("%1 points · Choose a frame or use the diamond to share the playhead frame.").arg(selected.size()):
        "Drag points or the path. Drag a box to select. Tap the line to add a point.");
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
    p.step=step->value();
    p.ease=SpacingEase(ease->currentIndex());
    p.curve=graph->curve;
    if (p.ease==SpacingEase::Manual) return true;
    auto points=spaceEvenly(p.first,p.last,p.step,p.ease,p.curve);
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
    int count=0,previous=-1;
    for (const auto &point:path()->points) {
        if (point.frame!=previous) ++count;
        previous=point.frame;
    }
    if (end-begin+1<count) {
        if (notice) notice("Allow one frame per pose or group points before shortening the path.");
        refresh();return;
    }
    change([=,this](auto &g) {
        auto &p=g.paths[index];
        const double rate=double(end-begin)/std::max(1,p.last-p.first);
        int low=begin,prior=-1,remaining=count;
        for (auto &pt:p.points) {
            if (pt.frame!=prior) {
                prior=pt.frame;
                low=std::clamp(begin+qRound((prior-p.first)*rate),low,end-(--remaining))+1;
            }
            pt.frame=low-1;
        }
        p.first=begin;p.last=end;
    });
}

void LiveSpacing::setFrame(int frame) {
    if (!path() || mark<0 || guide().locked || frame<0 || frame>=MaxFrames) return;
    const QSet<int> indices=selected.isEmpty()?QSet<int>{mark}:selected;
    auto g=guide();
    auto &p=g.paths[index];
    QVector<SpacingPoint> moved;
    for (int i=0;i<p.points.size();++i)
        if (indices.contains(i)) {
            moved.append(p.points[i]);
            moved.last().frame=frame;
        }
    for (int i=int(p.points.size())-1;i>=0;--i) if (indices.contains(i)) p.points.removeAt(i);
    const int at=int(std::upper_bound(p.points.cbegin(),p.points.cend(),frame,
        [](int f,const SpacingPoint &point){return f<point.frame;})-p.points.cbegin());
    auto rest=p.points.mid(at);
    p.points.resize(at);
    p.points+=moved;
    p.points+=rest;
    p.first=std::min(p.first,frame);
    p.last=std::max(p.last,frame);
    clearPoints();
    if (write(std::move(g))) {
        if (seek) seek(frame);
        QSet<int> result;
        for (int i=0;i<moved.size();++i) result.insert(at+i);
        selectPoints(result,at);
        refresh();
    }
}

void LiveSpacing::setHold(int count) {
    if (!path() || mark<0 || guide().locked) return;
    const int frame=path()->points.at(mark).frame;
    const int delta=frame+count-1-spacingHoldEnd(*path(),mark);
    change([=,this](auto &g){
        auto &p=g.paths[index];
        for (auto &point:p.points) if (point.frame>frame) point.frame+=delta;
        p.last+=delta;
    });
    if (seek) seek(frame);
}

void LiveSpacing::removeMark() {
    if (!path() || mark<0 || guide().locked) return;
    const QSet<int> indices=selected.isEmpty()?QSet<int>{mark}:selected;
    clearPoints();
    change([this,indices](auto &g){
        auto &p=g.paths[index];
        for (int i=int(p.points.size())-1;i>=0;--i) if (indices.contains(i)) p.points.removeAt(i);
        p.ease=SpacingEase::Manual;
    });
}

void LiveSpacing::setPoint(QPointF pos) {
    if (!path() || guide().locked) return;
    const int frame=s.target.frame;
    if (path()->points.size()>=MaxSpacingPoints) {
        if (notice) notice("A path can have 4,096 points.");
        return;
    }
    auto g=guide();
    auto &p=g.paths[index];
    const SpacingCurve curve(p.line);
    const auto it=std::upper_bound(p.points.cbegin(),p.points.cend(),frame,
        [](int f,const SpacingPoint &p){return f<p.frame;});
    const int at=int(it-p.points.cbegin());
    p.points.insert(at,SpacingPoint{frame,curve.nearest(pos),p.points.isEmpty()?SpacingKind::Key:SpacingKind::Inbetween});
    p.first=std::min(p.first,frame);
    p.last=std::max(p.last,frame);
    p.ease=SpacingEase::Manual;
    if (write(std::move(g))) {selectPoints({at},at);refresh();}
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
        mode=Mode::Edit;
        clearPoints();
    }
    if (!write(std::exchange(draft,{})) && drawing) newPath();
}

bool LiveSpacing::press(QPointF pos,const QTransform &stage,Qt::KeyboardModifiers mods) {
    if (drag!=Drag::None || guide().locked || !guide().visible || !guide().opacity) return false;
    start=stage.inverted().map(pos);
    const QRectF paper({},s.project.doc.size);
    if (!paper.contains(start)) return false;
    if (mode==Mode::Draw) {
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
    const bool extend=mods.testFlag(Qt::ShiftModifier) || mods.testFlag(Qt::ControlModifier);
    const int target=hit(pos,stage);
    if (target>=0) {
        const int frame=path()->points[target].frame;
        if (extend) {
            auto points=selected;
            if (points.contains(target)) points.remove(target);else points.insert(target);
            const int primary=points.isEmpty()?-1:points.contains(target)?target:*std::min_element(points.cbegin(),points.cend());
            selectPoints(points,primary);
            refresh();
            return true;
        }
        const bool group=selected.contains(target) && selected.size()>1;
        if (!group && seek && frame!=s.target.frame) seek(frame);
        if (!path() || target>=path()->points.size()) return false;
        selectPoints(group?selected:QSet<int>{target},target);
        startDrag(Drag::Point);
        grab=SpacingCurve(path()->line).position(path()->points[target])-start;
    } else {
        const SpacingCurve curve(path()->line);
        const bool onPath=QLineF(stage.map(curve.at(curve.nearest(start))),pos).length()<=8;
        prior=selected;
        box=QRectF(pos,pos);
        startDrag(onPath && !extend ? Drag::Path : Drag::Box);
    }
    return true;
}

void LiveSpacing::move(QPointF pos,const QTransform &stage,Qt::KeyboardModifiers mods,bool final) {
    if (drag==Drag::None || drag==Drag::Opacity || drag==Drag::Curve) return;
    if (version!=s.version || scene!=s.project.doc.activeScene) {cancel();return;}
    auto v=stage.inverted().map(pos);
    const auto size=s.project.doc.size;
    v={std::clamp(v.x(),0.,double(size.width())),std::clamp(v.y(),0.,double(size.height()))};
    if (drag==Drag::Draw) {
        auto &line=draft.paths.last().line;
        if (straight || mods.testFlag(Qt::ShiftModifier)) line={start,v};
        else if (final || QLineF(stage.map(line.last()),pos).length()>=1.) {
            if (line.size()>=MaxSpacingVertices*2) line=simplifySpacingLine(line,.5);
            line.append(v);
        }
        if (final) {
            const double scale=std::hypot(stage.m11(),stage.m12());
            if (!straight) line=simplifySpacingLine(line,.65/std::max(.001,scale));
            if (SpacingCurve(line).length()*scale<5) {cancel();return;}
        }
    } else if (drag==Drag::Box || drag==Drag::Path) {
        box=QRectF(stage.map(start),pos).normalized();
        const bool tap=box.width()+box.height()<5;
        if (final && tap) {
            const bool addHere=drag==Drag::Path || mods.testFlag(Qt::ShiftModifier);
            drag=Drag::None;
            draft={};
            clearPoints();
            if (addHere) setPoint(start);
            else refresh();
            return;
        }
        if (drag==Drag::Path) {
            auto &line=draft.paths[index].line;
            for (int i=0;i<line.size();++i) line[i]=path()->line.at(i)+v-start;
        } else {
            const bool extend=mods.testFlag(Qt::ShiftModifier) || mods.testFlag(Qt::ControlModifier);
            QSet<int> points=extend?prior:QSet<int>{};
            const SpacingCurve curve(path()->line);
            for (int i=0;i<path()->points.size();++i)
                if (box.contains(stage.map(curve.position(path()->points[i])))) points.insert(i);
            selectPoints(points,points.isEmpty()?-1:*std::min_element(points.cbegin(),points.cend()));
        }
    } else {
        auto &p=draft.paths[index];
        const SpacingCurve curve(p.line);
        const bool free=mods.testFlag(Qt::AltModifier);
        const double shift=curve.nearest(v+grab)-path()->points[mark].distance;
        for (int i:selected) {
            auto &pt=p.points[i];
            pt=path()->points[i];
            if (v==start) continue;
            if (free) pt.offset+=v-start;
            else {
                pt.distance=std::clamp(pt.distance+shift,0.,1.);
                pt.offset={};
            }
        }
        p.ease=p.points==path()->points?path()->ease:SpacingEase::Manual;
    }
    if (final) finishDrag();
}

bool LiveSpacing::cancel() {
    if (drag==Drag::None) return false;
    if (drag==Drag::Box) selectPoints(prior,prior.isEmpty()?-1:*std::min_element(prior.cbegin(),prior.cend()));
    if (drag==Drag::Curve) graph->cancel();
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
    paintSpacing(p,g,s.target.frame,stage,selected,mark,this->selected);
    if (drag==Drag::Box) {
        p.save();
        p.resetTransform();
        QColor fill(ui::accent);
        p.setPen(QPen(fill,1.5,Qt::DashLine));
        fill.setAlpha(38);
        p.setBrush(fill);
        p.drawRect(box);
        p.restore();
    }
}

Qt::CursorShape LiveSpacing::cursorAt(QPointF pos,const QTransform &stage) const {
    if (guide().locked || !guide().visible || !guide().opacity) return Qt::ForbiddenCursor;
    if (mode==Mode::Edit && path()) {
        if (hit(pos,stage)>=0) return Qt::OpenHandCursor;
        const SpacingCurve curve(path()->line);
        if (QLineF(pos,stage.map(curve.at(curve.nearest(stage.inverted().map(pos))))).length()<=8)
            return Qt::SizeAllCursor;
    }
    return Qt::CrossCursor;
}
} // namespace cel
