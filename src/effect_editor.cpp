#include "effect_editor.h"
#include "effect_library.h"
#include "effects.h"
#include <QtWidgets>
#include <array>
#include <cmath>

namespace cel {
namespace {
const QColor mint("#68e2d0"),gold("#ffd277");
Effects clipboard;

Effect initialEffect(Fx type) {
    auto result=makeEffect(type);
    if (type==Fx::Pixelate) {
        result.params[1].base=result.params[2].base=50;
        result.params[3].base=1;
    }
    return result;
}

class Preview final : public QWidget {
    QImage before,after;
    QPointF pan,last,grab;
    double zoom=1,split=.5;
    int drag=-1,linked=-1;
    QPointF linkedGrab;
    static constexpr std::array<std::pair<int,int>,4> edges{{{0,1},{1,3},{3,2},{2,0}}};
    bool panning=false,dividing=false;
    QRectF page() const {
        const double scale=zoom*std::min((width()-36.)/doc.outputSize().width(),(height()-36.)/doc.outputSize().height());
        const auto size=QSizeF(doc.outputSize())*scale;
        return {pan+QPointF((width()-size.width())*.5,(height()-size.height())*.5),size};
    }
    QPointF point(int i) const {
        const auto r=page();
        return r.topLeft()+QPointF(handles[i].x()*r.width(),handles[i].y()*r.height());
    }
    QImage renderScene(bool original) const {
        auto copy=doc;
        if (original) copy.layers[row].effects.clear();
        auto size=doc.outputSize();
        if (draft) size={std::max(1,size.width()/2),std::max(1,size.height()/2)};
        return copy.imageAtSize(frame,size,true);
    }
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.fillRect(rect(),QColor("#111319"));
        const auto r=page();
        const double edge=r.left()+split*r.width();
        p.setRenderHint(QPainter::SmoothPixmapTransform);
        QPixmap checks(20,20);
        checks.fill(QColor("#343844"));
        {
            QPainter b(&checks);
            b.fillRect(0,0,10,10,QColor("#414653"));
            b.fillRect(10,10,10,10,QColor("#414653"));
        }
        p.fillRect(r,QBrush(checks));
        if (compare!=2 && !sampling) {
            if (after.isNull()) after=renderScene(false);
            p.save();
            if (compare==1) p.setClipRect(QRectF(edge,0,width(),height()));
            p.drawImage(r,after);
            p.restore();
        }
        if (compare!=0 || sampling) {
            if (before.isNull()) before=renderScene(true);
            p.save();
            if (compare==1 && !sampling) p.setClipRect(QRectF(0,0,std::max(0.,edge),height()));
            p.drawImage(r,before);
            p.restore();
        }
        p.setRenderHint(QPainter::Antialiasing);
        if (compare==1 && !sampling) {
            p.setPen(QPen(QColor("#252335"),4));
            p.drawLine(QPointF(edge,r.top()),QPointF(edge,r.bottom()));
            p.setPen(QPen(Qt::white,1.5));
            p.drawLine(QPointF(edge,r.top()),QPointF(edge,r.bottom()));
            p.setBrush(QColor("#292636"));p.drawEllipse(QPointF(edge,r.center().y()),12,12);
            p.drawText(QRectF(edge-12,r.center().y()-12,24,24),Qt::AlignCenter,"↔");
            auto tag=[&](double x,QString text){
                const QRectF area(x,r.top()+10,70,22);
                p.setPen(Qt::NoPen);p.setBrush(QColor(28,26,38,209));p.drawRoundedRect(area,4,4);
                p.setPen(Qt::white);p.drawText(area,Qt::AlignCenter,text);
            };
            if (edge-r.left()>90) tag(r.left()+10,"Before");
            if (r.right()-edge>90) tag(r.right()-80,"Result");
        }
        if (handles.isEmpty()) return;
        const int side=handles.size()==4 ? 2 : 4;
        for (auto pen : {QPen(QColor(9,10,22,155),3.5),QPen(mint,1.2)}) {
            p.setPen(pen);
            for (int i=0;i<handles.size();++i) {
                if (i%side) p.drawLine(point(i-1),point(i));
                if (i>=side) p.drawLine(point(i-side),point(i));
            }
        }
        if (side==2) for (auto [a,b]:edges) {
            const auto mid=(point(a)+point(b))*.5;
            p.setPen(QPen(QColor("#221e31"),1.5));
            p.setBrush(linked==b ? gold : mint);
            p.drawRect(QRectF(mid-QPointF(4,4),QSizeF(8,8)));
        }
        for (int i=0;i<handles.size();++i) {
            p.setPen(QPen(QColor("#221e31"),2));
            p.setBrush(drag==i ? gold : mint);
            p.drawEllipse(point(i),5.5,5.5);
        }
    }
    void wheelEvent(QWheelEvent *event) override {
        const auto offset=event->position()-page().center();
        const double next=std::clamp(zoom*std::pow(1.0017,event->angleDelta().y()),.2,16.);
        pan+=offset*(1-next/zoom);
        zoom=next;
        update();
    }
    void mousePressEvent(QMouseEvent *event) override {
        last=event->position();
        if (event->button()!=Qt::LeftButton) {panning=true;return;}
        if (sampling) {
            const auto r=page();
            if (!r.contains(last)) return;
            const auto src=doc.outputSize();
            auto original=doc;
            original.layers[row].effects.clear();
            const auto color=original.imageAtSize(frame,src,true).pixelColor(
                std::clamp(qFloor((last.x()-r.x())*src.width()/r.width()),0,src.width()-1),
                std::clamp(qFloor((last.y()-r.y())*src.height()/r.height()),0,src.height()-1));
            if (color.alpha()) picked(color);
            return;
        }
        if (compare==1) {dividing=true;mouseMoveEvent(event);return;}
        for (int i=0;i<handles.size();++i) {
            if (QLineF(last,point(i)).length()>12.) continue;
            grab=last-point(i);drag=i;
            start();
            update();
            return;
        }
        if (handles.size()==4) for (auto [a,b]:edges) {
            const QLineF edge(point(a),point(b));
            if (edge.isNull()) continue;
            const auto direction=edge.unitVector().p2()-edge.p1();
            const auto t=QPointF::dotProduct(last-edge.p1(),direction)/edge.length();
            if (t<0 || t>1 || QLineF(last,edge.pointAt(t)).length()>8) continue;
            grab=last-point(a);linkedGrab=last-point(b);
            drag=a;linked=b;
            start();update();
            return;
        }
    }
    void mouseMoveEvent(QMouseEvent *event) override {
        const auto pos=event->position();
        if (panning) pan+=pos-last;
        else if (dividing) split=std::clamp((pos.x()-page().left())/page().width(),.02,.98);
        else if (drag>=0 && drag<handles.size()) {
            auto relative=[&](QPointF offset){
                const auto q=pos-offset-page().topLeft();
                return QPointF(q.x()/page().width(),q.y()/page().height());
            };
            movePoint(drag,relative(grab),linked,relative(linkedGrab));
        }
        last=pos;
        update();
    }
    void mouseReleaseEvent(QMouseEvent *event) override {
        if (event->position()!=last) mouseMoveEvent(event);
        if (drag>=0) finish();
        dividing=panning=false;
        drag=linked=-1;
        update();
    }
public:
    const Document &doc;
    const int row;
    int frame,compare=0;
    bool draft=false,sampling=false;
    std::function<void(QColor)> picked;
    QVector<QPointF> handles;
    std::function<void()> start,finish;
    std::function<void(int,QPointF,int,QPointF)> movePoint;
    Preview(const Document &doc,int row,int frame):doc(doc),row(row),frame(frame) {
        setMinimumSize(324,218);
        setObjectName("fxPreview");
        setAccessibleName("Effects preview");
    }
    void fit() {zoom=1;pan={};update();}
    void refresh(bool clearOriginal=false) {
        after={};
        if (clearOriginal) before={};
        update();
    }
};

class TimeRuler final : public QSlider {
    void seek(double x) {
        setValue(qRound((x-7.)*maximum()/std::max(1,width()-14)));
    }
    void mousePressEvent(QMouseEvent *event) override {seek(event->position().x());}
    void mouseMoveEvent(QMouseEvent *event) override {seek(event->position().x());}
    void paintEvent(QPaintEvent *event) override {
        QSlider::paintEvent(event);
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(Qt::NoPen);
        int last=-10;
        for (int key : std::as_const(marks)) {
            const double x=7.+(width()-14.)*key/std::max(1,maximum());
            if (x-last<3 && key!=value()) continue;
            p.setBrush(key==value() ? gold : mint);
            p.drawPolygon(QPolygonF{{x,0},{x-4,4},{x,8},{x+4,4}});
            last=int(x);
        }
    }
public:
    QVector<int> marks;
    TimeRuler():QSlider(Qt::Horizontal) {setMinimumHeight(36);setObjectName("fxSlider");}
};

QHBoxLayout *line(QVBoxLayout *layout) {
    auto *box=new QHBoxLayout;
    box->setSpacing(6);
    layout->addLayout(box);
    return box;
}
QPushButton *button(QBoxLayout *line,QString id,QString text,QString tip={}) {
    auto *b=new QPushButton(text);
    b->setObjectName(id);
    b->setToolTip(tip);
    b->setAutoDefault(false);
    line->addWidget(b);
    return b;
}
QComboBox *choice(QBoxLayout *line,QString id,QStringList items) {
    auto *c=new QComboBox;
    c->setObjectName(id);
    c->addItems(items);
    line->addWidget(c);
    return c;
}
QLabel *caption(QBoxLayout *line,QString name) {
    auto *l=new QLabel(name);
    l->setProperty("heading",true);
    line->addWidget(l);
    return l;
}
struct Field {
    QWidget *row=nullptr;
    QSlider *slider=nullptr;
    QDoubleSpinBox *spin=nullptr;
    QComboBox *menu=nullptr;
    QPushButton *key=nullptr;
};
struct SnapshotFx { Document doc; int selected,revision; };

class Editor final : public QDialog {
    const int row;
    const int artwork;
    int rigRevision=0,nextRevision=0;
    RigEffectEditor editRig;
    EffectLibrary *library;
    QPushButton *swatch=nullptr,*colorKey=nullptr,*pick=nullptr;
    QLabel *alpha=nullptr;
    Preview *preview;
    QVector<SnapshotFx> past,future;
    std::optional<SnapshotFx> gesture;
    QVector<Field> fields;
    QComboBox *catalog,*timing,*compare;
    QListWidget *stack;
    QLabel *heading,*status,*typeLabel,*empty;
    QPushButton *copy,*paste,*raiseFx,*lowerFx,*remove,*undo,*redo,*add,*play,*prev,*next;
    QLineEdit *name;
    QCheckBox *keying;
    QScrollArea *scroll;
    QWidget *panel,*properties;
    TimeRuler *ruler;
    QSpinBox *frameBox;
    QTimer timer;
    QElapsedTimer clock;
    int first=0,startFrame=0,index=-1;
    bool updating=false;
    QVector<int> source,shownKeys;
    QList<int> pickedRows() const {
        QList<int> rows;
        for (int i=0;i<stack->count();++i)
            if (stack->item(i)->isSelected()) rows.append(i);
        return rows;
    }
    Effect &selected() {return effects()[index];}
    int local() const {return source.isEmpty() ? preview->frame : source.at(preview->frame);}
    Ease ease() const {return Ease(std::max(0,timing->currentIndex()));}
    SnapshotFx snapshot() const {return {doc,index,rigRevision};}
    void record(SnapshotFx old) {
        if (old.revision==rigRevision && old.doc.layers.at(row).effects==effects()) return;
        if (past.size()>=64) past.removeFirst();
        past.append(std::move(old));future.clear();
    }
    void history(bool back) {
        auto &from=back ? past : future;
        if (from.isEmpty() || gesture) return;
        (back ? future : past).append(snapshot());
        auto entry=from.takeLast();
        index=entry.selected;doc=std::move(entry.doc);rigRevision=entry.revision;preview->refresh(true);
        refresh(true);
    }
    void beginGesture() {gesture=snapshot();}
    void endGesture() {
        if (!gesture) return;
        record(*gesture);gesture.reset();
        refresh();
    }
    template<class F> void change(F fn,bool structure=false) {
        if (updating || timer.isActive()) return;
        auto old=snapshot();
        fn();
        const bool invalid=!validEffects(effects());
        if (invalid) {index=old.selected;doc=std::move(old.doc);}
        else if (!gesture) record(std::move(old));
        refresh(structure);
        if (invalid) status->setText("Check the parameter range or the number of keys.");
    }
    void setParam(int i,double value,bool force=false) {
        auto &effect=selected();
        const auto &spec=fxParams(effect.type)[i];
        auto &track=effect.params[i];
        const int f=local();
        if (f<0) return;
        value=std::clamp(value,spec.min,spec.max);
        if (spec.decimals==0) value=std::round(value);
        if (track.keys.isEmpty() && !keying->isChecked() && !force) {
            track.base=value;
            return;
        }
        const Ease curve=spec.choices.isEmpty() ? ease() : Ease::Hold;
        if (track.keys.isEmpty() && f>first) track.keys.insert(first,Key{track.base,curve});
        auto key=track.keys.value(f,Key{value,curve});
        key.value=value;
        track.keys.insert(f,key);
    }
    void toggleKey(int i) {
        if (local()<0) return;
        change([&]{
            auto &track=selected().params[i];
            const auto value=selected().value(i,local());
            if (!track.keys.remove(local())) setParam(i,value,true);
            else {
                if (track.keys.isEmpty()) track.base=value;
                track.reconcileLoops();
            }
        });
    }
    void rigTool(bool mesh) {
        if (!editRig || timer.isActive()) return;
        Session draft;
        draft.project.doc=doc;
        draft.select({row,frame(),artwork});
        QString message;
        if (!editRig(this,draft,mesh,message)) {
            if (!message.isEmpty()) status->setText(message);
            return;
        }
        auto old=snapshot();
        doc=std::move(draft.project.doc);
        rigRevision=++nextRevision;
        record(std::move(old));
        preview->refresh(true);
        refresh(true);
    }
    void setColor(QColor color,bool force=false) {
        auto &effect=selected();
        const int f=local();
        if (f<0 || !effect.color.isValid()) return;
        if (effect.colorKeys.isEmpty() && !keying->isChecked() && !force) {
            effect.color=color;
            return;
        }
        auto &keys=effect.colorKeys;
        if (keys.isEmpty() && f>first) keys.insert(first,{effect.color,ease()});
        keys.insert(f,{color,keys.contains(f) ? keys.value(f).ease : ease()});
    }
    void insert(Effect effect) {
        if (effects().size()>=MaxEffects) return;
        change([&]{index=effects().size();effects().append(effect);},true);
    }
    void seek(int f) {
        if (updating || gesture || f==preview->frame) return;
        preview->frame=f;
        preview->refresh(true);
        refresh();
    }
    void updateKeys(int f) {
        const auto keys=index<0 ? QVector<int>{} : effectFrames({selected()});
        if (keys!=shownKeys) {
            shownKeys=keys;
            // A pasted effect can extend beyond the receiving scene.
            if (!keys.isEmpty() && keys.last()>ruler->maximum()) {
                ruler->setMaximum(keys.last());
                frameBox->setMaximum(keys.last()+1);
                if (!source.isEmpty()) for (int f=source.size();f<=keys.last();++f)
                    source.append(layerFrame(doc,row,f));
            }
            ruler->marks.clear();
            if (source.isEmpty()) ruler->marks=keys;
            else {
                const QSet<int> lookup(keys.cbegin(),keys.cend());
                for (int i=0;i<source.size();++i)
                    if (lookup.contains(source[i])) ruler->marks.append(i);
            }
            ruler->update();
        }
        const bool has=!ruler->marks.isEmpty();
        prev->setEnabled(has && f>ruler->marks.first());
        next->setEnabled(has && f<ruler->marks.last());
        ruler->setValue(f);frameBox->setValue(f+1);
    }
    void setFields() {
        fields.clear();
        preview->sampling=false;
        preview->unsetCursor();
        swatch=colorKey=pick=nullptr;
        alpha=nullptr;
        delete scroll->takeWidget();
        auto *container=new QWidget;
        auto *params=new QVBoxLayout(container);
        params->setContentsMargins(1,1,6,2);
        params->setSpacing(6);
        if (index<0) {scroll->setWidget(container);return;}
        const auto &effect=selected();
        if (effect.color.isValid()) {
            auto *bar=line(params);
            swatch=button(bar,"fxColor",{},"Choose a color and opacity");
            alpha=new QLabel;
            bar->addWidget(alpha);
            pick=button(bar,"fxPick","Pick","Sample from the scene before this layer’s effects");
            pick->setCheckable(true);
            bar->addStretch();
            colorKey=button(bar,"fxColorKey","◇","Add or remove a color and opacity key");
            colorKey->setCheckable(true);
            colorKey->setFixedWidth(30);
            connect(colorKey,&QPushButton::clicked,this,[this]{
                change([&]{
                    auto &effect=selected();
                    const auto current=effect.colorAt(local());
                    if (!effect.colorKeys.remove(local())) setColor(current,true);
                    else if (effect.colorKeys.isEmpty()) effect.color=current;
                });
            });
            connect(pick,&QPushButton::toggled,this,[this](bool on){
                preview->sampling=on;
                if (on) preview->setCursor(Qt::CrossCursor); else preview->unsetCursor();
                refresh();
            });
            connect(swatch,&QPushButton::clicked,this,[this]{
                const auto color=QColorDialog::getColor(selected().colorAt(local()),this,"Effect color",QColorDialog::ShowAlphaChannel);
                if (color.isValid()) change([&]{setColor(color.toRgb());});
            });
        }
        if (effect.type==Fx::Parallax) {
            auto *origin=button(params,"fxOrigin","Set origin to this frame");
            connect(origin,&QPushButton::clicked,this,[this]{
                change([&]{setParam(1,preview->frame+1);});
            });
        }
        const auto &specs=fxParams(effect.type);
        for (int i=0;i<specs.size();++i) {
            const auto &spec=specs[i];
            const auto suffix=QString::number(i);
            Field field;
            field.row=new QWidget;
            params->addWidget(field.row);
            auto *bar=new QHBoxLayout(field.row);
            bar->setContentsMargins(0,0,0,0);
            bar->setSpacing(4);
            auto *label=new QLabel(spec.label);
            label->setMinimumWidth(84);
            bar->addWidget(label);
            if (spec.choices.isEmpty()) {
                auto *slider=field.slider=new QSlider(Qt::Horizontal);
                slider->setObjectName("fxSlider"+suffix);
                slider->setRange(0,1000);
                slider->setMinimumWidth(36);
                bar->addWidget(slider,1);
                auto *spin=field.spin=new QDoubleSpinBox;
                spin->setObjectName("fxValue"+suffix);
                spin->setDecimals(spec.decimals);
                spin->setRange(spec.min,spec.max);
                spin->setSuffix(spec.suffix);
                spin->setFixedWidth(spec.label.size()>14 ? 79 : 96);
                spin->setKeyboardTracking(false);
                spin->setSingleStep(effect.type==Fx::Spin && i==3 ? .05 : spec.decimals ? .5 : 1.);
                connect(slider,&QSlider::sliderPressed,this,[this]{beginGesture();});
                connect(slider,&QSlider::sliderReleased,this,[this]{endGesture();});
                connect(slider,&QSlider::valueChanged,this,[this,i,spec](int value){
                    if (updating) return;
                    const auto unit=std::pow(10.,spec.decimals);
                    const auto target=spec.min+(spec.max-spec.min)*value/1000.;
                    change([&]{setParam(i,std::round(target*unit)/unit);});
                });
                connect(spin,&QDoubleSpinBox::valueChanged,this,[this,i](double value){
                    change([&]{setParam(i,value);});
                });
                bar->addWidget(spin);
            } else {
                field.menu=choice(bar,"fxChoice"+suffix,spec.choices);
                bar->setStretch(1,1);
                connect(field.menu,&QComboBox::currentIndexChanged,this,[this,i](int value){
                    change([&]{setParam(i,value);});
                });
            }
            field.key=button(bar,"fxKey"+suffix,"◇","Add or remove a key for "+spec.label);
            field.key->setFixedWidth(30);
            field.key->setCheckable(true);
            connect(field.key,&QPushButton::clicked,this,[this,i]{toggleKey(i);});
            fields.append(field);
        }
        params->addStretch();
        scroll->setWidget(container);
    }
    void refresh(bool structure=false) {
        if (updating) return;
        QScopedValueRollback<bool> lock(updating,true);
        const bool has=index>=0;
        const bool room=effects().size()<MaxEffects;
        const bool running=timer.isActive();
        const int f=local();
        if (structure) {
            stack->setMaximumHeight(std::clamp(int(effects().size())*31+6,96,130));
            stack->clear();
            for (const auto &effect : std::as_const(effects())) {
                auto *item=new QListWidgetItem(effect.name,stack);
                item->setToolTip(fxName(effect.type)+"   ·   Toggle to include in preview and export");
                item->setCheckState(effect.enabled ? Qt::Checked : Qt::Unchecked);
            }
            stack->setCurrentRow(index,QItemSelectionModel::ClearAndSelect);
            setFields();
        }
        panel->setEnabled(!running);
        library->setAvailable(room && !running, bool(editRig) && !running);
        library->setEnabled(!running);
        heading->setText(QString("EFFECT STACK    %1 / %2").arg(effects().size()).arg(MaxEffects));
        catalog->setEnabled(room);
        add->setEnabled(room);
        paste->setEnabled(!clipboard.isEmpty() && clipboard.size()+effects().size()<=MaxEffects);
        const int count=pickedRows().size();
        copy->setEnabled(count>0);remove->setEnabled(count>0);
        copy->setText(count>1 ? QString("Copy %1").arg(count) : "Copy");
        raiseFx->setEnabled(count==1 && index>0);
        lowerFx->setEnabled(count==1 && has && index+1<effects().size());
        undo->setEnabled(!past.isEmpty() && !running);
        redo->setEnabled(!future.isEmpty() && !running);
        properties->setVisible(has);
        empty->setVisible(!has);
        properties->setEnabled(f>=0);
        updateKeys(preview->frame);
        preview->handles.clear();
        QString info="Choose a tile to add an effect. Layer changes stay in the preview until you apply.";
        if (has) {
            const auto &effect=selected();
            typeLabel->setText(fxName(effect.type).toUpper());
            if (!name->hasFocus() || structure) name->setText(effect.name);
            stack->item(index)->setText(effect.name);
            const auto &params=fxParams(effect.type);
            const int side=effect.type==Fx::Warp ? 4 : effect.type==Fx::Perspective ? 2 : 0;
            const bool show=side && effect.enabled && !running && f>=0 && !preview->compare;
            if (show) for (int i=0;i<side*side;++i)
                preview->handles.append({double(i%side)/(side-1)+effect.value(i*2,f)/100.,
                                         double(i/side)/(side-1)+effect.value(i*2+1,f)/100.});
            bool gotEase=false;
            const int atFrame=std::max(0,f);
            if (swatch) {
                const auto color=effect.colorAt(atFrame);
                swatch->setText(color.name().toUpper());
                swatch->setStyleSheet(QString("QPushButton{background:%1;color:%2;border:1px solid #888795;}")
                    .arg(color.name(),qGray(color.rgb())<125 ? "white" : "black"));
                alpha->setText(QString("%1% alpha").arg(qRound(color.alphaF()*100)));
                const bool here=effect.colorKeys.contains(f);
                colorKey->setChecked(here);
                colorKey->setText(here ? "◆" : effect.colorKeys.isEmpty() ? "◇" : "◈");
                if (here) {timing->setCurrentIndex(int(effect.colorKeys.value(f).ease));gotEase=true;}
            }
            for (int i=0;i<fields.size();++i) {
                const auto &field=fields[i];
                const auto &spec=params[i];
                bool visible=true;
                if (effect.type==Fx::Turbulence) {
                    const int mode=qRound(effect.value(9,atFrame));
                    if (i==7 || i==8) visible=mode==3;
                    if (i==10) visible=mode==1 || mode==2;
                    if (i==11) visible=mode!=3;
                    if (i==6) field.spin->setSuffix(mode==3 ? "°" : "");
                }
                if (effect.type==Fx::Spin && (i==0 || i==3))
                    visible=(i==0)==(effect.value(2,atFrame)==2);
                if (effect.type==Fx::Shadow && i==5) visible=effect.value(4,atFrame)>0;
                if (effect.type==Fx::Pixelate && (i==1 || i==2))
                    field.spin->setSuffix(effect.value(3,atFrame)>0 ? "%" : " px");
                field.row->setVisible(visible);
                const auto &keys=effect.params[i].keys;
                const auto at=keys.constFind(f);
                if (at!=keys.cend() && !gotEase && !field.menu) {
                    if (at->ease!=Ease::Custom) timing->setCurrentIndex(int(at->ease));
                    gotEase=true;
                }
                field.key->setChecked(at!=keys.cend());
                field.key->setText(at!=keys.cend() ? "◆" : keys.isEmpty() ? "◇" : "◈");
                const auto value=effect.value(i,std::max(0,f));
                if (field.menu) field.menu->setCurrentIndex(qRound(value));
                else {
                    field.spin->setValue(value);
                    field.slider->setValue(qRound(1000*(value-spec.min)/(spec.max-spec.min)));
                }
            }
            info="◇ adds a key. Animated controls key each edit. Right-drag to pan and scroll to zoom.";
            if (show) info="Drag the mint handles to reshape the image. Turn on Auto key to animate a handle.";
            if (show && side==2) info="Drag a corner or an edge to reshape the image. Auto key animates both ends of a moved edge.";
            if (!effect.enabled) info="Disabled in preview and export. Check the box beside the effect to restore it.";
            if (f!=preview->frame) info=QString("Group repeat. Changes here affect source frame %1.").arg(f+1);
            if (f<0) info="Outside group playback. Choose a visible frame to edit parameters.";
        }
        if (has && selected().type==Fx::Parallax && doc.cameraRow()<0)
            info="Apply adds a camera to this scene. Animate its position to see depth.";
        if (preview->compare==1) info="Drag the divider to compare this layer with and without its stack.";
        if (preview->compare==2) info="Before shows the scene without this layer’s effects. Choose Result to see changes.";
        if (!stackVisible(doc.layers,row)) info="The selected layer or its parent is hidden.";
        if (preview->sampling) info="Pick a pixel in the original scene. Click Pick again to cancel.";
        status->setText(info);
        preview->refresh();
    }
    void stackPanel(QVBoxLayout *box) {
        auto *title=line(box);
        heading=caption(title,{});
        title->addStretch();
        caption(title,"TOP TO BOTTOM");
        auto *compact=new QWidget;
        auto *search=new QHBoxLayout(compact);
        search->setContentsMargins(0,0,0,0);
        box->addWidget(compact);
        compact->hide();
        connect(findChild<QPushButton *>("fxBrowse"),&QPushButton::toggled,this,[this,compact](bool on){
            library->setVisible(on);compact->setVisible(!on);
        });
        catalog=choice(search,"fxSearch",{});
        catalog->setEditable(true);
        catalog->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Fixed);
        search->setStretch(0,1);
        catalog->setInsertPolicy(QComboBox::NoInsert);
        for (int i=0;i<int(Fx::Count);++i) catalog->addItem(fxName(Fx(i)));
        catalog->setCurrentIndex(-1);
        catalog->lineEdit()->setPlaceholderText("Search effects…");
        catalog->lineEdit()->setClearButtonEnabled(true);
        catalog->completer()->setCompletionMode(QCompleter::PopupCompletion);
        catalog->completer()->setFilterMode(Qt::MatchContains);
        catalog->completer()->setCaseSensitivity(Qt::CaseInsensitive);
        add=button(search,"fxAdd","+ Add");
        connect(add,&QPushButton::clicked,this,[this]{
            const auto text=catalog->currentText().trimmed();
            if (text.isEmpty()) {catalog->showPopup();return;}
            int found=catalog->findText(text,Qt::MatchFixedString);
            if (found<0) found=catalog->findText(text,Qt::MatchContains);
            if (found<0) {
                status->setText("No matching effect. Try blur, shadow or parallax.");
                return;
            }
            insert(initialEffect(Fx(found)));
            catalog->setCurrentIndex(-1);
            catalog->clearEditText();
        });
        stack=new QListWidget;
        stack->setObjectName("fxStack");
        stack->setSelectionMode(QAbstractItemView::ExtendedSelection);
        stack->setAccessibleName("Effects on this layer");
        stack->setMinimumHeight(88);
        stack->setMaximumHeight(130);
        stack->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        stack->setTextElideMode(Qt::ElideRight);
        box->addWidget(stack,1);
        auto syncSelection=[this]{
            if (updating) return;
            const auto rows=pickedRows();
            const int active=rows.isEmpty() ? -1 : rows.contains(stack->currentRow()) ? stack->currentRow() : rows.last();
            if (index!=active) {
                index=active;
                setFields();
            }
            refresh();
        };
        connect(stack,&QListWidget::currentRowChanged,this,syncSelection);
        connect(stack,&QListWidget::itemSelectionChanged,this,syncSelection);
        connect(stack,&QListWidget::itemChanged,this,[this](QListWidgetItem *item){
            const int i=stack->row(item);
            if (i>=0 && i<effects().size()) change([&]{effects()[i].enabled=item->checkState()==Qt::Checked;});
        });
        auto *buttons=line(box);
        raiseFx=button(buttons,"fxUp","↑","Move earlier in the stack");
        lowerFx=button(buttons,"fxDown","↓","Move later in the stack");
        buttons->addStretch();
        copy=button(buttons,"fxCopy","Copy","Copy selected effects and keys in stack order");
        paste=button(buttons,"fxPaste","Paste","Append a copy to this stack");
        remove=button(buttons,"fxDelete","Remove");
        auto reorder=[this](int delta) {
            change([&]{effects().swapItemsAt(index,index+delta);index+=delta;},true);
        };
        connect(raiseFx,&QPushButton::clicked,this,[reorder]{reorder(-1);});
        connect(lowerFx,&QPushButton::clicked,this,[reorder]{reorder(1);});
        connect(copy,&QPushButton::clicked,this,[this]{
            clipboard.clear();
            for (int i:pickedRows()) clipboard.append(effects().at(i));
            refresh();
            status->setText("Copied with keys. Paste here or on another layer.");
        });
        connect(paste,&QPushButton::clicked,this,[this]{
            if (clipboard.isEmpty() || clipboard.size()+effects().size()>MaxEffects) return;
            change([&]{index=effects().size();effects()+=clipboard;},true);
        });
        connect(remove,&QPushButton::clicked,this,[this]{
            const auto rows=pickedRows();
            if (rows.isEmpty()) return;
            change([&]{
                for (auto it=rows.crbegin();it!=rows.crend();++it) effects().remove(*it);
                index=std::min(rows.first(),int(effects().size())-1);
            },true);
        });
        for (auto key:{Qt::Key_Delete,Qt::Key_Backspace}) {
            auto *shortcut=new QShortcut(QKeySequence(key),stack);
            shortcut->setContext(Qt::WidgetShortcut);
            connect(shortcut,&QShortcut::activated,remove,&QPushButton::click);
        }
        empty=new QLabel("Choose an effect to start.\n\nTry a soft drop shadow, a color adjustment or a camera depth effect.");
        empty->setWordWrap(true);
        empty->setStyleSheet("color:#afb8d2;padding:12px;");
        box->addWidget(empty,2);
        properties=new QWidget;
        properties->setObjectName("fxProperties");
        box->addWidget(properties,2);
        auto *controls=new QVBoxLayout(properties);
        controls->setContentsMargins(0,5,0,0);
        controls->setSpacing(7);
        auto *sub=line(controls);
        typeLabel=caption(sub,{});
        sub->addStretch();
        auto *reset=button(sub,"fxReset","Reset","Restore the effect defaults and clear its keys");
        name=new QLineEdit;
        name->setObjectName("fxName");
        name->setMaxLength(96);
        name->setToolTip("Rename this effect");
        controls->addWidget(name);
        connect(name,&QLineEdit::editingFinished,this,[this]{
            if (updating || index<0) return;
            const auto text=name->text().trimmed();
            if (text.isEmpty()) name->setText(selected().name);
            else change([&]{selected().name=text;});
        });
        connect(reset,&QPushButton::clicked,this,[this]{
            change([&]{
                auto fresh=initialEffect(selected().type);
                fresh.enabled=selected().enabled;fresh.name=selected().name;
                selected()=fresh;
            },true);
        });
        scroll=new QScrollArea;
        scroll->setWidgetResizable(true);
        scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        scroll->setMinimumHeight(88);
        controls->addWidget(scroll,1);
        auto *keys=line(controls);
        keying=new QCheckBox("Auto key");
        keying->setObjectName("fxAuto");
        keying->setToolTip("Anchor the initial value and key new changes at the playhead");
        keys->addWidget(keying);
        timing=choice(keys,"fxEase",{});
        for (int i=0;i<int(Ease::Custom);++i) timing->addItem(easeName(Ease(i)));
        timing->setToolTip("Timing from every parameter key here to its next key");
        keys->setStretch(1,1);
        auto *keyAll=button(keys,"fxKeyAll","Key all");
        connect(keyAll,&QPushButton::clicked,this,[this]{
            change([&]{
                if (selected().color.isValid()) setColor(selected().colorAt(local()),true);
                for (int i=0;i<selected().params.size();++i)
                    if (!fields.at(i).row->isHidden()) setParam(i,selected().value(i,local()),true);
            });
        });
        connect(timing,&QComboBox::activated,this,[this]{
            change([&]{
                const auto &specs=fxParams(selected().type);
                if (selected().colorKeys.contains(local())) selected().colorKeys[local()].ease=ease();
                for (int i=0;i<specs.size();++i) {
                    auto &keys=selected().params[i].keys;
                    if (specs[i].choices.isEmpty() && keys.contains(local())) keys[local()].ease=ease();
                }
            });
        });
        empty->setObjectName("fxEmpty");
    }
    void transport(QVBoxLayout *layout) {
        auto *bar=line(layout);
        play=button(bar,"fxPlay","Play");
        play->setCheckable(true);
        prev=button(bar,"fxPrevious","‹ Key");
        ruler=new TimeRuler;
        ruler->setRange(0,std::max(doc.extent(),doc.length)-1);
        bar->addWidget(ruler,1);
        next=button(bar,"fxNext","Key ›");
        frameBox=new QSpinBox;
        frameBox->setObjectName("fxFrame");
        frameBox->setRange(1,ruler->maximum()+1);
        frameBox->setPrefix("Frame  ");
        frameBox->setKeyboardTracking(false);
        bar->addWidget(frameBox);
        connect(ruler,&QSlider::valueChanged,this,[this](int f){seek(f);});
        connect(frameBox,&QSpinBox::valueChanged,this,[this](int f){seek(f-1);});
        connect(prev,&QPushButton::clicked,this,[this]{
            const auto &keys=ruler->marks;
            seek(*std::prev(std::lower_bound(keys.cbegin(),keys.cend(),preview->frame)));
        });
        connect(next,&QPushButton::clicked,this,[this]{
            const auto &keys=ruler->marks;
            seek(*std::upper_bound(keys.cbegin(),keys.cend(),preview->frame));
        });
        timer.setTimerType(Qt::PreciseTimer);
        connect(play,&QPushButton::toggled,this,[this](bool on){
            if (on) {
                if (pick) pick->setChecked(false);
                startFrame=preview->frame;
                clock.start();timer.start(qRound(1000./doc.fps));
            } else timer.stop();
            play->setText(on ? "Stop" : "Play");
            refresh();
        });
        connect(&timer,&QTimer::timeout,this,[this]{
            seek((startFrame+clock.elapsed()*doc.fps/1000)%doc.length);
        });
        for (int parent=stackParent(doc.layers,row);parent>=0;parent=stackParent(doc.layers,parent)) {
            if (!doc.layers[parent].playback) continue;
            bool started=false;
            for (int f=0;f<=ruler->maximum();++f) {
                const int t=layerFrame(doc,row,f);
                if (!started && t>=0) {first=t;started=true;}
                source.append(t);
            }
            break;
        }
    }
public:
    Document doc;
    Effects &effects() {return doc.layers[row].effects;}
    bool rigChanged() const {return rigRevision!=0;}
    int frame() const {return preview->frame;}
    Editor(QWidget *parent,const Session &s,RigEffectEditor rig):QDialog(parent),row(s.target.row),
        artwork(s.target.art),editRig(std::move(rig)),doc(s.project.doc) {
        setObjectName("effectEditor");
        setWindowTitle("Layer effects   ·   "+s.row().name);
        setStyleSheet(R"(
            QDialog#effectEditor {background:#1a1c24;}
            QFrame#fxPanel {background:#21242d;border:1px solid #393d49;border-radius:8px;}
            QWidget#fxProperties, QDialog#effectEditor QScrollArea, QDialog#effectEditor QScrollArea QWidget,
            QDialog#effectEditor QLabel, QDialog#effectEditor QCheckBox {background:transparent;}
            QDialog#effectEditor QScrollArea {border:0;}
            QLabel[heading="true"] {color:#acb4ca;font-weight:600;font-size:11px;}
            QDialog#effectEditor QPushButton {padding:4px 7px;}
            QDialog#effectEditor QScrollBar:vertical {width:8px;background:#20232c;}
            QDialog#effectEditor QScrollBar::handle:vertical {background:#64697c;border-radius:4px;}
            QListWidget#fxStack {background:#191c24;border:1px solid #383c48;border-radius:5px;}
            QListWidget#fxStack::item {padding:5px;}
            QListWidget#fxStack::item:selected {background:#44385f;color:#eee9ff;}
            QDialog#effectEditor QPushButton:checked {background:#294641;color:#72ebd8;border:1px solid #508980;}
            QDialog#effectEditor QSlider:disabled {color:#6c7080;}
            QDialog#effectEditor QScrollArea QDoubleSpinBox,
            QDialog#effectEditor QScrollArea QComboBox {background:#292c36;}
        )");
        auto *layout=new QVBoxLayout(this);
        layout->setSpacing(9);
        auto *bar=line(layout);
        auto *browse=button(bar,"fxBrowse","Library","Show effect previews or use compact search");
        browse->setCheckable(true);
        browse->setChecked(true);
        auto *layer=caption(bar,fontMetrics().elidedText(s.row().name,Qt::ElideRight,195));
        layer->setStyleSheet("color:#74e6d3;");
        bar->addStretch();
        compare=choice(bar,"fxCompare",{"Result","Split view","Before"});
        auto *quality=choice(bar,"fxQuality",{"Full quality","Draft   ·   50%"});
        auto *fit=button(bar,"fxFit","Fit");
        bar->addSpacing(10);
        undo=button(bar,"fxUndo","Undo");redo=button(bar,"fxRedo","Redo");
        auto *main=line(layout);
        layout->setStretch(1,1);
        library=new EffectLibrary;
        main->addWidget(library);
        library->add=[this](Fx type){insert(initialEffect(type));};
        library->rig=[this](bool mesh){rigTool(mesh);};
        preview=new Preview(doc,row,s.target.frame);
        main->addWidget(preview,1);
        preview->picked=[this](QColor color){
            if (!pick || !preview->sampling || timer.isActive()) return;
            pick->setChecked(false);
            change([&]{setColor(color.toRgb());});
        };
        preview->start=[this]{beginGesture();};
        preview->finish=[this]{endGesture();};
        preview->movePoint=[this](int i,QPointF point,int linked,QPointF end){
            const int n=selected().type==Fx::Warp ? 4 : 2;
            auto move=[&](int j,QPointF pos){
                setParam(j*2,100*(pos.x()-double(j%n)/(n-1)));
                setParam(j*2+1,100*(pos.y()-double(j/n)/(n-1)));
            };
            change([&]{
                move(i,point);
                if (linked>=0) move(linked,end);
            });
            scroll->ensureWidgetVisible(fields[i*2].spin,0,40);
        };
        connect(fit,&QPushButton::clicked,this,[this]{preview->fit();});
        connect(quality,&QComboBox::currentIndexChanged,this,[this](int i){
            preview->draft=i==1;preview->refresh(true);
        });
        connect(compare,&QComboBox::currentIndexChanged,this,[this](int i){
            preview->compare=i;refresh();
        });
        connect(undo,&QPushButton::clicked,this,[this]{history(true);});
        connect(redo,&QPushButton::clicked,this,[this]{history(false);});
        connect(new QShortcut(QKeySequence::Undo,this),&QShortcut::activated,undo,&QPushButton::click);
        connect(new QShortcut(QKeySequence::Redo,this),&QShortcut::activated,redo,&QPushButton::click);
        panel=new QFrame;panel->setObjectName("fxPanel");panel->setFixedWidth(348);
        main->addWidget(panel);
        auto *box=new QVBoxLayout(panel);
        box->setContentsMargins(11,10,11,10);box->setSpacing(7);
        stackPanel(box);
        transport(layout);
        auto *footer=line(layout);
        status=new QLabel;
        status->setStyleSheet("color:#b4bed3;");
        status->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Fixed);
        footer->addWidget(status,1);
        auto *cancel=button(footer,"fxCancel","Cancel");
        auto *apply=button(footer,"accent","Apply");
        connect(cancel,&QPushButton::clicked,this,&QDialog::reject);
        connect(apply,&QPushButton::clicked,this,&QDialog::accept);
        if (!effects().isEmpty()) index=0;
        refresh(true);
        resize(QSize(1320,785).boundedTo(screen()->availableGeometry().size()-QSize(36,62)));
    }
};
}

bool editEffects(QWidget *parent,Session &s,QString &error,RigEffectEditor rig) {
    error.clear();
    if (stackGuide(s.row()) || stackLocked(s.project.doc.layers,s.target.row)) {
        error="Select an unlocked artwork layer or group.";
        return false;
    }
    Editor dialog(parent,s,std::move(rig));
    if (dialog.exec()!=QDialog::Accepted || (!dialog.rigChanged() && dialog.effects()==s.row().effects)) return false;
    int row=s.target.row;
    const auto hasDepth=[](const Effects &list){
        return std::any_of(list.cbegin(),list.cend(),[](const Effect &effect){return effect.type==Fx::Parallax;});
    };
    if (dialog.doc.cameraRow()<0 && hasDepth(dialog.effects()) && !hasDepth(s.row().effects)) {
        if (dialog.doc.layers.size()>=MaxLayers) {error="Parallax needs room for a camera. Free a timeline row first.";return false;}
        Layer camera{dialog.doc.nextId++,"Camera",true,false,{}};
        camera.camera=true;
        dialog.doc.layers.prepend(camera);
        ++row;
    }
    if (!dialog.doc.valid()) {error="The effects could not be applied. Check their parameters and keys.";return false;}
    if (!fitsStorage(dialog.doc,error)) return false;
    return s.commit(std::move(dialog.doc),{row,dialog.frame(),s.target.art});
}
}
