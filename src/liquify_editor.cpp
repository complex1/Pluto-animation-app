#include "liquify_editor.h"
#include <QtWidgets>
#include <algorithm>
#include <array>
#include <cmath>
#include <functional>

namespace cel {
namespace {
using Mode=LiquifyMode;
struct ModeInfo {
    Mode mode;
    const char *id,*label,*hint;
};
constexpr std::array<ModeInfo,6> modes{{
    {Mode::Push,"Push","Push","Drag to move pixels along the stroke. Use a larger brush to bend a broader area."},
    {Mode::Clockwise,"Clockwise","Twirl CW","Hold to turn pixels clockwise. Move the center as you drag to sweep out a curl."},
    {Mode::Counterclockwise,"Counterclockwise","Twirl CCW","Hold to turn pixels counterclockwise. Move the center as you drag to sweep out a curl."},
    {Mode::Pinch,"Pinch","Pinch","Press or drag to pull surrounding pixels toward the center of the brush."},
    {Mode::Expand,"Expand","Expand","Press or drag to spread pixels outward and enlarge a detail."},
    {Mode::Reconstruct,"Reconstruct","Reconstruct","Paint over a change to restore the original shape. Use low intensity for a partial correction."}
}};

void drawMode(QPainter &p,Mode mode,QColor color) {
    p.setPen(QPen(color,1.8,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));
    auto arrow=[&](QPointF a,QPointF b,double length=3.4){
        const QPointF u=(b-a)*(length/QLineF(a,b).length()),v(-u.y(),u.x());
        p.drawLine(a,b);
        p.drawPolyline(QPolygonF{b-u+v,b,b-u-v});
    };
    switch (mode) {
    case Mode::Push:
        for (int x : {-10,-5}) {
            QPainterPath bend(QPointF(x,-10));
            bend.cubicTo(x,-4,x+6,-6,x+6,0);
            bend.cubicTo(x+6,6,x,4,x,10);
            p.drawPath(bend);
        }
        arrow({4,0},{11,0});
        break;
    case Mode::Clockwise:
    case Mode::Counterclockwise: {
        if (mode==Mode::Clockwise) p.scale(-1,1);
        QPainterPath swirl(QPointF(1,-1));
        swirl.cubicTo(-4,-5,-7,5,0,5);
        swirl.cubicTo(10,5,10,-10,0,-10);
        swirl.cubicTo(-12,-10,-15,10,1,10);
        p.drawPath(swirl);
        arrow({1,10},{6,9});
        break;
    }
    case Mode::Pinch:
    case Mode::Expand:
        for (int i=0;i<4;++i) {
            if (mode==Mode::Pinch) arrow({9,9},{3,3},2.9);
            else arrow({3,3},{9,9},2.9);
            p.rotate(90);
        }
        break;
    case Mode::Reconstruct:
        p.drawArc(QRectF(-10,-10,20,20),-48*16,269*16);
        arrow({-9.9,2},{-7,7.5});
        p.drawPolyline(QPolygonF{{-4,0},{-1,3},{5,-3}});
        break;
    }
}

class ModeButton final : public QPushButton {
    const Mode mode;
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const bool selected=isChecked();
        p.setPen(QPen(QColor(selected || hasFocus() ? "#b89afa" : "#404453"),1));
        p.setBrush(QColor(selected ? "#423553" : underMouse() ? "#393e4e" : "#2b2f3b"));
        p.drawRoundedRect(QRectF(rect()).adjusted(.5,.5,-.5,-.5),6,6);
        p.save();
        p.translate(width()*.5,height()*.33);
        drawMode(p,mode,QColor(selected ? "#ddc8ff" : "#b2bccf"));
        p.restore();
        p.setPen(QColor(selected ? "#faf5ff" : "#e0e2ef"));
        p.drawText(rect().adjusted(0,height()/2,0,-3),Qt::AlignCenter,text());
    }
public:
    explicit ModeButton(const ModeInfo &info):QPushButton(info.label),mode(info.mode) {
        setObjectName("liquify"+QString(info.id));
        setAccessibleName(info.label);
        setToolTip(info.hint);
        setCheckable(true);
        setAutoDefault(false);
        setProperty("liquifyMode",true);
        setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Fixed);
        setCursor(Qt::PointingHandCursor);
    }
};

class Preview final : public QWidget {
    LiquifyWarp &warp;
    const PixelSelection &selection;
    QBrush checks;
    QTimer hold;
    QPointF pan,pointer;
    double zoom=1,pressure=1;
    enum class Drag { None, Pan, Mouse, Pen } drag=Drag::None;
    bool hover=false;
    bool painting() const {return drag==Drag::Mouse || drag==Drag::Pen;}
    double scale() const {
        return zoom*std::min((width()-40.)/warp.image().width(),(height()-40.)/warp.image().height());
    }
    QRectF page() const {
        const QSizeF size=QSizeF(warp.image().size())*scale();
        return {pan+QPointF((width()-size.width())*.5,(height()-size.height())*.5),size};
    }
    QPointF position() const {return (pointer-page().topLeft())/scale();}
    void limitPan() {
        const auto size=page().size();
        const double x=(size.width()+width())*.5-48,y=(size.height()+height())*.5-48;
        pan={std::clamp(pan.x(),-x,x),std::clamp(pan.y(),-y,y)};
    }
    void updatePointer() {
        setCursor(drag==Drag::Pan ? Qt::ClosedHandCursor :
                  hover && !original && page().contains(pointer) ? Qt::BlankCursor : Qt::ArrowCursor);
        update();
    }
    void stamp() {
        warp.move(position(),pressure);
        update();
    }
    void startDrag(Drag type,QPointF pt,double force=1.) {
        if (drag!=Drag::None || original) return;
        setFocus(Qt::MouseFocusReason);
        pointer=pt;
        hover=true;
        if (type!=Drag::Pan && !page().contains(pt)) return;
        drag=type;
        if (painting()) {
            pressure=usePressure ? force : 1.;
            warp.begin(position(),settings,pressure);
            if (settings.mode!=Mode::Push) hold.start();
        }
        updatePointer();
    }
    void movePointer(QPointF pt,double force=1.) {
        const auto delta=pt-pointer;
        pointer=pt;
        hover=rect().contains(pt.toPoint());
        if (drag==Drag::Pan) {
            pan+=delta;
            limitPan();
        } else if (painting()) {
            pressure=usePressure ? force : 1.;
            if (!delta.isNull()) {
                stamp();
                // Only repeat a stationary tool after the pointer pauses.
                if (hold.isActive()) hold.start();
            }
        }
        updatePointer();
    }
    void finishDrag(bool cancel=false) {
        hold.stop();
        const bool wasPainting=painting();
        drag=Drag::None;
        if (wasPainting) {
            if (cancel) warp.cancelStroke();
            else warp.end();
            changed();
        }
        updatePointer();
    }
    bool event(QEvent *event) override {
        switch (event->type()) {
        case QEvent::WindowDeactivate:
        case QEvent::Hide:
        case QEvent::FocusOut:
        case QEvent::UngrabMouse:
            if (drag!=Drag::None) finishDrag();
            break;
        default: break;
        }
        return QWidget::event(event);
    }
    void leaveEvent(QEvent *) override {
        hover=false;
        updatePointer();
    }
    void mousePressEvent(QMouseEvent *e) override {
        startDrag(e->button()==Qt::LeftButton ? Drag::Mouse : Drag::Pan,e->position());
    }
    void mouseMoveEvent(QMouseEvent *e) override {
        if (drag!=Drag::Pen) movePointer(e->position());
    }
    void mouseReleaseEvent(QMouseEvent *e) override {
        if (drag!=Drag::Pan && drag!=Drag::Mouse) return;
        movePointer(e->position());
        finishDrag();
    }
    void tabletEvent(QTabletEvent *e) override {
        e->accept(); // Suppress the synthesized mouse stroke on tablet input.
        if (e->type()==QEvent::TabletPress) startDrag(Drag::Pen,e->position(),e->pressure());
        else if (e->type()==QEvent::TabletRelease && drag==Drag::Pen) {
            movePointer(e->position(),pressure);
            finishDrag();
        } else if (drag==Drag::Pen || drag==Drag::None) movePointer(e->position(),e->pressure());
    }
    void keyPressEvent(QKeyEvent *e) override {
        if (e->key()==Qt::Key_Escape && drag!=Drag::None) {finishDrag(true);return;}
        QWidget::keyPressEvent(e);
    }
    void wheelEvent(QWheelEvent *e) override {
        if (drag!=Drag::None) return;
        pointer=e->position();
        const int distance=e->pixelDelta().isNull() ? e->angleDelta().y() : e->pixelDelta().y()*2;
        magnify(std::pow(1.0017,distance),pointer);
    }
    void resizeEvent(QResizeEvent *) override {
        limitPan();
        zoomChanged(scale());
    }
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.fillRect(rect(),QColor("#111319"));
        const auto area=page();
        p.fillRect(area,checks);
        p.setRenderHint(QPainter::SmoothPixmapTransform,scale()<1 || warp.filter()!=LiquifyFilter::Nearest);
        p.drawImage(area,original ? warp.original() : warp.image());
        p.save();
        p.setClipRect(area);
        if (grid) {
            // Keep a readable pitch while anchoring the grid to the artwork.
            const double pitch=scale()*std::exp2(std::ceil(std::log2(32./scale())));
            const auto visible=area.intersected(rect());
            for (auto pen:{QPen(QColor(12,16,32,95),2),QPen(QColor(255,255,255,125),.8)}) {
                p.setPen(pen);
                for (double x=area.left()+pitch;x<visible.right();x+=pitch)
                    p.drawLine(QPointF(x,visible.top()),QPointF(x,visible.bottom()));
                for (double y=area.top()+pitch;y<visible.bottom();y+=pitch)
                    p.drawLine(QPointF(visible.left(),y),QPointF(visible.right(),y));
            }
        }
        if (!selection.mask.isNull()) {
            p.translate(area.topLeft());
            p.scale(scale(),scale());
            selection.paintOverlay(p);
        }
        p.restore();
        if (hover && !original && drag!=Drag::Pan && area.contains(pointer)) {
            const double radius=settings.diameter*.5*scale();
            p.setRenderHint(QPainter::Antialiasing);
            for (auto pen:{QPen(QColor(14,15,27,210),3),QPen(QColor(painting() ? "#78efd7" : "#ffffff"),1.25)}) {
                p.setPen(pen);
                p.drawEllipse(pointer,radius,radius);
                p.drawLine(pointer-QPointF(3,0),pointer+QPointF(3,0));
                p.drawLine(pointer-QPointF(0,3),pointer+QPointF(0,3));
            }
            const auto inner=radius*settings.hardness*.01;
            if (inner>6 && inner<radius-4) {
                p.setPen(QPen(QColor(35,34,50,165),1,Qt::DashLine));
                p.drawEllipse(pointer,inner,inner);
            }
        }
    }
public:
    LiquifySettings settings;
    bool grid=false,original=false,usePressure=true;
    std::function<void()> changed=[]{};
    std::function<void(double)> zoomChanged=[](double){};
    Preview(LiquifyWarp &warp,const PixelSelection &selection):warp(warp),selection(selection) {
        setObjectName("liquifyCanvas");
        setAccessibleName("Liquify artwork preview");
        setMouseTracking(true);
        setFocusPolicy(Qt::StrongFocus);
        setMinimumSize(310,230);
        QPixmap pattern(24,24);
        pattern.fill(QColor("#3a3d48"));
        QPainter p(&pattern);
        p.fillRect(0,0,12,12,QColor("#484c58"));
        p.fillRect(12,12,12,12,QColor("#484c58"));
        p.end();
        checks=QBrush(pattern);
        hold.setInterval(60);
        connect(&hold,&QTimer::timeout,this,[this] {
            if (painting() && hover && page().contains(pointer)) stamp();
        });
    }
    void magnify(double factor,QPointF anchor) {
        if (drag!=Drag::None) return;
        const auto next=std::clamp(zoom*factor,.25,32.);
        pan+=(anchor-page().center())*(1.-next/zoom);
        zoom=next;
        limitPan();
        zoomChanged(scale());
        updatePointer();
    }
    void fit() {
        pan={};zoom=1;
        zoomChanged(scale());
        updatePointer();
    }
    void history(bool back) {
        if (painting()) {finishDrag(true);return;}
        if (back) warp.undo();
        else warp.redo();
        changed();
    }
};

QPushButton *button(QBoxLayout *row,QString id,QString text,QString tip={}) {
    auto *b=new QPushButton(text);
    b->setObjectName("liquify"+id);
    b->setToolTip(tip);
    b->setCursor(Qt::PointingHandCursor);
    b->setAutoDefault(false);
    row->addWidget(b);
    return b;
}
QLabel *label(QBoxLayout *layout,QString text,QString kind={}) {
    auto *caption=new QLabel(text);
    caption->setTextFormat(Qt::PlainText);
    caption->setProperty("kind",kind);
    layout->addWidget(caption);
    return caption;
}
QSpinBox *parameter(QVBoxLayout *layout,Preview *preview,QString id,QString caption,int low,int high,
                    double LiquifySettings::*field,QString tip) {
    auto *row=new QHBoxLayout;
    layout->addLayout(row);
    label(row,caption)->setFixedWidth(68);
    auto *slider=new QSlider(Qt::Horizontal);
    auto *value=new QSpinBox;
    const QString key="liquify"+id;
    slider->setObjectName(key+"Slider");
    value->setObjectName(key);
    slider->setAccessibleName(caption);
    value->setAccessibleName(caption);
    slider->setRange(low,high);
    value->setRange(low,high);
    value->setSuffix(id=="Size" ? " px" : "%");
    value->setButtonSymbols(QSpinBox::NoButtons);
    value->setAlignment(Qt::AlignRight);
    value->setKeyboardTracking(false);
    value->setFixedWidth(73);
    value->setToolTip(tip);
    slider->setToolTip(tip);
    row->addWidget(slider,1);
    row->addWidget(value);
    QObject::connect(slider,&QSlider::valueChanged,value,&QSpinBox::setValue);
    QObject::connect(value,&QSpinBox::valueChanged,slider,&QSlider::setValue);
    QObject::connect(value,&QSpinBox::valueChanged,preview,[preview,field](int n){
        preview->settings.*field=n;
        preview->update();
    });
    slider->setValue(qRound(preview->settings.*field));
    return value;
}

void settingsPanel(QHBoxLayout *body,Preview *preview,LiquifyWarp &warp) {
    auto *scroll=new QScrollArea;
    scroll->setFixedWidth(318);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    body->addWidget(scroll);
    auto *panel=new QWidget;
    panel->setObjectName("liquifySettings");
    scroll->setWidget(panel);
    auto *box=new QVBoxLayout(panel);
    box->setContentsMargins(14,15,14,15);
    box->setSpacing(10);
    label(box,"DEFORMATION","heading");
    auto *options=new QGridLayout;
    options->setSpacing(6);
    box->addLayout(options);
    auto *group=new QButtonGroup(panel);
    auto *help=label(box,modes.front().hint,"help");
    help->setWordWrap(true);
    help->setMinimumHeight(help->fontMetrics().lineSpacing()*3);
    help->setAlignment(Qt::AlignLeft|Qt::AlignTop);
    for (const auto &info:modes) {
        auto *mode=new ModeButton(info);
        const int i=int(info.mode);
        options->addWidget(mode,i/3,i%3);
        group->addButton(mode,i);
        if (i==0) mode->setChecked(true);
    }
    QObject::connect(group,&QButtonGroup::idClicked,preview,[preview,help](int i){
        preview->settings.mode=modes[i].mode;
        help->setText(modes[i].hint);
        preview->setFocus();
    });
    auto divide=[box] {
        auto *rule=new QFrame;
        rule->setFixedHeight(1);
        rule->setStyleSheet("background:#3c404e;");
        box->addWidget(rule);
    };
    divide();
    label(box,"BRUSH","heading");
    auto *diameter=parameter(box,preview,"Size","Size",4,1024,&LiquifySettings::diameter,
                             "Brush diameter in drawing pixels. Use [ or ] to resize.");
    parameter(box,preview,"Intensity","Intensity",0,100,&LiquifySettings::intensity,
              "How much each pass moves the artwork");
    parameter(box,preview,"Hardness","Hardness",0,100,&LiquifySettings::hardness,
              "Raise hardness to extend full strength toward the edge of the brush");
    auto *pressure=new QCheckBox("Pen pressure controls intensity");
    pressure->setObjectName("liquifyPressure");
    pressure->setChecked(preview->usePressure);
    box->addWidget(pressure);
    QObject::connect(pressure,&QCheckBox::toggled,preview,[preview](bool on){preview->usePressure=on;});
    for (int direction:{-1,1}) {
        auto *resize=new QShortcut(direction<0 ? Qt::Key_BracketLeft : Qt::Key_BracketRight,preview);
        QObject::connect(resize,&QShortcut::activated,diameter,[diameter,direction]{
            diameter->setValue(diameter->value()+direction*std::max(1,diameter->value()/10));
        });
    }
    box->addSpacing(2);
    divide();
    label(box,"INTERPOLATION","heading");
    auto *filter=new QComboBox;
    filter->setObjectName("liquifyFilter");
    filter->setAccessibleName("Interpolation");
    filter->addItems({"Nearest neighbor","Bilinear","Bicubic"});
    filter->setCurrentIndex(int(warp.filter()));
    box->addWidget(filter);
    auto *description=label(box,"","help");
    description->setWordWrap(true);
    auto explain=[description](int i) {
        static constexpr const char *text[]={
            "Keeps pixel edges sharp. Try it on pixel art.",
            "Blends neighboring pixels for smooth edges while you work.",
            "Blends a larger neighborhood to preserve fine details. May be slower on large brushes."
        };
        description->setText(text[i]);
    };
    explain(filter->currentIndex());
    QObject::connect(filter,&QComboBox::currentIndexChanged,preview,[&warp,explain,preview](int i){
        if (i<0) return;
        warp.setFilter(LiquifyFilter(i));
        explain(i);
        preview->changed();
    });
    box->addStretch();
}
}

bool editLiquify(QWidget *parent,LiquifyWarp &warp,const PixelSelection &selection,const QString &target) {
    if (!warp.valid() || warp.image().isNull()) return false;
    QDialog dialog(parent);
    dialog.setObjectName("liquifyEditor");
    dialog.setWindowTitle("Liquify");
    dialog.setStyleSheet(R"(
        QDialog#liquifyEditor {background:#191b23;}
        QDialog#liquifyEditor QLabel, QDialog#liquifyEditor QCheckBox {background:transparent;color:#e5e6ef;font-size:12px;}
        QDialog#liquifyEditor QLabel[kind="heading"] {color:#b9c0d3;font-size:11px;font-weight:600;letter-spacing:.8px;}
        QDialog#liquifyEditor QLabel[kind="help"] {color:#abb3c8;}
        QDialog#liquifyEditor QLabel[kind="title"] {color:#f3eefc;font-size:19px;font-weight:600;}
        QDialog#liquifyEditor QLabel[kind="target"] {color:#7de8cc;font-size:13px;font-weight:500;}
        QDialog#liquifyEditor QPushButton {color:#e7e7f2;background:#303441;border:1px solid transparent;
            padding:5px 9px;min-height:17px;border-radius:5px;font-size:12px;}
        QDialog#liquifyEditor QPushButton[liquifyMode="true"] {
            min-height:64px;max-height:64px;padding:0;border:0;}
        QDialog#liquifyEditor QPushButton:hover {background:#404653;}
        QDialog#liquifyEditor QPushButton:disabled {color:#777e93;background:#232732;}
        QDialog#liquifyEditor QPushButton:checked, QDialog#liquifyEditor QPushButton:pressed {
            background:#413359;color:#e5d8ff;border:1px solid #9273c7;}
        QDialog#liquifyEditor QPushButton#liquifyApply:enabled {background:#bda5ff;color:#211a32;font-weight:600;}
        QDialog#liquifyEditor QPushButton#liquifyApply:hover:enabled {background:#cfbfff;}
        QDialog#liquifyEditor QSpinBox,QDialog#liquifyEditor QComboBox {
            color:#efeff8;background:#292d38;border:1px solid #4a5062;border-radius:5px;padding:5px;}
        QDialog#liquifyEditor QScrollArea {background:#21242e;}
        QWidget#liquifySettings {background:#21242e;border:1px solid #373b49;border-radius:8px;}
        QDialog#liquifyEditor QSlider {background:transparent;}
        QDialog#liquifyEditor QScrollBar:vertical {width:8px;background:#1a1c23;}
        QDialog#liquifyEditor QScrollBar::handle:vertical {background:#626777;border-radius:4px;}
    )");
    auto *layout=new QVBoxLayout(&dialog);
    layout->setContentsMargins(15,13,15,13);
    layout->setSpacing(12);
    auto *header=new QHBoxLayout;
    layout->addLayout(header);
    label(header,"Liquify","title");
    header->addSpacing(9);
    auto *subject=label(header,target,"target");
    subject->setToolTip(target);
    subject->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Preferred);
    header->setStretchFactor(subject,1);
    if (!selection.mask.isNull()) label(header,"SELECTION","heading");
    auto *undo=button(header,"Undo","Undo","Undo the last Liquify stroke");
    auto *redo=button(header,"Redo","Redo","Redo a Liquify stroke");
    auto *reset=button(header,"Reset","Reset","Restore all original pixels. You can undo this.");
    auto *body=new QHBoxLayout;
    layout->addLayout(body,1);
    body->setSpacing(12);
    auto *left=new QVBoxLayout;
    body->addLayout(left,1);
    left->setSpacing(9);
    auto *view=new Preview(warp,selection);
    left->addWidget(view,1);
    auto *bar=new QHBoxLayout;
    left->addLayout(bar);
    auto *minus=button(bar,"ZoomOut","−","Zoom out");
    minus->setAccessibleName("Zoom out");
    auto *percent=label(bar,"100%");
    percent->setFixedWidth(59);
    percent->setAlignment(Qt::AlignCenter);
    auto *plus=button(bar,"ZoomIn","+","Zoom in");
    plus->setAccessibleName("Zoom in");
    auto *fit=button(bar,"Fit","Fit","Fit artwork in the preview");
    bar->addStretch();
    auto *grid=button(bar,"Grid","Grid","Show a reference grid");
    grid->setCheckable(true);
    auto *original=button(bar,"Original","Hold for original","Hold to compare with the original artwork");
    settingsPanel(body,view,warp);
    auto *footer=new QHBoxLayout;
    layout->addLayout(footer);
    auto *tips=label(footer,"Scroll to zoom    ·    Right-drag to pan    ·    [  ] to resize the brush","help");
    tips->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Preferred);
    footer->setStretchFactor(tips,1);
    auto *cancel=button(footer,"Cancel","Cancel");
    auto *apply=button(footer,"Apply","Apply","Apply all Liquify strokes as a single edit");
    apply->setMinimumWidth(85);
    view->zoomChanged=[percent](double scale){percent->setText(QString::number(qRound(scale*100))+"%");};
    view->changed=[&warp,view,undo,redo,apply,reset,original]{
        const bool dirty=warp.changed();
        undo->setEnabled(warp.canUndo());
        redo->setEnabled(warp.canRedo());
        reset->setEnabled(warp.canUndo() || dirty);
        apply->setEnabled(dirty);
        original->setEnabled(dirty);
        if (!dirty) view->original=false;
        view->update();
    };
    view->changed();
    QObject::connect(fit,&QPushButton::clicked,view,&Preview::fit);
    QObject::connect(minus,&QPushButton::clicked,view,[view]{view->magnify(.8,view->rect().center());});
    QObject::connect(plus,&QPushButton::clicked,view,[view]{view->magnify(1.25,view->rect().center());});
    QObject::connect(grid,&QPushButton::toggled,view,[view](bool on){view->grid=on;view->update();});
    QObject::connect(original,&QPushButton::pressed,view,[view]{view->original=true;view->update();});
    QObject::connect(original,&QPushButton::released,view,[view]{view->original=false;view->update();});
    QObject::connect(reset,&QPushButton::clicked,view,[&warp,view]{warp.reset();view->changed();});
    QObject::connect(undo,&QPushButton::clicked,view,[view]{view->history(true);});
    QObject::connect(redo,&QPushButton::clicked,view,[view]{view->history(false);});
    QObject::connect(new QShortcut(QKeySequence::Undo,&dialog),&QShortcut::activated,view,[view]{view->history(true);});
    QObject::connect(new QShortcut(QKeySequence::Redo,&dialog),&QShortcut::activated,view,[view]{view->history(false);});
    QObject::connect(cancel,&QPushButton::clicked,&dialog,&QDialog::reject);
    QObject::connect(apply,&QPushButton::clicked,&dialog,&QDialog::accept);
    dialog.resize(QSize(1160,740).boundedTo(dialog.screen()->availableGeometry().size()-QSize(32,60)));
    view->setFocus();
    return dialog.exec()==QDialog::Accepted && warp.changed();
}
}
