#include "live_gradient.h"
#include "ui_theme.h"
#include "inline_color.h"
#include "rig.h"
#include "workspace_icons.h"
#include <QtWidgets>
#include <algorithm>
#include <cmath>

namespace cel {
namespace {
constexpr double bound=HandleLimit;
const QColor defaultEndColor("#73ebd3"),ink(ui::well);
QHBoxLayout *line(QVBoxLayout *parent) {
    auto *l=new QHBoxLayout;
    l->setSpacing(4);
    parent->addLayout(l);
    return l;
}
QPushButton *action(QBoxLayout *bar,Glyph glyph,QString name,QString tip) {
    auto *b=new QPushButton;
    b->setObjectName(name);
    iconButton(b,glyph,tip,27);
    bar->addWidget(b);
    return b;
}
QComboBox *choices(QBoxLayout *bar,QString name,QString tip,QStringList entries={}) {
    auto *c=new QComboBox;
    c->setObjectName(name);
    c->setToolTip(tip);
    c->setAccessibleName(tip);
    c->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Fixed);
    c->addItems(entries);
    bar->addWidget(c,1);
    return c;
}
QDoubleSpinBox *number(QBoxLayout *bar,QString name,QString tip,double lo,double hi) {
    auto *n=new QDoubleSpinBox;
    n->setObjectName(name);
    n->setToolTip(tip);
    n->setAccessibleName(tip);
    n->setButtonSymbols(QAbstractSpinBox::NoButtons);
    n->setKeyboardTracking(false);
    n->setRange(lo,hi);
    n->setAlignment(Qt::AlignRight);
    n->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Fixed);
    bar->addWidget(n,1);
    return n;
}
void marker(QPainter &p,QPointF center,QColor color,bool selected,double radius) {
    p.setPen(QPen(ink,4.5));
    p.setBrush(ink);
    p.drawEllipse(center,radius,radius);
    p.setPen(QPen(selected?QColor(ui::accent):Qt::white,selected?2.8:1.5));
    p.setBrush(color);
    p.drawEllipse(center,radius,radius);
}
Gradient initial(const QPainterPath &path,int mode) {
    auto box=path.boundingRect();
    if (box.width()<1) box.adjust(-8,0,8,0);
    Gradient g;
    g.start=mode==2?QPointF(box.left(),box.center().y()):box.center();
    g.end={box.right(),box.center().y()};
    return g;
}
// Preserve the visible color at insertion, including translucent neighbors.
int insert(Gradient &g,double t) {
    const auto stops=g.colors();
    if (stops.size()>=MaxGradientStops || !(t>0 && t<1)) return -1;
    int index=1;
    while (stops.at(index).first<t) ++index;
    const auto &[start,a]=stops[index-1];
    const auto &[end,b]=stops[index];
    if (end==t) return -1;
    const double f=(t-start)/(end-start),u=(1-f)*a.alphaF(),v=f*b.alphaF();
    const auto mix=[&](double l,double r){return (u+v)>0 ? (l*u+r*v)/(u+v) : l*(1-f)+r*f;};
    auto c=QColor::fromRgbF(mix(a.redF(),b.redF()),mix(a.greenF(),b.greenF()),
                             mix(a.blueF(),b.blueF()),u+v);
    g.stops.insert(index-1,{t,c});
    return index;
}
void reposition(Gradient &g,int i,double t) {
    const auto stops=g.colors();
    if (i<=0 || i>=stops.size()-1) return;
    const double lo=std::min(stops[i].first,stops[i-1].first+.001);
    const double hi=std::max(stops[i].first,stops[i+1].first-.001);
    g.stops[i-1].first=std::clamp(t,lo,hi);
}

class Ramp final : public QWidget {
    double down=0,initialStop=0;
    double x(double t) const {return 10+t*(width()-20);}
    double offset(double pixel) const {return (pixel-10)/std::max(1,width()-20);}
public:
    QGradientStops stops;
    int selected=0;
    bool dragging=false;
    std::function<void(int)> choose;
    std::function<void(double)> add;
    std::function<void(double,bool)> moveStop;
    Ramp() {
        setObjectName("gradientStops");
        setAccessibleName("Gradient color stops");
        setToolTip("Click to add a stop. Drag to move it. Use arrows to select adjacent stops.");
        setFixedHeight(38);
        setCursor(Qt::PointingHandCursor);
        setFocusPolicy(Qt::StrongFocus);
    }
    void paintEvent(QPaintEvent *) override {
        if (stops.isEmpty()) return;
        QPainter p(this);
        QLinearGradient ramp(x(0),0,x(1),0);
        ramp.setStops(stops);
        p.setRenderHint(QPainter::Antialiasing);
        QPainterPath path;
        path.addRoundedRect(QRectF(x(0),2,x(1)-x(0),22),4,4);
        p.save();
        p.setClipPath(path);
        for (int y=0;y<24;y+=6) for (int col=0;col<width();col+=6)
            p.fillRect(col,y,6,6,((col+y)/6)%2?QColor(ui::dim):QColor(ui::line));
        p.fillPath(path,ramp);
        p.restore();
        for (int i=0;i<stops.size();++i) if (i!=selected)
            marker(p,{x(stops[i].first),26},stops[i].second,false,5.5);
        marker(p,{x(stops[selected].first),26},stops[selected].second,true,6.5);
    }
    void mousePressEvent(QMouseEvent *e) override {
        if (e->button()!=Qt::LeftButton || stops.isEmpty()) return;
        double distance=8;
        int best=-1;
        for (int i=0;i<stops.size();++i) {
            auto d=std::abs(e->position().x()-x(stops[i].first));
            if (d<distance) {best=i;distance=d;}
        }
        if (best<0) {add(offset(e->position().x()));return;}
        choose(best);
        down=offset(e->position().x());
        initialStop=stops[best].first;
        dragging=best>0 && best<stops.size()-1;
    }
    void mouseMoveEvent(QMouseEvent *e) override {
        if (dragging) moveStop(initialStop+(offset(e->position().x())-down),false);
    }
    void mouseReleaseEvent(QMouseEvent *e) override {
        if (e->button()==Qt::LeftButton && dragging) {
            dragging=false;
            moveStop(initialStop+(offset(e->position().x())-down),true);
        }
    }
    void keyPressEvent(QKeyEvent *e) override {
        if (e->key()==Qt::Key_Left) choose(selected-1);
        else if (e->key()==Qt::Key_Right) choose(selected+1);
        else QWidget::keyPressEvent(e);
    }
};
}

struct LiveGradient::Panel {
    LiveGradient &ui;
    Session &s;
    QComboBox *layers,*kind,*spread;
    QPushButton *fill,*stroke,*add,*remove,*eye,*newLayer,*previous,*next;
    QWidget *controls,*gradientBox,*axis,*widthRow,*fillRow;
    QLabel *status,*stopName;
    QSpinBox *path;
    QDoubleSpinBox *position,*width;
    std::array<QDoubleSpinBox *,4> coords{};
    InlineColor *color;
    Ramp *ramp;
    int layer=-1,scene=-1,index=-1,stop=0;
    bool updating=false;
    enum class Drag {None,First,Last,Translate,Create,Stop};
    Drag drag=Drag::None;
    QPointF down;
    int originalStop=0;
    QPointF stopAnchor;
    double stopOffset=0;
    struct Draft {
        Document doc;
        quint64 version;
        int row,frame;
    };
    std::optional<Draft> draft;
    const Document &doc() const {return s.project.doc;}
    const VectorShape &shape() const {return s.row().vectorArt->shapes[index];}
    const VectorShape &current() const {
        if (!draft) return shape();
        return draft->doc.layers.at(draft->row).vectorArt->shapes[index];
    }
    int count() const {return s.row().vectorArt ? int(s.row().vectorArt->shapes.size()):0;}
    bool selected() const {return index>=0 && index<count() && layer==s.row().id && scene==doc().activeScene;}
    bool valid() const {
        return selected() && (!draft || (draft->version==s.version &&
            draft->frame==s.target.frame && draft->row==s.target.row));
    }
    bool deformed() const {
        return s.row().mesh || (s.row().binding.mode!=BindMode::Off && rigOwner(doc(),s.target.row)>=0);
    }
    bool editable() const {
        return valid() && s.atSource() && !stackLocked(doc().layers,s.target.row) &&
            stackVisible(doc().layers,s.target.row);
    }
    bool handles() const {
        return eye->isChecked() && editable() && !deformed() && s.row().reveal.at(s.sourceFrame())>0;
    }
    QTransform matrix(const QTransform &view) const {
        return worldTransform(doc(),doc().size,s.target.row,s.target.frame)*view;
    }
    QPainterPath pathAtFrame() const {
        if (s.row().morph.isEmpty()) return shape().path;
        return s.row().vectorAt(s.sourceFrame()).shapes[index].path;
    }
    void repaintCanvas() {
        if (ui.preview) ui.preview(draft ? &draft->doc : nullptr);
    }
    bool discard() {
        bool active=draft || drag!=Drag::None || ramp->dragging || color->dragging();
        if (!active) return false;
        if (drag!=Drag::None) stop=originalStop;
        drag=Drag::None;
        ramp->dragging=false;
        color->cancel();
        draft.reset();
        repaintCanvas();
        return true;
    }
    bool begin() {
        if (updating || !editable()) return false;
        if (!draft) {
            if (ui.prepare) ui.prepare();
            if (!editable()) return false;
            draft.emplace(Draft{doc(),s.version,s.target.row,s.target.frame});
        }
        return true;
    }
    void apply() {
        if (!draft) return;
        const bool changed=editable() && current()!=shape();
        auto nextDoc=std::move(draft->doc);
        draft.reset();
        repaintCanvas();
        if (changed && ui.commit) {
            if (validVector(*nextDoc.layers.at(s.target.row).vectorArt)) ui.commit(std::move(nextDoc));
            else if (ui.notice) ui.notice("Choose two distinct gradient points.");
        }
        sync();
    }
    template<class F> void edit(F editShape,bool final=true) {
        if (!begin()) return;
        auto &item=draft->doc.layers[draft->row].vectorArt->shapes[index];
        editShape(item);
        if (final) apply();
        else {refresh();repaintCanvas();}
    }
    void chooseStop(int i) {
        if (!valid() || !current().gradient) return;
        stop=std::clamp(i,0,int(current().gradient->stops.size())+1);
        refresh();
        repaintCanvas();
    }
    void changeColor(QColor c,bool final) {
        if (!c.isValid()) return;
        edit([&](VectorShape &v) {
            if (stroke->isChecked()) v.stroke=c;
            else if (!v.gradient) v.fill=c;
            else if (!stop) v.gradient->first=c;
            else if (stop>v.gradient->stops.size()) v.gradient->last=c;
            else v.gradient->stops[stop-1].second=c;
        },final);
    }
    void chooseMode(int mode) {
        if (updating || mode<0) return;
        if (mode<=1 || !selected() || !shape().gradient) stop=0;
        edit([&](VectorShape &v) {
            if (mode<=1) {
                if (v.gradient) v.fill=v.gradient->first;
                v.gradient.reset();
                if (!mode) v.fill=Qt::transparent;
                else if (!v.fill.alpha()) v.fill.setAlpha(255);
            } else {
                if (!v.gradient) {
                    auto g=initial(pathAtFrame(),mode);
                    g.first=v.fill.alpha()?v.fill:QColor("#9c81ff");
                    g.last=defaultEndColor;
                    v.gradient=g;
                }
                v.gradient->radial=mode==3;
                v.gradient->conical=mode==4;
                if (mode==4) v.gradient->spread=QGradient::PadSpread;
            }
        });
    }
    void refresh() {
        if (!selected()) return;
        const QScopedValueRollback<bool> guard(updating,true);
        const auto &v=current();
        const auto &g=v.gradient;
        const bool outline=stroke->isChecked();
        const bool gradient=g.has_value() && !outline;
        fillRow->setVisible(!outline);
        widthRow->setVisible(outline);
        gradientBox->setVisible(gradient);
        axis->setVisible(gradient);
        kind->setCurrentIndex(g ? (g->conical ? 4 : g->radial ? 3 : 2) : int(v.fill.alpha()!=0));
        spread->setVisible(gradient && !g->conical);
        width->setValue(v.width);
        QColor c=outline?v.stroke:v.fill;
        if (gradient) {
            const auto stops=g->colors();
            stop=std::clamp(stop,0,int(stops.size())-1);
            c=stops[stop].second;
            spread->setCurrentIndex(int(g->spread));
            ramp->stops=stops;
            ramp->selected=stop;
            ramp->update();
            const bool inside=stop>0 && stop<stops.size()-1;
            add->setEnabled(stops.size()<MaxGradientStops);
            remove->setEnabled(inside);
            position->setEnabled(inside);
            position->setValue(100*stops[stop].first);
            stopName->setText(QString("%1/%2").arg(stop+1).arg(stops.size()));
            const double values[]{g->start.x(),g->start.y(),g->end.x(),g->end.y()};
            for (int i=0;i<4;++i) coords[i]->setValue(values[i]);
        }
        if (!color->dragging()) color->setColor(c);
    }
    void sync(int choose=-1) {
        QScopedValueRollback<bool> guard(updating,true);
        if (!valid()) discard();
        if (choose>=0 || layer!=s.row().id || scene!=doc().activeScene || index>=count() || index<0) {
            index=count()-1;
            if (choose>=0 && choose<count()) index=choose;
            else if (count()) {
                for (int i=count()-1;i>=0;--i)
                    if (s.row().vectorArt->shapes[i].gradient) {index=i;break;}
            }
            layer=s.row().id;
            scene=doc().activeScene;
            stop=0;
            fill->setChecked(true);
        }
        int shown=0;
        for (int i=0;i<doc().layers.size();++i) {
            const auto &row=doc().layers[i];
            if (!row.vectorArt || stackHidden(doc().layers,i)) continue;
            if (shown>=layers->count()) layers->addItem(row.name,i);
            else if (layers->itemData(shown).toInt()!=i || layers->itemText(shown)!=row.name) {
                layers->setItemText(shown,row.name);
                layers->setItemData(shown,i);
            }
            ++shown;
        }
        while (layers->count()>shown) layers->removeItem(layers->count()-1);
        layers->setCurrentIndex(layers->findData(s.target.row));
        layers->setEnabled(shown);
        newLayer->setEnabled(doc().layers.size()<MaxLayers);
        path->setRange(1,std::max(1,count()));
        path->setSuffix(" / "+QString::number(count()));
        path->setValue(index+1);
        previous->setEnabled(index>0);
        next->setEnabled(index+1<count());
        path->parentWidget()->setVisible(selected());
        controls->setVisible(selected());
        controls->setEnabled(editable());
        QString hint;
        if (!selected()) hint=shown ? "Choose a vector layer or use + to add one." : "Use + to add a gradient layer.";
        else if (!s.atSource()) hint=frameEditWarning(doc(),s.target.row,s.target.frame);
        else if (stackLocked(doc().layers,s.target.row)) hint="Unlock this layer or its group.";
        else if (!stackVisible(doc().layers,s.target.row)) hint="Show this layer and its group.";
        else if (deformed()) hint="Edit the original fill here. Canvas handles are hidden for deformed paths.";
        else if (s.row().reveal.at(s.sourceFrame())<=0) hint="This path is hidden at this frame.";
        status->setText(hint);
        status->setVisible(!hint.isEmpty());
        refresh();
    }
    void selectPath(int i) {
        if (updating || i<0 || i>=count()) return;
        discard();
        sync(i);
        repaintCanvas();
    }
    void buildStops(QVBoxLayout *box) {
        gradientBox=new QWidget;
        box->addWidget(gradientBox);
        auto *layout=new QVBoxLayout(gradientBox);
        layout->setSpacing(2);
        layout->setContentsMargins(0,0,0,0);
        ramp=new Ramp;
        layout->addWidget(ramp);
        auto *bar=line(layout);
        auto *prev=action(bar,Glyph::Left,"gradientPrevious","Previous stop");
        stopName=new QLabel;
        stopName->setAlignment(Qt::AlignCenter);
        stopName->setFixedWidth(std::max(35,stopName->fontMetrics().horizontalAdvance("32/32")+1));
        bar->addWidget(stopName);
        auto *following=action(bar,Glyph::Right,"gradientNext","Next stop");
        position=number(bar,"gradientPosition","Stop position",0,100);
        position->setSuffix("%");
        position->setDecimals(1);
        position->setMinimumWidth(46);
        add=action(bar,Glyph::Plus,"gradientAdd","Add a stop in the widest gap");
        remove=action(bar,Glyph::Minus,"gradientRemove","Remove stop");
        auto *reverse=action(bar,Glyph::Swap,"gradientReverse","Reverse colors");
        bar->setSpacing(2);
        for (auto *button:{prev,following,add,remove,reverse}) button->setFixedSize(25,27);
        connect(prev,&QPushButton::clicked,&ui,[this]{chooseStop(stop-1);});
        connect(following,&QPushButton::clicked,&ui,[this]{chooseStop(stop+1);});
        ramp->choose=[this](int i){chooseStop(i);};
        ramp->add=[this](double t) {
            edit([&](VectorShape &v){
                int i=insert(*v.gradient,t);
                if (i>0) stop=i;
            });
        };
        ramp->moveStop=[this](double t,bool final){
            edit([&](VectorShape &v){reposition(*v.gradient,stop,t);},final);
        };
        connect(position,&QDoubleSpinBox::valueChanged,&ui,[this](double t){
            if (!updating) ramp->moveStop(t*.01,true);
        });
        connect(add,&QPushButton::clicked,&ui,[this]{
            const auto &stops=ramp->stops;
            int best=0;
            auto gap=[&](int i){return stops[i+1].first-stops[i].first;};
            for (int i=1;i+1<stops.size();++i) if (gap(i)>gap(best)) best=i;
            ramp->add(stops[best].first+gap(best)*.5);
        });
        connect(remove,&QPushButton::clicked,&ui,[this]{
            edit([&](VectorShape &v){v.gradient->stops.removeAt(--stop);});
        });
        connect(reverse,&QPushButton::clicked,&ui,[this]{
            edit([&](VectorShape &v){
                auto &g=*v.gradient;
                std::swap(g.first,g.last);
                std::reverse(g.stops.begin(),g.stops.end());
                for (auto &point:g.stops) point.first=1.-point.first;
                stop=int(g.stops.size())+1-stop;
            });
        });
    }
    void buildAxis(QVBoxLayout *box) {
        axis=new QWidget;
        box->addWidget(axis);
        auto *layout=new QVBoxLayout(axis);
        layout->setContentsMargins(0,0,0,0);
        layout->setSpacing(4);
        auto *bar=line(layout);
        auto *heading=new QLabel("GRADIENT AXIS");
        heading->setStyleSheet(ui::style("color:@muted;font-size:11px;font-weight:600;"));
        bar->addWidget(heading,1);
        auto *fit=action(bar,Glyph::Fit,"gradientFit","Fit gradient to path");
        connect(fit,&QPushButton::clicked,&ui,[this]{
            edit([&](VectorShape &v){
                auto reset=initial(pathAtFrame(),kind->currentIndex());
                v.gradient->start=reset.start;
                v.gradient->end=reset.end;
            });
        });
        for (int i=0;i<4;++i) {
            const auto label=QString(i<2?"Start":"End");
            if (!(i%2)) {
                bar=line(layout);
                auto *l=new QLabel(label);
                l->setFixedWidth(40);
                bar->addWidget(l);
            }
            const auto xy=QString(i%2?"Y":"X");
            auto *n=coords[i]=number(bar,"gradient"+label+xy,label+" "+xy,-bound,bound);
            n->setPrefix(xy+"  ");
            n->setDecimals(1);
            connect(n,&QDoubleSpinBox::valueChanged,&ui,[this,i](double value){
                edit([&](VectorShape &v) {
                    auto &point=i<2?v.gradient->start:v.gradient->end;
                    if (i%2) point.setY(value); else point.setX(value);
                });
            });
        }
    }
    Panel(LiveGradient &u,Session &session):ui(u),s(session) {
        ui.setObjectName("liveGradient");
        auto *layout=new QVBoxLayout(&ui);
        layout->setContentsMargins(8,4,8,8);
        layout->setSpacing(6);
        auto *bar=line(layout);
        auto *title=new QLabel("GRADIENT");
        title->setStyleSheet(ui::style("font-size:11px;font-weight:600;color:@muted"));
        bar->addWidget(title,1);
        eye=action(bar,Glyph::Eye,"gradientHandles","Show gradient handles");
        eye->setCheckable(true);
        eye->setChecked(true);
        newLayer=action(bar,Glyph::Plus,"gradientNewLayer","New gradient layer");
        auto *close=action(bar,Glyph::Close,"gradientClose","Close gradients");
        connect(close,&QPushButton::clicked,&ui,[this]{if (ui.closeRequested) ui.closeRequested();});
        connect(eye,&QPushButton::toggled,&ui,[this](bool show){
            eye->setIcon(workspaceIcon(show?Glyph::Eye:Glyph::EyeOff));
            repaintCanvas();
        });
        connect(newLayer,&QPushButton::clicked,&ui,[this]{if (ui.createLayer) ui.createLayer();});
        layers=choices(line(layout),"gradientLayer","Vector layer");
        layers->setPlaceholderText("Choose a vector layer");
        connect(layers,&QComboBox::currentIndexChanged,&ui,[this](int i){
            if (updating || i<0 || !ui.chooseRow) return;
            discard();
            ui.chooseRow(layers->itemData(i).toInt());
        });
        auto *selector=new QWidget;
        auto *paths=new QHBoxLayout(selector);
        paths->setContentsMargins(0,0,0,0);
        paths->setSpacing(4);
        paths->addWidget(new QLabel("Path"),1);
        previous=action(paths,Glyph::Left,"gradientPrevPath","Previous path");
        path=new QSpinBox;
        path->setObjectName("gradientShape");
        path->setAccessibleName("Selected path");
        path->setToolTip("Click a path on the canvas or enter its number");
        path->setKeyboardTracking(false);
        path->setButtonSymbols(QAbstractSpinBox::NoButtons);
        path->setAlignment(Qt::AlignCenter);
        paths->addWidget(path,2);
        next=action(paths,Glyph::Right,"gradientNextPath","Next path");
        layout->addWidget(selector);
        connect(path,&QSpinBox::valueChanged,&ui,[this](int n){selectPath(n-1);});
        connect(previous,&QPushButton::clicked,&ui,[this]{selectPath(index-1);});
        connect(next,&QPushButton::clicked,&ui,[this]{selectPath(index+1);});
        status=new QLabel;
        status->setWordWrap(true);
        status->setStyleSheet(ui::style("color:@muted;padding:5px;"));
        layout->addWidget(status);
        auto *scroll=new QScrollArea;
        scroll->setWidgetResizable(true);
        scroll->setFrameShape(QFrame::NoFrame);
        scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        layout->addWidget(scroll,1);
        controls=new QWidget;
        scroll->setWidget(controls);
        auto *box=new QVBoxLayout(controls);
        box->setContentsMargins(0,2,3,4);
        box->setSpacing(7);
        bar=line(box);
        auto tab=[&](QString text,Glyph glyph){
            auto *b=new QPushButton(workspaceIcon(glyph),text);
            b->setObjectName("gradient"+text);
            b->setCheckable(true);
            b->setAutoExclusive(true);
            bar->addWidget(b,1);
            return b;
        };
        fill=tab("Fill",Glyph::Fill);
        stroke=tab("Stroke",Glyph::Pen);
        fill->setChecked(true);
        connect(stroke,&QPushButton::toggled,&ui,[this]{
            if (!updating) {refresh();repaintCanvas();}
        });
        auto row=[&](QWidget *&container){
            container=new QWidget;
            auto *l=new QHBoxLayout(container);
            l->setContentsMargins(0,0,0,0);
            box->addWidget(container);
            return l;
        };
        bar=row(fillRow);
        kind=choices(bar,"fillType","Fill type",{"No fill","Solid","Linear","Radial","Conical"});
        spread=choices(bar,"gradientSpread","Spread",{"Pad","Reflect","Repeat"});
        connect(kind,&QComboBox::currentIndexChanged,&ui,[this](int i){chooseMode(i);});
        connect(spread,&QComboBox::currentIndexChanged,&ui,[this](int i){
            edit([&](VectorShape &v){v.gradient->spread=QGradient::Spread(i);});
        });
        bar=row(widthRow);
        bar->addWidget(new QLabel("Width"),1);
        width=number(bar,"gradientStrokeWidth","Stroke width",0,MaxBrushSize);
        width->setSuffix(" px");
        connect(width,&QDoubleSpinBox::valueChanged,&ui,[this](double n){
            edit([&](VectorShape &v){v.width=n;});
        });
        buildStops(box);
        color=new InlineColor;
        color->setObjectName("gradientColor");
        box->addWidget(color);
        color->changed=[this](QColor c,bool final){changeColor(c,final);};
        color->pickRequested=[this]{
            if (ui.pick && editable()) {
                ui.pick([this,id=layer,i=index,j=stop,pen=stroke->isChecked(),version=s.version](QColor c){
                    if (editable() && id==layer && i==index && j==stop && pen==stroke->isChecked() && version==s.version)
                        changeColor(c,true);
                });
            }
        };
        buildAxis(box);
        box->addStretch();
        sync();
    }
    // Axis math stays in the path's own coordinate space through arbitrary
    // parent transforms, nonuniform scaling and a rotated canvas.
    static QPointF along(const Gradient &g,double t) {
        QLineF edge(g.start,g.end);
        if (!g.conical) return edge.pointAt(t);
        edge.setAngle(edge.angle()+360*t);
        return edge.p2();
    }
    static double parameter(const Gradient &g,QPointF pt) {
        const QLineF edge(g.start,g.end);
        if (g.conical) return edge.angleTo(QLineF(g.start,pt))/360.;
        const auto axis=g.end-g.start;
        return QPointF::dotProduct(axis,pt-g.start)/QPointF::dotProduct(axis,axis);
    }
    static QPainterPath axisPath(const Gradient &g) {
        QPainterPath curve;
        if (g.radial || g.conical) {
            const auto radius=QLineF(g.start,g.end).length();
            curve.addEllipse(g.start,radius,radius);
        }
        curve.moveTo(g.start);
        curve.lineTo(g.end);
        return curve;
    }
    void draw(QPainter &p,const QTransform &view) const {
        if (!handles()) return;
        const auto transform=matrix(view);
        if (!transform.isInvertible()) return;
        p.save();
        p.resetTransform();
        p.setRenderHint(QPainter::Antialiasing);
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(ui::alpha(QColor(ui::accent),185),1,Qt::DashLine));
        p.drawPath(transform.map(pathAtFrame()));
        const auto &v=current();
        if (fill->isChecked() && v.gradient) {
            const auto &g=*v.gradient;
            const auto curve=transform.map(axisPath(g));
            p.setPen(QPen(ui::alpha(ink,195),3));
            p.drawPath(curve);
            p.setPen(QPen(Qt::white,1));
            p.drawPath(curve);
            auto stops=g.colors();
            auto handle=[&](int i){
                const auto pt=i==0 ? g.start : i==stops.size()-1 ? g.end : along(g,stops[i].first);
                marker(p,transform.map(pt),stops[i].second,i==stop,i==0 || i==stops.size()-1?7:5.5);
            };
            for (int i=0;i<stops.size();++i) if (i!=stop) handle(i);
            handle(stop);
        }
        p.restore();
    }
    int hit(const Gradient &g,QPointF point,const QTransform &transform) const {
        auto best=-1;
        double d=11;
        auto test=[&](int i,QPointF pt){
            const auto dist=QLineF(transform.map(pt),point).length();
            if (dist<d) {best=i;d=dist;}
        };
        test(0,g.start);
        test(int(g.stops.size())+1,g.end);
        for (int i=0;i<g.stops.size();++i) test(i+1,along(g,g.stops[i].first));
        return best;
    }
    int pathHit(QPointF point,const QTransform &transform) const {
        auto art=s.row().vectorAt(s.sourceFrame());
        const auto local=transform.inverted().map(point);
        QPainterPathStroker strokeTest;
        strokeTest.setWidth(10);
        for (int i=int(art.shapes.size())-1;i>=0;--i) {
            const auto &v=art.shapes.at(i);
            if ((v.gradient || v.fill.alpha()) && v.path.contains(local)) return i;
            const auto box=transform.mapRect(v.path.controlPointRect().adjusted(-v.width,-v.width,v.width,v.width));
            if (!box.adjusted(-6,-6,6,6).contains(point)) continue;
            if (strokeTest.createStroke(transform.map(v.path)).contains(point)) return i;
            if (v.width>0 && v.stroke.alpha()) {
                QPainterPathStroker wide;
                wide.setWidth(v.width);
                wide.setCapStyle(v.cap);
                wide.setJoinStyle(v.join);
                if (wide.createStroke(v.path).contains(local)) return i;
            }
        }
        return -1;
    }
    bool start(QPointF pt,const QTransform &view,Qt::KeyboardModifiers mods) {
        if (!handles() || draft) return false;
        const auto transform=matrix(view);
        if (!transform.isInvertible()) return false;
        const auto at=transform.inverted().map(pt);
        down=at;
        originalStop=stop;
        if (shape().gradient && fill->isChecked()) {
            const auto g=*shape().gradient;
            const int i=hit(g,pt,transform);
            if (i>=0) {
                if (!begin()) return false;
                drag=mods.testFlag(Qt::AltModifier) ? Drag::Translate : i==0 ? Drag::First :
                    i==g.stops.size()+1 ? Drag::Last : Drag::Stop;
                if (drag==Drag::Stop) {
                    stopOffset=g.stops.at(i-1).first;
                    stopAnchor=along(g,stopOffset);
                }
                chooseStop(i);
                return true;
            }
            const auto t=parameter(g,at);
            if (t>0 && t<1 && QLineF(transform.map(along(g,t)),pt).length()<5) {
                if (!begin()) return false;
                drag=Drag::Translate;
                if (!mods.testFlag(Qt::AltModifier)) edit([&](VectorShape &v){
                    const auto n=insert(*v.gradient,t);
                    if (n>0) {stop=n;drag=Drag::Stop;stopOffset=t;stopAnchor=along(g,t);}
                },false);
                return true;
            }
        }
        int i=pathHit(pt,transform);
        if (i<0) return false;
        if (index!=i) selectPath(i);
        if (!fill->isChecked()) return true;
        if (!begin()) return false;
        originalStop=stop;
        drag=Drag::Create;
        return true;
    }
    void moveTo(QPointF pt,const QTransform &view,Qt::KeyboardModifiers mods,bool final) {
        if (drag==Drag::None) return;
        if (!editable()) {discard();sync();return;}
        const auto transform=matrix(view);
        const auto actual=transform.inverted().map(pt),delta=actual-down;
        const auto moved=QLineF(transform.map(down),pt).length();
        if (drag==Drag::Create && moved<3) {
            if (final) {discard();refresh();}
            return;
        }
        const auto action=drag;
        if (final) drag=Drag::None;
        edit([&](VectorShape &v){
            if (action==Drag::Stop) {
                auto &g=*v.gradient;
                const double t=moved<.5 ? stopOffset : parameter(g,stopAnchor+delta);
                reposition(g,stop,t);
                return;
            }
            const auto &original=shape();
            Gradient g;
            if (original.gradient) g=*original.gradient;
            else {
                g.first=original.fill.alpha()?original.fill:QColor("#9c81ff");
                g.last=defaultEndColor;
            }
            if (action==Drag::Translate) {g.start+=delta;g.end+=delta;}
            else {
                if (action==Drag::Create) {g.start=down;g.end=actual;stop=0;}
                else if (action==Drag::First) g.start+=delta;
                else g.end+=delta;
                if (mods.testFlag(Qt::ShiftModifier)) {
                    auto &target=action==Drag::First?g.start:g.end;
                    QLineF ray(action==Drag::First?g.end:g.start,target);
                    ray.setAngle(std::round(ray.angle()/15.)*15.);
                    target=ray.p2();
                }
            }
            auto bounded=[](QPointF point){return std::abs(point.x())<=bound && std::abs(point.y())<=bound;};
            if (bounded(g.start) && bounded(g.end) && g.start!=g.end) v.gradient=g;
        },final);
    }
};

LiveGradient::LiveGradient(Session &s,QWidget *parent)
    : CanvasInspector(parent),panel(std::make_unique<Panel>(*this,s)) {}
LiveGradient::~LiveGradient()=default;
void LiveGradient::open(int shape) {
    panel->discard();
    panel->layer=-1;
    panel->eye->setChecked(true);
    panel->sync(shape);
    panel->repaintCanvas();
}
void LiveGradient::sync() {panel->sync();}
void LiveGradient::overlay(QPainter &p,const QTransform &view) const {panel->draw(p,view);}
bool LiveGradient::press(QPointF pt,const QTransform &view,Qt::KeyboardModifiers keys) {
    return panel->start(pt,view,keys);
}
void LiveGradient::move(QPointF pt,const QTransform &view,Qt::KeyboardModifiers keys,bool final) {
    panel->moveTo(pt,view,keys,final);
}
bool LiveGradient::cancel() {
    if (!panel->discard()) return false;
    panel->sync();
    return true;
}
Qt::CursorShape LiveGradient::cursorAt(QPointF pt,const QTransform &view) const {
    if (!panel->handles()) return Qt::ArrowCursor;
    auto &g=panel->current().gradient;
    if (g && panel->fill->isChecked() && panel->hit(*g,pt,panel->matrix(view))>=0)
        return Qt::SizeAllCursor;
    return Qt::CrossCursor;
}
}
