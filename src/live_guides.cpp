#include "live_guides.h"
#include "pen_value.h"
#include "slider_style.h"
#include "ui_theme.h"
#include "inline_color.h"
#include "workspace_icons.h"
#include <QtWidgets>
#include <algorithm>
#include <array>
#include <cmath>

namespace cel {
namespace {
using Mode=SymmetryMode;
const QColor handleColor(ui::accent);

bool grid(const DrawingGuide &g) {
    return g.mode==GuideMode::Grid || g.mode==GuideMode::Isometric;
}
int points(const DrawingGuide &g) {
    return g.mode==GuideMode::ThreePoint ? 3 : g.mode==GuideMode::TwoPoint ? 2 : 1;
}
template<class Guide> auto &point(Guide &g,int i) {
    if (grid(g) || g.mode==GuideMode::Fisheye) return g.origin;
    return i==0 ? g.first : i==1 ? g.second : g.third;
}
template<class Guide> auto &ink(Guide &g,int i) {
    return i==0 ? g.color : i==1 ? g.secondColor : g.thirdColor;
}
QPointF pixel(QPointF pos,QSize page) {
    return {pos.x()*page.width(),pos.y()*page.height()};
}
QPointF unit(double degrees) {
    const auto a=qDegreesToRadians(degrees);
    return {std::cos(a),std::sin(a)};
}
void turn(Symmetry &s,double angle) {
    if (s.mode==Mode::Vertical || s.mode==Mode::Horizontal) s.mode=Mode::Mirror;
    s.angle=angle;
}
void changeMode(DrawingGuide &g,GuideMode next) {
    if (next==GuideMode::OnePoint && g.first==DrawingGuide{}.first) g.first={.5,.44};
    if (g.mode==GuideMode::OnePoint && next!=GuideMode::OnePoint && g.first==QPointF(.5,.44))
        g.first=DrawingGuide{}.first;
    g.mode=next;
    g.visible=true;
}

QPushButton *icon(QBoxLayout *box,QString id,Glyph glyph,QString hint,bool toggle=false) {
    auto *button=new QPushButton;
    button->setObjectName(id);
    button->setCheckable(toggle);
    iconButton(button,glyph,hint,28);
    box->addWidget(button);
    return button;
}
QPushButton *tab(QBoxLayout *box,QString id,Glyph glyph,QString name) {
    auto *button=new QPushButton(workspaceIcon(glyph),name);
    button->setObjectName(id);
    button->setCheckable(true);
    button->setCursor(Qt::PointingHandCursor);
    button->setMinimumHeight(29);
    box->addWidget(button,1);
    return button;
}
QHBoxLayout *line(QVBoxLayout *box) {
    auto *row=new QHBoxLayout;
    row->setSpacing(5);
    box->addLayout(row);
    return row;
}
QLabel *caption(QVBoxLayout *box,QString text) {
    auto *label=new QLabel(text);
    label->setStyleSheet(ui::style("font-size:11px;color:@muted;font-weight:600;padding-top:7px;"));
    box->addWidget(label);
    return label;
}
template<class Spin=QDoubleSpinBox>
Spin *field(QBoxLayout *row,QString id,QString name,double low,double high,QString suffix) {
    auto *spin=new Spin;
    spin->setRange(low,high);
    spin->setObjectName(id);
    spin->setAccessibleName(name);
    spin->setButtonSymbols(QAbstractSpinBox::NoButtons);
    spin->setKeyboardTracking(false);
    spin->setSuffix(suffix);
    spin->setAlignment(Qt::AlignRight);
    if constexpr(std::is_same_v<Spin,QDoubleSpinBox>) spin->setDecimals(1);
    penValue(spin);
    spin->setMinimumHeight(36);
    row->addWidget(spin,1);
    return spin;
}

// The hit position always stays inside the viewport, even when the true
// vanishing point is several canvas widths away. Deltas use the true point.
struct Handle {
    QPointF stage,display;
    QColor color;
    QString label;
};
class Handles {
public:
    QVector<Handle> items;
    void add(QPointF stage,const QTransform &view,QRectF bounds,QColor color,QString label={}) {
        const auto mapped=view.map(stage);
        auto pos=mapped;
        if (bounds.isValid() && !bounds.contains(pos)) {
            const auto d=pos-bounds.center();
            const auto ratio=std::max(std::abs(d.x())/bounds.width(),std::abs(d.y())/bounds.height());
            pos=bounds.center()+d*(.5/ratio);
        }
        // Keep coincident handles accessible on very small or zoomed-out pages.
        const auto free=[this](QPointF p){
            return std::none_of(items.begin(),items.end(),[p](const Handle &h){
                return QLineF(h.display,p).length()<24;
            });
        };
        if (!free(pos)) {
            const auto center=pos;
            for (int i=1;i<=3 && !free(pos);++i)
                for (int j=0;j<8;++j) {
                    const auto candidate=center+unit(j*45)*double(i*27);
                    if (free(candidate) && (!bounds.isValid() || bounds.contains(candidate))) {
                        pos=candidate;
                        break;
                    }
                }
        }
        items.append({stage,pos,color,std::move(label)});
    }
    int hit(QPointF pos) const {
        int candidate=-1;
        double best=14;
        for (int i=0;i<items.size();++i) {
            const double distance=QLineF(items.at(i).display,pos).length();
            if (distance<best) {candidate=i;best=distance;}
        }
        return candidate;
    }
};
}

struct LiveGuides::Panel {
    LiveGuides &ui;
    Session &session;
    QLabel *title;
    QPushButton *editButton,*drawButton,*guideVisible,*assist,*enabled,*axes;
    QPushButton *example;
    QWidget *guideBody,*symBody,*rotationRow,*radiusRow,*sectorsRow,*axisRow;
    QComboBox *guideMode,*symMode;
    QSlider *opacity,*spacingSlider,*angleSlider,*radiusSlider,*sectorSlider,*axisSlider;
    QSpinBox *spacing,*level,*sectors;
    QDoubleSpinBox *radius,*angle,*axis,*x,*y;
    QLabel *pointTitle,*copies,*hint;
    QScrollArea *scroll;
    std::array<QWidget *,3> coordRows;
    std::array<QPushButton *,3> coordinateButtons;
    QPushButton *centerDetails,*angleSnap;
    int activePoint=-1;
    std::array<QLabel *,3> coordNames;
    std::array<QDoubleSpinBox *,6> coords;
    std::array<QPushButton *,3> swatches;
    InlineColor *colors;
    bool mirror=false,handles=true,updating=false,ghost=false;
    int colorIndex=-1;
    QRectF viewport;
    struct Gesture {
        DrawingTools tools;
        quint64 version;
        int handle=-1;
        QPointF start,origin;
        int previousPoint;
        bool previousCenter;
    };
    std::optional<Gesture> draft;

    const Document &doc() const {return session.project.doc;}
    const DrawingTools &tools() const {
        return draft ? draft->tools : static_cast<const DrawingTools &>(doc());
    }
    double side() const {return std::min(doc().size.width(),doc().size.height());}
    void invalidate() {if (ui.preview) ui.preview(nullptr);}
    void cancel() {
        if (!draft) return;
        QScopedValueRollback<bool> guard(updating,true);
        activePoint=draft->previousPoint;
        centerDetails->setChecked(draft->previousCenter);
        draft.reset();
        colors->cancel();
        for (auto *slider:ui.findChildren<QSlider *>())
            if (slider->isSliderDown()) slider->setSliderDown(false);
        invalidate();
    }
    void begin() {
        if (draft || updating) return;
        if (ui.prepare) ui.prepare();
        draft=Gesture{doc(),session.version,-1,{},{},activePoint,centerDetails->isChecked()};
    }
    void publish(bool final) {
        if (!draft) return;
        if (draft->version!=session.version) {cancel();sync();return;}
        auto next=doc();
        static_cast<DrawingTools &>(next)=draft->tools;
        if (final) {
            draft.reset();
            invalidate();
            if (static_cast<const DrawingTools &>(next)!=static_cast<const DrawingTools &>(doc())) {
                ghost=false;
                if (ui.commit) ui.commit(std::move(next));
            }
        } else if (ui.preview) ui.preview(&next);
        sync();
    }
    template<class Fn> void change(Fn fn,bool final=true) {
        if (updating) return;
        if (!draft) begin();
        if (!draft) return;
        fn(draft->tools);
        publish(final);
    }
    template<class Fn> void guideChange(Fn fn,bool final=true) {
        change([&](DrawingTools &d){d.guide.visible=true;fn(d.guide);},final);
    }
    template<class Fn> void symChange(Fn fn,bool final=true) {
        change([&](DrawingTools &d){
            if (!d.symmetry.enabled) d.symmetry.visible=true;
            d.symmetry.enabled=true;
            fn(d.symmetry);
        },final);
    }
    void open(bool symmetry,bool fisheye) {
        cancel();
        mirror=symmetry;
        activePoint=-1;
        centerDetails->setChecked(false);
        handles=true;
        example->setChecked(false);
        colorIndex=-1;
        ghost=mirror ? !doc().symmetry.enabled : !doc().guide.visible;
        if (!mirror && fisheye) {
            guideChange([](DrawingGuide &g){
                if (g.mode!=GuideMode::Fisheye) g.assist=true;
                changeMode(g,GuideMode::Fisheye);
            });
        }
        sync();
        scroll->verticalScrollBar()->setValue(0);
        invalidate();
    }
    void setHandles(bool on) {
        cancel();
        handles=on;
        if (!on) example->setChecked(false);
        sync();
        invalidate();
    }
    void sync() {
        if (updating) return;
        QScopedValueRollback<bool> guard(updating,true);
        if (draft && draft->version!=session.version) cancel();
        const auto &g=tools().guide;
        const auto &s=tools().symmetry;
        const bool lens=g.mode==GuideMode::Fisheye;
        title->setText(mirror?"Symmetry":"Drawing guides");
        editButton->setChecked(handles);
        drawButton->setChecked(!handles);
        symBody->setVisible(mirror);
        guideBody->setVisible(!mirror);
        guideMode->setCurrentIndex(int(g.mode));
        guideVisible->setChecked(g.visible);
        assist->setChecked(g.assist);
        opacity->setValue(qRound(g.opacity*100));
        level->setValue(opacity->value());
        spacing->setMaximum(int(side()));
        spacingSlider->setMaximum(int(side()));
        spacing->setValue(qRound(g.spacing*side()));
        spacingSlider->setValue(spacing->value());
        rotationRow->setVisible(grid(g) || lens);
        radiusRow->setVisible(lens);
        angle->setValue(g.angle);
        angleSlider->setValue(qRound(g.angle*10));
        radius->setMaximum(4*side());
        radiusSlider->setMaximum(qRound(40*side()));
        radius->setValue(g.radius*side());
        radiusSlider->setValue(qRound(g.radius*side()*10));
        pointTitle->setText(lens ? "LENS CENTER" : grid(g) ? "ORIGIN" : "VANISHING POINTS");
        const auto count=points(g);
        if (activePoint>=count) activePoint=-1;
        if (colorIndex>=(lens?3:count)) colorIndex=-1;
        for (int i=0;i<3;++i) {
            coordRows[i]->setVisible(i==activePoint);
            coordinateButtons[i]->setVisible(i<count);
            coordinateButtons[i]->setChecked(i==activePoint);
            coordinateButtons[i]->setText(count==1?"Edit X / Y":QString(QChar('A'+i))+" · X / Y");
            const auto p=point(g,i);
            const auto name=grid(g) || lens ? QString("+") : QString(QChar('A'+i));
            coordNames[i]->setText(name);
            coords[i*2]->setValue(p.x()*100);
            coords[i*2+1]->setValue(p.y()*100);
            auto *swatch=swatches[i];
            swatch->setVisible(lens || i<count);
            if (!swatch->isHidden()) {
                const auto color=ink(g,i);
                const QString label=lens ? QStringList{"X","Y","Depth"}.at(i) :
                    count==1 ? color.name().toUpper() : name;
                swatch->setText(label);
                swatch->setToolTip(lens ? QStringList{"Horizontal","Vertical","Depth"}.at(i)+" lines" :
                    count==1 ? "Guide color" : "Line color "+name);
                swatch->setAccessibleName(swatch->toolTip());
                const auto style=QString("QPushButton{background:%1;color:%2;font-weight:600;border:2px solid %3;border-radius:5px;}")
                    .arg(color.name(),qGray(color.rgb())<130?"white":"black",i==colorIndex?"#ffffff":"transparent");
                if (swatch->styleSheet()!=style) swatch->setStyleSheet(style);
            }
        }
        colors->setVisible(colorIndex>=0);
        if (colorIndex>=0 && !colors->dragging()) colors->setColor(ink(g,colorIndex));
        symMode->setCurrentIndex(int(s.mode));
        enabled->setChecked(s.enabled);
        axes->setChecked(s.visible);
        const bool radial=s.mode==Mode::Rotation;
        sectorsRow->setVisible(radial || s.mode==Mode::Kaleidoscope);
        axisRow->setVisible(!radial);
        axis->setValue(s.axisDegrees());
        axisSlider->setValue(qRound(s.axisDegrees()*10));
        sectors->setValue(s.sectors);
        sectorSlider->setValue(s.sectors);
        x->setValue(s.center.x()*100);
        y->setValue(s.center.y()*100);
        copies->setText(s.enabled ? QString("×%1").arg(s.rotationCount()*(radial?1:2)) : "Off");
        const bool temporary=handles && ghost && (mirror?!s.enabled:!g.visible);
        hint->setVisible(temporary);
        hint->setText(mirror ? "Preview · Enable to draw copies" : "Preview · Use the eye to show guides");
    }
    // Keep a slider and its exact value together, sharing one change path.
    template<class Spin,class Fn>
    QWidget *setting(QVBoxLayout *box,QString id,QString title,QString suffix,double min,double max,
                     QSlider *&slider,Spin *&number,Fn apply) {
        auto *group=new QWidget;
        box->addWidget(group);
        auto *bar=new QHBoxLayout(group);
        bar->setContentsMargins(0,0,0,0);
        bar->setSpacing(5);
        auto *name=new QLabel(title);
        name->setMinimumWidth(name->fontMetrics().horizontalAdvance("Lens radius"));
        bar->addWidget(name);
        const int scale=std::is_same_v<Spin,QDoubleSpinBox> ? 10 : 1;
        slider=makePropertySlider();
        slider->setRange(qRound(min*scale),qRound(max*scale));
        slider->setObjectName(id+"Slider");
        slider->setAccessibleName(title);
        bar->addWidget(slider,1);
        number=field<Spin>(bar,id,title,min,max,suffix);
        styleSliderValue(number,76);
        bar->setStretchFactor(number,0);
        connect(number,&Spin::valueChanged,&ui,[this,apply](double value){
            if (!updating) apply(value,true);
        });
        connect(slider,&QSlider::sliderPressed,&ui,[this]{begin();});
        connect(slider,&QSlider::valueChanged,&ui,[this,slider,apply](int value){
            if (!updating) apply(double(value)/scale,!slider->isSliderDown());
        });
        connect(slider,&QSlider::sliderReleased,&ui,[this]{if (!updating) publish(true);});
        return group;
    }
    void buildGuide(QVBoxLayout *box) {
        guideBody=new QWidget;
        box->addWidget(guideBody);
        auto *column=new QVBoxLayout(guideBody);
        column->setContentsMargins(0,0,0,0);
        guideMode=new QComboBox;
        guideMode->setObjectName("guideMode");
        guideMode->setAccessibleName("Guide type");
        guideMode->addItems({"Square grid","Isometric grid","One-point perspective","Two-point perspective",
                             "Three-point perspective","Fisheye · Five-point"});
        guideMode->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Fixed);
        column->addWidget(guideMode);
        auto *bar=line(column);
        guideVisible=tab(bar,"showGuide",Glyph::Eye,"Show");
        guideVisible->setToolTip("Show guides on the canvas");
        assist=tab(bar,"guideAssist",Glyph::Magnet,"Assist");
        assist->setToolTip("Constrain pen and eraser strokes, even with guides hidden");
        auto *reset=icon(bar,"guideReset",Glyph::Reset,"Reset drawing guides");
        connect(guideMode,&QComboBox::currentIndexChanged,&ui,[this](int i){
            if (updating || i<0) return;
            colorIndex=-1;
            guideChange([&](DrawingGuide &g){changeMode(g,GuideMode(i));});
        });
        connect(guideVisible,&QPushButton::clicked,&ui,[this](bool on){
            change([&](DrawingTools &d){d.guide.visible=on;});
        });
        connect(assist,&QPushButton::clicked,&ui,[this](bool on){
            change([&](DrawingTools &d){d.guide.assist=on;});
        });
        connect(reset,&QPushButton::clicked,&ui,[this]{
            change([](DrawingTools &d){d.guide=DrawingGuide{};d.guide.visible=true;});
        });
        caption(column,"LINES");
        setting(column,"guideSpacing","Spacing"," px",1,1,spacingSlider,spacing,[this](int n,bool final){
            guideChange([&](DrawingGuide &g){g.spacing=n/side();},final);
        });
        setting(column,"guideOpacityValue","Opacity","%",0,100,opacity,level,[this](int n,bool final){
            guideChange([&](DrawingGuide &g){g.opacity=n*.01;},final);
        });
        opacity->setObjectName("guideOpacity");
        rotationRow=setting(column,"guideRotation","Rotation","°",-180,180,angleSlider,angle,
            [this](double n,bool final){
                guideChange([&](DrawingGuide &g){g.angle=n;},final);
            });
        radiusRow=setting(column,"guideRadius","Lens radius"," px",.1,4.,radiusSlider,radius,
            [this](double n,bool final){
                guideChange([&](DrawingGuide &g){g.radius=n/side();},final);
            });
        pointTitle=caption(column,"");
        auto *buttons=line(column);
        for (int i=0;i<3;++i) {
            auto *b=coordinateButtons[i]=new QPushButton;
            b->setObjectName("guidePrecision"+QString::number(i));
            b->setCheckable(true);
            b->setFixedHeight(38);
            buttons->addWidget(b,1);
            connect(b,&QPushButton::clicked,&ui,[this,i](bool on){
                activePoint=on?i:-1;
                sync();invalidate();
            });
            auto *row=coordRows[i]=new QWidget;
            column->addWidget(row);
            auto *layout=new QHBoxLayout(row);
            layout->setContentsMargins(0,0,0,0);
            layout->setSpacing(5);
            coordNames[i]=new QLabel;
            coordNames[i]->setFixedWidth(15);
            layout->addWidget(coordNames[i]);
            for (int j=0;j<2;++j) {
                const QString label=j?"Y":"X";
                auto *spin=coords[i*2+j]=field(layout,QString("guide%1%2").arg(i).arg(label),
                    QString("Guide point %1 %2").arg(i+1).arg(label),-500,600,"%");
                spin->setPrefix(label+" ");
                connect(spin,&QDoubleSpinBox::valueChanged,&ui,[this,i,j](double value){
                    guideChange([&](DrawingGuide &g){
                        auto &pos=point(g,i);
                        (j?pos.ry():pos.rx())=value/100;
                    });
                });
            }
        }
        caption(column,"LINE COLOR");
        auto *lineColors=line(column);
        for (int i=0;i<3;++i) {
            auto *swatch=swatches[i]=new QPushButton;
            swatch->setObjectName("guideColor"+QString::number(i));
            swatch->setCursor(Qt::PointingHandCursor);
            swatch->setMinimumHeight(28);
            lineColors->addWidget(swatch,1);
            connect(swatch,&QPushButton::clicked,&ui,[this,i]{
                colorIndex=colorIndex==i ? -1 : i;
                sync();
                if (colorIndex>=0)
                    QTimer::singleShot(0,&ui,[this]{scroll->ensureWidgetVisible(colors,0,6);});
            });
        }
        colors=new InlineColor;
        column->addWidget(colors);
        colors->changed=[this](QColor color,bool final){
            if (colorIndex<0 || updating || !color.isValid()) return;
            guideChange([&](DrawingGuide &g){ink(g,colorIndex)=color;},final);
        };
        colors->pickRequested=[this]{
            if (!ui.pick || colorIndex<0) return;
            ui.pick([this,i=colorIndex](QColor color){
                if (color.isValid() && colorIndex==i && !mirror)
                    guideChange([&](DrawingGuide &g){ink(g,i)=color;});
            });
        };
    }
    void buildSymmetry(QVBoxLayout *box) {
        symBody=new QWidget;
        box->addWidget(symBody);
        auto *column=new QVBoxLayout(symBody);
        column->setContentsMargins(0,0,0,0);
        auto *modeRow=line(column);
        symMode=new QComboBox;
        symMode->setObjectName("symmetryMode");
        symMode->setAccessibleName("Symmetry pattern");
        symMode->addItems({"Vertical mirror","Horizontal mirror","Four quadrants","Mirror at angle",
                           "Rotation","Kaleidoscope","Octagon"});
        symMode->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Fixed);
        modeRow->addWidget(symMode,1);
        copies=new QLabel;
        copies->setStyleSheet(ui::style("font-weight:600;color:@accent;"));
        copies->setToolTip("Number of strokes, including the original");
        modeRow->addWidget(copies);
        auto *bar=line(column);
        enabled=tab(bar,"symmetryEnabled",Glyph::Power,"Enable");
        enabled->setToolTip("Repeat strokes around the symmetry center");
        axes=tab(bar,"symmetryVisible",Glyph::Eye,"Axes");
        axes->setToolTip("Show axes on the canvas");
        auto *reset=icon(bar,"symmetryReset",Glyph::Reset,"Reset symmetry");
        connect(symMode,&QComboBox::currentIndexChanged,&ui,[this](int i){
            if (i<0) return;
            symChange([&](Symmetry &s){
                if (Mode(i)==Mode::Mirror && (s.mode==Mode::Vertical || s.mode==Mode::Horizontal)) s.angle=45;
                s.mode=Mode(i);
                if (s.mode==Mode::Vertical || s.mode==Mode::Horizontal) s.angle=s.axisDegrees();
            });
        });
        connect(enabled,&QPushButton::clicked,&ui,[this](bool on){
            change([&](DrawingTools &d){d.symmetry.enabled=on;});
        });
        connect(axes,&QPushButton::clicked,&ui,[this](bool on){
            change([&](DrawingTools &d){d.symmetry.visible=on;});
        });
        connect(reset,&QPushButton::clicked,&ui,[this]{
            change([](DrawingTools &d){d.symmetry=Symmetry{};d.symmetry.enabled=true;});
        });
        sectorsRow=setting(column,"symmetrySectors","Sectors","",2,12,sectorSlider,sectors,
            [this](int n,bool final){symChange([&](Symmetry &s){s.sectors=n;},final);});
        axisRow=setting(column,"symmetryAngle","Axis angle","°",-180,180,axisSlider,axis,
            [this](double n,bool final){symChange([&](Symmetry &s){turn(s,n);},final);});
        auto *center=line(column);
        centerDetails=tab(center,"symmetryPrecision",Glyph::Target,"Center X / Y");
        auto *position=line(column);
        x=field(position,"symmetryX","Center X",0,100,"%");
        y=field(position,"symmetryY","Center Y",0,100,"%");
        x->setPrefix("X ");
        y->setPrefix("Y ");
        auto *recenter=icon(center,"symmetryRecenter",Glyph::Reset,"Recenter");
        for (auto *spin:{x,y}) {
            spin->hide();
            connect(centerDetails,&QPushButton::toggled,spin,&QWidget::setVisible);
        }
        connect(recenter,&QPushButton::clicked,&ui,[this]{symChange([](Symmetry &s){s.center={.5,.5};});});
        connect(x,&QDoubleSpinBox::valueChanged,&ui,[this](double n){
            symChange([&](Symmetry &s){s.center.setX(n/100);});
        });
        connect(y,&QDoubleSpinBox::valueChanged,&ui,[this](double n){
            symChange([&](Symmetry &s){s.center.setY(n/100);});
        });
        column->addSpacing(8);
        example=tab(line(column),"symmetryExample",Glyph::Preview,"Preview copies");
        example->setToolTip("Show a sample stroke and its copies without adding artwork");
        connect(example,&QPushButton::clicked,&ui,[this](bool on){
            if (on) setHandles(true);
            invalidate();
        });
    }
    Panel(LiveGuides &owner,Session &s):ui(owner),session(s) {
        ui.setObjectName("liveGuides");
        ui.setStyleSheet(ui::style(R"(
            QWidget#liveGuides QScrollArea {background:transparent;border:none;}
            QWidget#liveGuides QPushButton:checked {background:@selected;border:1px solid @edge;}
        )"));
        auto *box=new QVBoxLayout(&ui);
        box->setContentsMargins(5,5,5,5);
        box->setSpacing(10);
        auto *header=line(box);
        title=new QLabel;
        title->setStyleSheet("font-weight:600;font-size:13px;");
        header->addWidget(title,1);
        auto *close=icon(header,"guidesClose",Glyph::Close,"Close drawing settings");
        connect(close,&QPushButton::clicked,&ui,[this]{if (ui.closeRequested) ui.closeRequested();});
        scroll=new QScrollArea;
        scroll->setWidgetResizable(true);
        scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        scroll->setFrameShape(QFrame::NoFrame);
        scroll->setMinimumHeight(100);
        box->addWidget(scroll,1);
        auto *properties=new QWidget;
        auto *content=new QVBoxLayout(properties);
        content->setContentsMargins(0,0,4,0);
        buildGuide(content);
        buildSymmetry(content);
        content->addStretch();
        scroll->setWidget(properties);
        properties->setAutoFillBackground(false);
        hint=new QLabel;
        hint->setStyleSheet(ui::style("color:@muted;font-size:11px;"));
        hint->setAlignment(Qt::AlignCenter);
        hint->setWordWrap(true);
        box->addWidget(hint);
        auto *footer=line(box);
        editButton=tab(footer,"guideEdit",Glyph::Move,"Handles");
        editButton->setToolTip("Move handles on the canvas. Shift snaps rotations to 15°.");
        angleSnap=new QPushButton("15°");
        angleSnap->setObjectName("guideSnapAngle");
        angleSnap->setCheckable(true);
        angleSnap->setFixedSize(44,36);
        angleSnap->setAccessibleName("Snap rotation to 15 degrees");
        footer->addWidget(angleSnap);
        drawButton=tab(footer,"guideDraw",Glyph::Pen,"Draw");
        drawButton->setToolTip("Draw with the current settings");
        connect(editButton,&QPushButton::clicked,&ui,[this]{setHandles(true);});
        connect(drawButton,&QPushButton::clicked,&ui,[this]{
            if (ghost && (mirror ? !doc().symmetry.enabled : !doc().guide.visible)) {
                if (mirror) symChange([](Symmetry &){});
                else guideChange([](DrawingGuide &){});
            }
            setHandles(false);
        });
        sync();
    }
    Handles positions(const QTransform &view) const {
        Handles result;
        if (!handles) return result;
        const auto size=doc().size;
        const auto &g=tools().guide;
        const auto &s=tools().symmetry;
        const auto edge=viewport.adjusted(17,17,-17,-17);
        const auto scale=std::max(1.e-6,std::hypot(view.m11(),view.m12()));
        const double arm=std::clamp(.3*side()*scale,58.,120.)/scale;
        auto add=[&](QPointF pos,QColor tint,QString label=QString()){
            if (!tint.alpha()) tint=handleColor;
            tint.setAlpha(255);
            result.add(pos,view,edge,tint,label);
        };
        if (mirror) {
            if ((!s.enabled && !ghost) || !s.visible) return result;
            const auto center=pixel(s.center,size);
            add(center,handleColor,"+");
            if (s.mode!=Mode::Rotation) add(center+unit(s.axisDegrees()-90)*arm,handleColor);
        } else if (g.visible || ghost) {
            const auto origin=pixel(g.origin,size);
            if (grid(g)) {
                add(origin,g.color,"+");
                add(origin+unit(g.angle+(g.mode==GuideMode::Isometric ? 30 : 0))*arm,g.color);
            } else if (g.mode==GuideMode::Fisheye) {
                add(origin,g.thirdColor,"+");
                for (int i=0;i<4;++i)
                    add(origin+unit(g.angle+90*i)*(g.radius*side()),ink(g,i%2));
            } else {
                for (int i=0;i<points(g);++i)
                    add(pixel(point(g,i),size),ink(g,i),QString(QChar('A'+i)));
            }
        }
        return result;
    }
    void sample(QPainter &p,Symmetry s) const {
        s.enabled=true;
        const auto all=symmetryTransforms(s,doc().size);
        const double w=.67*std::sin(qDegreesToRadians(180./all.size()));
        QPainterPath leaf;
        leaf.moveTo(0,-.15);
        leaf.cubicTo(-w*.9,-.31,-w*.88,-.72,0,-1);
        leaf.cubicTo(w*.9,-.78,w*.75,-.37,0,-.15);
        leaf.cubicTo(-w*.47,-.41,w*.55,-.88,w*.2,-.6);
        const auto center=pixel(s.center,doc().size);
        QTransform transform;
        transform.translate(center.x(),center.y());
        transform.rotate(s.axisDegrees()+(all.size()==2 ? 55. : 180./all.size()));
        transform.scale(.4*side(),.4*side());
        leaf=transform.map(leaf);
        for (int i=int(all.size())-1;i>=0;--i) {
            auto tint=i==0 ? QColor(ui::playhead) : handleColor;
            QPen pen(tint,2,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin);
            pen.setCosmetic(true);
            p.setPen(pen);
            tint.setAlpha(51);
            p.setBrush(tint);
            p.drawPath(all[i].map(leaf));
        }
    }
    void paint(QPainter &p,const QTransform &view) {
        viewport=p.viewport();
        if (!handles) return;
        const auto &t=tools();
        p.save();
        p.setRenderHint(QPainter::Antialiasing);
        p.save();
        p.setWorldTransform(view);
        p.setClipRect(QRectF(QPointF(),doc().size));
        // Before the first edit show the disabled aid without changing the
        // project, playback or exports. An explicit hide always wins.
        if (ghost && mirror && !t.symmetry.enabled) {
            auto s=t.symmetry;
            s.enabled=true;
            drawSymmetry(p,s,doc().size);
        } else if (ghost && !mirror && !t.guide.visible) {
            auto g=t.guide;
            g.visible=true;
            drawGuide(p,g,doc().size);
        }
        if (mirror && example->isChecked()) sample(p,t.symmetry);
        p.restore();
        const auto marks=positions(view).items;
        if (marks.size()==2 && (mirror || grid(t.guide))) {
            p.setPen(QPen(marks[1].color,1.5,Qt::DashLine));
            p.drawLine(marks[0].display,marks[1].display);
        }
        for (int i=0;i<marks.size();++i) {
            const auto &h=marks[i];
            auto delta=view.map(h.stage)-h.display;
            const auto length=std::hypot(delta.x(),delta.y());
            const bool active=draft ? draft->handle==i : mirror ? centerDetails->isChecked() && i==0 : i==activePoint;
            const int r=(h.label.isEmpty()?7:10)+(active?2:0);
            if (length>r) {
                const auto stem=h.display+delta*(r/length);
                const auto tip=h.display+delta*(std::min(length,16.)/length);
                p.setPen(QPen(h.color,2.,Qt::SolidLine,Qt::RoundCap));
                p.drawLine(stem,tip);
                if (length>16) {
                    const QPointF normal(-delta.y()/length,delta.x()/length);
                    p.drawLine(stem+normal*4,tip);
                    p.drawLine(stem-normal*4,tip);
                }
            }
            p.setPen(QPen(QColor(ui::well),4));
            p.setBrush(QColor(ui::well));
            p.drawEllipse(h.display,r,r);
            p.setPen(QPen(active?Qt::white:h.color,2));
            if (h.label.isEmpty()) p.setBrush(h.color);
            p.drawEllipse(h.display,r,r);
            if (!h.label.isEmpty()) {
                p.setPen(Qt::white);
                p.drawText(QRectF(h.display-QPointF(10,10),QSizeF(20,20)),Qt::AlignCenter,h.label);
            }
        }
        p.restore();
    }
    bool start(QPointF pos,const QTransform &view) {
        if (!handles || draft || !view.isInvertible()) return false;
        const auto marks=positions(view);
        const int i=marks.hit(pos);
        if (i<0) return false;
        begin();
        if (!draft) return false;
        draft->start=view.inverted().map(pos);
        draft->origin=marks.items.at(i).stage;
        draft->handle=i;
        if (mirror) centerDetails->setChecked(i==0);
        else activePoint=i<points(tools().guide)?i:-1;
        sync();
        invalidate();
        return true;
    }
    void drag(QPointF pos,const QTransform &view,Qt::KeyboardModifiers mods,bool final) {
        if (!draft || draft->handle<0) return;
        if (draft->version!=session.version || !view.isInvertible()) {cancel();sync();return;}
        const QPointF offset=view.inverted().map(pos)-draft->start;
        const int i=draft->handle;
        draft->tools=doc();
        if (offset.isNull()) {publish(final);return;}
        const auto stage=draft->origin+offset;
        const auto size=doc().size;
        const auto normalized=[&](double low,double high) {
            return QPointF(std::clamp(stage.x()/size.width(),low,high),
                           std::clamp(stage.y()/size.height(),low,high));
        };
        auto degrees=[&](QPointF delta,double bias) {
            auto angle=qRadiansToDegrees(std::atan2(delta.y(),delta.x()))-bias;
            if (angleSnap->isChecked() || mods.testFlag(Qt::ShiftModifier)) angle=15.*std::round(angle/15.);
            return std::remainder(angle,360.);
        };
        if (mirror) {
            auto &s=draft->tools.symmetry;
            s.enabled=true;
            if (i==0) s.center=normalized(0,1);
            else {
                const auto delta=stage-pixel(s.center,size);
                if (std::hypot(delta.x(),delta.y())>.1) turn(s,degrees(delta,-90));
            }
        } else {
            auto &g=draft->tools.guide;
            g.visible=true;
            if (i>0 && (grid(g) || g.mode==GuideMode::Fisheye)) {
                const auto delta=stage-pixel(g.origin,size);
                const auto length=std::hypot(delta.x(),delta.y());
                if (length>.1) {
                    if (grid(g)) g.angle=degrees(delta,g.mode==GuideMode::Isometric?30:0);
                    else {
                        g.radius=std::min(4.,length/side());
                        g.angle=degrees(delta,90*(i-1));
                    }
                }
            } else point(g,i)=normalized(-5,6);
        }
        publish(final);
    }
};

LiveGuides::LiveGuides(Session &s,QWidget *parent):CanvasInspector(parent),panel(std::make_unique<Panel>(*this,s)) {}
LiveGuides::~LiveGuides()=default;
void LiveGuides::open(bool symmetry,bool fisheye) {panel->open(symmetry,fisheye);}
bool LiveGuides::symmetryPage() const {return panel->mirror;}
void LiveGuides::sync() {panel->sync();}
void LiveGuides::overlay(QPainter &p,const QTransform &view) const {panel->paint(p,view);}
bool LiveGuides::press(QPointF pos,const QTransform &view,Qt::KeyboardModifiers) {return panel->start(pos,view);}
void LiveGuides::move(QPointF pos,const QTransform &view,Qt::KeyboardModifiers mods,bool final) {
    panel->drag(pos,view,mods,final);
}
bool LiveGuides::cancel() {
    if (!panel->draft) return false;
    panel->cancel();
    sync();
    return true;
}
Qt::CursorShape LiveGuides::cursorAt(QPointF pos,const QTransform &view) const {
    if (panel->draft && panel->draft->handle>=0) return Qt::ClosedHandCursor;
    if (allowsDrawing()) return Qt::CrossCursor;
    return panel->positions(view).hit(pos)>=0 ? Qt::OpenHandCursor : Qt::ArrowCursor;
}
bool LiveGuides::allowsDrawing() const {return !panel->handles;}
} // namespace cel
