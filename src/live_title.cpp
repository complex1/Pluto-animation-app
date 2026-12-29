#include "color_controls.h"
#include "live_title.h"
#include "pen_text.h"
#include "pen_value.h"
#include "anchor_bar.h"
#include "style_control.h"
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
    iconButton(b,glyph,tip,38);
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
    n->setFixedHeight(40);
    penValue(n);
    n->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Fixed);
    row->addWidget(n,1);
    return n;
}
QComboBox *combo(QBoxLayout *row,QString id,QString tip,const QStringList &names={}) {
    auto *c=new QComboBox;
    c->setObjectName(id);c->setToolTip(tip);c->setAccessibleName(tip);
    c->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Fixed);
    c->setMinimumHeight(38);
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
// Keep the two hit regions on opposite sides of the interval so that even a
// two-frame reveal in a long shot has separately reachable grips.
class RevealRange final : public QWidget {
    int left=0,right=1,limit=2,playhead=0;
    int initial=0;
    quint64 version=0;
    int layer=-1,row=-1,frame=-1;
    double down=0;
    bool moved=false;
    double x(int frame) const {return 26.+(width()-52.)*frame/std::max(1,limit-1);}
    QPointF grip(int index) const {return {x(index?right:left)+(index?12:-12),49.};}
    void adjust(double pos,bool final) {
        if (active<0) return;
        moved|=std::abs(pos-down)>5;
        const int value=moved?initial+qRound((pos-down)*(limit-1)/std::max(1,width()-52)):initial;
        const auto edge=active;
        if (final) active=-1;
        if (!moved) return;
        if (edge) right=std::clamp(value,left+1,limit-1);
        else left=std::clamp(value,0,right-1);
        update();
        changed(left,right,final);
    }
    void mousePressEvent(QMouseEvent *e) override {
        if (e->button()!=Qt::LeftButton || active>=0) return;
        const auto p=e->position();
        const double a=QLineF(p,grip(0)).length(),b=QLineF(p,grip(1)).length();
        if (std::min(a,b)>23.) return;
        active=a<=b?0:1;
        version=session.version;
        layer=session.graphicRow().id;
        row=session.target.row;
        frame=session.target.frame;
        down=p.x();
        initial=active?right:left;
        moved=false;
        update();
    }
    void mouseMoveEvent(QMouseEvent *e) override {adjust(e->position().x(),false);}
    void mouseReleaseEvent(QMouseEvent *e) override {
        if (e->button()==Qt::LeftButton) {adjust(e->position().x(),true);update();}
    }
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(QColor(ui::text));
        p.drawText(QRect(0,0,width()/2,22),Qt::AlignLeft|Qt::AlignVCenter,QString("First  %1").arg(left+1));
        p.drawText(QRect(width()/2,0,width()/2,22),Qt::AlignRight|Qt::AlignVCenter,QString("Last  %1").arg(right+1));
        p.setPen(QPen(QColor(ui::line),5));
        p.drawLine(QPointF(26,49),QPointF(width()-26,49));
        p.setPen(QPen(QColor(ui::accent),5));
        p.drawLine(grip(0),grip(1));
        if (playhead>=0 && playhead<limit) {
            p.setPen(QPen(QColor(ui::playhead),2));
            p.drawLine(QPointF(x(playhead),28),QPointF(x(playhead),70));
        }
        for (int i:{0,1}) {
            const auto pt=grip(i);
            p.setPen(QPen(QColor(ui::accent),1));
            p.setBrush(QColor(i==active?ui::selected:ui::control));
            p.drawRoundedRect(QRectF(pt-QPointF(11,19),QSizeF(22,38)),5,5);
            workspaceIcon(Glyph::Grip).paint(&p,QRect(pt.toPoint()-QPoint(9,9),QSize(18,18)));
        }
    }
public:
    int active=-1;
    std::function<void(int,int,bool)> changed;
    Session &session;
    explicit RevealRange(Session &s):session(s) {
        setObjectName("revealRange");
        setAccessibleName("Drag first and last reveal frames");
        setFixedHeight(74);
        setCursor(Qt::SizeHorCursor);
    }
    void sync(int start,int end,int frames,int frame) {
        if (active>=0 && current()) return;
        active=-1;
        left=start;right=end;
        limit=std::max(frames,right+1);
        playhead=frame;
        update();
    }
    bool current() const {
        return version==session.version && row==session.target.row && frame==session.target.frame &&
               layer==session.graphicRow().id;
    }
};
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
    QWidget *typography,*interval,*textTrim;
    StyleControl trimStart,trimEnd;
    InlineColor *color;
    QElapsedTimer typed;
    quint64 lastTyping=0,merge=0;
    int layer=-1,scene=-1,frame=-1,handle=-1;
    QPointF down;
    QRectF original;
    bool moved=false,editText=true,grip=false;
    int selectionStart=0;
    mutable AnchorBar titleBar;
    QPushButton *fitReveal;
    RevealRange *range;
    QButtonGroup *moveAxis;
    QPushButton *colorDetails,*boxDetails;
    struct Gesture {
        Document doc;
        quint64 version;
        int row,frame;
    };
    std::optional<Gesture> draft;
    bool valid() const {
        return !draft || (s.version==draft->version && s.target.row==draft->row &&
                         s.target.frame==draft->frame && s.graphicRow().id==draft->doc.layers.at(draft->row).id);
    }
    bool writable() const {
        return valid() && s.graphicRow().graphic() && s.atSource() &&
            !s.targetLocked();
    }
    const Layer &row() const {
        return draft && valid()?draft->doc.layers.at(draft->row):s.graphicRow();
    }
    bool handles() const {
        return writable() && row().title && !showReveal && !row().mesh &&
            (row().binding.mode==BindMode::Off || rigOwner(s.project.doc,s.target.row)<0) &&
            s.graphicVisible();
    }
    QTransform matrix(const QTransform &view) const {
        return s.graphicSpace()*view;
    }
    void repaint() {
        if (!ui.preview) return;
        if (!draft) {ui.preview(nullptr);return;}
        const auto preview=s.restoreGraphic(draft->doc);
        ui.preview(&preview);
    }
    bool cancel() {
        if (!draft && !color->dragging() && handle<0 && range->active<0) return false;
        range->active=-1;
        handle=-1;draft.reset();
        color->cancel();repaint();sync();return true;
    }
    template<class Fn> void change(Fn fn,bool final=true,bool typing=false) {
        if (updating || !writable() || !row().title) return;
        if (!draft) {
            if (ui.prepare) ui.prepare();
            draft.emplace(Gesture{s.graphicDraft(),s.version,s.target.row,s.target.frame});
        }
        auto &next=draft->doc.layers[draft->row];
        auto &title=*next.title;
        fn(title);
        if (!validTitle(title)) {cancel();return;}
        if (typing && next.name==s.graphicRow().title->text.simplified().left(48))
            next.name=title.text.simplified().left(48);
        if (!final) {repaint();sync();return;}
        const bool different=title!=*s.graphicRow().title;
        auto result=std::move(draft->doc);
        draft.reset();repaint();
        if (different) {
            merge=typing && typed.isValid() && typed.elapsed()<850 ? lastTyping : 0;
            lastTyping=0;
            if (ui.commit && ui.commit(s.restoreGraphic(std::move(result))) && typing) {
                typed.start();lastTyping=s.version;
            }
            merge=0;
        }
        sync();
    }

    void updateTiming() {
        if (updating || !writable() || !ui.commit) return;
        if (ui.prepare) ui.prepare();
        auto next=s.graphicDraft();
        auto &timing=next.layers[s.target.row].reveal;
        const bool animated=direction->currentIndex()!=0;
        timing.start=std::min(MaxFrames-1-int(animated),start->value()-1);
        timing.duration=animated ? std::max(2,end->value()-timing.start) : 0;
        timing.reverse=direction->currentIndex()==2;
        timing.smooth=ease->currentIndex()==1;
        if (timing!=s.graphicRow().reveal) ui.commit(s.restoreGraphic(std::move(next)));
        sync();
    }
    void buildTiming(QVBoxLayout *box) {
        interval=new QWidget;
        auto *layout=new QVBoxLayout(interval);
        layout->setContentsMargins(0,0,0,0);
        layout->setSpacing(9);
        box->addWidget(interval);
        textTrim=new QWidget;
        auto *trimBox=new QVBoxLayout(textTrim);
        trimBox->setContentsMargins(0,0,0,0);
        label(trimBox,"TEXT TRIM");
        auto bind=[this,trimBox](StyleControl &control,QString id,QString name,Track Title::*member){
            control.build(line(trimBox),id,name,[this,member](bool toggle,double value){
                change([&](Title &t){StyleControl::set(t.*member,s.sourceFrame(),toggle,value);});
            });
            control.value->setFixedHeight(38);
            penValue(control.value);
            QObject::connect(control.timing,&QPushButton::clicked,&ui,[this,name]{
                if (ui.propertyRequested) ui.propertyRequested("Text · Trim "+name.toLower());
            });
        };
        bind(trimStart,"textTrimStart","Start",&Title::trimStart);
        bind(trimEnd,"textTrimEnd","End",&Title::trimEnd);
        label(layout,"ANIMATION");
        direction=combo(line(layout),"revealDirection","Reveal direction",{"Instant","Reveal","Hide"});
        range=new RevealRange(s);
        layout->addWidget(range);
        range->changed=[this](int first,int last,bool final){
            if (!range->current() || !writable() || !row().reveal.duration || !ui.commit) {cancel();return;}
            if (!draft) {
                if (ui.prepare) ui.prepare();
                draft.emplace(Gesture{s.graphicDraft(),s.version,s.target.row,s.target.frame});
            }
            auto &r=draft->doc.layers[draft->row].reveal;
            r.start=first;
            r.duration=last-first+1;
            if (!final) {repaint();sync();return;}
            const bool different=r!=s.graphicRow().reveal;
            auto next=std::move(draft->doc);
            draft.reset();repaint();
            if (different) ui.commit(s.restoreGraphic(std::move(next)));
            sync();
        };
        auto *details=new QPushButton("Frame values");
        details->setObjectName("revealDetails");
        details->setCheckable(true);
        details->setFixedHeight(38);
        layout->addWidget(details);
        auto *offsets=new QWidget;
        auto *exact=new QVBoxLayout(offsets);
        exact->setContentsMargins(0,0,0,0);
        offsets->hide();
        layout->addWidget(offsets);
        connect(details,&QPushButton::toggled,offsets,&QWidget::setVisible);
        auto at=[&](QString text,QString id,QSpinBox *&field){
            auto *bar=line(exact);
            auto *spin=new QSpinBox;
            field=spin;
            spin->setRange(1,MaxFrames);spin->setKeyboardTracking(false);
            spin->setAccessibleName(text);spin->setObjectName(id);
            spin->setProperty("penRate",.125);
            bar->addWidget(penRow(text,spin),1);
            auto *jump=icon(bar,Glyph::Target,id+"Here","Set to the current frame");
            connect(jump,&QPushButton::clicked,&ui,[this,spin]{spin->setValue(s.sourceFrame()+1);});
            connect(spin,&QSpinBox::valueChanged,&ui,[this]{updateTiming();});
        };
        at("First frame","revealStart",start);at("Last frame","revealEnd",end);
        fitReveal=new QPushButton("Outside clip · Fit inside");
        fitReveal->setObjectName("fitReveal");
        layout->addWidget(fitReveal);
        connect(fitReveal,&QPushButton::clicked,&ui,[this]{
            if (!writable() || !row().clip || !ui.commit) return;
            if (ui.prepare) ui.prepare();
            const auto clip=*row().clip;
            auto next=s.graphicDraft();
            auto &r=next.layers[s.target.row].reveal;
            r.duration=std::min(r.duration,clip.end-clip.begin);
            if (r.duration==1) r.duration=0;
            r.start=std::clamp(r.start,clip.begin,clip.end-std::max(1,r.duration));
            if (r!=s.graphicRow().reveal) ui.commit(s.restoreGraphic(std::move(next)));
            sync();
        });
        ease=combo(line(layout),"revealEase","Easing",{"Linear","Ease in and out"});
        connect(direction,&QComboBox::currentIndexChanged,&ui,[this]{updateTiming();});
        connect(ease,&QComboBox::currentIndexChanged,&ui,[this]{updateTiming();});
        auto *nav=line(layout);
        auto *previous=icon(nav,Glyph::Previous,"revealFirst","Go to first frame");
        percent=new QLabel;percent->setAlignment(Qt::AlignCenter);nav->addWidget(percent,1);
        auto *next=icon(nav,Glyph::Next,"revealLast","Go to last frame");
        connect(previous,&QPushButton::clicked,&ui,[this]{if(ui.seek)ui.seek(start->value()-1);});
        connect(next,&QPushButton::clicked,&ui,[this]{if(ui.seek)ui.seek(end->value()-1);});
        layout->addWidget(textTrim);
    }
    static QDir fontDir() {
        return QDir(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation)+"/Fonts");
    }
    static QMap<QString,int> &loadedFonts() {
        static QMap<QString,int> loaded=[]{
            QMap<QString,int> result;
            for (const auto &item:fontDir().entryInfoList({"*.ttf","*.otf","*.ttc"},QDir::Files|QDir::NoSymLinks)) {
                const auto id=QFontDatabase::addApplicationFont(item.absoluteFilePath());
                if (id>=0) result.insert(item.fileName(),id);
            }
            if (!result.isEmpty()) titleFontsChanged();
            return result;
        }();
        return loaded;
    }
    void manageFonts(QPushButton *button) {
        QMenu menu;
        for (auto it=loadedFonts().cbegin();it!=loadedFonts().cend();++it) {
            auto names=QFontDatabase::applicationFontFamilies(it.value());
            auto *entry=menu.addAction("Remove "+names.join(", "));
            entry->setData(it.key());
        }
        if (menu.isEmpty()) menu.addAction("No imported fonts")->setEnabled(false);
        auto *chosen=menu.exec(button->mapToGlobal(QPoint(0,button->height())));
        if (!chosen) return;
        const auto name=chosen->data().toString();
        if (!loadedFonts().contains(name)) return;
        if (QMessageBox::question(&ui,"Remove imported font?",
                "Remove the Pluto copy only? Projects using this family may use a fallback.")!=QMessageBox::Yes) return;
        if (!fontDir().remove(name)) {if (ui.notice) ui.notice("Could not remove the imported font.");return;}
        QFontDatabase::removeApplicationFont(loadedFonts().take(name));
        titleFontsChanged();fonts();sync();repaint();
    }
    void fonts() {
        const QSignalBlocker guard(family);
        family->clear();family->addItem("System default",QString{});
        for (const auto &name:QFontDatabase::families()) family->addItem(name,name);
    }
    void addFont() {
        const auto path=QFileDialog::getOpenFileName(&ui,"Add font to Pluto",{},"Fonts (*.ttf *.otf *.ttc)");
        if (path.isEmpty()) return;
        QFile source(path);
        if (!source.open(QIODevice::ReadOnly) || source.size()<=0 || source.size()>128*1024*1024) {
            if (ui.notice) ui.notice("Cannot read this font or the file exceeds 128 MB.");
            return;
        }
        const auto bytes=source.readAll();
        auto extension=QFileInfo(path).suffix().toLower();
        if (extension!="ttf" && extension!="otf" && extension!="ttc") return;
        const QString name=QString::fromLatin1(QCryptographicHash::hash(bytes,QCryptographicHash::Sha256).toHex())+"."+extension;
        const bool exists=loadedFonts().contains(name);
        const int id=exists ? loadedFonts().value(name) : QFontDatabase::addApplicationFontFromData(bytes);
        const auto names=id<0?QStringList{}:QFontDatabase::applicationFontFamilies(id);
        if (names.isEmpty()) {
            if (id>=0) QFontDatabase::removeApplicationFont(id);
            if (ui.notice) ui.notice("Choose a valid TTF, OTF or TTC font.");
            return;
        }
        if (!exists) {
            auto dir=fontDir();
            QSaveFile file(dir.filePath(name));
            if (!dir.mkpath(".") || !file.open(QIODevice::WriteOnly) ||
                file.write(bytes)!=bytes.size() || !file.commit()) {
                QFontDatabase::removeApplicationFont(id);
                if (ui.notice) ui.notice("Could not save a copy in the Pluto font library.");
                return;
            }
            loadedFonts().insert(name,id);
        }
        titleFontsChanged();fonts();
        change([&](Title &t){t.family=names.first();});
        if (ui.notice) ui.notice("Font saved in Pluto on this computer.");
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
        auto *editor=line(layout);
        editor->addWidget(text,1);
        auto *typing=new QVBoxLayout;
        typing->setSpacing(2);
        editor->addLayout(typing);
        typing->addWidget(penKeyboard(text));
        auto *paste=icon(typing,Glyph::Paste,"titlePaste","Paste at the selection");
        connect(paste,&QPushButton::clicked,text,&QPlainTextEdit::paste);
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
        loadedFonts();
        fonts();
        auto *load=icon(font,Glyph::Import,"titleLoad","Import a font into Pluto");
        auto *manage=icon(font,Glyph::More,"titleFonts","Manage imported fonts");
        connect(manage,&QPushButton::clicked,&ui,[this,manage]{manageFonts(manage);});
        connect(load,&QPushButton::clicked,&ui,[this]{addFont();});
        connect(family,&QComboBox::currentIndexChanged,&ui,[this]{
            change([&](Title &t){t.family=family->currentData().toString();});
        });
        auto *style=line(layout);
        size=number(style,"titleSize","Font size",1,2048,{}," px");
        auto styleButton=[this,style](QString caption,QString id,QString tip,bool Title::*prop){
            auto *b=new QPushButton(caption);style->addWidget(b);
            b->setObjectName(id);b->setToolTip(tip);b->setAccessibleName(tip);
            b->setCheckable(true);b->setFixedSize(38,38);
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
        auto *spacingDetails=new QPushButton("Spacing");
        spacingDetails->setObjectName("titleSpacing");
        spacingDetails->setCheckable(true);
        spacingDetails->setFixedHeight(36);
        layout->addWidget(spacingDetails);
        auto *tracking=line(layout);
        letter=number(tracking,"letterSpacing","Tracking in pixels",-1024,1024,"AV  "," px",.5);
        spacing=number(tracking,"lineSpacing","Line height",.25,5,"↕  "," ×",.05);
        for (auto *spin:{letter,spacing}) {
            spin->hide();
            connect(spacingDetails,&QPushButton::toggled,spin,&QWidget::setVisible);
        }
        auto *appearance=line(layout);
        fill=new QPushButton("Fill");outline=new QPushButton("Outline");
        auto *inkTarget=new QButtonGroup(&ui);
        for (auto *b:{fill,outline}) {
            appearance->addWidget(b);
            b->setObjectName(b==fill?"titleFill":"titleStroke");
            b->setCheckable(true);
            b->setFixedHeight(38);
            b->setIconSize(color_controls::swatchSize);
            inkTarget->addButton(b);
            connect(b,&QPushButton::clicked,&ui,[this]{sync();});
        }
        fill->setChecked(true);
        colorDetails=icon(appearance,Glyph::Sliders,"titleChannels","Color and opacity controls");
        colorDetails->setCheckable(true);
        auto *picker=icon(appearance,Glyph::Picker,"titlePick","Sample from the canvas");
        width=number(line(layout),"outlineWidth","Outline width",0,256,"Width  "," px",.5);
        auto link=[this](QDoubleSpinBox *n,double Title::*prop){
            connect(n,&QDoubleSpinBox::valueChanged,&ui,[this,prop](double v){
                change([&](Title &t){t.*prop=v;});
            });
        };
        link(size,&Title::size);link(width,&Title::width);link(letter,&Title::letterSpacing);link(spacing,&Title::lineSpacing);
        color=new InlineColor;
        auto *swatches=line(layout);
        for (const auto &hex:QStringList{"#202225","#FFFFFF","#F9CA63","#ED7865","#57BFBC","#899CF5"}) {
            auto *b=new QPushButton;
            color_controls::paletteButton(b,QColor(hex));
            b->setObjectName("titleSwatch"+hex.mid(1));
            b->setAccessibleName("Apply "+hex);
            b->setToolTip(hex);
            swatches->addWidget(b,1);
            connect(b,&QPushButton::clicked,&ui,[this,hex]{color->changed(QColor(hex),true);});
        }
        for (auto *n:color->findChildren<QSpinBox *>()) {
            n->setFixedSize(58,26);
        }
        color->hide();
        connect(colorDetails,&QPushButton::toggled,color,&QWidget::setVisible);
        connect(picker,&QPushButton::clicked,&ui,[this]{color->pickRequested();});
        color->findChild<QPushButton *>("inlinePick")->hide();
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
                if (c.isValid() && id==s.graphicRow().id && version==s.version && stroke==outline->isChecked())
                    color->changed(c,true);
            });
        };
        auto *boxTitle=line(layout);
        moveAxis=new QButtonGroup(&ui);
        for (const auto &name:QStringList{"Free","X","Y"}) {
            auto *b=new QPushButton(name);
            b->setCheckable(true);
            b->setObjectName("titleAxis"+name);
            b->setAccessibleName(name=="Free"?"Move text freely":"Move text along "+name);
            b->setToolTip(b->accessibleName());
            b->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Fixed);
            b->setFixedHeight(38);
            boxTitle->addWidget(b,1);
            moveAxis->addButton(b,int(moveAxis->buttons().size()));
        }
        moveAxis->button(0)->setChecked(true);
        connect(moveAxis,&QButtonGroup::idClicked,&ui,[this]{editText=false;repaint();});
        boxDetails=icon(boxTitle,Glyph::Sliders,"titleBoxDetails","Position and dimensions");
        boxDetails->setCheckable(true);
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
        for (auto *n:bounds) {
            n->hide();
            connect(boxDetails,&QPushButton::toggled,n,&QWidget::setVisible);
            connect(n,&QDoubleSpinBox::valueChanged,&ui,[this,n](double value){
                change([&](Title &t){
                    if (n==bounds[0]) t.box.moveLeft(value);
                    else if (n==bounds[1]) t.box.moveTop(value);
                    else if (n==bounds[2]) t.box.setWidth(value);
                    else t.box.setHeight(value);
                });
            });
        }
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
                cancel();showReveal=b==timing;sync();scroll->verticalScrollBar()->setValue(0);repaint();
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
        else if (l.clip && !l.clip->contains(s.sourceFrame()))
            message=QString("Title visible on frames %1–%2. Drag its timeline edges to extend it.").arg(l.clip->begin+1).arg(l.clip->end);
        else if (!s.graphicVisible()) message="Layer or parent hidden.";
        else if (!reveal && !handles()) message="Edit deformed text with the box values.";
        else if (!reveal && l.reveal.at(s.sourceFrame())==0) message="The title is hidden at this frame.";
        if (l.graphic()) {
            const auto &r=l.reveal;
            const bool animated=r.duration>=2;
            range->setVisible(animated);
            if (animated) range->sync(r.start,r.start+r.duration-1,s.project.doc.extent(),s.sourceFrame());
            const bool outside=l.clip && (r.start<l.clip->begin || r.start+std::max(1,r.duration)>l.clip->end);
            fitReveal->setVisible(outside);
            if (outside) {
                const bool single=l.clip->end-l.clip->begin==1;
                fitReveal->setText(single?"Outside clip · Fit as cut":"Outside clip · Fit inside");
                if (reveal && message.isEmpty()) message=QString("Transition outside frames %1–%2.").arg(l.clip->begin+1).arg(l.clip->end);
            }
            direction->setCurrentIndex(animated?(r.reverse?2:1):0);
            start->setMaximum(MaxFrames-int(animated));start->setValue(r.start+1);
            end->setMinimum(std::min(MaxFrames,r.start+2));
            end->setValue(r.start+(animated?r.duration:std::max(2,s.project.doc.fps)));
            end->setEnabled(animated);ease->setEnabled(animated);
            ease->setCurrentIndex(int(r.smooth));
            percent->setText(QString::number(qRound(100*r.at(s.sourceFrame())))+"%");
        }
        textTrim->setVisible(isText);
        if (l.title) {
            trimStart.sync(l.title->trimStart,s.sourceFrame());
            trimEnd.sync(l.title->trimEnd,s.sourceFrame());
        }
        if (l.title && !showReveal) {
            const auto &t=*l.title;
            fill->setIcon(color_controls::swatchIcon(t.fill));outline->setIcon(color_controls::swatchIcon(t.stroke));
            width->setVisible(outline->isChecked());
            if (!handles()) boxDetails->setChecked(true);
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
        int best=-1;
        double radius=13.;
        for (int i=0;i<points.size();++i) {
            const auto distance=QLineF(point,points[i]).length();
            if (distance<=radius) {best=i;radius=distance;}
        }
        if (best>=0) return best;
        return b.contains(transform.inverted().map(point))?body:-1;
    }
    void paint(QPainter &p,const QTransform &view) const {
        titleBar.visible=ui.actionViewport ? ui.actionViewport() : QRect{};
        titleBar.cells.clear();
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
        const auto bounds=points.boundingRect();
        titleBar.draw(p,{bounds.center().x(),bounds.top()},{"Edit text","Move box","✥"},points,editText?0:1);
        if (editText && text->hasFocus() && text->toPlainText()==t.text && !draft) {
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
        if (!handles() || !matrix(view).isInvertible()) return false;
        const int action=titleBar.hit(pos);
        if (action==0) {editText=true;focusText();return true;}
        if (action==1) editText=false;
        grip=action>=1;
        handle=grip ? body : hit(pos,view);
        if (handle<0) return false;
        if (ui.prepare) ui.prepare();
        original=row().title->box;
        down=matrix(view).inverted().map(pos);
        if (handle==body && !grip && editText) {
            selectionStart=nearest(down);
            focusText(selectionStart);
        }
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
        if (part==body && editText && !grip) {
            auto cursor=text->textCursor();
            cursor.setPosition(selectionStart);
            cursor.setPosition(nearest(point),QTextCursor::KeepAnchor);
            text->setTextCursor(cursor);
            text->setFocus(Qt::MouseFocusReason);
            repaint();
            return;
        }
        moved|=QLineF(pos,transform.map(down)).length()>5;
        if (!moved) {
            if (final && part==body && !grip) {editText=true;focusText(nearest(point));}
            return;
        }
        auto box=original;
        if (part==body) {
            const bool snap=mods.testFlag(Qt::ShiftModifier);
            const auto d=moveAxis->checkedId()==1?QPointF(delta.x(),0):
                         moveAxis->checkedId()==2?QPointF(0,delta.y()):
                         snap ? (std::abs(delta.x())>std::abs(delta.y()) ?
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
    panel->editText=true;
    panel->lastTyping=0;panel->sync();
    panel->scroll->verticalScrollBar()->setValue(0);
    if (!reveal && selectText && panel->writable()) panel->focusText();
    panel->repaint();
}
bool LiveTitle::revealing() const {return panel->showReveal || !panel->s.graphicRow().title;}
QRectF LiveTitle::moveGrip() const {return panel->titleBar.cells.value(2);}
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
    if (key==Qt::Key_Return || key==Qt::Key_Enter) {panel->editText=true;panel->focusText();return true;}
    if (panel->editText) return false;
    if (key<Qt::Key_Left || key>Qt::Key_Down) return false;
    const double step=mods.testFlag(Qt::ShiftModifier)?10.:1.;
    panel->change([&](Title &t){
        t.box.translate(step*((key==Qt::Key_Right)-(key==Qt::Key_Left)),
                        step*((key==Qt::Key_Down)-(key==Qt::Key_Up)));
    });
    return true;
}
Qt::CursorShape LiveTitle::cursorAt(QPointF p,const QTransform &v) const {
    if (const int button=panel->titleBar.hit(p);button>=0)
        return button==2?Qt::OpenHandCursor:Qt::PointingHandCursor;
    const int handle=panel->hit(p,v);
    if (handle<0) return Qt::ArrowCursor;
    if (handle==body) return panel->editText ? Qt::IBeamCursor : Qt::OpenHandCursor;
    constexpr Qt::CursorShape shapes[]{Qt::SizeFDiagCursor,Qt::SizeVerCursor,Qt::SizeBDiagCursor,Qt::SizeHorCursor};
    return shapes[handle%4];
}
}
