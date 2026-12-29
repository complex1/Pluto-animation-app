#include "pen_text.h"
#include "pen_value.h"
#include "pose_panel.h"
#include "ui_theme.h"
#include "workspace_icons.h"
#include <QtWidgets>
#include <algorithm>

namespace cel {
namespace {
QPushButton *button(const QString &text, const QString &help) {
    auto *b = new QPushButton(text);
    b->setToolTip(help);
    b->setAccessibleName(help);
    b->setFocusPolicy(Qt::NoFocus);
    b->setCursor(Qt::PointingHandCursor);
    return b;
}
QLabel *label(const QString &style) {
    auto *text = new QLabel;
    text->setTextFormat(Qt::PlainText);
    text->setStyleSheet(ui::style(style));
    return text;
}
const auto heading = QStringLiteral("color:@muted;font-weight:600;font-size:11px;");
const auto dim = QStringLiteral("color:@muted;font-size:11px;");
const auto emphasis = QStringLiteral("color:@accent;font-weight:600;font-size:11px;");

QString range(const FrameMarker &m) {
    return m.end==m.begin+1 ? QString::number(m.end) : QString("%1–%2").arg(m.begin+1).arg(m.end);
}

// Keys outside a split instance's window still drive its initial phase.
// Navigation and removal must only target keys in the visible portion.
int adjacentTime(const Instance &instance, int frame, int direction) {
    const auto &keys=instance.time;
    if (direction>0) {
        const auto next=keys.lowerBound(std::max(instance.first(),frame+1));
        if (next!=keys.cend() && next.key()<instance.outFrame) return next.key();
    } else {
        const auto after=keys.lowerBound(std::min(instance.outFrame,frame));
        if (after!=keys.cbegin() && std::prev(after).key()>=instance.first()) return std::prev(after).key();
    }
    return -1;
}

// Camera-aware preview at thumbnail resolution. Fit the ink rather than
// the whole page, so a small mouth from a full-size drawing stays readable.
QImage thumbnail(const Document &source, int frame) {
    QImage image(360,200,QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    QPainter p(&image);
    p.setRenderHint(QPainter::SmoothPixmapTransform);
    const auto scale = std::min(360./source.size.width(),200./source.size.height());
    p.scale(scale,scale);
    p.setClipRect(QRect({},source.size));
    source.render(p,frame);
    p.end();
    int left=image.width(),right=-1,top=image.height(),bottom=-1;
    for (int y=0; y<image.height(); ++y) {
        const auto *rgba = reinterpret_cast<const QRgb *>(image.constScanLine(y));
        int x=0;
        while (x<image.width() && !qAlpha(rgba[x])) ++x;
        if (x==image.width()) continue;
        left=std::min(left,x);
        top=std::min(top,y);
        bottom=y;
        for (x=image.width()-1; x>right && !qAlpha(rgba[x]); --x) {}
        right=std::max(right,x);
    }
    if (right<0) return image;
    return image.copy(left,top,right-left+1,bottom-top+1);
}

void drawPreview(QPainter &p, const QRectF &area, const QImage &image) {
    p.save();
    QPainterPath clip;
    clip.addRoundedRect(area,4,4);
    p.setClipPath(clip);
    p.fillRect(area,QColor("#DADDE0"));
    for (int row=0; row*7 < area.height(); ++row)
        for (int col=row%2; col*7 < area.width(); col+=2)
            p.fillRect(QRectF(area.left()+col*7,area.top()+row*7,7,7),QColor("#CBCDD0"));
    const auto extent = QSizeF(image.size()).scaled(area.size()-QSizeF(16,14),Qt::KeepAspectRatio);
    QRectF ink({},extent);
    ink.moveCenter(area.center());
    p.setRenderHint(QPainter::SmoothPixmapTransform);
    p.drawImage(ink,image);
    p.restore();
}

std::optional<FrameMarker> markerDialog(QWidget *parent, const Document &source, int index, int frame,bool scene) {
    QDialog dialog(parent);
    dialog.setWindowTitle(index<0 ? "Add marker" : "Edit marker");
    dialog.setMinimumWidth(364);
    auto *body = new QVBoxLayout(&dialog);
    auto *preview = new QLabel;
    preview->setFixedSize(320,124);
    body->addWidget(preview,0,Qt::AlignHCenter);
    auto *scrub = new QSlider(Qt::Horizontal);
    scrub->setAccessibleName("Preview source frame");
    body->addWidget(scrub);
    auto *form = new QFormLayout;
    form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    auto *name = new QLineEdit;
    penText(name);
    name->setMaxLength(64);
    name->setAccessibleName("Marker name");
    name->setPlaceholderText("Closed, Wide, Blink…");
    form->addRow("Name",name);
    auto *span = new QHBoxLayout;
    auto *first = new QSpinBox;
    auto *last = new QSpinBox;
    first->setAccessibleName("First source frame");
    last->setAccessibleName("Last source frame");
    const auto original = index<0 ? FrameMarker{{},frame,frame+1,false} : source.markers.at(index);
    for (auto *field : {first,last}) field->setRange(1,std::max(original.end,source.length));
    for (auto *field : {first,last}) {field->setProperty("penRate",0.125);penValue(field);}
    name->setText(original.name);
    name->selectAll();
    first->setValue(original.begin+1);
    last->setValue(original.end);
    span->addWidget(first,1);
    span->addWidget(new QLabel("to"));
    span->addWidget(last,1);
    form->addRow("Frames",span);
    auto *comment=new QLineEdit;
    penText(comment);
    comment->setMaxLength(1024);
    comment->setAccessibleName("Marker comment");
    comment->setText(original.comment);
    comment->setPlaceholderText("Dialogue, timing or direction…");
    form->addRow("Comment",comment);
    auto *colors=new QComboBox;
    colors->setAccessibleName("Marker color");
    colors->addItem("Automatic",QColor());
    const auto addColor=[&](const QString &label,QColor color) {
        QPixmap chip(14,14);
        chip.fill(color);
        colors->addItem(QIcon(chip),label,color);
    };
    addColor("Coral",QColor("#ff9085"));
    addColor("Gold",QColor("#f4c16d"));
    addColor("Green",QColor("#71d59c"));
    addColor("Blue",QColor("#79bcff"));
    addColor("Violet",QColor("#cba2ff"));
    if (colors->findData(original.color)<0) addColor(original.color.name(),original.color);
    colors->setCurrentIndex(colors->findData(original.color));
    form->addRow("Color",colors);
    auto *loop = new QCheckBox(scene ? "Loop this range on marker click" : "Repeat until the next pose");
    loop->setChecked(original.loop);
    form->addRow(loop);
    body->addLayout(form);
    auto *help = label(dim);
    help->setWordWrap(true);
    body->addWidget(help);
    auto *actions = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    auto *ok = actions->button(QDialogButtonBox::Ok);
    ok->setText(index<0 ? "Add marker" : "Update marker");
    body->addWidget(actions);
    QObject::connect(actions,&QDialogButtonBox::accepted,&dialog,&QDialog::accept);
    QObject::connect(actions,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
    auto result = [&] {
        return FrameMarker{name->text().trimmed(),first->value()-1,last->value(),
                           loop->isChecked() && first->value()!=last->value(),colors->currentData().value<QColor>(),comment->text()};
    };
    auto validate = [&] {
        const auto marker = result();
        const bool single = marker.end==marker.begin+1;
        loop->setEnabled(!single);
        QString error;
        if (marker.name.isEmpty()) error="Give this marker a name.";
        else if (marker.end>source.length) error="Move the range inside the source duration.";
        else for (int i=0; i<source.markers.size(); ++i)
            if (i!=index && source.markers[i].name.toCaseFolded()==marker.name.toCaseFolded()) {
                error="Another marker already uses this name.";
                break;
            }
        ok->setEnabled(error.isEmpty());
        help->setText(!error.isEmpty() ? error : scene ? "Click a marker card to jump to its frame or preview its range." : single ? "One Time key holds this pose until the next choice." :
            marker.loop ? "Two Time keys loop this range until the next choice." :
                          "Two Time keys play this range once and hold its final frame.");
    };
    auto render = [&](int value) {
        QPixmap tile(640,248);
        tile.setDevicePixelRatio(2);
        tile.fill(Qt::transparent);
        QPainter p(&tile);
        p.setRenderHint(QPainter::Antialiasing);
        drawPreview(p,{0,0,320,124},thumbnail(source,value-1));
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(ui::control));
        p.drawRoundedRect(QRectF(6,6,62,20),4,4);
        p.setPen(Qt::white);
        p.drawText(QRect(6,6,62,20),Qt::AlignCenter,QString::number(value));
        p.end();
        preview->setPixmap(tile);
    };
    auto updateSpan = [&] {
        const QSignalBlocker guard(scrub);
        scrub->setRange(first->value(),last->value());
        scrub->setValue((first->value()+last->value())/2);
        scrub->setEnabled(first->value()!=last->value());
        render(scrub->value());
        validate();
    };
    QObject::connect(name,&QLineEdit::textChanged,&dialog,validate);
    QObject::connect(loop,&QCheckBox::toggled,&dialog,validate);
    QObject::connect(scrub,&QSlider::valueChanged,&dialog,render);
    QObject::connect(first,&QSpinBox::valueChanged,&dialog,[&](int n) {
        if (n>last->value()) last->setValue(n); else updateSpan();
    });
    QObject::connect(last,&QSpinBox::valueChanged,&dialog,[&](int n) {
        if (n<first->value()) first->setValue(n); else updateSpan();
    });
    updateSpan();
    name->setFocus();
    if (dialog.exec()!=QDialog::Accepted || !ok->isEnabled()) return {};
    return result();
}
} // namespace

static QString cuePreview(const Instance &placement,const FrameMarker &m,int frame,int sourceRate,int hostRate) {
    auto trial=placement;
    if (!placeTime(trial,m,frame,sourceRate,hostRate)) return {};
    const auto key=trial.time.constFind(frame);
    auto next=std::next(key);
    if (next!=trial.time.cend() && next->endpoint) ++next;
    const int end=std::min(placement.outFrame,next==trial.time.cend()?MaxFrames:next.key());
    const int available=end-frame;
    if (available<key->duration)
        return QString("%1f → %2f · F%3").arg(key->duration).arg(available).arg(end+1);
    return (m.loop?"Loop ":m.begin+1==m.end?"Hold ":"Once ")+QString::number(key->duration)+"f";
}

class MarkerTile final : public QAbstractButton {
public:
    explicit MarkerTile(const Document &source) : clip(source) {
        setCursor(Qt::PointingHandCursor);
        setFocusPolicy(Qt::NoFocus);
        setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Fixed);
        setFixedHeight(110);
        iconButton(pin,Glyph::Pin,"Pin above timeline",24);
        pin->move(5,5);
        pin->setCheckable(true);
        setAttribute(Qt::WA_Hover);
    }
    int index = -1;
    QPushButton *pin=new QPushButton(this);
    QString cue;
    void showCue(const QString &text,bool pinned) {
        pin->setVisible(!source);
        pin->setChecked(pinned);
        pin->setAccessibleName((pinned?"Unpin ":"Pin ")+marker.name);
        pin->setToolTip(pin->accessibleName());
        if (cue!=text) {cue=text;update();}
    }
    void bind(int i, const FrameMarker &m, bool stale, bool active, bool outside, bool inSource) {
        if (stale || m.begin!=marker.begin || m.end!=marker.end) ink={};
        if (index!=i || marker!=m || clipped!=outside || source!=inSource) {
            index=i;
            marker=m;
            clipped=outside;
            source=inSource;
            setAccessibleName((source ? "Go to marker " : "Use pose ")+m.name);
            setToolTip(Qt::convertFromPlainText(m.name+"   ·   "+range(m)+"\n"+
                (m.comment.isEmpty() ? QString{} : m.comment+"\n")+
                (source ? "Jump to the first marked frame." :
                m.end==m.begin+1 ? "Hold this pose until the next Time key." :
                m.loop ? "Repeat this range until the next Time key." :
                         "Play once and hold the last frame.")));
            update();
        }
        if (selected!=active || stale) { selected=active; update(); }
    }
private:
    const Document &clip;
    FrameMarker marker;
    QImage ink;
    bool selected=false, clipped=false, source=false;
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const bool hover=underMouse() && isEnabled();
        const auto accent = QColor(ui::accent);
        p.setBrush(QColor((isDown() || selected) ? ui::selected : hover ? ui::hover : ui::bar));
        p.setPen(QPen(selected ? accent : QColor(hover ? ui::edge : ui::line),selected ? 1.6 : 1));
        p.drawRoundedRect(QRectF(rect()).adjusted(1,1,-1,-1),7,7);
        if (!isEnabled()) p.setOpacity(.58);
        if (ink.isNull()) ink=thumbnail(clip,(marker.begin+marker.end-1)/2);
        drawPreview(p,QRectF(7,7,width()-14,57),ink);
        if (marker.color.isValid()) p.fillRect(7,61,width()-14,3,marker.color);
        if (selected) {
            p.setBrush(accent);
            p.setPen(Qt::NoPen);
            p.drawEllipse(QPointF(width()-15,15),8,8);
            p.setPen(QPen(QColor(ui::well),1.6,Qt::SolidLine,Qt::RoundCap));
            p.drawPolyline(QPolygonF{{width()-19.,15},{width()-16.,18},{width()-11.,12}});
        }
        auto f=p.font();
        f.setWeight(QFont::DemiBold);
        // Shortcuts keep the source's indices when trimmed cards are hidden.
        const bool shortcut=!source && index<9;
        if (shortcut) {
            f.setPixelSize(10);
            p.setFont(f);
            p.setPen(Qt::NoPen);
            p.setBrush(selected ? QColor(ui::well) : QColor(ui::control));
            p.drawRoundedRect(QRectF(7,68,16,16),3,3);
            p.setPen(selected ? accent : QColor(ui::muted));
            p.drawText(QRect(7,68,16,16),Qt::AlignCenter,QString::number(index+1));
        }
        f.setPixelSize(12);
        p.setFont(f);
        p.setPen(selected ? accent : QColor(ui::text));
        const int inset=shortcut ? 27 : 6;
        const auto title=p.fontMetrics().elidedText(marker.name,Qt::ElideRight,width()-inset-6);
        const bool wide=p.fontMetrics().horizontalAdvance(title)>width()-2*inset;
        const int left=wide ? inset : 0;
        p.drawText(QRect(left,65,width()-left,21),Qt::AlignVCenter|(wide ? Qt::AlignLeft : Qt::AlignHCenter),title);
        f.setWeight(QFont::Normal);
        f.setPixelSize(10);
        p.setFont(f);
        p.setPen(QColor(clipped ? ui::playhead : ui::muted));
        const QString mode = clipped ? "Trimmed" : marker.end==marker.begin+1 ? "Hold" : marker.loop ? "Loop" : "Once";
        const auto detail = cue.isEmpty()?mode+"  ·  F"+range(marker):cue;
        if (cue.contains("→")) p.setPen(QColor(ui::playhead));
        p.drawText(QRect(4,84,width()-8,18),Qt::AlignCenter,
                   p.fontMetrics().horizontalAdvance(detail)>width()-8 ? range(marker) : detail);
    }
};

PosePanel::PosePanel(Session &session) : s(session) {
    setMinimumWidth(254);
    auto *body = new QVBoxLayout(this);
    body->setContentsMargins(12,9,12,12);
    body->setSpacing(9);
    auto *top = new QHBoxLayout;
    title=label(heading);
    frame=label(emphasis);
    top->addWidget(title);
    top->addStretch();
    top->addWidget(frame);
    body->addLayout(top);
    instances=new QComboBox;
    instances->setAccessibleName("Symbol instance");
    instances->setPlaceholderText("Select a symbol…");
    instances->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    instances->setFocusPolicy(Qt::NoFocus);
    body->addWidget(instances);
    connect(instances,&QComboBox::activated,this,[this](int i) {
        if (i>=0 && chooseRow) chooseRow(instances->itemData(i).toInt());
    });
    auto *source = new QHBoxLayout;
    sourceName=label("color:@accent;font-size:12px;font-weight:600;");
    sourceName->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Preferred);
    source->addWidget(sourceName,1);
    edit=button("Edit source","Edit the shared drawings and frame markers");
    source->addWidget(edit);
    connect(edit,&QPushButton::clicked,this,[this] {
        if (editSource) editSource();
    });
    body->addLayout(source);

    auto *tools = new QHBoxLayout;
    tools->setSpacing(5);
    create=button("+ Marker","Add marker");
    create->setObjectName("accent");
    rename=button("Edit…","Edit selected marker");
    erase=button("Remove","Remove selected marker");
    for (auto *b : {create,rename,erase}) tools->addWidget(b);
    body->addLayout(tools);
    connect(create,&QPushButton::clicked,this,&PosePanel::addMarker);
    connect(rename,&QPushButton::clicked,this,[this]{if (selected>=0) editMarker(selected);});
    connect(erase,&QPushButton::clicked,this,&PosePanel::deleteMarker);

    count=label(heading);
    body->addWidget(count);
    empty=label("background:@bar;border-radius:6px;padding:14px;color:@muted;");
    empty->setWordWrap(true);
    empty->setAlignment(Qt::AlignCenter);
    body->addWidget(empty);
    scroll=new QScrollArea;
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setWidgetResizable(true);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll->setFocusPolicy(Qt::NoFocus);
    scroll->setAccessibleName("Frame markers");
    auto *cards = new QWidget;
    grid=new QGridLayout(cards);
    grid->setAlignment(Qt::AlignTop);
    grid->setSpacing(5);
    grid->setContentsMargins(0,0,0,0);
    for (int i=0; i<2; ++i) grid->setColumnStretch(i,1);
    scroll->setWidget(cards);
    body->addWidget(scroll,1);

    timeControls=new QWidget;
    auto *time = new QVBoxLayout(timeControls);
    time->setContentsMargins(0,0,0,0);
    auto *row = new QHBoxLayout;
    status=label(emphasis);
    status->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Preferred);
    sourceFrame=label(dim);
    row->addWidget(status,1);
    row->addWidget(sourceFrame);
    time->addLayout(row);
    auto *navigation = new QHBoxLayout;
    previous=button("‹","Previous Time key");
    next=button("›","Next Time key");
    for (auto *b : {previous,next}) b->setFixedWidth(34);
    remove=button("Remove pose","Remove the pose at this Time key");
    navigation->addWidget(previous);
    navigation->addWidget(remove,1);
    navigation->addWidget(next);
    time->addLayout(navigation);
    connect(previous,&QPushButton::clicked,this,[this]{jump(-1);});
    connect(next,&QPushButton::clicked,this,[this]{jump(1);});
    connect(remove,&QPushButton::clicked,this,&PosePanel::removeTime);
    body->addWidget(timeControls);
    hint=label(dim);
    hint->setWordWrap(true);
    hint->setMinimumHeight(34);
    body->addWidget(hint);
    sync(false);
}

void PosePanel::sync(bool inSource) {
    const auto &doc=s.project.doc;
    const auto &instance=s.row().instance;
    const auto *symbol=inSource ? nullptr : doc.symbol(instance.source);
    const bool entering=sourceMode!=inSource;
    const int f=inSource ? s.target.frame : s.sourceFrame();
    sourceMode=inSource;
    title->setText(sceneMode ? "SCENE MARKERS" : inSource ? "SOURCE MARKERS" : "SYMBOL TIME");
    frame->setText(QString("Frame %1").arg(f+1));
    instances->setVisible(!inSource);
    edit->setVisible(symbol!=nullptr);
    for (auto *b : {create,rename,erase}) b->setVisible(inSource);
    timeControls->setVisible(symbol!=nullptr);
    if (!inSource) {
        int row=0, current=-1;
        for (int i=0; i<doc.layers.size(); ++i) {
            const auto &layer=doc.layers.at(i);
            if (layer.instance.source.isEmpty() || stackHidden(doc.layers,i)) continue;
            const bool duplicate=std::any_of(doc.layers.cbegin(),doc.layers.cend(),[&](const Layer &other) {
                return layer.id!=other.id && !other.instance.source.isEmpty() && layer.name==other.name;
            });
            const auto name=duplicate ? QString("%1   ·   Row %2").arg(layer.name).arg(i+1) : layer.name;
            if (row==instances->count()) instances->addItem(name,i);
            else {
                if (instances->itemText(row)!=name) instances->setItemText(row,name);
                if (instances->itemData(row).toInt()!=i) instances->setItemData(row,i);
            }
            if (i==s.target.row) current=row;
            ++row;
        }
        while (instances->count()>row) instances->removeItem(row);
        instances->setCurrentIndex(current);
        instances->setEnabled(row>0);
    }

    const auto clip=inSource ? doc : symbol ? symbolDocument(*symbol,doc.symbols) : Document{};
    const bool stale=entering || preview.layers.constData()!=clip.layers.constData() ||
                     preview.size!=clip.size || preview.background!=clip.background ||
                     preview.symbols.constData()!=clip.symbols.constData();
    if (entering || clip.sceneName!=preview.sceneName) {
        selected=-1;
        scroll->verticalScrollBar()->setValue(0);
    }
    preview=clip;
    const bool locked=!inSource && (!s.atSource() || stackLocked(doc.layers,s.target.row));
    const bool within=f>=instance.first() && f<instance.outFrame;
    const bool enabled=inSource || (symbol && !locked && within);
    sourceName->setVisible(inSource || symbol);
    sourceName->setText(sourceName->fontMetrics().elidedText((sceneMode ? "Scene   ·   " : "Source   ·   ")+clip.sceneName,Qt::ElideRight,
                                                            width()-(inSource ? 28 : 136)));
    sourceName->setToolTip(clip.sceneName);
    const auto &markers=clip.markers;
    const auto &keys=instance.time;
    const auto after=keys.upperBound(f);
    const auto current=!within || after==keys.cbegin() ? keys.cend() : std::prev(after);
    if (inSource) {
        if (selected<0 || selected>=markers.size() ||
            f<markers[selected].begin || f>=markers[selected].end) {
            selected=-1;
            for (int i=0; i<markers.size(); ++i) {
                if (f>=markers[i].begin && f<markers[i].end) selected=i;
                if (markers[i].begin==f) break;
            }
        }
        create->setEnabled(markers.size()<MaxMarkers && f<clip.length);
        for (auto *b : {rename,erase}) b->setEnabled(selected>=0);
        hint->setText(f>=clip.length ? "Outside playback. Extend the source or edit the selected marker." :
            sceneMode ? "Click a card to jump or set its preview range. Double-click the ruler to restore the full range." :
            "Click a marker to jump. Changes here leave poses already placed in the scene intact.");
    } else if (symbol) {
        previous->setEnabled(adjacentTime(instance,f,-1)>=0);
        next->setEnabled(adjacentTime(instance,f,1)>=0);
        remove->setEnabled(enabled && current!=keys.cend() && current.key()==f &&
                           (!current->endpoint || f-current->duration+1>=instance.first()));
        const int local=symbolFrame(*symbol,instance,f,doc.fps);
        const auto text=!within ? QString("Outside instance") : current==keys.cend() ? QString("Base playback") :
                        (current.key()==f ? "◆  " : "◇  ")+current->name;
        status->setText(status->fontMetrics().elidedText(text,Qt::ElideRight,std::max(80,width()-130)));
        status->setToolTip(text);
        sourceFrame->setText(local<0 ? "" : QString("Source %1").arg(local+1));
        hint->setText(locked ? "Unlock the symbol layer or its parent group to place a pose." :
            !within ? QString("Place a pose on frames %1–%2 of this instance.")
                      .arg(instance.first()+1).arg(std::min(instance.outFrame,doc.extent())) :
            "Scrub the timeline and click a pose to set its Time key on this instance.");
    } else hint->clear();

    int shown=0;
    for (int i=0; i<markers.size(); ++i) {
        const auto &m=markers[i];
        const bool outside=m.end>clip.length;
        if (!inSource && outside) continue;
        if (shown==tiles.size()) {
            auto *tile=new MarkerTile(preview);
            tiles.append(tile);
            connect(tile->pin,&QPushButton::clicked,this,[this,tile]{pin(tile->index);});
            grid->addWidget(tile,shown/2,shown%2);
            connect(tile,&QAbstractButton::clicked,this,[this,tile]{ applyMarker(tile->index); });
        }
        const bool active=inSource ? selected==i : current!=keys.cend() &&
            current->begin==m.begin && current->end==m.end && current->loop==m.loop && current->name==m.name;
        auto *tile=tiles[shown++];
        tile->bind(i,m,stale,active,outside,inSource);
        const auto pinned=favorites.constFind(instance.source);
        tile->showCue(!inSource && enabled ? cuePreview(instance,m,f,symbol->fps,doc.fps) : QString{},
                      pinned!=favorites.cend() && pinned->contains(m));
        tile->setEnabled(enabled);
        tile->show();
    }
    while (tiles.size()>shown) {
        auto *unused=tiles.takeLast();
        grid->removeWidget(unused);
        unused->hide();
        unused->deleteLater();
    }
    count->setVisible(shown>0);
    count->setText(QString("%1  ·  %2").arg(inSource ? "MARKERS" : "POSES").arg(shown));
    empty->setVisible(!shown);
    if (!shown) {
        if (inSource) empty->setText("Choose a frame and click + Marker. Name one pose or a range such as a blink.");
        else if (!symbol) empty->setText(instances->count() ? "Select a symbol above to time its poses." :
            "Add a symbol from the Symbols menu, or expand a group containing one.");
        else empty->setText(markers.isEmpty() ? "Click Edit source to name a pose or a range of frames." :
            "All markers are outside playback. Edit the source to extend it or change the markers.");
    }
}

void PosePanel::message(const QString &text) {
    if (notice) notice(text);
}

bool PosePanel::commit(Document nextDoc, const QString &text) {
    QString error;
    if (!fitsStorage(nextDoc,error)) { message(error); return false; }
    if (!s.commit(std::move(nextDoc),s.target)) { message("Check marker names and frame ranges."); return false; }
    if (changed) changed(); else sync(sourceMode);
    message(text);
    return true;
}

void PosePanel::addMarker() {
    if (!sourceMode) return message("Open a symbol source to add a marker.");
    editMarker(-1);
}

void PosePanel::editMarker(int index) {
    if (!sourceMode) return;
    if (prepare) prepare();
    auto doc=s.project.doc;
    if (index>=doc.markers.size()) return;
    if (index<0 && doc.markers.size()>=MaxMarkers) return message("Remove a marker first. The source has 256 markers.");
    if (index<0 && s.target.frame>=doc.length) return message("Choose a frame inside playback.");
    const auto value=markerDialog(this,doc,index,s.target.frame,sceneMode);
    if (!value) return;
    if (index<0) {
        index=int(doc.markers.size());
        doc.markers.append(*value);
    } else {
        if (doc.markers.at(index)==*value) return;
        doc.markers[index]=*value;
    }
    if (!commit(std::move(doc),"Saved marker   ·   "+value->name)) return;
    selected=index;
    if (seek && s.target.frame!=value->begin) seek(value->begin);
    else sync(true);
    if (index<tiles.size()) scroll->ensureWidgetVisible(tiles[index]);
}

void PosePanel::deleteMarker() {
    if (!sourceMode || selected<0 || selected>=s.project.doc.markers.size()) return;
    if (prepare) prepare();
    auto doc=s.project.doc;
    const auto name=doc.markers.takeAt(selected).name;
    selected=-1;
    commit(std::move(doc),"Removed marker   ·   "+name);
}

QWidget *PosePanel::favoriteBar() {
    if (pins) return pins;
    pins=new QWidget(this);
    pins->setObjectName("favoritePoses");
    auto *line=new QHBoxLayout(pins);
    line->setContentsMargins(8,2,8,2);
    auto *label=new QLabel("Pinned poses");
    line->addWidget(label);
    for(int i=0;i<4;++i) {
        auto *item=new QPushButton;
        item->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Fixed);
        item->setFixedHeight(30);
        shortcuts.append(item);
        line->addWidget(item,1);
        connect(item,&QPushButton::clicked,this,[this,item]{
            const auto &inst=s.row().instance;
            const auto *source=s.project.doc.symbol(inst.source);
            const int index=item->property("marker").toInt();
            if (!source || item->property("source").toString()!=inst.source || index<0 ||
                index>=source->scene.markers.size() || !favorites.value(inst.source).contains(source->scene.markers[index])) return;
            sync(false);
            applyMarker(index);
        });
    }
    auto *clear=new QPushButton;
    iconButton(clear,Glyph::Close,"Unpin all for this symbol",26);
    connect(clear,&QPushButton::clicked,this,[this]{favorites.remove(s.row().instance.source);pins->hide();sync(false);});
    line->addWidget(clear);
    pins->hide();
    return pins;
}

void PosePanel::pin(int index) {
    const auto &id=s.row().instance.source;
    const auto *source=s.project.doc.symbol(id);
    if (sourceMode || !source || index<0 || index>=source->scene.markers.size()) return;
    auto &list=favorites[id];
    const auto &mark=source->scene.markers[index];
    if (!list.removeOne(mark)) {
        if (list.size()>=4) list.removeFirst();
        list.append(mark);
    }
    sync(false);
    syncFavorites(true);
}
void PosePanel::syncFavorites(bool visible) {
    if (!pins) return;
    const auto &doc=s.project.doc;
    const auto &inst=s.row().instance;
    const auto *src=doc.symbol(inst.source);
    const auto saved=favorites.constFind(inst.source);
    if (!visible || !src || saved==favorites.cend()) {pins->hide();return;}
    int used=0;
    for(const auto &mark:*saved) {
        const auto i=src->scene.markers.indexOf(mark);
        if (i<0 || mark.end>src->scene.length) continue;
        auto *item=shortcuts[used++];
        const auto span=cuePreview(inst,mark,s.target.frame,src->fps,doc.fps);
        item->setProperty("marker",int(i));
        item->setProperty("source",inst.source);
        item->setToolTip(mark.name+" · "+span);
        item->setAccessibleName("Apply "+mark.name+" "+span);
        item->setText(item->fontMetrics().elidedText(mark.name,Qt::ElideRight,64).replace("&","&&")+" · "+span);
        item->setEnabled(s.atSource() && !s.targetLocked() && !span.isEmpty());
        item->show();
    }
    for(int i=used;i<shortcuts.size();++i) shortcuts[i]->hide();
    pins->setVisible(used>0);
}

void PosePanel::applyMarker(int index) {
    if (prepare) prepare();
    if (sourceMode) {
        const auto &markers=std::as_const(s.project.doc.markers);
        if (index<0 || index>=markers.size()) return;
        selected=index;
        const auto marker=markers.at(index);
        if (sceneMode && marker.end<=s.project.doc.length && previewRange)
            previewRange(marker.begin,marker.end-1,marker.loop);
        if (seek) seek(marker.begin);
        return;
    }
    auto doc=s.project.doc;
    if (!s.atSource()) return message(s.blocked());
    if (stackLocked(doc.layers,s.target.row)) return message("Unlock the symbol or its parent group first.");
    auto &instance=doc.layers[s.target.row].instance;
    const auto *symbol=doc.symbol(instance.source);
    if (!symbol || index<0 || index>=symbol->scene.markers.size()) return;
    const auto &m=symbol->scene.markers.at(index);
    const int f=s.target.frame;
    if (m.end>symbol->scene.length) return message("The marker lies outside source playback.");
    if (f<instance.first() || f>=instance.outFrame) return message("Move the playhead inside this instance.");
    if (!placeTime(instance,m,f,symbol->fps,doc.fps)) return message("Move the playhead earlier to fit this action.");
    const auto key=instance.time.constFind(f);
    const auto after=std::next(key);
    const auto stop=std::min(instance.outFrame,f+key->duration);
    const bool interrupted=after!=instance.time.cend() && !after->endpoint && after.key()<stop;
    const int end=interrupted ? after.key() : stop;
    const bool extend=end>doc.length;
    if (!extend && instance.time==s.row().instance.time) return;
    QString text=QString("%1   ·   Frame %2").arg(m.name).arg(f+1);
    if (interrupted) text+=QString("   ·   Next pose takes over at %1").arg(after.key()+1);
    else if (stop<f+key->duration) text+=QString("   ·   Instance ends at %1").arg(stop);
    if (extend) {
        doc.length=end;
        text+=QString("   ·   Extended scene to %1").arg(end);
    }
    commit(std::move(doc),text);
}

void PosePanel::removeTime() {
    if (sourceMode || !s.row().instance.time.contains(s.target.frame)) return;
    if (prepare) prepare();
    auto doc=s.project.doc;
    if (!s.atSource()) return message(s.blocked());
    if (stackLocked(doc.layers,s.target.row)) return message("Unlock the symbol or its parent group first.");
    if (cel::removeTime(doc.layers[s.target.row].instance,s.target.frame)) commit(std::move(doc),"Removed pose");
}

void PosePanel::jump(int direction) {
    if (sourceMode || !seek) return;
    const int target=adjacentTime(s.row().instance,s.target.frame,direction);
    if (target>=0) seek(target);
}
} // namespace cel
