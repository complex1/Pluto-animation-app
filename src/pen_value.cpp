#include "pen_value.h"
#include "slider_style.h"
#include "ui_theme.h"
#include <QtWidgets>
#include <cmath>
#include <optional>
#include <utility>

namespace cel {
namespace {
class PenEdit;
QPointer<PenEdit> active;
struct Number {
    double value,minimum,maximum,step;
    int decimals;
    QString prefix,suffix;
};
Number read(QAbstractSpinBox *box) {
    if (auto *d=qobject_cast<QDoubleSpinBox *>(box))
        return {d->value(),d->minimum(),d->maximum(),d->singleStep(),d->decimals(),d->prefix(),d->suffix()};
    const auto *s=static_cast<QSpinBox *>(box);
    return {double(s->value()),double(s->minimum()==-1 && s->specialValueText()=="—"?0:s->minimum()),double(s->maximum()),double(s->singleStep()),0,s->prefix(),s->suffix()};
}

// Separate the visible rail from the contact area. A pen may land anywhere
// vertically in the row without needing to hit a four-pixel line.
class Rail final : public QWidget {
public:
    QAbstractSpinBox *field;
    bool logarithmic;
    std::optional<double> draft;
    double paintedValue=0,paintedMin=0,paintedMax=0;
    Rail(QAbstractSpinBox *spin,bool log):field(spin),logarithmic(log) {
        setObjectName("penTrack");
        setAttribute(Qt::WA_TransparentForMouseEvents);
        setFixedHeight(SliderThumbSize);
        setMinimumWidth(36);
        setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Fixed);
    }
    double span() const {return std::max(1,width()-SliderThumbSize);}
    // A layer or playhead change can refresh a spin box with signals blocked.
    // Invalidate only when its painted value or range is stale.
    void sync() {
        const auto n=read(field);
        if (paintedValue!=n.value || paintedMin!=n.minimum || paintedMax!=n.maximum) update();
    }
    void paintEvent(QPaintEvent *) override {
        const auto n=read(field);
        paintedValue=n.value;
        paintedMin=n.minimum;
        paintedMax=n.maximum;
        const auto map=[this](double v){return logarithmic?std::log1p(std::max(0.,v)):v;};
        const auto extent=map(n.maximum)-map(n.minimum);
        const double val=draft.value_or(n.value);
        const auto fraction=extent>0?std::clamp((map(val)-map(n.minimum))/extent,0.,1.):0.;
        const double radius=SliderThumbSize/2.;
        const double x=radius+span()*fraction;
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setPen(Qt::NoPen);
        painter.setBrush(QColor(ui::line));
        painter.drawRoundedRect(QRectF(0,radius-2,width(),4),2,2);
        if (val<n.minimum) return; // Mixed selection has no single position.
        if (field->isEnabled()) {
            painter.setBrush(QColor(ui::accent));
            painter.drawRoundedRect(QRectF(0,radius-2,x,4),2,2);
        }
        painter.setBrush(QColor(!field->isEnabled()?ui::dim:field->hasFocus()?ui::accent:ui::text));
        painter.drawEllipse(QPointF(x,radius),radius,radius);
    }
};

class ValueRow final : public QWidget {
public:
    QAbstractSpinBox *field;
    Rail *rail;
    QLabel *label,*readout;
    QString caption;
    ValueRow(QString name,QAbstractSpinBox *spin,QSlider *slider,bool log):field(spin),caption(name) {
        setObjectName(spin->objectName()+"PenRow");
        setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Fixed);
        setFixedHeight(SliderRowHeight);
        setCursor(Qt::SizeHorCursor);
        setToolTip(name+" · Tap or drag the slider. Tap the value for exact entry.");
        auto *line=new QHBoxLayout(this);
        line->setContentsMargins(3,0,2,0);
        line->setSpacing(7);
        label=new QLabel(name);
        label->setObjectName("penCaption");
        label->setAttribute(Qt::WA_TransparentForMouseEvents);
        label->setStyleSheet(ui::style("background:transparent;color:@text;padding:0;"));
        label->setSizePolicy(QSizePolicy::Preferred,QSizePolicy::Fixed);
        label->setMinimumWidth(1);
        line->addWidget(label);
        rail=new Rail(spin,log);
        line->addWidget(rail,1);
        if (slider) {slider->setParent(this);slider->hide();}
        if (spin->accessibleName().isEmpty()) spin->setAccessibleName(name);
        styleSliderValue(spin);
        spin->setSizePolicy(QSizePolicy::Preferred,QSizePolicy::Fixed);
        line->addWidget(spin);
        readout=new QLabel(spin);
        readout->setAttribute(Qt::WA_TransparentForMouseEvents);
        readout->setStyleSheet(ui::style("background:@well;color:@accent;padding:0 5px;border-radius:4px;"));
        readout->hide();
        if (auto *d=qobject_cast<QDoubleSpinBox *>(spin))
            connect(d,&QDoubleSpinBox::valueChanged,this,[this]{rail->update();});
        else connect(static_cast<QSpinBox *>(spin),&QSpinBox::valueChanged,this,[this]{rail->update();});
    }
    void preview(std::optional<double> n,const QString &value={}) {
        rail->draft=n;
        rail->update();
        if (!n) {readout->hide();return;}
        readout->setGeometry(field->rect());
        readout->setText(value);
        readout->setAlignment(field->alignment());
        readout->raise();
        readout->show();
    }
    void arrange(bool left) {
        auto *line=static_cast<QHBoxLayout *>(layout());
        line->setDirection(left?QBoxLayout::RightToLeft:QBoxLayout::LeftToRight);
        field->setAlignment((left?Qt::AlignLeft:Qt::AlignRight)|Qt::AlignVCenter);
        label->setAlignment((left?Qt::AlignRight:Qt::AlignLeft)|Qt::AlignVCenter);
    }
    void resizeEvent(QResizeEvent *e) override {
        const auto fm=label->fontMetrics();
        const auto available=width()-19-field->sizeHint().width()-rail->minimumWidth();
        const int w=std::min(std::max(1,available),std::max(58,fm.horizontalAdvance(caption)+2));
        label->setFixedWidth(w);
        label->setText(fm.elidedText(caption,Qt::ElideRight,w));
        QWidget::resizeEvent(e);
    }
    void showEvent(QShowEvent *e) override {
        arrange(window()->property("penOnLeft").toBool());
        QWidget::showEvent(e);
    }
};

class PenEdit final : public QObject {
    QAbstractSpinBox *field;
    QPointer<ValueRow> row;
    QPointer<QFrame> popup;
    QPointer<QLabel> bubble;
    QPointer<QAbstractScrollArea> scroll;
    QPointF origin,last;
    Number start{};
    double candidate=0,raw=0;
    bool onTrack=false;
    enum class Mode { Idle, Tap, Drag, Scroll, Exact };
    Mode mode=Mode::Idle;
    bool tablet=false,logarithmic=false,previewed=false;
    std::function<void(double)> preview;
    std::function<void()> rollback;

    QWidget *anchor() const {return row ? static_cast<QWidget *>(row.data()) : field;}
    QLocale locale() const {
        auto locale=field->locale();
        locale.setNumberOptions(locale.numberOptions()|QLocale::OmitGroupSeparator|QLocale::RejectGroupSeparator);
        return locale;
    }
    QString format(double n) const {return locale().toString(n,'f',start.decimals);}
    double curve(double n) const {return logarithmic?std::log1p(std::max(0.,n)):n;}
    void propose(double n) {
        candidate=std::clamp(n,start.minimum,start.maximum);
        if (row) row->preview(candidate,start.prefix+format(candidate)+start.suffix);
        if (preview) {previewed=true;preview(candidate);}
    }
    void finish(bool apply) {
        if (mode==Mode::Idle) return;
        mode=Mode::Idle;
        if (active==this) active=nullptr;
        if (row) row->preview({});
        if (bubble) {bubble->hide();bubble->deleteLater();bubble=nullptr;}
        if (popup) {
            auto *pad=popup.data();
            popup=nullptr;
            pad->removeEventFilter(this);
            pad->hide();
            pad->deleteLater();
        }
        QPointer<QAbstractSpinBox> keep=field;
        const auto old=start;
        const double result=candidate;
        if (std::exchange(previewed,false) && rollback) rollback();
        if (!keep || !apply || result==old.value || !keep->isEnabled() || keep->isReadOnly()) return;
        const auto current=read(keep);
        if (current.value!=old.value || current.minimum!=old.minimum || current.maximum!=old.maximum) return;
        if (auto *d=qobject_cast<QDoubleSpinBox *>(keep)) d->setValue(result);
        else static_cast<QSpinBox *>(keep.data())->setValue(qRound(result));
        if (keep) emit keep->editingFinished();
    }
    void exact() {
        mode=Mode::Exact;
        auto *pad=new QFrame(field,Qt::Popup|Qt::FramelessWindowHint);
        popup=pad;
        pad->setObjectName("penPad");
        pad->setAttribute(Qt::WA_NoMouseReplay);
        pad->setStyleSheet(ui::style(
            "QFrame#penPad{background:@panel;border:1px solid @line;border-radius:8px;}"
            "QLabel{background:transparent;color:@muted;padding:0;}QLineEdit{background:@well;color:@text;border:1px solid @edge;border-radius:4px;padding:5px;font-size:16px;}"
            "QPushButton{border:0;background:@control;color:@text;border-radius:5px;padding:0;font-size:14px;}"
            "QPushButton:pressed{background:@selected;}QPushButton#penApply{background:@accent;color:@well;}"
            "QPushButton:disabled,QPushButton#penApply:disabled{background:@bar;color:@dim;}"));
        auto *grid=new QGridLayout(pad);
        grid->setContentsMargins(10,10,10,10);
        grid->setSpacing(5);
        auto *name=new QLabel;
        name->setTextFormat(Qt::PlainText);
        name->setText(name->fontMetrics().elidedText(field->accessibleName().isEmpty()?start.prefix:field->accessibleName(),Qt::ElideRight,222));
        grid->addWidget(name,0,0,1,4);
        auto *input=new QLineEdit(start.value<start.minimum?QString():format(start.value));
        input->setObjectName("penInput");
        input->setAccessibleName(name->text());
        input->setAlignment(Qt::AlignRight);
        input->setMaxLength(32);
        input->selectAll();
        grid->addWidget(input,1,0,1,4);
        auto *hint=new QLabel;
        hint->setTextFormat(Qt::PlainText);
        hint->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Preferred);
        const auto limits=format(start.minimum)+" … "+format(start.maximum)+start.suffix;
        hint->setToolTip(limits);
        grid->addWidget(hint,2,0,1,4);
        const auto button=[grid](int r,int c,const QString &text,QString id,int columns=1){
            auto *b=new QPushButton(text);
            b->setAutoDefault(false);
            b->setObjectName("pen"+id);
            b->setFocusPolicy(Qt::NoFocus);
            b->setMinimumSize(50,44);
            grid->addWidget(b,r,c,1,columns);
            return b;
        };
        auto *apply=button(7,2,"Apply","Apply",2);
        apply->setEnabled(start.value>=start.minimum);
        connect(apply,&QPushButton::clicked,this,[this]{finish(true);});
        connect(button(7,0,"Cancel","Cancel",2),&QPushButton::clicked,this,[this]{finish(false);});
        connect(input,&QLineEdit::returnPressed,apply,&QPushButton::click);
        const auto validate=[this,input,hint,limits,apply]{
            auto s=input->text().trimmed();
            const auto point=locale().decimalPoint();
            if (point!=".") s.replace(".",point);
            bool ok=false;
            const double n=locale().toDouble(s,&ok);
            const int at=s.indexOf(point);
            ok=ok && std::isfinite(n) && !s.contains('e',Qt::CaseInsensitive) &&
               (at<0 || (start.decimals && s.size()-at-point.size()<=start.decimals)) &&
               n>=start.minimum && n<=start.maximum;
            apply->setEnabled(ok);
            hint->setText(hint->fontMetrics().elidedText((ok?QString():"Enter ")+limits,Qt::ElideMiddle,225));
            hint->setStyleSheet(ui::style(ok?"color:@muted;":"color:@danger;"));
            propose(ok?n:start.value);
        };
        connect(input,&QLineEdit::textChanged,this,validate);
        for (int i=0;i<10;++i) {
            const auto digit=QString::number(i);
            auto *key=button(i?5-(i-1)/3:6,i?(i-1)%3:1,digit,digit);
            connect(key,&QPushButton::clicked,input,[input,digit]{input->insert(digit);});
        }
        auto *decimal=button(6,2,locale().decimalPoint(),"Decimal");
        decimal->setEnabled(start.decimals>0);
        connect(decimal,&QPushButton::clicked,input,[this,input]{
            const auto mark=locale().decimalPoint();
            if (input->hasSelectedText() || input->text().isEmpty()) input->insert("0"+mark);
            else if (!input->text().contains(mark)) input->insert(mark);
        });
        auto *sign=button(6,0,"±","Sign");
        sign->setEnabled(start.minimum<0);
        connect(sign,&QPushButton::clicked,input,[input]{
            const QString s=input->text();
            if (input->hasSelectedText()) input->insert("-");
            else input->setText(s.startsWith('-')?s.mid(1):"-"+s);
        });
        auto *erase=button(3,3,"⌫","Backspace");
        erase->setAccessibleName("Backspace");
        connect(erase,&QPushButton::clicked,input,&QLineEdit::backspace);
        connect(button(6,3,"C","Clear"),&QPushButton::clicked,input,&QLineEdit::clear);
        for (int delta:{-1,1}) {
            auto *b=button(delta>0?4:5,3,delta>0?"+":"−",delta>0?"Up":"Down");
            b->setAutoRepeat(true);
            connect(b,&QPushButton::clicked,input,[this,input,delta]{
                input->setText(format(std::clamp(candidate+delta*start.step,start.minimum,start.maximum)));
                input->selectAll();
            });
        }
        hint->setText(hint->fontMetrics().elidedText(limits,Qt::ElideMiddle,225));
        input->installEventFilter(this);
        pad->installEventFilter(this);
        pad->setFixedSize(248,pad->sizeHint().height());
        const auto *host=anchor();
        const auto available=host->screen()->availableGeometry();
        QRect area=host->window()->frameGeometry().intersected(available);
        if (area.width()<pad->width() || area.height()<pad->height()) area=available;
        const QPoint pos=host->mapToGlobal(QPoint());
        const int x=pos.x()+(host->width()-pad->width())/2;
        pad->move(std::clamp(x,area.left(),std::max(area.left(),area.right()-pad->width()+1)),
                  std::clamp(pos.y()-8,area.top(),std::max(area.top(),area.bottom()-pad->height()+1)));
        pad->show();
        input->setFocus();
        input->selectAll();
    }
    void begin(QPointF pt,bool stylus) {
        cancelPenEdit();
        active=this;
        mode=Mode::Tap;
        tablet=stylus;
        start=read(field);
        candidate=start.value;
        raw=curve(start.value);
        onTrack=false;
        if (row) {
            const double x=row->rail->mapFromGlobal(pt).x();
            onTrack=x>=0 && x<row->rail->width();
            if (onTrack) {
                const auto fraction=std::clamp((x-SliderThumbSize/2.)/row->rail->span(),0.,1.);
                raw=curve(start.minimum)+fraction*(curve(start.maximum)-curve(start.minimum));
            }
        }
        origin=last=pt;
        scroll=nullptr;
        for (auto *parent=field->parentWidget();parent;parent=parent->parentWidget())
            if ((scroll=qobject_cast<QAbstractScrollArea *>(parent))) break;
    }
    double fromCurve() const {
        const auto scale=std::pow(10.,start.decimals);
        return std::round((logarithmic?std::expm1(raw):raw)*scale)/scale;
    }
    void move(QPointF pt) {
        auto diff=pt-origin;
        if (mode==Mode::Tap && std::hypot(diff.x(),diff.y())>5)
            mode=std::abs(diff.x())>std::abs(diff.y())?Mode::Drag:Mode::Scroll;
        if (mode==Mode::Scroll && scroll) {
            auto *bar=scroll->verticalScrollBar();
            bar->setValue(bar->value()-qRound(pt.y()-last.y()));
        }
        if (mode==Mode::Drag) {
            const bool fine=std::abs(diff.y())>=48;
            const auto step=field->property("penRate").toDouble();
            const auto rate=onTrack && row ? (curve(start.maximum)-curve(start.minimum))/row->rail->span() :
                            step>0?step:logarithmic ? .018:std::min(.5,(start.maximum-start.minimum)/160.);
            raw=std::clamp(raw+(pt.x()-last.x())*rate*(fine ? .1 : 1.),curve(start.minimum),curve(start.maximum));
            const double n=fromCurve();
            if (!bubble) {
                bubble=new QLabel(field->window());
                bubble->setObjectName("penReadout");
                bubble->setAttribute(Qt::WA_TransparentForMouseEvents);
                bubble->setStyleSheet(ui::style("background:@selected;color:@onSelected;border:1px solid @edge;border-radius:5px;padding:5px;"));
            }
            auto *host=field->window();
            bubble->setText((fine?QString("Fine · "):QString())+start.prefix+format(n)+start.suffix);
            bubble->adjustSize();
            auto local=host->mapFromGlobal(pt.toPoint());
            bubble->move(std::clamp(local.x()-bubble->width()/2,0,std::max(0,host->width()-bubble->width())),
                         local.y()>55?local.y()-bubble->height()-16:local.y()+20);
            bubble->show();
            bubble->raise();
            if (candidate!=n) propose(n);
        }
        if (mode!=Mode::Tap) last=pt;
    }
    bool eventFilter(QObject *obj,QEvent *e) override {
        const auto type=e->type();
        if (row && type==QEvent::Paint && obj!=row) row->rail->sync();
        if (row && obj==field && (type==QEvent::EnabledChange || type==QEvent::FocusIn ||
                                  type==QEvent::FocusOut)) row->rail->update();
        if ((obj==field && (type==QEvent::Hide || (type==QEvent::EnabledChange && !field->isEnabled()))) ||
            (obj==popup && (type==QEvent::Hide || type==QEvent::WindowDeactivate))) {
            finish(false);
            return false;
        }
        if (type==QEvent::KeyPress && mode!=Mode::Idle && static_cast<QKeyEvent *>(e)->key()==Qt::Key_Escape) {
            finish(false);return true;
        }
        if (mode==Mode::Exact) return false;
        if (type==QEvent::WindowDeactivate || type==QEvent::UngrabMouse) {finish(false);return false;}
        if (field->isReadOnly() || !field->isEnabled()) return false;
        const bool stylus=type==QEvent::TabletPress || type==QEvent::TabletMove || type==QEvent::TabletRelease;
        if (!stylus && type!=QEvent::MouseButtonPress && type!=QEvent::MouseMove &&
            type!=QEvent::MouseButtonDblClick && type!=QEvent::MouseButtonRelease) return false;
        auto *p=static_cast<QSinglePointEvent *>(e);
        if (mode!=Mode::Idle && stylus!=tablet) {e->accept();return true;}
        if (type==QEvent::TabletPress || type==QEvent::MouseButtonPress || type==QEvent::MouseButtonDblClick) {
            if (p->button()!=Qt::LeftButton) return false;
            begin(p->globalPosition(),stylus);
        } else if (mode==Mode::Idle) return false;
        else {
            move(p->globalPosition());
            if (type==QEvent::MouseButtonRelease || type==QEvent::TabletRelease) {
                if (mode==Mode::Tap && onTrack) {
                    candidate=fromCurve();
                    finish(true);
                } else if (mode==Mode::Tap) exact();
                else finish(mode==Mode::Drag);
            }
        }
        e->accept();return true;
    }
public:
    PenEdit(QAbstractSpinBox *f,bool log):QObject(f),field(f),logarithmic(log){
        field->installEventFilter(this);
        if (auto *line=field->findChild<QLineEdit *>()) line->installEventFilter(this);
    }
    void setRow(ValueRow *r){row=r;r->installEventFilter(this);}
    void setPreview(std::function<void(double)> fn,std::function<void()> undo){
        preview=std::move(fn);rollback=std::move(undo);
    }
    void stop(){finish(false);}
};
PenEdit *binding(QAbstractSpinBox *field,bool log=false) {
    for (auto *child:field->children())
        if (auto *existing=dynamic_cast<PenEdit *>(child)) return existing;
    return new PenEdit(field,log);
}
}
void penValue(QAbstractSpinBox *box,bool log){binding(box,log);}
QWidget *penRow(QString label,QAbstractSpinBox *box,QSlider *slider,bool log) {
    auto *r=new ValueRow(label,box,slider,log);
    binding(box,log)->setRow(r);
    return r;
}
void penPreview(QAbstractSpinBox *field,std::function<void(double)> preview,std::function<void()> cancel){
    binding(field)->setPreview(std::move(preview),std::move(cancel));
}
void setPenSide(QWidget *window,bool left) {
    if (window->property("penOnLeft").toBool()==left) return;
    window->setProperty("penOnLeft",left);
    for (auto *child:window->findChildren<QWidget *>())
        if (auto *row=dynamic_cast<ValueRow *>(child);row && row->window()==window) row->arrange(left);
}
void cancelPenEdit(){if (active) active->stop();}
}
