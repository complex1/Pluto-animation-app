#include "live_effects.h"
#include "direct_slider.h"
#include "ui_theme.h"
#include "effect_library.h"
#include "effect_fields.h"
#include "workspace_icons.h"

#include <QtWidgets>
#include <algorithm>
#include <array>
#include <cmath>

namespace cel {
namespace {
Effect freshEffect(Fx type) {
    auto effect=makeEffect(type);
    if (type==Fx::Pixelate) {
        effect.params[1].base=effect.params[2].base=50;
        effect.params[3].base=1;
    }
    return effect;
}

QPushButton *action(QBoxLayout *bar,QString id,Glyph icon,QString hint) {
    auto *b=new QPushButton;
    b->setObjectName(id);
    iconButton(b,icon,hint,27);
    bar->addWidget(b);
    return b;
}
QHBoxLayout *line(QBoxLayout *parent) {
    auto *bar=new QHBoxLayout;
    bar->setSpacing(4);
    parent->addLayout(bar);
    return bar;
}
QComboBox *choice(QBoxLayout *bar,QString id,QString label,const QStringList &values) {
    auto *b=new QComboBox;
    b->setObjectName(id);
    b->setAccessibleName(label);
    b->setToolTip(label);
    b->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Fixed);
    b->addItems(values);
    bar->addWidget(b,1);
    return b;
}

// Select the target of the keyboard commands even when the field has
// only received focus. Qt also routes spin-box clicks to a child line edit.
class PropertyFocus final : public QObject {
    std::function<void()> select;
    bool eventFilter(QObject *,QEvent *e) override {
        if (e->type()==QEvent::MouseButtonPress) select();
        if (e->type()==QEvent::FocusIn) {
            const auto reason=static_cast<QFocusEvent *>(e)->reason();
            if (reason==Qt::MouseFocusReason || reason==Qt::TabFocusReason ||
                reason==Qt::BacktabFocusReason) select();
        }
        return false;
    }
public:
    PropertyFocus(QWidget *field,std::function<void()> action)
        : QObject(field),select(std::move(action)) {
        field->installEventFilter(this);
        if (auto *input=field->findChild<QLineEdit *>()) input->installEventFilter(this);
    }
};

class StackRows final : public QStyledItemDelegate {
    const QIcon eye=workspaceIcon(Glyph::Eye),off=workspaceIcon(Glyph::EyeOff,QColor(ui::dim));
public:
    using QStyledItemDelegate::QStyledItemDelegate;
    QSize sizeHint(const QStyleOptionViewItem &,const QModelIndex &) const override {return {160,32};}
    void paint(QPainter *p,const QStyleOptionViewItem &opt,const QModelIndex &item) const override {
        const auto r=opt.rect.adjusted(0,1,0,-1);
        const bool selected=opt.state&QStyle::State_Selected;
        const bool on=item.data(Qt::CheckStateRole).toInt()==Qt::Checked;
        p->save();
        p->setRenderHint(QPainter::Antialiasing);
        p->setBrush(QColor(selected?ui::selected:(opt.state&QStyle::State_MouseOver)?ui::hover:ui::bar));
        p->setPen(Qt::NoPen);
        p->drawRoundedRect(r,6,6);
        const int y=r.center().y();
        (on?eye:off).paint(p,QRect(r.right()-24,y-8,17,17));
        p->setPen(QColor(on?(selected?ui::onSelected:ui::text):ui::muted));
        const QRect label=r.adjusted(10,0,-35,0);
        p->drawText(label,Qt::AlignVCenter|Qt::AlignLeft,
                    opt.fontMetrics.elidedText(item.data().toString(),Qt::ElideRight,label.width()));
        p->restore();
    }
    bool editorEvent(QEvent *event,QAbstractItemModel *model,const QStyleOptionViewItem &opt,
                     const QModelIndex &item) override {
        if (event->type()==QEvent::MouseButtonRelease) {
            const auto *e=static_cast<QMouseEvent *>(event);
            if (e->button()!=Qt::LeftButton || e->position().x()<opt.rect.right()-31) return false;
        } else if (event->type()!=QEvent::KeyPress || static_cast<QKeyEvent *>(event)->key()!=Qt::Key_Space)
            return false;
        return model->setData(item,item.data(Qt::CheckStateRole).toInt()==Qt::Checked ?
                              Qt::Unchecked:Qt::Checked,Qt::CheckStateRole);
    }
};

struct Field {
    QWidget *body;
    QPushButton *label,*diamond;
    DirectSlider *slider=nullptr;
    QDoubleSpinBox *number=nullptr;
    QComboBox *menu=nullptr;
};

void diamond(QPushButton *b,bool here,bool animated,QString label) {
    static const auto keyed=workspaceIcon(Glyph::Keyed,QColor(ui::accent));
    static const auto between=workspaceIcon(Glyph::KeyBetween,QColor(ui::accent));
    static const auto empty=workspaceIcon(Glyph::Key);
    const auto &icon=here?keyed:animated?between:empty;
    if (b->icon().cacheKey()!=icon.cacheKey()) b->setIcon(icon);
    b->setChecked(here);
    const auto hint=(here?"Remove ":"Add ")+label+" key";
    b->setAccessibleName(hint);
    b->setToolTip(!here&&animated ? hint+" · Edits insert a key" : hint);
}


}

struct LiveEffects::Panel {
    LiveEffects &ui;
    Session &s;
    QLabel *status;
    QComboBox *target;
    quint64 revision=0;
    EffectLibrary *library;
    QWidget *editor,*properties,*colors=nullptr;
    QScrollArea *scroll;
    QListWidget *stack;
    QLineEdit *name,*hex=nullptr;
    QPushButton *browse,*source,*remove,*up,*down,*copy,*paste,*duplicate,*autoKey,*draft,*keyAll;
    QPushButton *rename,*reset;
    QPushButton *swatch=nullptr,*pick=nullptr,*colorKey=nullptr;
    QComboBox *compare,*timing;
    std::array<DirectSlider *,4> rgba{};
    std::array<QSpinBox *,4> components{};
    QVector<Field> fields;
    Effects clipboard;
    bool updating=false,anchor=true,chooseColor=false;
    int scene=-1,layer=-1,index=-1,param=0,lastFrame=-1;
    Fx form=Fx::Count;
    Ease easing=Ease::Linear;
    struct Gesture {
        Document doc;
        int row,frame,first;
        quint64 version;
    };
    std::optional<Gesture> drag;

    const Effects &list() const {
        return drag?drag->doc.layers.at(drag->row).effects:s.row().effects;
    }
    bool selected() const {return index>=0 && index<list().size();}
    const Effect &current() const {return list().at(index);}
    bool editable() const {
        return s.atSource() && !stackGuide(s.row()) && !stackLocked(s.project.doc.layers,s.target.row);
    }
    int frame() const {return s.sourceFrame();}
    // The earliest playable frame may occur inside nested repeating groups.
    int first() const {
        if (!s.row().stack.depth) return 0;
        for (int i=0;i<s.target.frame;++i) {
            const int local=layerFrame(s.project.doc,s.target.row,i);
            if (local>=0) return local;
        }
        return frame();
    }
    void warn(const QString &text) {
        if (ui.notice) ui.notice(text);
        else {status->setText(text);status->show();}
    }
    void notify() {
        if (ui.propertySelected) ui.propertySelected(index,param);
    }
    void sample(bool on) {
        if (on==chooseColor) return;
        chooseColor=on;
        if (pick) pick->setChecked(on);
        if (ui.pickChanged) ui.pickChanged(on);
    }
    void libraryPage(bool on) {
        if (on) sample(false);
        library->setVisible(on);
        editor->setVisible(!on);
        browse->setChecked(on);
        browse->setIcon(workspaceIcon(on?Glyph::Back:Glyph::Plus));
        browse->setToolTip(on?"Back to effect stack":"Add effect");
        browse->setAccessibleName(browse->toolTip());
        if (on) library->filter({});
    }
    bool validGesture() const {
        return drag && s.version==drag->version && drag->row==s.target.row &&
               drag->frame==frame() && s.row().id==layer && s.project.doc.activeScene==scene;
    }
    void discard() {
        if (!drag) return;
        QScopedValueRollback<bool> guard(updating,true);
        if (ui.preview) ui.preview(nullptr);
        drag.reset();
        for (auto *slider:ui.findChildren<QSlider *>())
            if (slider->isSliderDown()) slider->setSliderDown(false);
    }
    void begin() {
        if (updating || drag || !selected() || !editable()) return;
        if (ui.prepare) ui.prepare();
        if (frame()<0 || !selected() || !editable()) return;
        drag.emplace(Gesture{s.project.doc,s.target.row,frame(),first(),s.version});
    }
    void apply(Document next,int newIndex,int newParam,bool structure=false) {
        int row=s.target.row;
        const auto &effects=next.layers.at(row).effects;
        if (!validEffects(effects)) {sync();warn("Effect or key limit reached.");return;}
        if (effects!=s.row().effects) {
            const auto depth=[](const Effect &fx){return fx.type==Fx::Parallax;};
            if (next.cameraRow()<0 && std::any_of(effects.begin(),effects.end(),depth) &&
                !std::any_of(s.row().effects.cbegin(),s.row().effects.cend(),depth)) {
                if (next.layers.size()>=MaxLayers) {sync();warn("Parallax needs a free camera row.");return;}
                Layer camera{next.nextId++,"Camera",true,false,{}};
                camera.camera=true;
                next.layers.prepend(camera);
                ++row;
            }
            bool success=false;
            {
                QScopedValueRollback<bool> guard(updating,true);
                success=ui.commit && ui.commit(std::move(next),row);
            }
            if (!success) {sync();return;}
        }
        index=newIndex;
        param=newParam;
        if (structure) {
            sample(false);
            libraryPage(s.row().effects.isEmpty());
        }
        sync(structure);
        notify();
    }
    void finish() {
        if (updating || !drag) return;
        if (!validGesture()) {discard();sync();return;}
        if (ui.preview) ui.preview(nullptr);
        auto doc=std::move(drag->doc);
        drag.reset();
        apply(std::move(doc),index,param);
    }
    template<class Fn> void edit(Fn fn) {
        if (updating || !editable() || !selected()) return;
        const bool single=!drag;
        if (single) begin();
        if (!validGesture()) {discard();sync();return;}
        fn(drag->doc.layers[drag->row].effects[index]);
        if (single) finish();
        else {
            if (ui.preview) ui.preview(&drag->doc);
            QScopedValueRollback<bool> guard(updating,true);
            values();
        }
    }
    template<class Fn> void stackEdit(Fn fn,bool structure=true) {
        if (updating || drag || !editable()) return;
        if (ui.prepare) ui.prepare();
        auto doc=s.project.doc;
        auto &list=doc.layers[s.target.row].effects;
        int next=index;
        fn(list,next);
        apply(std::move(doc),next,structure?0:param,structure);
    }
    void focus(int i) {
        if (updating || drag || !selected() || param==i) return;
        param=i;
        notify();
        sync();
    }
    void assign(Effect &fx,int i,double v,bool force=false) {
        auto &t=fx.params[i];
        const auto &spec=fxParams(fx.type)[i];
        v=std::clamp(v,spec.min,spec.max);
        if (spec.decimals==0) v=std::round(v);
        if (!force && t.keys.isEmpty() && !autoKey->isChecked()) {t.base=v;return;}
        const auto ease=spec.choices.isEmpty()?easing:Ease::Hold;
        if (anchor && t.keys.isEmpty() && drag->frame>drag->first)
            t.keys.insert(drag->first,Key{t.base,ease});
        auto key=t.keys.value(drag->frame,Key{v,ease});
        key.value=v;
        t.keys.insert(drag->frame,key);
    }
    void assignColor(Effect &fx,QColor color,bool force=false) {
        auto &keys=fx.colorKeys;
        if (!force && keys.isEmpty() && !autoKey->isChecked()) {fx.color=color;return;}
        if (anchor && keys.isEmpty() && drag->frame>drag->first)
            keys.insert(drag->first,{fx.color,easing});
        const int f=drag->frame;
        keys.insert(f,{color,keys.contains(f)?keys.value(f).ease:easing});
    }
    void toggle(int i) {
        focus(i);
        edit([&](Effect &fx){
            const int f=drag->frame;
            if (i<0) {
                const auto v=fx.colorAt(f);
                if (!fx.colorKeys.remove(f)) assignColor(fx,v,true);
                else if (fx.colorKeys.isEmpty()) fx.color=v;
            } else {
                auto &t=fx.params[i];
                const auto v=fx.value(i,f);
                if (!t.keys.remove(f)) assign(fx,i,v,true);
                else if (t.keys.isEmpty()) t.base=v;
            }
        });
    }
    void all() {
        edit([&](Effect &fx){
            const int f=drag->frame;
            if (fx.color.isValid()) assignColor(fx,fx.colorAt(f),true);
            for (int i=0;i<fields.size();++i)
                if (!fields.at(i).body->isHidden()) assign(fx,i,fx.value(i,f),true);
        });
    }
    void jump(int direction) {
        if (!ui.seek || !selected() || drag || !direction) return;
        if (ui.prepare) ui.prepare();
        const auto &fx=current();
        const int end=s.project.doc.extent(),step=direction<0?-1:1;
        for (int i=s.target.frame+step;i>=0&&i<end;i+=step) {
            const int t=layerFrame(s.project.doc,s.target.row,i);
            if (param<0?fx.colorKeys.contains(t):fx.params.at(param).keys.contains(t)) {
                ui.seek(i);
                return;
            }
        }
        warn(direction<0?"No previous key for this property.":"No next key for this property.");
    }
    void colorEditor(QVBoxLayout *box) {
        auto *bar=line(box);
        swatch=new QPushButton;
        swatch->setObjectName("fxColor");
        swatch->setCheckable(true);
        swatch->setToolTip("Edit color and opacity");
        swatch->setAccessibleName(swatch->toolTip());
        bar->addWidget(swatch,1);
        pick=action(bar,"fxPick",Glyph::Picker,"Sample from the canvas before effects");
        pick->setCheckable(true);
        colorKey=action(bar,"fxColorKey",Glyph::Key,"Add color key");
        colorKey->setCheckable(true);
        connect(colorKey,&QPushButton::clicked,&ui,[this]{toggle(-1);});
        connect(pick,&QPushButton::clicked,&ui,[this](bool on){
            if (on && ui.prepare) ui.prepare();
            focus(-1);
            sample(on);
        });

        colors=new QWidget;
        box->addWidget(colors);
        auto *layout=new QVBoxLayout(colors);
        layout->setContentsMargins(4,1,1,4);
        layout->setSpacing(3);
        colors->hide();
        connect(swatch,&QPushButton::clicked,&ui,[this](bool on){
            focus(-1);
            colors->setVisible(on);
        });
        hex=new QLineEdit;
        hex->setObjectName("fxHex");
        hex->setAccessibleName("Color hex RGB");
        hex->setMaxLength(7);
        new PropertyFocus(hex,[this]{focus(-1);});
        layout->addWidget(hex);
        connect(hex,&QLineEdit::editingFinished,&ui,[this]{
            if (updating || !selected() || !hex->isModified()) return;
            auto text=hex->text().trimmed();
            if (!text.startsWith('#')) text.prepend('#');
            QColor value(text);
            hex->setModified(false);
            if (!value.isValid()) {sync();return;}
            value.setAlpha(current().colorAt(frame()).alpha());
            ui.setPickedColor(value);
        });
        const QStringList names{"Red","Green","Blue","Alpha"};
        const QStringList tints{ui::danger,"#8ABD9B",ui::accent,ui::muted};
        for (int i=0;i<4;++i) {
            auto *row=line(layout);
            auto *label=new QLabel(names[i].left(1));
            label->setFixedWidth(15);
            row->addWidget(label);
            auto *slider=rgba[i]=new DirectSlider;
            slider->setObjectName("fxColorSlider"+QString::number(i));
            slider->setAccessibleName(names[i]);
            slider->setRange(0,255);
            slider->setStyleSheet("QSlider::sub-page:horizontal{background:"+tints[i]+";}");
            row->addWidget(slider,1);
            auto *num=components[i]=new QSpinBox;
            num->setObjectName("fxColorValue"+QString::number(i));
            num->setAccessibleName(names[i]);
            num->setRange(0,255);
            num->setKeyboardTracking(false);
            num->setButtonSymbols(QAbstractSpinBox::NoButtons);
            num->setAlignment(Qt::AlignCenter);
            num->setFixedWidth(45);
            row->addWidget(num);
            new PropertyFocus(num,[this]{focus(-1);});
            new PropertyFocus(slider,[this]{focus(-1);});
            const auto adjust=[this,i](int v){
                if (updating) return;
                param=-1;
                edit([&](Effect &fx){
                    auto c=fx.colorAt(drag->frame).toRgb();
                    if (i==0) c.setRed(v);
                    if (i==1) c.setGreen(v);
                    if (i==2) c.setBlue(v);
                    if (i==3) c.setAlpha(v);
                    assignColor(fx,c);
                });
            };
            connect(slider,&QSlider::sliderPressed,&ui,[this]{focus(-1);begin();});
            connect(slider,&QSlider::sliderReleased,&ui,[this]{finish();});
            connect(slider,&QSlider::valueChanged,&ui,adjust);
            connect(num,&QSpinBox::valueChanged,&ui,adjust);
        }
    }
    void rebuild() {
        sample(false);
        if (auto *old=scroll->takeWidget()) {
            old->hide();
            old->deleteLater();
        }
        swatch=pick=colorKey=nullptr;
        colors=nullptr;
        fields.clear();
        form=selected()?current().type:Fx::Count;
        if (!selected()) return;
        auto *body=new QWidget;
        auto *box=new QVBoxLayout(body);
        box->setContentsMargins(0,2,5,7);
        box->setSpacing(4);
        if (current().color.isValid()) colorEditor(box);
        if (form==Fx::Parallax) {
            auto *origin=new QPushButton("Set origin here");
            origin->setObjectName("fxOrigin");
            origin->setIcon(workspaceIcon(Glyph::Target));
            box->addWidget(origin);
            connect(origin,&QPushButton::clicked,&ui,[this]{
                param=1;
                edit([this](Effect &fx){assign(fx,1,s.target.frame+1);});
            });
        }
        const auto &specs=fxParams(form);
        for (int i=0;i<specs.size();++i) {
            const auto &spec=specs[i];
            const auto suffix=QString::number(i);
            Field fld;
            fld.body=new QWidget;
            box->addWidget(fld.body);
            auto *layout=new QVBoxLayout(fld.body);
            layout->setContentsMargins(1,0,0,0);
            layout->setSpacing(1);
            auto *bar=line(layout);
            auto *label=fld.label=new QPushButton(spec.label);
            label->setObjectName("fxLabel"+suffix);
            label->setProperty("parameter",true);
            label->setCheckable(true);
            label->setToolTip("Show "+spec.label+" keys");
            label->setCursor(Qt::PointingHandCursor);
            bar->addWidget(label,1);
            connect(label,&QPushButton::clicked,&ui,[this,i]{
                focus(i);
                sync();
            });
            if (!spec.choices.isEmpty()) {
                auto *menu=fld.menu=choice(bar,"fxChoice"+suffix,spec.label,spec.choices);
                bar->setStretch(1,2);
                connect(menu,&QComboBox::currentIndexChanged,&ui,[this,i](int value){
                    if (updating || value<0) return;
                    param=i;
                    edit([&](Effect &fx){assign(fx,i,value);});
                });
            } else {
                auto *num=fld.number=new QDoubleSpinBox;
                num->setObjectName("fxValue"+suffix);
                num->setAccessibleName(spec.label);
                num->setDecimals(spec.decimals);
                num->setRange(spec.min,spec.max);
                num->setSuffix(spec.suffix);
                num->setButtonSymbols(QAbstractSpinBox::NoButtons);
                num->setAlignment(Qt::AlignRight);
                num->setKeyboardTracking(false);
                num->setSingleStep(form==Fx::Spin && i==3?.05:spec.decimals?.5:1.);
                num->setFixedWidth(std::clamp(num->sizeHint().width()+4,70,108));
                bar->addWidget(num);
                auto *slider=fld.slider=new DirectSlider;
                slider->setObjectName("fxSlider"+suffix);
                slider->setRange(0,1000);
                slider->setAccessibleName(spec.label);
                slider->setFixedHeight(18);
                if (form==Fx::LineBoil) {
                    static const QStringList hints{
                        "How far the lines move. Set to zero for the original drawing.",
                        "Smaller sizes make tighter wiggles. Larger sizes make broader bends.",
                        "How many frames each variation stays on screen.",
                        "How many different drawings appear before the pattern repeats.",
                        "Pick a different pattern, or match this number across layers to keep their edges together."
                    };
                    num->setToolTip(hints.at(i));
                    slider->setToolTip(hints.at(i));
                }
                layout->addWidget(slider);
                connect(slider,&QSlider::sliderPressed,&ui,[this,i]{focus(i);begin();});
                connect(slider,&QSlider::sliderReleased,&ui,[this]{finish();});
                connect(slider,&QSlider::valueChanged,&ui,[this,i,spec](int t){
                    if (updating) return;
                    const auto unit=std::pow(10.,spec.decimals);
                    const auto v=spec.min+(spec.max-spec.min)*(t/1000.);
                    param=i;
                    edit([&](Effect &fx){assign(fx,i,std::round(unit*v)/unit);});
                });
                connect(num,&QDoubleSpinBox::valueChanged,&ui,[this,i](double v){
                    if (updating) return;
                    param=i;
                    edit([&](Effect &fx){assign(fx,i,v);});
                });
            }
            const auto selectProperty=[this,i]{focus(i);};
            new PropertyFocus(label,selectProperty);
            if (fld.menu) new PropertyFocus(fld.menu,selectProperty);
            else {
                new PropertyFocus(fld.slider,selectProperty);
                new PropertyFocus(fld.number,selectProperty);
            }
            fld.diamond=action(bar,"fxKey"+suffix,Glyph::Key,"Add "+spec.label+" key");
            fld.diamond->setCheckable(true);
            connect(fld.diamond,&QPushButton::clicked,&ui,[this,i]{toggle(i);});
            fields.append(fld);
        }
        box->addStretch();
        scroll->setWidget(body);
    }
    void values() {
        if (!selected()) return;
        const int f=std::max(0,frame());
        const auto &fx=current();
        if (swatch) {
            const auto color=fx.colorAt(f);
            const auto text=color.name().toUpper();
            swatch->setText(text+QString("     %1%").arg(qRound(color.alphaF()*100)));
            if (swatch->property("ink").toString()!=text) {
                swatch->setProperty("ink",text);
                swatch->setStyleSheet(ui::style(QString("QPushButton{background:%1;color:%2;border:1px solid @dim;}")
                    .arg(text,qGray(color.rgb())<125?"white":"black")));
            }
            if (!hex->hasFocus() || !hex->isModified()) hex->setText(text);
            const std::array<int,4> channels{color.red(),color.green(),color.blue(),color.alpha()};
            for (int i=0;i<4;++i) {
                rgba[i]->setValue(channels[i]);
                components[i]->setValue(channels[i]);
            }
            diamond(colorKey,fx.colorKeys.contains(f),!fx.colorKeys.isEmpty(),"color");
        }
        const auto &specs=fxParams(fx.type);
        for (int i=0;i<fields.size();++i) {
            auto &fld=fields[i];
            const auto &spec=specs[i];
            const auto &keys=fx.params[i].keys;
            const double value=fx.value(i,f);
            fld.body->setVisible(visibleEffectParam(fx,i,f));
            fld.label->setChecked(param==i);
            if (fld.menu) fld.menu->setCurrentIndex(qRound(value));
            else {
                const auto suffix=effectParamUnit(fx,i,f);
                if (suffix!=fld.number->suffix()) fld.number->setSuffix(suffix);
                fld.number->setValue(value);
                fld.slider->setValue(qRound(1000.*(value-spec.min)/(spec.max-spec.min)));
            }
            diamond(fld.diamond,keys.contains(f),!keys.isEmpty(),spec.label);
        }
        const bool discrete=param>=0 && !specs[param].choices.isEmpty();
        if (param<0 && fx.colorKeys.contains(f)) easing=fx.colorKeys.value(f).ease;
        else if (param>=0 && !discrete && fx.params[param].keys.contains(f)) {
            const auto curve=fx.params[param].keys.value(f).ease;
            if (curve!=Ease::Custom) easing=curve;
        }
        timing->setEnabled(!discrete && frame()>=0 && editable());
        timing->setCurrentIndex(int(discrete?Ease::Hold:easing));
    }
    void sync(bool structural=false) {
        if (updating) return;
        QScopedValueRollback<bool> guard(updating,true);
        if (drag && !validGesture()) discard();
        const bool changed=layer!=s.row().id || scene!=s.project.doc.activeScene;
        const bool allowed=editable();
        const auto &effects=list();
        const int count=int(effects.size());
        const bool had=stack->count()>0;
        // Playback uses the same controls. Refresh time-varying values
        // without relaying out the stack and library on every frame.
        const bool frameChanged=lastFrame!=s.target.frame;
        lastFrame=s.target.frame;
        if (frameChanged && allowed && browse->isEnabled() && !changed && !structural &&
            revision==s.version && count==stack->count() && selected() && form==current().type) {
            values();
            return;
        }
        if (changed) {
            sample(false);
            layer=s.row().id;
            scene=s.project.doc.activeScene;
            index=count?0:-1;
            param=0;
        }
        index=count?std::clamp(index,0,count-1):-1;
        const bool available=allowed && frame()>=0;
        if (!available) sample(false);
        if (selected() && (param>=current().params.size() || param< -1 ||
            (param<0 && !current().color.isValid()))) param=0;
        if (changed || had!=bool(count)) libraryPage(!count&&allowed);
        if (!allowed && !library->isHidden()) libraryPage(false);
        if (structural || changed || count!=stack->count()) {
            stack->clear();
            for (const auto &fx:effects) {
                auto *item=new QListWidgetItem(fx.name,stack);
                item->setCheckState(fx.enabled?Qt::Checked:Qt::Unchecked);
            }
        }
        stack->setFixedHeight(std::clamp(count,1,4)*32+2);
        for (int i=0;i<count;++i) {
            auto *item=stack->item(i);
            const auto &fx=effects[i];
            item->setText(fx.name);
            item->setToolTip(fxName(fx.type)+" · Eye toggles preview and export");
            item->setCheckState(fx.enabled?Qt::Checked:Qt::Unchecked);
        }
        if (stack->currentRow()!=index)
            stack->setCurrentRow(index,QItemSelectionModel::ClearAndSelect);
        if (changed || revision!=s.version || !target->count()) {
            revision=s.version;
            target->clear();
            for (int i=0;i<s.project.doc.layers.size();++i) {
                if (stackHidden(s.project.doc.layers,i)) continue;
                const auto &row=s.project.doc.layers.at(i);
                target->addItem(QString(row.stack.depth*2,' ')+row.name,i);
            }
        }
        target->setCurrentIndex(target->findData(s.target.row));
        target->setToolTip(s.row().name);
        browse->setEnabled(allowed);
        library->setAvailable(allowed && count<MaxEffects,allowed && bool(ui.rigRequested));
        stack->setEnabled(allowed);
        stack->setVisible(count>0);
        properties->setVisible(count>0);
        properties->setEnabled(available);
        autoKey->setEnabled(available);
        keyAll->setEnabled(available && selected());
        const int n=stack->selectedItems().size();
        up->setEnabled(allowed && n==1 && index>0);
        down->setEnabled(allowed && n==1 && index+1<count);
        copy->setEnabled(n>0);
        duplicate->setEnabled(allowed && n>0 && n+count<=MaxEffects);
        remove->setEnabled(allowed && n>0);
        rename->setEnabled(allowed && n==1);
        reset->setEnabled(allowed && n==1);
        paste->setEnabled(allowed && !clipboard.isEmpty() && clipboard.size()+count<=MaxEffects);
        if (changed || structural || form!=(selected()?current().type:Fx::Count)) rebuild();
        if (selected()) {
            if (structural || changed || !available) name->hide();
            if (!name->hasFocus() || !name->isModified() || structural || changed)
                name->setText(current().name);
            name->setToolTip("Rename "+fxName(current().type));
            values();
        }
        QString message;
        if (stackGuide(s.row())) message="Choose an artwork layer or group.";
        else if (!s.atSource()) message=frameEditWarning(s.project.doc,s.target.row,s.target.frame);
        else if (!allowed) message="Unlock this layer or its parent to edit.";
        else if (!stackVisible(s.project.doc.layers,s.target.row)) message="Layer or parent hidden.";
        else if (selected() && !current().enabled) message="Off in preview and export.";
        else if (!count && library->isHidden()) message="Use + to add an effect.";
        source->setVisible(frame()>=0 && !s.atSource() && ui.seek &&
                layerFrame(s.project.doc,s.target.row,frame())==frame());
        status->setText(message);
        status->setVisible(!message.isEmpty());
    }
    QVector<int> selection() const {
        QVector<int> rows;
        for (int i=0;i<stack->count();++i)
            if (stack->item(i)->isSelected()) rows.append(i);
        return rows;
    }
    Effects copies() const {
        Effects result;
        for (int i:selection()) result.append(list().at(i));
        return result;
    }
    void append(Effects extra) {
        if (extra.isEmpty() || list().size()+extra.size()>MaxEffects) return;
        stackEdit([&](Effects &effects,int &active){
            active=effects.size();
            effects+=extra;
        });
    }
    void drawStack(QVBoxLayout *layout) {
        stack=new QListWidget;
        stack->setObjectName("fxStack");
        stack->setSelectionMode(QAbstractItemView::ExtendedSelection);
        stack->setAccessibleName("Layer effects");
        stack->setItemDelegate(new StackRows(stack));
        stack->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        stack->setMouseTracking(true);
        stack->setFrameShape(QFrame::NoFrame);
        layout->addWidget(stack);
        auto select=[this]{
            if (updating || drag) return;
            const auto rows=selection();
            if (rows.isEmpty()) return;
            const int i=rows.contains(stack->currentRow())?stack->currentRow():rows.last();
            if (i!=index) {
                sample(false);
                index=i;
                param=0;
                sync();
                notify();
            } else sync();
        };
        connect(stack,&QListWidget::currentRowChanged,&ui,select);
        connect(stack,&QListWidget::itemSelectionChanged,&ui,select);
        connect(stack,&QListWidget::itemChanged,&ui,[this](QListWidgetItem *item){
            if (updating) return;
            const int row=stack->row(item);
            if (row<0 || row>=list().size()) return;
            const bool on=item->checkState()==Qt::Checked;
            stackEdit([&](Effects &fx,int &){fx[row].enabled=on;},false);
        });
        auto *bar=line(layout);
        up=action(bar,"fxUp",Glyph::Up,"Move earlier");
        down=action(bar,"fxDown",Glyph::Down,"Move later");
        bar->addStretch();
        rename=action(bar,"fxRename",Glyph::Edit,"Rename effect");
        duplicate=action(bar,"fxDuplicate",Glyph::Duplicate,"Duplicate with keys");
        copy=action(bar,"fxCopy",Glyph::Copy,"Copy with keys");
        paste=action(bar,"fxPaste",Glyph::Paste,"Paste effects");
        bar->addStretch();
        reset=action(bar,"fxReset",Glyph::Reset,"Reset values and clear this effect’s keys");
        remove=action(bar,"fxDelete",Glyph::Trash,"Remove selected effects");
        connect(rename,&QPushButton::clicked,&ui,[this]{
            name->show();
            name->setFocus();
            name->selectAll();
        });
        connect(stack,&QListWidget::itemDoubleClicked,&ui,[this]{rename->click();});
        auto reorder=[this](int delta) {
            stackEdit([&](Effects &fx,int &i){fx.swapItemsAt(i,i+delta);i+=delta;});
        };
        connect(up,&QPushButton::clicked,&ui,[reorder]{reorder(-1);});
        connect(down,&QPushButton::clicked,&ui,[reorder]{reorder(1);});
        connect(duplicate,&QPushButton::clicked,&ui,[this]{append(copies());});
        connect(copy,&QPushButton::clicked,&ui,[this]{clipboard=copies();sync();});
        connect(paste,&QPushButton::clicked,&ui,[this]{append(clipboard);});
        connect(remove,&QPushButton::clicked,&ui,[this]{
            const auto rows=selection();
            if (rows.isEmpty()) return;
            stackEdit([&](Effects &fx,int &i){
                for (auto it=rows.crbegin();it!=rows.crend();++it) fx.remove(*it);
                i=std::min(rows.first(),int(fx.size())-1);
            });
        });
    }
    void drawProperties(QVBoxLayout *layout) {
        properties=new QWidget;
        layout->addWidget(properties,1);
        auto *box=new QVBoxLayout(properties);
        box->setContentsMargins(0,3,0,0);
        name=new QLineEdit;
        name->setObjectName("fxName");
        name->setAccessibleName("Effect name");
        name->setMaxLength(96);
        box->addWidget(name);
        name->hide();
        connect(name,&QLineEdit::editingFinished,&ui,[this]{
            name->hide();
            if (updating || !selected() || !name->isModified()) return;
            const auto text=name->text().trimmed();
            name->setModified(false);
            if (text.isEmpty()) {sync();return;}
            stackEdit([&](Effects &fx,int &i){fx[i].name=text;},false);
        });
        connect(reset,&QPushButton::clicked,&ui,[this]{
            stackEdit([](Effects &fx,int &i){
                auto fresh=freshEffect(fx[i].type);
                fresh.name=fx[i].name;
                fresh.enabled=fx[i].enabled;
                fx[i]=fresh;
            });
        });
        scroll=new QScrollArea;
        scroll->setWidgetResizable(true);
        scroll->setFrameShape(QFrame::NoFrame);
        scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        scroll->setMinimumHeight(100);
        box->addWidget(scroll,1);

        auto *nav=line(box);
        auto *prev=action(nav,"fxPrevious",Glyph::Previous,"Previous property key");
        QStringList curves;
        for (int i=0;i<int(Ease::Custom);++i) curves.append(easeName(Ease(i)));
        timing=choice(nav,"fxEase","Outgoing easing for the focused property",curves);
        auto *next=action(nav,"fxNext",Glyph::Next,"Next property key");
        connect(prev,&QPushButton::clicked,&ui,[this]{jump(-1);});
        connect(next,&QPushButton::clicked,&ui,[this]{jump(1);});
        connect(timing,&QComboBox::activated,&ui,[this](int i){
            if (updating || !selected()) return;
            easing=Ease(i);
            const int f=frame();
            if (param<0 ? !current().colorKeys.contains(f):!current().params[param].keys.contains(f)) return;
            edit([&](Effect &fx){
                if (param<0) fx.colorKeys[f].ease=easing;
                else fx.params[param].keys[f].ease=easing;
            });
        });
    }

    Panel(LiveEffects &owner,Session &session):ui(owner),s(session) {
        ui.setObjectName("liveEffects");
        ui.setMinimumWidth(270);
        ui.setStyleSheet(ui::style(R"(
            QWidget#liveEffects QPushButton[parameter=true]{padding:1px 3px;text-align:left;background:transparent;color:@text;}
            QWidget#liveEffects QPushButton[parameter=true]:checked{color:@accent;font-weight:600;border:1px solid transparent;}
            QWidget#liveEffects QPushButton[parameter=true]:hover{background:@hover;}
            QWidget#liveEffects QPushButton[parameter=true]:focus{border:1px solid @accent;}
            QWidget#liveEffects QLineEdit#fxName{background:transparent;border:1px solid transparent;font-weight:600;}
            QWidget#liveEffects QLineEdit#fxName:hover,QWidget#liveEffects QLineEdit#fxName:focus{border:1px solid @edge;}
            QWidget#liveEffects QDoubleSpinBox,QWidget#liveEffects QSpinBox{padding:3px 5px;border:1px solid @line;background:@well;border-radius:5px;}
            QWidget#liveEffects QDoubleSpinBox:focus,QWidget#liveEffects QSpinBox:focus{border:1px solid @accent;}
            QWidget#liveEffects QScrollBar:vertical{width:7px;background:@panel;}
            QWidget#liveEffects QScrollBar::handle:vertical{background:@hover;border-radius:3px;min-height:24px;}
            QWidget#liveEffects QScrollBar::add-line:vertical,QWidget#liveEffects QScrollBar::sub-line:vertical{height:0;}
            QWidget#liveEffects QPushButton#fxAuto:checked{background:@selected;color:@onSelected;border:1px solid @edge;}
        )"));
        auto *box=new QVBoxLayout(&ui);
        box->setContentsMargins(12,8,12,10);
        box->setSpacing(7);
        auto *bar=line(box);
        target=choice(bar,"fxTarget","Layer", {});
        connect(target,&QComboBox::activated,&ui,[this](int i){
            if (updating || !ui.chooseRow || i<0) return;
            const int row=target->itemData(i).toInt();
            if (row<0 || row>=s.project.doc.layers.size() || stackHidden(s.project.doc.layers,row)) return;
            sample(false);
            ui.chooseRow(row);
        });
        browse=action(bar,"fxBrowse",Glyph::Plus,"Add effect");
        browse->setCheckable(true);
        connect(browse,&QPushButton::clicked,&ui,[this]{ui.toggleLibrary();});
        auto *close=action(bar,"fxClose",Glyph::Close,"Close effects");
        connect(close,&QPushButton::clicked,&ui,[this]{
            discard();sample(false);
            if (ui.closeRequested) ui.closeRequested();
        });
        status=new QLabel;
        status->setStyleSheet(ui::style("color:@playhead;font-size:11px;"));
        status->setWordWrap(true);
        box->addWidget(status);
        source=new QPushButton("Go to source frame");
        source->setObjectName("fxSource");
        source->setIcon(workspaceIcon(Glyph::Target));
        box->addWidget(source);
        connect(source,&QPushButton::clicked,&ui,[this]{
            if (ui.prepare) ui.prepare();
            if (ui.seek && frame()>=0) ui.seek(frame());
        });

        library=new EffectLibrary;
        library->setMinimumWidth(0);
        library->setMaximumWidth(QWIDGETSIZE_MAX);
        library->setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Expanding);
        library->add=[this](Fx type){append({freshEffect(type)});};
        library->rig=[this](bool mesh){if (ui.rigRequested) ui.rigRequested(mesh);};
        box->addWidget(library,1);
        editor=new QWidget;
        box->addWidget(editor,1);
        auto *layout=new QVBoxLayout(editor);
        layout->setContentsMargins(0,0,0,0);
        layout->setSpacing(5);
        drawStack(layout);
        drawProperties(layout);
        auto *footer=line(box);
        autoKey=new QPushButton("Auto key");
        autoKey->setObjectName("fxAuto");
        autoKey->setCheckable(true);
        autoKey->setChecked(true);
        autoKey->setToolTip("Start keying static properties. Animated properties always key edits.");
        footer->addWidget(autoKey);
        connect(autoKey,&QPushButton::toggled,&ui,[this](bool checked){
            if (!updating && ui.autoKeyChanged) ui.autoKeyChanged(checked);
        });
        keyAll=action(footer,"fxKeyAll",Glyph::KeyAll,"Key all visible properties");
        connect(keyAll,&QPushButton::clicked,&ui,[this]{all();});
        compare=choice(footer,"fxCompare","Preview this stack",{"Result","Split","Before"});
        draft=action(footer,"fxDraft",Glyph::HalfResolution,"Half-resolution preview");
        draft->setCheckable(true);
        auto display=[this]{
            if (ui.displayChanged) ui.displayChanged(compare->currentIndex(),draft->isChecked());
        };
        connect(compare,&QComboBox::currentIndexChanged,&ui,display);
        connect(draft,&QPushButton::toggled,&ui,display);
        sync();
    }
};

LiveEffects::LiveEffects(Session &s,QWidget *parent):QWidget(parent),panel(std::make_unique<Panel>(*this,s)) {}
LiveEffects::~LiveEffects()=default;
int LiveEffects::index() const {return panel->index;}
int LiveEffects::property() const {return panel->param;}
int LiveEffects::compare() const {return panel->compare->currentIndex();}
bool LiveEffects::draft() const {return panel->draft->isChecked();}
bool LiveEffects::picking() const {return panel->chooseColor;}
bool LiveEffects::dragging() const {return panel->drag.has_value();}
void LiveEffects::sync() {panel->sync();}
void LiveEffects::setAutoKey(bool enabled) {
    const QSignalBlocker stop(panel->autoKey);
    panel->autoKey->setChecked(enabled);
}
void LiveEffects::setAnchorFirst(bool enabled) {panel->anchor=enabled;}
void LiveEffects::toggleKey() {panel->toggle(panel->param);}
void LiveEffects::keyAll() {panel->all();}
void LiveEffects::jump(int direction) {panel->jump(direction);}
void LiveEffects::toggleLibrary() {showLibrary(panel->library->isHidden());}
void LiveEffects::showLibrary(bool show) {
    if (panel->updating || dragging()) return;
    panel->libraryPage(show && panel->editable());
    panel->sync();
    if (show && !panel->library->isHidden())
        panel->library->findChild<QLineEdit *>("fxLibrarySearch")->setFocus();
}
void LiveEffects::setProperty(int index,int param) {
    if (panel->updating || dragging()) return;
    panel->sync();
    if (index<0 || index>=panel->list().size()) return;
    if (index!=panel->index) panel->sample(false);
    panel->index=index;
    panel->param=param;
    panel->libraryPage(false);
    panel->sync();
    if (!panel->selected()) return;
    auto *focus=panel->param<0?panel->swatch:panel->fields.at(panel->param).label;
    panel->scroll->ensureWidgetVisible(focus,0,28);
}
void LiveEffects::setPickedColor(QColor color) {
    panel->sample(false);
    if (!color.isValid() || !panel->selected() || !panel->current().color.isValid()) return;
    panel->param=-1;
    panel->edit([&](Effect &fx){panel->assignColor(fx,color.toRgb());});
}
void LiveEffects::setHandle(int i,QPointF point,bool final,int linked,QPointF other) {
    if (!panel->selected() || (panel->form!=Fx::Warp && panel->form!=Fx::Perspective)) return;
    const int count=panel->fields.size()/2;
    if (i<0 || i>=count || linked>=count) return;
    if (!dragging()) {
        panel->focus(2*i);
        panel->begin();
        panel->scroll->ensureWidgetVisible(panel->fields.at(2*i).label,0,48);
    }
    panel->edit([&](Effect &fx){
        panel->assign(fx,2*i,point.x());
        panel->assign(fx,2*i+1,point.y());
        if (linked>=0) {
            panel->assign(fx,2*linked,other.x());
            panel->assign(fx,2*linked+1,other.y());
        }
    });
    if (final) panel->finish();
}
bool LiveEffects::cancel() {
    if (panel->updating) return false;
    if (dragging()) {panel->discard();panel->sync();return true;}
    if (picking()) {panel->sample(false);return true;}
    if (!panel->name->isHidden()) {
        panel->name->setModified(false);
        panel->name->hide();panel->sync();return true;
    }
    if (!panel->library->isHidden()) {showLibrary(false);return true;}
    if (panel->colors && !panel->colors->isHidden()) {
        panel->swatch->setChecked(false);panel->colors->hide();return true;
    }
    return false;
}
}
