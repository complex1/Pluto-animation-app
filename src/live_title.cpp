#include "live_title.h"
#include "ui_theme.h"
#include "inline_color.h"
#include "workspace_icons.h"
#include "rig.h"
#include <QtWidgets>
#include <array>
#include <cmath>

namespace cel {
namespace {
// QPlainTextEdit reserves undo shortcuts even with its own undo stack
// disabled. Text and canvas gestures must share project history.
class TitleInput final : public QPlainTextEdit {
    LiveTitle &owner;
public:
    explicit TitleInput(LiveTitle &ui):owner(ui) {setUndoRedoEnabled(false);}
protected:
    void keyPressEvent(QKeyEvent *event) override {
        if (owner.history && (event->matches(QKeySequence::Undo) || event->matches(QKeySequence::Redo))) {
            owner.history(event->matches(QKeySequence::Undo));
            event->accept();
            return;
        }
        QPlainTextEdit::keyPressEvent(event);
    }
};

QHBoxLayout *line(QBoxLayout *box) {
    auto *row=new QHBoxLayout;
    row->setSpacing(5);
    box->addLayout(row);
    return row;
}
QPushButton *icon(QBoxLayout *row,Glyph glyph,QString id,QString tip) {
    auto *b=new QPushButton;
    b->setObjectName(id);
    iconButton(b,glyph,tip,27);
    row->addWidget(b);
    return b;
}
QDoubleSpinBox *number(QBoxLayout *row,QString id,QString tip,double low,double high,
                       QString prefix={},QString suffix={},double increment=1) {
    auto *n=new QDoubleSpinBox;
    n->setAccessibleName(tip);n->setToolTip(tip);
    n->setObjectName(id);
    n->setRange(low,high);
    n->setDecimals(2);
    n->setButtonSymbols(QAbstractSpinBox::NoButtons);
    n->setSingleStep(increment);
    n->setPrefix(prefix);n->setSuffix(suffix);
    n->setKeyboardTracking(false);
    n->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Fixed);
    row->addWidget(n,1);
    return n;
}
QComboBox *combo(QBoxLayout *row,QString id,QString tip,const QStringList &names={}) {
    auto *c=new QComboBox;
    c->setObjectName(id);c->setToolTip(tip);c->setAccessibleName(tip);
    c->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Fixed);
    c->addItems(names);row->addWidget(c,1);
    return c;
}
void label(QBoxLayout *row,QString caption) {
    auto *l=new QLabel(caption);
    l->setStyleSheet(ui::style("color:@muted;font-size:11px;font-weight:600;"));
    row->addWidget(l);
}
const std::array<Qt::AlignmentFlag,3> alignments{Qt::AlignLeft,Qt::AlignHCenter,Qt::AlignRight};
constexpr int body=8;
QPolygonF controls(const QRectF &b,const QTransform &view) {
    const QPolygonF box=view.map(QPolygonF(b));
    QPolygonF points;
    for(int i=0;i<4;++i) points<<box[i]<<(box[i]+box[i+1])*.5;
    return points;
}
}

struct LiveTitle::Panel {
    LiveTitle &ui;
    Session &s;
    bool updating=false,showReveal=false;
    QPlainTextEdit *text;
    QComboBox *family,*align,*direction,*ease;
    QPushButton *bold,*italic,*outline,*fill,*timing,*edit;
    QDoubleSpinBox *size,*letter,*spacing,*width;
    std::array<QDoubleSpinBox *,4> bounds;
    QSpinBox *start,*end;
    QLabel *hint,*percent;
    QScrollArea *scroll;
    QWidget *typography,*interval;
    InlineColor *color;
    QElapsedTimer typed;
    quint64 lastTyping=0,merge=0;
    int layer=-1,scene=-1,frame=-1,handle=-1;
    QPointF down;
    QRectF original;
    bool moved=false;
    struct Gesture {
        Document doc;
        quint64 version;
        int row,frame;
    };
    std::optional<Gesture> draft;
    bool valid() const {
        return !draft || (s.version==draft->version && s.target.row==draft->row &&
                         s.target.frame==draft->frame);
    }
    bool writable() const {
        return valid() && s.row().graphic() && s.atSource() &&
            !stackLocked(s.project.doc.layers,s.target.row);
    }
    const Layer &row() const {
        return draft && valid()?draft->doc.layers.at(draft->row):s.row();
    }
    bool handles() const {
        return writable() && row().title && !showReveal && !row().mesh &&
            (row().binding.mode==BindMode::Off || rigOwner(s.project.doc,s.target.row)<0) &&
            stackVisible(s.project.doc.layers,s.target.row);
    }
    QTransform matrix(const QTransform &view) const {
        return worldTransform(s.project.doc,s.project.doc.size,s.target.row,s.target.frame)*view;
    }
    void repaint() {
        if (ui.preview) ui.preview(draft?&draft->doc:nullptr);
    }
    bool cancel() {
        if (!draft && !color->dragging() && handle<0) return false;
        handle=-1;draft.reset();
        color->cancel();repaint();sync();return true;
    }
    template<class Fn> void change(Fn fn,bool final=true,bool typing=false) {
        if (updating || !writable() || !row().title) return;
        if (!draft) {
            if (ui.prepare) ui.prepare();
            draft.emplace(Gesture{s.project.doc,s.version,s.target.row,s.target.frame});
        }
        auto &next=draft->doc.layers[draft->row];
        auto &title=*next.title;
        fn(title);
        if (!validTitle(title)) {cancel();return;}
        if (typing && next.name==s.row().title->text.simplified().left(48))
            next.name=title.text.simplified().left(48);
        if (!final) {repaint();sync();return;}
        const bool different=title!=*s.row().title;
        auto result=std::move(draft->doc);
        draft.reset();repaint();
        if (different) {
            merge=typing && typed.isValid() && typed.elapsed()<850 ? lastTyping : 0;
            lastTyping=0;
            if (ui.commit && ui.commit(std::move(result)) && typing) {
                typed.start();lastTyping=s.version;
            }
            merge=0;
        }
        sync();
    }

    void updateTiming() {
        if (updating || !writable() || !ui.commit) return;
        if (ui.prepare) ui.prepare();
        auto next=s.project.doc;
        auto &timing=next.layers[s.target.row].reveal;
        const bool animated=direction->currentIndex()!=0;
        timing.start=std::min(MaxFrames-1-int(animated),start->value()-1);
        timing.duration=animated ? std::max(2,end->value()-timing.start) : 0;
        timing.reverse=direction->currentIndex()==2;
        timing.smooth=ease->currentIndex()==1;
        if (timing!=s.row().reveal) ui.commit(std::move(next));
        sync();
    }
    void buildTiming(QVBoxLayout *box) {
        interval=new QWidget;
        auto *layout=new QVBoxLayout(interval);
        layout->setContentsMargins(0,0,0,0);
        layout->setSpacing(9);
        box->addWidget(interval);
        label(layout,"ANIMATION");
        direction=combo(line(layout),"revealDirection","Reveal direction",{"Instant","Reveal","Hide"});
        auto at=[&](QString text,QString id,QSpinBox *&field){
            auto *bar=line(layout);
            bar->addWidget(new QLabel(text),1);
            auto *spin=new QSpinBox;
            field=spin;
            spin->setRange(1,MaxFrames);spin->setKeyboardTracking(false);
            spin->setAccessibleName(text);spin->setObjectName(id);
            bar->addWidget(spin);
            auto *jump=icon(bar,Glyph::Target,id+"Here","Set to the current frame");
            connect(jump,&QPushButton::clicked,&ui,[this,spin]{spin->setValue(s.sourceFrame()+1);});
            connect(spin,&QSpinBox::valueChanged,&ui,[this]{updateTiming();});
        };
        at("First frame","revealStart",start);at("Last frame","revealEnd",end);
        ease=combo(line(layout),"revealEase","Easing",{"Linear","Ease in and out"});
        connect(direction,&QComboBox::currentIndexChanged,&ui,[this]{updateTiming();});
        connect(ease,&QComboBox::currentIndexChanged,&ui,[this]{updateTiming();});
        auto *nav=line(layout);
        auto *previous=icon(nav,Glyph::Previous,"revealFirst","Go to first frame");
        percent=new QLabel;percent->setAlignment(Qt::AlignCenter);nav->addWidget(percent,1);
        auto *next=icon(nav,Glyph::Next,"revealLast","Go to last frame");
        connect(previous,&QPushButton::clicked,&ui,[this]{if(ui.seek)ui.seek(start->value()-1);});
        connect(next,&QPushButton::clicked,&ui,[this]{if(ui.seek)ui.seek(end->value()-1);});
    }
    void fonts() {
        const QSignalBlocker guard(family);
        family->clear();family->addItem("System default",QString{});
        for (const auto &name:QFontDatabase::families()) family->addItem(name,name);
    }
    void addFont() {
        const auto path=QFileDialog::getOpenFileName(&ui,"Add font for this session",{},"Fonts (*.ttf *.otf *.ttc)");
        if (path.isEmpty()) return;
        const int id=QFontDatabase::addApplicationFont(path);
        const auto names=id<0?QStringList{}:QFontDatabase::applicationFontFamilies(id);
        if (names.isEmpty()) {
            if (id>=0) QFontDatabase::removeApplicationFont(id);
            if (ui.notice) ui.notice("Choose a valid TTF, OTF or TTC font.");
            return;
        }
        titleFontsChanged();fonts();
        change([&](Title &t){t.family=names.first();});
        if (ui.notice) ui.notice("Font added for this session. Install it locally to keep using it.");
    }
    void focusText(int cursor=-1) {
        text->setFocus(Qt::MouseFocusReason);
        if (cursor<0) text->selectAll();
        else {
            auto c=text->textCursor();
            c.setPosition(std::min(cursor,text->document()->characterCount()-1));
            text->setTextCursor(c);
        }
        scroll->ensureWidgetVisible(text);
        repaint();
    }
    void buildText(QVBoxLayout *box) {
        typography=new QWidget;
        auto *layout=new QVBoxLayout(typography);
        layout->setContentsMargins(0,0,0,0);
        layout->setSpacing(7);
        box->addWidget(typography);
        text=new TitleInput(ui);
        text->setObjectName("titleText");
        text->setAccessibleName("Title text");
        text->setPlaceholderText("Type a title");
        text->setFixedHeight(76);
        text->setTabChangesFocus(true);
        text->setStyleSheet(ui::style("QPlainTextEdit{background:@well;color:@text;font-size:15px;"
                            "border:1px solid @line;border-radius:6px;padding:5px}"
                            "QPlainTextEdit:focus{border-color:@accent;}"));
        layout->addWidget(text);
        connect(text,&QPlainTextEdit::textChanged,&ui,[this]{
            if (updating || !writable() || !row().title) return;
            const auto input=text->toPlainText();
            if (input.trimmed().isEmpty() || input.size()>MaxTitleLength || !input.isValidUtf16() ||
                input.contains(QChar::Null)) {
                hint->setText(input.trimmed().isEmpty()?"Enter text to replace this title.":
                                "Enter valid text up to 4,096 characters.");
                hint->show();return;
            }
            change([&](Title &t){t.text=input;},true,true);
        });
        connect(text,&QPlainTextEdit::cursorPositionChanged,&ui,[this]{if (!updating) repaint();});
        connect(text,&QPlainTextEdit::selectionChanged,&ui,[this]{if (!updating) repaint();});
        auto *font=line(layout);
        family=combo(font,"titleFamily","Font family");
        fonts();
        auto *load=icon(font,Glyph::Import,"titleLoad","Load font for this session");
        connect(load,&QPushButton::clicked,&ui,[this]{addFont();});
        connect(family,&QComboBox::currentIndexChanged,&ui,[this]{
            change([&](Title &t){t.family=family->currentData().toString();});
        });
        auto *style=line(layout);
        size=number(style,"titleSize","Font size",1,2048,{}," px");
        auto styleButton=[this,style](QString caption,QString id,QString tip,bool Title::*prop){
            auto *b=new QPushButton(caption);style->addWidget(b);
            b->setObjectName(id);b->setToolTip(tip);b->setAccessibleName(tip);
            b->setCheckable(true);b->setFixedSize(27,28);
            connect(b,&QPushButton::clicked,&ui,[this,prop](bool on){change([&](Title &t){t.*prop=on;});});
            return b;
        };
        bold=styleButton("B","titleBold","Bold",&Title::bold);
        bold->setStyleSheet("font-weight:bold;padding:0;");
        italic=styleButton("I","titleItalic","Italic",&Title::italic);
        italic->setStyleSheet("font-style:italic;padding:0;");
        align=combo(style,"titleAlign","Alignment",{"Left","Center","Right"});
        connect(align,&QComboBox::currentIndexChanged,&ui,[this](int i){
            if (i>=0) change([&](Title &t){t.alignment=alignments[i];});
        });
        auto *tracking=line(layout);
        letter=number(tracking,"letterSpacing","Tracking in pixels",-1024,1024,"AV  "," px",.5);
        spacing=number(tracking,"lineSpacing","Line height",.25,5,"↕  "," ×",.05);
        auto *appearance=line(layout);
        fill=new QPushButton("Fill");outline=new QPushButton("Outline");
        for (auto *b:{fill,outline}) {
            appearance->addWidget(b);
            b->setObjectName(b==fill?"titleFill":"titleStroke");
            b->setCheckable(true);b->setAutoExclusive(true);
            connect(b,&QPushButton::clicked,&ui,[this]{sync();});
        }
        fill->setChecked(true);
        width=number(appearance,"outlineWidth","Outline width",0,256,{}," px",.5);
        auto link=[this](QDoubleSpinBox *n,double Title::*prop){
            connect(n,&QDoubleSpinBox::valueChanged,&ui,[this,prop](double v){
                change([&](Title &t){t.*prop=v;});
            });
        };
        link(size,&Title::size);link(width,&Title::width);link(letter,&Title::letterSpacing);link(spacing,&Title::lineSpacing);
        color=new InlineColor;
        layout->addWidget(color);
        color->changed=[this](QColor c,bool final){
            change([&](Title &t){
                if (outline->isChecked()) {
                    t.stroke=c;
                    if (t.width==0) t.width=std::max(1.,t.size*.04);
                } else t.fill=c;
            },final);
        };
        color->pickRequested=[this]{
            if (ui.pick) ui.pick([this,id=layer,version=s.version,stroke=outline->isChecked()](QColor c) {
                if (c.isValid() && id==s.row().id && version==s.version && stroke==outline->isChecked())
                    color->changed(c,true);
            });
        };
        auto *boxTitle=line(layout);
        label(boxTitle,"TEXT BOX");
        boxTitle->addStretch();
        auto *center=icon(boxTitle,Glyph::Target,"titleCenter","Center box on stage");
        connect(center,&QPushButton::clicked,&ui,[this]{
            const auto m=matrix({});
            if (!m.isInvertible()) return;
            change([&](Title &t){t.box.moveCenter(m.inverted().map(QRectF({},s.project.doc.size).center()));});
        });
        auto *pos=line(layout),*dims=line(layout);
        bounds={number(pos,"boxX","Horizontal position",-131072,131072,"X  "),
                number(pos,"boxY","Vertical position",-131072,131072,"Y  "),
                number(dims,"boxWidth","Width",.01,32768,"W  "),
                number(dims,"boxHeight","Height",.01,32768,"H  ")};
        for (auto *n:bounds) connect(n,&QDoubleSpinBox::valueChanged,&ui,[this]{
            change([&](Title &t){t.box={bounds[0]->value(),bounds[1]->value(),bounds[2]->value(),bounds[3]->value()};});
        });
    }

    Panel(LiveTitle &owner,Session &session):ui(owner),s(session) {
        ui.setObjectName("liveTitle");
        auto *box=new QVBoxLayout(&ui);
        box->setContentsMargins(11,8,11,10);
        auto *header=line(box);
        edit=icon(header,Glyph::Text,"titleEdit","Edit text");
        timing=icon(header,Glyph::Reveal,"titleReveal","Reveal timing");
        for (auto *b:{edit,timing}) {
            b->setCheckable(true);b->setFixedWidth(89);
            b->setText(b==edit?"Text":"Reveal");
            connect(b,&QPushButton::clicked,&ui,[this,b]{
                cancel();showReveal=b==timing;sync();repaint();
            });
        }
        header->addStretch();
        auto *close=icon(header,Glyph::Close,"titleClose","Back to drawing");
        connect(close,&QPushButton::clicked,&ui,[this]{if(ui.closeRequested)ui.closeRequested();});
        scroll=new QScrollArea;scroll->setFrameShape(QFrame::NoFrame);
        scroll->setWidgetResizable(true);
        scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        scroll->setMinimumHeight(100);
        auto *content=new QWidget;
        auto *layout=new QVBoxLayout(content);
        layout->setContentsMargins(0,2,4,0);
        buildText(layout);buildTiming(layout);
        layout->addStretch();
        scroll->setWidget(content);
        box->addWidget(scroll,1);
        hint=new QLabel;
        hint->setWordWrap(true);
        hint->setStyleSheet(ui::style("color:@playhead;padding:4px;font-size:11px;"));
        box->addWidget(hint);
    }

    void sync() {
        if (updating) return;
        if (!valid()) cancel();
        QScopedValueRollback<bool> guard(updating,true);
        const auto &l=row();
        const bool targetChanged=layer!=l.id || scene!=s.project.doc.activeScene;
        if (targetChanged || frame!=s.target.frame || s.version!=lastTyping) lastTyping=0;
        if (targetChanged) fill->setChecked(true);
        layer=l.id;scene=s.project.doc.activeScene;frame=s.target.frame;
        const bool isText=l.title.has_value();
        const bool reveal=showReveal || !isText;
        edit->setEnabled(isText);
        edit->setChecked(!reveal);timing->setChecked(reveal);
        typography->setVisible(!reveal);
        interval->setVisible(reveal && l.graphic());
        scroll->setEnabled(writable());
        QString message;
        if (!l.graphic()) message="Select a text or vector layer.";
        else if (!s.atSource()) message=frameEditWarning(s.project.doc,s.target.row,s.target.frame);
        else if (!writable()) message="Unlock this layer and its parent to edit.";
        else if (!stackVisible(s.project.doc.layers,s.target.row)) message="Layer or parent hidden.";
        else if (!reveal && !handles()) message="Edit deformed text with the box values.";
        else if (!reveal && l.reveal.at(s.sourceFrame())==0) message="The title is hidden at this frame.";
        if (l.graphic()) {
            const auto &r=l.reveal;
            const bool animated=r.duration>=2;
            direction->setCurrentIndex(animated?(r.reverse?2:1):0);
            start->setMaximum(MaxFrames-int(animated));start->setValue(r.start+1);
            end->setMinimum(std::min(MaxFrames,r.start+2));
            end->setValue(r.start+(animated?r.duration:std::max(2,s.project.doc.fps)));
            end->setEnabled(animated);ease->setEnabled(animated);
            ease->setCurrentIndex(int(r.smooth));
            percent->setText(QString::number(qRound(100*r.at(s.sourceFrame())))+"%");
        }
        if (l.title && !showReveal) {
            const auto &t=*l.title;
            if (text->toPlainText()!=t.text) text->setPlainText(t.text);
            int index=family->findData(t.family);
            if (index<0) {family->addItem(t.family+" (missing)",t.family);index=family->count()-1;}
            family->setCurrentIndex(index);
            size->setValue(t.size);letter->setValue(t.letterSpacing);spacing->setValue(t.lineSpacing);
            width->setValue(t.width);bold->setChecked(t.bold);italic->setChecked(t.italic);
            for (int i=0;i<3;++i) if (alignments[i]==t.alignment) align->setCurrentIndex(i);
            const double values[]{t.box.x(),t.box.y(),t.box.width(),t.box.height()};
            for (int i=0;i<4;++i) bounds[i]->setValue(values[i]);
            color->setColor(outline->isChecked()?t.stroke:t.fill);
            if (message.isEmpty() && titleClipped(t)) message="Text clipped. Enlarge the box or reduce the size.";
        }
        hint->setText(message);hint->setVisible(!message.isEmpty());
    }
    int hit(QPointF point,const QTransform &view) const {
        if (!handles()) return -1;
        const auto transform=matrix(view);
        if (!transform.isInvertible()) return -1;
        const auto b=row().title->box;
        const auto points=controls(b,transform);
        for (int i=0;i<points.size();++i)
            if (QLineF(point,points[i]).length()<=8) return i;
        return b.contains(transform.inverted().map(point))?body:-1;
    }
    void paint(QPainter &p,const QTransform &view) const {
        if (!handles()) return;
        const auto &t=*row().title;
        const auto transform=matrix(view);
        const auto points=controls(t.box,transform);
        p.save();
        p.setRenderHint(QPainter::Antialiasing);
        const QColor textFrameColor(ui::accent),dark=ui::alpha(QColor(ui::well),200);
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(dark,3));p.drawPolygon(points);
        p.setPen(QPen(textFrameColor,1.25));p.drawPolygon(points);
        p.setPen(QPen(dark,1.3));
        for (int i=0;i<points.size();++i) {
            p.setBrush(handle==i?QColor(ui::playhead):textFrameColor);
            const auto at=points.at(i);
            if (i%2==0) p.drawEllipse(at,5.,5.);
            else p.drawRoundedRect(QRectF(at-QPointF(3.5,3.5),QSizeF(7,7)),1.5,1.5);
        }
        if (text->hasFocus() && text->toPlainText()==t.text && !draft) {
            const auto carets=titleCarets(t);
            const auto cursor=text->textCursor();
            const int from=cursor.selectionStart(),to=cursor.selectionEnd();
            p.setClipRegion(QRegion(transform.map(QPolygonF(t.box)).toPolygon()));
            p.setBrush(ui::alpha(textFrameColor,85));
            p.setPen(Qt::NoPen);
            QLineF prev;
            for (int i=from;i<=to && i<carets.size();++i) {
                auto here=carets.at(i);
                if (here.isNull()) continue;
                if (!prev.isNull() && prev.y1()==here.y1())
                    p.drawPolygon(transform.map(QPolygonF(QRectF(prev.p1(),here.p2()).normalized())));
                prev=here;
            }
            const auto caret=carets.value(cursor.position());
            if (!caret.isNull()) {
                p.setPen(QPen(dark,3));p.drawLine(transform.map(caret));
                p.setPen(QPen(Qt::white,1.6));p.drawLine(transform.map(caret));
            }
        }
        p.restore();
    }
    int nearest(QPointF at) const {
        const auto carets=titleCarets(*row().title);
        double best=1.e15;
        int position=0;
        for (int i=0;i<carets.size();++i) {
            const auto &c=carets.at(i);
            if (c.isNull()) continue;
            const auto distance=QLineF(c.center(),at).length();
            if (distance<best) {best=distance;position=i;}
        }
        return position;
    }
    bool begin(QPointF pos,const QTransform &view) {
        handle=hit(pos,view);
        if (handle<0) return false;
        if (ui.prepare) ui.prepare();
        original=row().title->box;
        down=matrix(view).inverted().map(pos);
        lastTyping=0;
        moved=false;
        return true;
    }
    void drag(QPointF pos,const QTransform &view,Qt::KeyboardModifiers mods,bool final) {
        if (handle<0) return;
        if (!handles()) {cancel();return;}
        const auto transform=matrix(view);
        if (!transform.isInvertible()) {cancel();return;}
        const auto point=transform.inverted().map(pos);
        const auto delta=point-down;
        const int part=handle;
        if (final) handle=-1;
        moved|=QLineF(pos,transform.map(down)).length()>=2;
        if (!moved) {
            if (final && part==body) focusText(nearest(point));
            return;
        }
        auto box=original;
        if (part==body) {
            const bool snap=mods.testFlag(Qt::ShiftModifier);
            const auto d=snap ? (std::abs(delta.x())>std::abs(delta.y()) ?
                QPointF(delta.x(),0):QPointF(0,delta.y())):delta;
            box.translate(d);
        } else {
            if (part==0 || part>=6) box.setLeft(std::min(original.right()-1,original.left()+delta.x()));
            if (part>=2 && part<=4) box.setRight(std::max(original.left()+1,original.right()+delta.x()));
            if (part<=2) box.setTop(std::min(original.bottom()-1,original.top()+delta.y()));
            if (part>=4 && part<=6) box.setBottom(std::max(original.top()+1,original.bottom()+delta.y()));
        }
        change([&](Title &t){t.box=box;},final);
    }
};

LiveTitle::LiveTitle(Session &s,QWidget *parent):CanvasInspector(parent),panel(std::make_unique<Panel>(*this,s)) {}
LiveTitle::~LiveTitle()=default;
void LiveTitle::open(bool reveal,bool selectText) {
    panel->cancel();panel->showReveal=reveal;
    panel->lastTyping=0;panel->sync();
    panel->scroll->verticalScrollBar()->setValue(0);
    if (!reveal && selectText && panel->writable()) panel->focusText();
    panel->repaint();
}
bool LiveTitle::revealing() const {return panel->showReveal || !panel->s.row().title;}
quint64 LiveTitle::continueTypingFrom() const {return panel->merge;}
void LiveTitle::sync() {panel->sync();}
void LiveTitle::overlay(QPainter &p,const QTransform &v) const {panel->paint(p,v);}
bool LiveTitle::press(QPointF p,const QTransform &v,Qt::KeyboardModifiers) {return panel->begin(p,v);}
void LiveTitle::move(QPointF p,const QTransform &v,Qt::KeyboardModifiers mods,bool final) {
    panel->drag(p,v,mods,final);
}
bool LiveTitle::cancel() {return panel->cancel();}
bool LiveTitle::keyPress(int key,Qt::KeyboardModifiers mods) {
    if (!panel->handles()) return false;
    if (key==Qt::Key_Return || key==Qt::Key_Enter) {panel->focusText();return true;}
    if (key<Qt::Key_Left || key>Qt::Key_Down) return false;
    const double step=mods.testFlag(Qt::ShiftModifier)?10.:1.;
    panel->change([&](Title &t){
        t.box.translate(step*((key==Qt::Key_Right)-(key==Qt::Key_Left)),
                        step*((key==Qt::Key_Down)-(key==Qt::Key_Up)));
    });
    return true;
}
Qt::CursorShape LiveTitle::cursorAt(QPointF p,const QTransform &v) const {
    const int handle=panel->hit(p,v);
    if (handle<0) return Qt::ArrowCursor;
    if (handle==body) return Qt::IBeamCursor;
    constexpr Qt::CursorShape shapes[]{Qt::SizeFDiagCursor,Qt::SizeVerCursor,Qt::SizeBDiagCursor,Qt::SizeHorCursor};
    return shapes[handle%4];
}
}
