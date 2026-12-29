#include "pen_text.h"
#include "color_studio.h"
#include "ui_theme.h"
#include "color_controls.h"
#include "pen_value.h"
#include "workspace_icons.h"
#include <array>
#include <optional>

namespace cel {
using namespace color_controls;
namespace {
constexpr int maxSwatches=30,maxPalettes=64;
const QString preference="studio/v2";

struct Swatch {
    QColor first,second{};
    std::optional<Gradient> gradient{};
    bool ramp() const {return second.isValid();}
    QString label() const {
        if (gradient) return QString("%1 stops · Tap to apply gradient").arg(gradient->stops.size()+2);
        return ramp() ? hex(first)+" → "+hex(second) : hex(first);
    }
};
struct Palette {
    QString name;
    QVector<Swatch> colors;
};
QVector<Palette> builtins() {
    auto make=[](QString name,QString line) {
        Palette p{name,{}};
        for (const auto &token : line.split(' ',Qt::SkipEmptyParts)) {
            const auto ends=token.split('/');
            p.colors.append(Swatch{parseHex(ends[0]),parseHex(ends.value(1))});
        }
        return p;
    };
    return {
        make("Studio pigments",
          "FFF8E9 FFE7B3 FFC895 FFA696 F895B1 D69BE6 B2A9FF 8CCAFF 80EADD C9E992 "
          "D6B894 F4BB55 F4803D EE513F D83A75 A747BA 695CDE 3184D6 1AAA9D 86B849 "
          "26243C 193D62 11595C 315441"),
        make("Moonlit garden",
          "161B36 263457 455791 726CBC A998DA CFBADE EBC2CC FFE0AC FFF5DD FFFFFF "
          "123B47 185764 367878 6AA78F 9FCEA6 E8C96B F79062 D95158 9A3861 622952 "
          "182444/625694 27345B/2DBAB1 229890/CFDF9E 89CAC5/F3F5D0 725BAA/F4A9BB "
          "8F375A/FF9A78 DD5862/FFCB60 FFA662/FFF3D7 534057/194757 0F132CFF/0F132C00"),
        make("Graphite & paper",
          "FFFFFF E2E2E2 C6C6C6 AAAAAA 8E8E8E 717171 555555 393939 1C1C1C 000000 "
          "FFF9EA E9DBBF D2C5AE C2AE96 A89784 91806D 756457 594F45 403834 262125 "
          "F5F8F9 D7E5E8 C1D0D7 A4B6C0 8A9DAE 677C94 4F637C 364A61 233244 111D2C")
    };
}
// Reuse project gradient validation and stop encoding for shared palettes.
VectorShape paintSample() {
    VectorShape shape;
    shape.path.addRect(0,0,1,1);
    return shape;
}
QJsonObject encode(const Palette &p) {
    QJsonArray list;
    int version=1;
    for (const auto &c : p.colors) {
        if (c.gradient) {
            version=2;
            auto shape=paintSample();
            shape.gradient=c.gradient;
            const auto entry=encodeVector({{shape}})["shapes"].toArray().first().toObject();
            list.append(QJsonObject{{"gradient",entry["gradient"]}});
        } else if (c.ramp()) list.append(QJsonArray{hex(c.first),hex(c.second)});
        else list.append(hex(c.first));
    }
    return {{"format","celstudio.palette"},{"version",version},{"name",p.name},{"swatches",list}};
}
bool validName(const QString &text) {
    return !text.trimmed().isEmpty() && text.size()<=48 &&
        std::all_of(text.cbegin(),text.cend(),[](QChar ch){return ch.isPrint() || ch.isSurrogate();});
}
bool decode(const QJsonObject &data,Palette &p) {
    const auto version=data["version"].toInt();
    bool complete=false;
    if (data["format"]!="celstudio.palette" || (version!=1 && version!=2) ||
        !data["swatches"].isArray() || !validName(data["name"].toString())) return false;
    const auto items=data["swatches"].toArray();
    if (items.size()>maxSwatches) return false;
    p={data["name"].toString().trimmed(),{}};
    for (const auto &item : items) {
        Swatch color;
        if (item.isObject()) {
            if (version!=2 || !item.toObject()["gradient"].isArray()) return false;
            auto entry=encodeVector({{paintSample()}})["shapes"].toArray().first().toObject();
            entry["gradient"]=item.toObject()["gradient"];
            const auto art=decodeVector({{"shapes",QJsonArray{entry}}});
            if (!art || !art->shapes.first().gradient) return false;
            const auto &g=*art->shapes.first().gradient;
            color={g.first,g.last,g};
            complete=true;
        } else if (item.isArray()) {
            const auto ramp=item.toArray();
            if (ramp.size()!=2) return false;
            color={parseHex(ramp[0].toString()),parseHex(ramp[1].toString())};
            if (!color.ramp()) return false;
        } else color.first=parseHex(item.toString());
        if (!color.first.isValid()) return false;
        p.colors.append(color);
    }
    return complete==(version==2);
}

void chip(QPainter &p,QRectF r,Swatch color) {
    p.save();
    QPainterPath clip;
    clip.addRect(r);
    p.setClipPath(clip);
    if (color.gradient || color.first.alpha()!=255 || (color.ramp() && color.second.alpha()!=255)) checker(p,r);
    if (color.ramp()) {
        QLinearGradient ramp(r.topLeft(),r.topRight());
        if (color.gradient) ramp.setStops(color.gradient->colors());
        ramp.setColorAt(0,color.first);
        ramp.setColorAt(1,color.second);
        p.fillRect(r,ramp);
    } else p.fillRect(r,color.first);
    p.restore();
}
class PaletteList final : public QComboBox {
    void wheelEvent(QWheelEvent *e) override {e->ignore();}
};

class InkButton final : public QPushButton {
public:
    QColor ink;
    explicit InkButton(const QString &name) : QPushButton(name) {
        setAutoDefault(false);setCheckable(true);setFixedHeight(28);
        setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Fixed);
    }
    QSize sizeHint() const override {return {90,28};}
    QSize minimumSizeHint() const override {return {56,28};}
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        p.setBrush(QColor(isChecked() ? ui::selected : underMouse() ? ui::hover : ui::panel));
        p.setPen(QPen(QColor(isChecked() ? ui::accent : ui::line),1));
        p.drawRoundedRect(QRectF(rect()).adjusted(.5,.5,-.5,-.5),4,4);
        chip(p,QRect(QPoint(7,(height()-swatchSide)/2),swatchSize),{ink});
        p.setPen(isChecked() ? QColor(ui::onSelected) : QColor(ui::text));
        auto f=font();
        f.setPixelSize(11);
        p.setFont(f);
        const auto bounds=rect().adjusted(23,0,-4,0);
        const auto label=text()+"  "+hex(ink);
        p.drawText(bounds,Qt::AlignVCenter|Qt::AlignLeft,
                   p.fontMetrics().horizontalAdvance(label)<=bounds.width()?label:
                   p.fontMetrics().elidedText(text(),Qt::ElideRight,bounds.width()));
    }
};

class Swatches final : public QWidget {
    static constexpr int columns=10;
    bool recents=false;
    int start=-1,hover=-1,initialScroll=0;
    bool dragging=false,scrolling=false;
    QPointF origin;
    QScrollArea *area;
    QRectF cell(int id) const {
        const int x=(2*(id%columns)+1)*width()/(2*columns);
        const int y=(id/columns)*swatchPitch+swatchPitch/2;
        return QRect(QPoint(x-swatchSide/2,y-swatchSide/2),swatchSize);
    }
    int at(QPointF p) const {
        if (p.x()<0 || p.y()<0 || p.x()>=width() || p.y()>=height()) return -1;
        const auto id=int(p.y()/swatchPitch)*columns+int(columns*p.x()/width());
        return id>=0 && id<(recents?10:maxSwatches) ? id : -1;
    }
    void mousePressEvent(QMouseEvent *e) override {
        const int i=at(e->position());
        if (i<0 || e->button()!=Qt::LeftButton) return;
        start=i;origin=e->globalPosition();
        initialScroll=area->verticalScrollBar()->value();
        dragging=scrolling=false;
    }
    void mouseMoveEvent(QMouseEvent *e) override {
        hover=at(e->position());
        if (start>=0) {
            const auto delta=origin-e->globalPosition();
            if (!dragging && !scrolling && delta.manhattanLength()>5) {
                // Vertical drags pan the panel. Explicit editing unlocks all drag directions.
                if (edit && start<list.size() && (edit->isChecked() || std::abs(delta.x())>std::abs(delta.y())))
                    dragging=true;
                else scrolling=true;
            }
            if (scrolling) area->verticalScrollBar()->setValue(initialScroll+qRound(delta.y()));
        }
        if (hover>=0 && hover<list.size())
            setToolTip(list.at(hover).label()+(recents?QString():"\nEdit swatch to change or reorder."));
        else setToolTip(!recents && hover==list.size() ? "Add the active color" : QString{});
        update();
    }
    void leaveEvent(QEvent *) override {hover=-1;update();}
    void mouseReleaseEvent(QMouseEvent *e) override {
        const int i=at(e->position()),from=start;
        const bool moved=dragging,panned=scrolling;
        start=-1;dragging=scrolling=false;update();
        if (panned || e->button()!=Qt::LeftButton || i<0 || from<0) return;
        if (moved && from<list.size()) reorder(from,std::min(i,int(list.size())-1));
        else if (from==i && i<list.size()) {
            if (edit && (edit->isChecked() || list.at(i).gradient)) actions(i,mapToGlobal(cell(i).bottomLeft().toPoint()));
            else picked(list.at(i));
        }
        else if (from==i && !recents && i==list.size()) add();
    }
    void contextMenuEvent(QContextMenuEvent *e) override {
        actions(at(e->pos()),e->globalPos());
    }
    void actions(int i,QPoint position) {
        if (recents || i<0 || i>=list.size()) return;
        edit->setChecked(false);
        auto *menu=new QMenu(this);
        menu->setObjectName("swatchActions");
        menu->setAttribute(Qt::WA_DeleteOnClose);
        menu->setStyleSheet("QMenu::item{padding:11px 20px;}");
        auto item=[menu,this](QString title,auto op){
            return menu->addAction(title,menu,[this,version=revision,op]{
                if (version==revision) op();
            });
        };
        const auto c=list.at(i);
        if (c.ramp()) {
            item("Apply gradient to vector",[this,c]{
                const auto paint=c.gradient.value_or(Gradient{false,{0,.5},{1,.5},c.first,c.second});
                apply(paint,!c.gradient);
            });
            item("Use ink pair",[this,c]{picked(c);});
            menu->addSeparator();
        }
        item("Replace with active color",[this,i]{replace(i,false);});
        item("Replace with ink pair",[this,i]{replace(i,true);});
        menu->addSeparator();
        item("Move earlier",[this,i]{reorder(i,i-1);})->setEnabled(i>0);
        item("Move later",[this,i]{reorder(i,i+1);})->setEnabled(i+1<list.size());
        menu->addSeparator();
        item("Remove swatch",[this,i]{remove(i);});
        menu->popup(position);
    }
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);p.setRenderHint(QPainter::Antialiasing);
        for (int i=0;i<(recents ? 10 : maxSwatches);++i) {
            const auto r=cell(i);
            bool match=false;
            if (i<list.size()) {
                chip(p,r,list[i]);
                match=!recents && (list[i].ramp() ? list[i].first==primary && list[i].second==secondary :
                        list[i].first==active);
            } else {
                p.setPen(Qt::NoPen);p.setBrush(QColor(ui::bar));p.drawRect(r);
                if (!recents && i==list.size()) {
                    p.setPen(QColor(ui::accent));
                    p.drawLine(r.center()-QPointF(3,0),r.center()+QPointF(3,0));
                    p.drawLine(r.center()-QPointF(0,3),r.center()+QPointF(0,3));
                }
            }
            if (match || hover==i) {
                p.setBrush(Qt::NoBrush);p.setPen(QPen(QColor(dragging ? ui::accent : match ? ui::text : ui::muted),1.5));
                p.drawRoundedRect(r.adjusted(-2,-2,2,2),2,2);
            }
        }
    }
public:
    QPushButton *edit=nullptr;
    quint64 revision=0;
    QVector<Swatch> list;
    QColor primary,secondary,active;
    std::function<void(Swatch)> picked;
    std::function<void(const Gradient &,bool)> apply;
    std::function<void(int,int)> reorder;
    std::function<void(int,bool)> replace;
    std::function<void(int)> remove;
    std::function<void()> add;
    explicit Swatches(bool recent,QScrollArea *scroll) : recents(recent),area(scroll) {
        setObjectName(recent ? "colorRecents" : "colorSwatches");
        setAccessibleName(recent ? "Recent colors" : "Palette swatches");
        setMouseTracking(true);setCursor(Qt::PointingHandCursor);
        setFixedHeight((recent?1:maxSwatches/columns)*swatchPitch);
        setMinimumWidth(columns*18);
    }
};
QPushButton *button(QBoxLayout *box,QString text,QString id,bool checkable=false) {
    auto *b=new QPushButton(text);b->setObjectName(id);
    b->setAutoDefault(false);b->setCheckable(checkable);
    b->setFixedHeight(28);
    b->setFocusPolicy(Qt::NoFocus);
    box->addWidget(b);
    return b;
}
QLabel *label(QBoxLayout *box,const QString &name) {
    auto *l=new QLabel(name);box->addWidget(l);return l;
}
QHBoxLayout *row(QBoxLayout *box) {
    auto *r=new QHBoxLayout;r->setSpacing(6);box->addLayout(r);return r;
}
QPushButton *tool(QBoxLayout *bar,QString id,Glyph glyph,QString title) {
    auto *b=button(bar,{},id);
    iconButton(b,glyph,title,28);
    return b;
}
}

struct ColorStudio::Panel {
    ColorStudio &window;
    std::array<Tone,2> inks;
    int active=0;
    std::optional<Tone> start;
    bool syncing=false;
    QColor current() const {return inks[active].color;}
    QVector<Palette> palettes=builtins();
    int selected=0;
    Palette &palette() {return palettes[selected];}
    Spectrum *field;
    std::array<InkButton *,2> buttons;
    std::array<ColorBar *,color_controls::ChannelCount> channels;
    std::array<QSpinBox *,color_controls::ChannelCount> values;
    QLineEdit *code;
    QComboBox *library;
    QPushButton *addSolid,*addPair;
    QAction *deletePalette;
    Swatches *recents,*swatches;
    QLabel *feedback;
    QWidget *nameRow;
    QLineEdit *nameField;
    QPushButton *confirm;
    enum Task {Create,Rename,Remove} task=Create;
    void notice(const QString &message={}) {
        feedback->setText(message);
        feedback->setVisible(!message.isEmpty());
    }
    void dismiss() {
        nameRow->hide();
        notice();
    }
    const bool smoke=QCoreApplication::arguments().contains("--self-test") ||
                     QCoreApplication::arguments().contains("--check-project");
    void restore() {
        if (smoke) return;
        QSettings storage(QSettings::IniFormat,QSettings::UserScope,"Cel Studio","colors");
        const auto root=QJsonDocument::fromJson(storage.value(preference,storage.value("studio/v1")).toByteArray()).object();
        const auto items=root["palettes"].toArray();
        if (items.isEmpty() || items.size()>maxPalettes) return;
        QVector<Palette> loaded;
        for (const auto &entry : items) {
            Palette one;
            if (!decode(entry.toObject(),one)) return;
            loaded.append(one);
        }
        palettes=loaded;
        selected=std::clamp(root["active"].toInt(),0,int(palettes.size())-1);
        for (const auto &value : root["recent"].toArray()) {
            const auto c=parseHex(value.toString());
            if (c.isValid()) recents->list.append(Swatch{c});
            if (recents->list.size()>=10) break;
        }
    }
    void migrateGradients() {
        if (smoke) return;
        QSettings storage(QSettings::IniFormat,QSettings::UserScope,"Cel Studio","colors");
        if (storage.contains(preference)) return;
        const auto saved=QSettings().value("gradients/v1").toList();
        // Preserve the old library for users returning to the previous app.
        Palette *destination=nullptr;
        for (const auto &raw:saved) {
            if (raw.toByteArray().size()>65536) continue;
            const auto art=decodeVector(QJsonDocument::fromJson(raw.toByteArray()).object());
            if (!art || art->shapes.size()!=1 || !art->shapes.first().gradient) continue;
            if (!destination || destination->colors.size()==maxSwatches) {
                if (palettes.size()>=maxPalettes) break;
                palettes.append(Palette{uniqueName("Saved gradients"),{}});
                destination=&palettes.last();
            }
            const auto &g=*art->shapes.first().gradient;
            destination->colors.append(Swatch{g.first,g.last,g});
        }
        if (destination) save();
    }
    void save() {
        if (smoke) return;
        QJsonArray lists,recent;
        for (const auto &p : std::as_const(palettes)) lists.append(encode(p));
        for (const auto &color : std::as_const(recents->list)) recent.append(hex(color.first));
        QSettings storage(QSettings::IniFormat,QSettings::UserScope,"Cel Studio","colors");
        storage.setValue(preference,QJsonDocument(QJsonObject{
            {"palettes",lists},{"active",selected},{"recent",recent}
        }).toJson(QJsonDocument::Compact));
        storage.sync();
        if (storage.status()!=QSettings::NoError)
            notice("Could not save palettes");
    }
    void remember(QColor c) {
        auto &recent=recents->list;
        recent.removeIf([&](const Swatch &x){return x.first==c;});
        recent.prepend(Swatch{c});
        if (recent.size()>10) recent.removeLast();
        recents->show();
        recents->update();
        save();
    }
    void refresh() {
        QScopedValueRollback<bool> updating(syncing,true);
        const auto &tone=inks[active];
        const auto c=tone.color;
        for (int i=0;i<2;++i) {
            buttons[i]->ink=inks[i].color;
            buttons[i]->setChecked(active==i);
            buttons[i]->setToolTip(buttons[i]->text()+"   "+hex(inks[i].color));
            buttons[i]->update();
        }
        // The pair icon previews the exact ramp that will be stored.
        addPair->setIcon(gradientSwatchIcon({{0,inks[0].color},{1,inks[1].color}}));
        addPair->setIconSize(swatchSize);
        field->tone=tone;field->update();
        const int inputs[]={qRound(tone.h*360.)%360,qRound(tone.s*100.),qRound(tone.v*100.),
                            c.red(),c.green(),c.blue(),qRound(c.alphaF()*100.)};
        for (int i=0;i<color_controls::ChannelCount;++i) {
            values[i]->setValue(inputs[i]);
            channels[i]->tone=tone;
            channels[i]->setValue(inputs[i]);
            channels[i]->update();
        }
        code->setText(hex(c));code->setModified(false);
        swatches->primary=inks[0].color;swatches->secondary=inks[1].color;
        swatches->active=c;swatches->update();
    }
    void publish(bool final=true) {
        refresh();
        if (final) {start.reset();remember(current());}
        if (window.changed) window.changed(inks[0].color,inks[1].color);
    }
    bool cancel() {
        if (start) {
            inks[active]=*start;
            start.reset();
            field->cancel();
            {
                QScopedValueRollback<bool> guard(syncing,true);
                for (auto *bar : channels) bar->setSliderDown(false);
            }
            publish(false);
            return true;
        }
        if (swatches->edit->isChecked()) {swatches->edit->setChecked(false);return true;}
        if (!nameRow->isHidden()) {dismiss();return true;}
        if (code->isModified()) {refresh();return true;}
        return false;
    }
    void adjust(int i,int value,bool final) {
        if (syncing) return;
        auto &t=inks[active];
        auto c=t.color;
        switch (i) {
        case Hue: t.setHsv(value/360.,t.s,t.v);break;
        case Sat: t.setHsv(t.h,value/100.,t.v);break;
        case Value: t.setHsv(t.h,t.s,value/100.);break;
        case Red: c.setRed(value);t.read(c);break;
        case Green: c.setGreen(value);t.read(c);break;
        case Blue: c.setBlue(value);t.read(c);break;
        case Alpha: t.color.setAlpha(qRound(value*255./100.));break;
        }
        publish(final);
    }
    void updatePalette(bool write=true) {
        dismiss();
        QSignalBlocker block(library);
        library->clear();
        for (const auto &entry : std::as_const(palettes)) library->addItem(entry.name);
        library->setCurrentIndex(selected);
        library->setToolTip(palette().name);
        swatches->list=palette().colors;
        ++swatches->revision;
        swatches->edit->setChecked(false);
        swatches->edit->setEnabled(!swatches->list.isEmpty());
        swatches->update();
        const int n=swatches->list.size();
        swatches->setToolTip(QString("%1 / 30 swatches").arg(n));
        addSolid->setEnabled(n<maxSwatches);addPair->setEnabled(n<maxSwatches);
        deletePalette->setEnabled(palettes.size()>1);
        if (write) save();
    }
    QString uniqueName(QString proposed) const {
        auto exists=[&](const QString &text){
            return std::any_of(palettes.cbegin(),palettes.cend(),[&](const Palette &p){return p.name==text;});
        };
        QString value=proposed;
        for (int i=2;exists(value);++i) value=proposed.left(44)+" "+QString::number(i);
        return value;
    }
    void append(Palette p) {
        p.name=uniqueName(p.name);
        palettes.append(p);
        selected=palettes.size()-1;
        updatePalette();
    }
    void prompt(Task action) {
        dismiss();
        if (action==Create && palettes.size()>=maxPalettes) {
            notice("The library holds up to 64 palettes.");
            return;
        }
        task=action;
        nameField->setText(task==Create ? uniqueName("Untitled") : palette().name);
        nameField->setReadOnly(task==Remove);
        iconButton(confirm,task==Remove ? Glyph::Trash : Glyph::Check,
                   task==Remove ? "Delete palette" : "Save palette name",40);
        nameRow->show();
        if (task==Remove) notice("Delete this palette?");
        else {nameField->setFocus();nameField->selectAll();}
    }
    void finishPrompt() {
        if (nameRow->isHidden()) return;
        if (task==Remove) {
            if (palettes.size()<=1) {dismiss();return;}
            palettes.remove(selected);
            selected=std::min(int(palettes.size())-1,selected);
            updatePalette();
            return;
        }
        const auto text=nameField->text().trimmed();
        if (task==Rename && text==palette().name) {dismiss();return;}
        if (!validName(text) || uniqueName(text)!=text) {
            notice("Choose a unique name with 1 to 48 characters.");return;
        }
        if (task==Create) append({text,{}});
        else {palette().name=text;updatePalette();}
    }
    void paletteControls(QVBoxLayout *box,QScrollArea *scroll) {
        auto *bar=row(box);
        bar->setSpacing(2);
        library=new PaletteList;
        library->setObjectName("colorPalette");
        library->setAccessibleName("Color palette");
        library->setFixedHeight(28);
        library->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Fixed);
        bar->addWidget(library,1);
        auto *more=button(bar,"Palette","colorManage");
        more->setToolTip("Manage or share palettes");
        nameRow=new QWidget;
        box->addWidget(nameRow);
        auto *rename=new QHBoxLayout(nameRow);
        rename->setContentsMargins(0,0,0,0);
        nameField=new QLineEdit;
        penText(nameField);
        nameField->setAccessibleName("Palette name");
        nameField->setObjectName("colorPaletteName");
        nameField->setMaxLength(48);
        rename->addWidget(nameField,1);
        confirm=tool(rename,"colorPaletteConfirm",Glyph::Check,"Save palette name");
        auto *cancel=tool(rename,"colorPaletteCancel",Glyph::Close,"Cancel");
        connect(nameField,&QLineEdit::returnPressed,&window,[this]{if (task!=Remove) finishPrompt();});
        connect(confirm,&QPushButton::clicked,&window,[this]{finishPrompt();});
        connect(cancel,&QPushButton::clicked,&window,[this]{dismiss();});
        feedback=new QLabel;
        feedback->setWordWrap(true);
        feedback->setTextFormat(Qt::PlainText);
        feedback->setStyleSheet(ui::style("color:@danger"));
        box->addWidget(feedback);
        auto *menu=new QMenu(more);
        menu->setStyleSheet("QMenu::item{padding:11px 20px;}");
        more->setMenu(menu);
        auto addAction=[&](QString name,QString id,auto function){
            auto *action=menu->addAction(name,&window,function);
            action->setObjectName(id);
            return action;
        };
        addAction("New palette…","paletteNew",[this]{prompt(Create);});
        addAction("Duplicate palette","paletteDuplicate",[this]{
            if (palettes.size()>=maxPalettes)
                notice("The library holds up to 64 palettes.");
            else append(palette());
        });
        addAction("Rename palette…","paletteRename",[this]{prompt(Rename);});
        deletePalette=addAction("Delete palette…","paletteDelete",[this]{prompt(Remove);});
        menu->addSeparator();
        addAction("Import palette…","paletteImport",[this]{
            const auto path=QFileDialog::getOpenFileName(&window,"Import palette",{},
                "Pluto palettes (*.celpalette *.json)");
            QString error;
            if (!path.isEmpty() && !window.importPalette(path,error))
                notice(error);
        });
        addAction("Export palette…","paletteExport",[this]{
            QString name=palette().name;
            name.replace(QRegularExpression("[^\\p{L}\\p{N}_ -]"),"_");
            const auto path=QFileDialog::getSaveFileName(&window,"Export palette",
                name+".celpalette","Pluto palettes (*.celpalette)");
            QString error;
            if (!path.isEmpty() && !window.exportPalette(path,error))
                notice(error);
        });
        auto *defaults=menu->addMenu("Add studio palette");
        for (const auto &entry : builtins()) defaults->addAction(entry.name,&window,[this,entry]{
            if (palettes.size()>=maxPalettes)
                notice("The library holds up to 64 palettes.");
            else append(entry);
        });
        auto *tools=row(box);
        addSolid=tool(tools,"colorAdd",Glyph::Plus,"Save the active color with its opacity");
        addPair=tool(tools,"colorPair",Glyph::Fill,"Save both colors as a gradient pair");
        swatches=new Swatches(false,scroll);
        swatches->edit=button(tools,"Edit swatch","colorEditSwatch",true);
        swatches->edit->setToolTip("Tap a swatch to edit or apply a gradient. Drag to reorder.");
        connect(swatches->edit,&QPushButton::toggled,&window,[this](bool on){
            swatches->edit->setText(on?"Tap a swatch":"Edit swatch");
        });
        box->addWidget(swatches);
        auto snapshot=[this](bool pair) {
            return pair ? Swatch{inks[0].color,inks[1].color} : Swatch{current()};
        };
        auto add=[this,snapshot](bool pair){
            if (palette().colors.size()>=maxSwatches) return;
            palette().colors.append(snapshot(pair));
            updatePalette();
        };
        swatches->apply=[this](const Gradient &g,bool pair){
            if (window.applyGradient) window.applyGradient(g,pair);
            else notice("Open a vector path to apply this gradient.");
        };
        swatches->add=[add]{add(false);};
        swatches->replace=[this,snapshot](int i,bool pair){
            palette().colors[i]=snapshot(pair);
            updatePalette();
        };
        swatches->remove=[this](int i){palette().colors.remove(i);updatePalette();};
        swatches->reorder=[this](int from,int to) {
            palette().colors.move(from,to);updatePalette();
        };
        swatches->picked=recents->picked=[this](Swatch c){
            if (c.ramp()) {
                inks[0].read(c.first);inks[1].read(c.second);
                remember(inks[1-active].color);
            } else inks[active].read(c.first);
            publish();
        };
        connect(addSolid,&QPushButton::clicked,&window,[add]{add(false);});
        connect(addPair,&QPushButton::clicked,&window,[add]{add(true);});
        connect(library,&QComboBox::currentIndexChanged,&window,[this](int i){
            if (i>=0 && i<palettes.size()) {selected=i;updatePalette();}
        });
    }
    void numericControls(QVBoxLayout *box) {
        auto *top=row(box);
        auto *hsv=button(top,"HSV","colorHSV",true);
        auto *rgb=button(top,"RGB","colorRGB",true);
        hsv->setToolTip("Hue, saturation and value");
        rgb->setToolTip("Red, green and blue");
        code=new QLineEdit;
        penText(code);
        code->setObjectName("colorHex");
        code->setAccessibleName("Hex color");
        code->setPlaceholderText("#RRGGBBAA");
        code->setToolTip("Hex color  ·  #RRGGBB or #RRGGBBAA");
        code->setMaxLength(9);
        top->addWidget(code,1);
        auto *copy=tool(top,"colorCopy",Glyph::Copy,"Copy hex color");
        std::array<QWidget *,color_controls::ChannelCount> rows;
        for (int i=0;i<color_controls::ChannelCount;++i) {
            auto *body=rows[i]=new QWidget;
            box->addWidget(body);
            auto *line=new QHBoxLayout(body);
            line->setContentsMargins(0,0,0,0);
            auto *name=label(line,i==Alpha?"A":labels[i].left(1));
            name->setToolTip(labels[i]);
            name->setFixedWidth(15);
            auto *slider=channels[i]=new ColorBar(i);
            line->addWidget(slider,1);
            auto *spin=values[i]=new Number;
            spin->setObjectName(ids[i]);
            spin->setAccessibleName(labels[i]);
            spin->setRange(0,limits[i]);spin->setKeyboardTracking(false);
            spin->setButtonSymbols(QAbstractSpinBox::NoButtons);
            spin->setAlignment(Qt::AlignRight);
            spin->setFixedSize(56,26);
            slider->setFixedHeight(26);
            if (i==Hue) spin->setSuffix("°");
            else if (i==Sat || i==Value || i==Alpha) spin->setSuffix("%");
            line->addWidget(spin);
            penValue(spin);
            connect(spin,&QSpinBox::valueChanged,&window,[this,i](int n){adjust(i,n,true);});
            connect(slider,&QSlider::valueChanged,&window,[this,i,slider](int n){adjust(i,n,!slider->isSliderDown());});
            connect(slider,&QSlider::sliderPressed,&window,[this]{start=inks[active];});
            connect(slider,&QSlider::sliderReleased,&window,[this]{
                if (!syncing) {start.reset();remember(current());}
            });
        }
        auto showChannels=[rows,hsv,rgb](bool colors) {
            hsv->setChecked(!colors);
            rgb->setChecked(colors);
            for (int i=Hue;i<Alpha;++i) rows[i]->setVisible((i>=Red)==colors);
        };
        showChannels(false);
        connect(hsv,&QPushButton::clicked,&window,[showChannels]{showChannels(false);});
        connect(rgb,&QPushButton::clicked,&window,[showChannels]{showChannels(true);});
        connect(copy,&QPushButton::clicked,&window,[this]{
            QApplication::clipboard()->setText(hex(current()));
        });
        connect(code,&QLineEdit::editingFinished,&window,[this]{
            if (syncing || !code->isModified()) return;
            auto c=parseHex(code->text());
            if (c.isValid()) {inks[active].read(c);publish();}
            else {
                QToolTip::showText(code->mapToGlobal(QPoint(0,code->height())),"Enter #RRGGBB or #RRGGBBAA.",code);
                refresh();
            }
        });
    }
    explicit Panel(ColorStudio &view):window(view) {
        auto *layout=new QVBoxLayout(&view);
        layout->setSpacing(6);
        layout->setContentsMargins(6,6,6,6);
        auto *mode=row(layout);
        mode->setSpacing(3);
        auto *wheel=button(mode,"Wheel","colorWheel",true);
        auto *classic=button(mode,"Classic","colorClassic",true);
        auto *paletteTab=button(mode,"Palette","colorPaletteTab",true);
        for (auto *tab:{wheel,classic,paletteTab}) {
            tab->setStyleSheet("QPushButton{padding:2px;font-size:11px;}");
            tab->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Fixed);
            mode->setStretchFactor(tab,1);
        }
        wheel->setChecked(true);
        auto *pick=tool(mode,"colorPick",Glyph::Picker,"Sample the active ink from the canvas");
        auto *compact=tool(mode,"colorCompact",Glyph::Sliders,"Hide numeric controls");
        compact->setCheckable(true);
        connect(pick,&QPushButton::clicked,&window,[this]{
            if (window.pickRequested) window.pickRequested();
        });
        auto *top=row(layout);
        buttons[0]=new InkButton("Primary");buttons[0]->setObjectName("colorPrimary");
        buttons[1]=new InkButton("Secondary");buttons[1]->setObjectName("colorSecondary");
        top->addWidget(buttons[0],1);
        auto *swap=tool(top,"colorSwap",Glyph::Swap,"Swap primary and secondary");
        top->addWidget(buttons[1],1);
        auto *close=tool(top,"colorClose",Glyph::Close,"Close colors");
        connect(close,&QPushButton::clicked,&window,[this]{
            if (window.closeRequested) window.closeRequested();
        });
        for (int i=0;i<2;++i)
            connect(buttons[i],&QPushButton::clicked,&window,[this,i]{active=i;refresh();});
        connect(swap,&QPushButton::clicked,&window,[this]{
            std::swap(inks[0],inks[1]);publish();
        });
        auto *scroll=new QScrollArea;
        scroll->setObjectName("colorScroll");
        scroll->setFrameShape(QFrame::NoFrame);
        scroll->setWidgetResizable(true);
        scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        scroll->setMinimumHeight(120);
        layout->addWidget(scroll,1);
        auto *contents=new QWidget;
        scroll->setWidget(contents);
        auto *body=new QVBoxLayout(contents);
        body->setContentsMargins(0,0,4,0);
        body->setSpacing(5);
        field=new Spectrum;
        field->setMinimumSize(180,192);
        field->setMaximumHeight(278);
        body->addWidget(field,1);
        field->changed=[this](double h,double s,double v,bool final){
            if (!start) start=inks[active];
            inks[active].setHsv(h,s,v);publish(final);
        };
        auto *numbers=new QWidget;
        auto *controls=new QVBoxLayout(numbers);
        controls->setSpacing(3);
        controls->setContentsMargins(0,0,0,0);
        body->addWidget(numbers);
        numericControls(controls);
        recents=new Swatches(true,scroll);
        body->addWidget(recents);
        body->addSpacing(2);
        paletteControls(body,scroll);
        body->addStretch(0);
        for (auto *b:{wheel,classic,paletteTab}) connect(b,&QPushButton::clicked,&window,
              [this,wheel,classic,paletteTab,b,compact,numbers,scroll]{
            const bool palette=b==paletteTab;
            wheel->setChecked(b==wheel);classic->setChecked(b==classic);paletteTab->setChecked(palette);
            field->setVisible(!palette);
            field->classic=b==classic;field->update();
            compact->setEnabled(!palette);
            numbers->setVisible(!palette && !compact->isChecked());
            swatches->edit->setChecked(false);
            scroll->verticalScrollBar()->setValue(0);
        });
        connect(compact,&QPushButton::toggled,&window,[numbers,compact](bool small){
            numbers->setVisible(!small);
            const auto hint=small?"Show numeric controls":"Hide numeric controls";
            compact->setToolTip(hint);
            compact->setAccessibleName(hint);
        });
        restore();
        migrateGradients();
        recents->setVisible(!recents->list.isEmpty());
        updatePalette(false);
        inks[0].read(QColor("#26243c"));inks[1].read(QColor("#fdf8ed"));
        refresh();
    }
};

ColorStudio::ColorStudio(QWidget *parent):QWidget(parent) {
    setAccessibleName("Color Studio");
    setObjectName("colorStudio");
    setStyleSheet(ui::style(R"(
        QWidget#colorStudio {background:@bg;}
        QWidget#colorStudio QLabel {background:transparent;color:@text;}
        QScrollArea#colorScroll, QScrollArea#colorScroll QWidget {background:transparent;}
        QWidget#colorStudio QPushButton {background:@control;color:@text;padding:3px 6px;border:1px solid transparent;border-radius:5px;min-height:18px;}
        QWidget#colorStudio QPushButton#colorPrimary,QWidget#colorStudio QPushButton#colorSecondary {
            min-height:28px;max-height:28px;padding:0;border:0;
        }
        QWidget#colorStudio QPushButton:hover {background:@hover;}
        QWidget#colorStudio QPushButton:checked {background:@selected;color:@onSelected;border-color:@edge;}
        QWidget#colorStudio QPushButton:disabled {background:@panel;color:@dim;}
        QWidget#colorStudio QSpinBox,QWidget#colorStudio QLineEdit,QWidget#colorStudio QComboBox {padding:3px 5px;background:@well;color:@text;border:1px solid @line;border-radius:4px;}
        QWidget#colorStudio QSpinBox:focus,QWidget#colorStudio QLineEdit:focus {border-color:@accent;}
    )"));
    panel=std::make_unique<Panel>(*this);
}
ColorStudio::~ColorStudio()=default;

bool ColorStudio::secondarySelected() const {return panel->active==1;}
bool ColorStudio::dragging() const {return panel->start.has_value();}
bool ColorStudio::cancel() {return panel->cancel();}

void ColorStudio::setColors(QColor primary,QColor secondary,bool remember,bool second) {
    if (!primary.isValid() || !secondary.isValid()) return;
    panel->inks[0].read(primary);panel->inks[1].read(secondary);
    if (remember) {panel->active=second ? 1 : 0;panel->remember(panel->current());}
    panel->refresh();
}
QStringList ColorStudio::paletteNames() const {
    QStringList names;
    for (const auto &p:std::as_const(panel->palettes)) names.append(p.name);
    return names;
}
int ColorStudio::activePalette() const {return panel->selected;}
void ColorStudio::selectPalette(int index) {
    if (index<0 || index>=panel->palettes.size() || panel->selected==index) return;
    panel->selected=index;
    panel->updatePalette();
}
QVector<ColorStudio::Paint> ColorStudio::paints() const {
    QVector<Paint> result;
    for (const auto &swatch:std::as_const(panel->palette().colors)) {
        Paint p{swatch.first,swatch.gradient,swatch.gradient.has_value()};
        if (!p.gradient && swatch.ramp())
            p.gradient=Gradient{false,{0,.5},{1,.5},swatch.first,swatch.second};
        result.append(p);
    }
    return result;
}
bool ColorStudio::saveGradient(const Gradient &value) {
    auto shape=paintSample();
    shape.gradient=value;
    if (!validVector({{shape}})) return false;
    const Swatch entry{value.first,value.last,value};
    if (panel->palette().colors.size()>=maxSwatches) {
        if (panel->palettes.size()>=maxPalettes) return false;
        panel->append({"Saved gradients",{entry}});
    } else {
        panel->palette().colors.append(entry);
        panel->updatePalette();
    }
    return true;
}
bool ColorStudio::removeGradient(int index) {
    auto &colors=panel->palette().colors;
    if (index<0 || index>=colors.size() || !colors.at(index).gradient) return false;
    colors.remove(index);
    panel->updatePalette();
    return true;
}

bool ColorStudio::importPalette(const QString &path,QString &error) {
    error.clear();
    if (panel->palettes.size()>=maxPalettes) {error="The library holds up to 64 palettes.";return false;}
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {error=file.errorString();return false;}
    Palette palette;
    const auto bytes=file.read(262145);
    if (bytes.size()>262144 || !decode(QJsonDocument::fromJson(bytes).object(),palette)) {
        error="Choose a Pluto palette with up to 30 colors, pairs or gradients.";return false;
    }
    panel->append(palette);
    return true;
}
bool ColorStudio::exportPalette(const QString &path,QString &error) const {
    error.clear();
    const auto palette=encode(panel->palette());
    const auto bytes=QJsonDocument(palette).toJson(palette["version"].toInt()==1 ?
        QJsonDocument::Indented : QJsonDocument::Compact);
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly) || file.write(bytes)!=bytes.size() || !file.commit()) {
        error=file.errorString();return false;
    }
    return true;
}
}
