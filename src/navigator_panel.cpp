#include "pen_value.h"
#include "slider_style.h"
#include "navigator_panel.h"
#include "ui_theme.h"
#include "canvas.h"
#include "navigator_map.h"
#include "workspace_icons.h"
#include "workspace_layout.h"

#include <QBoxLayout>
#include <QLabel>
#include <QMouseEvent>
#include <QSlider>
#include <QSpinBox>
#include <algorithm>
#include <cmath>

namespace cel {
namespace {
constexpr int head=34, rows=100, steps=1000;
QHBoxLayout *row(QVBoxLayout *layout) {
    auto *r=new QHBoxLayout;
    r->setSpacing(3);
    layout->addLayout(r);
    return r;
}

QPushButton *button(QHBoxLayout *r, const QString &id, const QString &hint, Glyph glyph,
                    std::function<void()> click, bool check=false) {
    auto *b=new QPushButton;
    b->setObjectName("nav"+id);
    b->setAccessibleName(hint);
    b->setToolTip(hint);
    b->setIcon(workspaceIcon(glyph));
    b->setIconSize({18,18});
    b->setFixedSize(27,27);
    b->setFocusPolicy(Qt::TabFocus);
    b->setCheckable(check);
    QObject::connect(b,&QPushButton::clicked,b,std::move(click));
    r->addWidget(b);
    return b;
}

QSlider *slider(QHBoxLayout *r,const QString &id,const QString &hint,int min,int max) {
    auto *value=makePropertySlider();
    value->setObjectName("nav"+id);
    value->setAccessibleName(hint);
    value->setToolTip(hint);
    value->setRange(min,max);
    value->setFocusPolicy(Qt::TabFocus);
    r->addWidget(value,1);
    return value;
}

void field(QHBoxLayout *r,QAbstractSpinBox *value,const QString &id,const QString &hint) {
    value->setObjectName("nav"+id);
    value->setKeyboardTracking(false);
    value->setAccessibleName(hint);
    value->setToolTip(hint);
    styleSliderValue(value,72);
    penValue(value,id=="Percent");
    r->addWidget(value);
}

} // namespace

NavigatorPanel::NavigatorPanel(Canvas *surface)
    : QWidget(surface->parentWidget()), canvas(surface), map(new NavigatorMap(this)), controls(new QWidget(this)) {
    hide();
    setObjectName("navigatorPanel");
    setAccessibleName("Navigator");
    setAttribute(Qt::WA_StyledBackground);
    setAttribute(Qt::WA_NoMousePropagation);
    setMouseTracking(true);
    setStyleSheet(ui::style(R"(
        #navigatorPanel {background:@panel;border:1px solid @line;border-radius:9px;}
        #navigatorPanel QWidget#navControls {background:transparent;}
        #navigatorPanel QSlider {background:transparent;}
        #navigatorPanel QPushButton {padding:0;background:transparent;border-radius:5px;}
        #navigatorPanel QPushButton:hover {background:@hover;}
        #navigatorPanel QPushButton:pressed {background:@selected;}
        #navigatorPanel QPushButton:checked {background:@selected;border:1px solid @edge;}
        #navigatorPanel QPushButton:focus {border:1px solid @accent;}
        #navigatorPanel QSpinBox,#navigatorPanel QDoubleSpinBox {
            background:@well;border:1px solid @line;padding:1px;font-size:11px;
        }
        #navigatorPanel QSpinBox:focus,#navigatorPanel QDoubleSpinBox:focus {border-color:@accent;}
    )"));

    auto *header=new QWidget(this);
    header->setObjectName("navHeader");
    header->setStyleSheet("QWidget#navHeader{background:transparent;}");
    auto *title=new QHBoxLayout(header);
    title->setContentsMargins(0,0,0,0);
    title->setSpacing(2);
    auto *grip=new QLabel;
    grip->setPixmap(workspaceIcon(Glyph::Grip,QColor(ui::muted)).pixmap(18,18));
    grip->setAttribute(Qt::WA_TransparentForMouseEvents);
    title->addWidget(grip);
    auto *label=new QLabel("Navigator");
    label->setAttribute(Qt::WA_TransparentForMouseEvents);
    label->setStyleSheet(ui::style("font-weight:600;color:@text;"));
    title->addWidget(label,1);
    header->setCursor(Qt::OpenHandCursor);
    header->setToolTip("Drag to move · Double-click to collapse or expand");
    back=button(title,"Back","Back to view",Glyph::Undo,[this]{restorePrevious();});
    back->setEnabled(false);
    fold=button(title,"Fold","Collapse navigator",Glyph::Up,[this]{toggleFold();});
    button(title,"Close","Hide navigator",Glyph::Close,[this]{if (closeRequested) closeRequested();});

    auto *body=new QVBoxLayout(this);
    body->setSizeConstraint(QLayout::SetNoConstraint);
    body->setContentsMargins(7,3,7,3);
    body->setSpacing(3);
    header->setFixedHeight(28);
    body->addWidget(header);
    body->addWidget(map,1);
    body->addWidget(controls);
    map->setToolTip("Tap to center · Drag to pan · Scroll to zoom · Double-click to fit");
    map->center=[this](QPointF point){canvas->centerOnStage(point);};
    map->zoom=[this](double factor){canvas->setViewScale(canvas->viewScale()*factor);};
    map->fit=[this]{fit();};
    map->dragStarted=[this]{fittingBeforeDrag=canvas->autoFit();};
    map->dragCancelled=[this]{if (fittingBeforeDrag) canvas->setAutoFit(true);};

    controls->setObjectName("navControls");
    auto *layout=new QVBoxLayout(controls);
    layout->setContentsMargins(0,0,0,4);
    layout->setSpacing(3);
    auto *z=row(layout);
    button(z,"Out","Zoom out",Glyph::Minus,[this]{map->zoom(.8);});
    button(z,"In","Zoom in",Glyph::Plus,[this]{map->zoom(1.25);});
    zoom=slider(z,"Zoom","Zoom",0,steps);
    connect(zoom,&QSlider::valueChanged,this,[this](int v){canvas->setViewScale(scaleAt(v));});
    percent=new QDoubleSpinBox;
    percent->setDecimals(2);
    percent->setSuffix("%");
    field(z,percent,"Percent","Zoom percentage");
    connect(percent,&QDoubleSpinBox::valueChanged,this,[this](double v){canvas->setViewScale(v/100);});

    auto *rotation=row(layout);
    button(rotation,"Left","Rotate left 15°",Glyph::Undo,[this]{canvas->rotate(-15);});
    button(rotation,"Right","Rotate right 15°",Glyph::Redo,[this]{canvas->rotate(15);});
    angle=slider(rotation,"Angle","Rotate view",-180,180);
    connect(angle,&QSlider::valueChanged,this,[this](int v){canvas->rotate(v-canvas->viewState().angle);});
    degrees=new QSpinBox;
    degrees->setRange(-180,180);
    degrees->setSuffix("°");
    field(rotation,degrees,"Degrees","View rotation");
    connect(degrees,&QSpinBox::valueChanged,this,[this](int v){angle->setValue(v);});

    percent->installEventFilter(this);
    degrees->installEventFilter(this);
    auto *actions=row(layout);
    actions->setSpacing(2);
    actions->addStretch();
    auto *fitButton=button(actions,"Fit","Tap to fit · Hold to peek · Back restores your view",Glyph::Fit,[]{});
    connect(fitButton,&QPushButton::pressed,this,[this]{
        if (!canvas->acceptsNavigation()) return;
        fit();
        holding.start();
    });
    connect(fitButton,&QPushButton::released,this,[this]{
        if (holding.isValid() && holding.elapsed()>=260) restorePrevious();
        holding.invalidate();
    });
    automatic=button(actions,"Auto","Auto fit · Follow the available space",Glyph::AutoFit,
                     [this]{canvas->setAutoFit(!canvas->autoFit());},true);
    auto *actual=button(actions,"Actual","Actual size · 100%",Glyph::Fit,[this]{canvas->setViewScale(1.);});
    actual->setIcon({});
    actual->setText("1:1");
    actions->addSpacing(4);
    button(actions,"Level","Reset rotation",Glyph::Level,[this]{canvas->rotate(-canvas->viewState().angle);});
    horizontal=button(actions,"FlipX","Flip view horizontally",Glyph::MirrorX,[this]{canvas->flip(true);},true);
    vertical=button(actions,"FlipY","Flip view vertically",Glyph::MirrorY,[this]{canvas->flip(false);},true);
    button(actions,"Reset","Reset view",Glyph::Reset,[this]{canvas->resetView();});
    actions->addStretch();

    canvas->installEventFilter(this);
    repaintTimer.setSingleShot(true);
    connect(&repaintTimer,&QTimer::timeout,this,&NavigatorPanel::renderNow);
}

void NavigatorPanel::forgetView() {
    previous={};
    holding.invalidate();
    back->setEnabled(false);
}

void NavigatorPanel::restorePrevious() {
    if (!previous || !canvas->acceptsNavigation()) return;
    const auto go=std::move(previous);
    forgetView();
    go();
}

void NavigatorPanel::fit() {
    if (!canvas->acceptsNavigation()) return;
    const auto v=canvas->viewState();
    // A view bookmark must never bring back an old selection, fill mode,
    // camera preview or enclosing symbol context.
    previous=[this,pan=v.pan,zoom=v.zoom,angle=v.angle,x=v.mirrorX,y=v.mirrorY,automatic=v.autoFit,basis=v.stageFit]{
        auto view=canvas->viewState();
        view.pan=pan;view.zoom=zoom;view.angle=angle;
        view.mirrorX=x;view.mirrorY=y;
        view.autoFit=automatic;view.stageFit=basis;
        canvas->restoreView(view);
    };
    back->setEnabled(true);
    canvas->fitStage();
}

void NavigatorPanel::restore(const WorkspaceLayout &l) {
    drag=Drag::None;
    position=l.navigatorPosition;
    panelWidth=l.navigatorWidth;
    folded=l.navigatorFolded;
    place();
    sync(true);
}

void NavigatorPanel::store(WorkspaceLayout &l) const {
    l.navigatorPosition=position;
    l.navigatorWidth=panelWidth;
    l.navigatorFolded=folded;
}

QRect NavigatorPanel::area() const {
    return canvas->geometry().adjusted(10,10,-10,-10);
}

void NavigatorPanel::place() {
    const auto bounds=area();
    if (bounds.isEmpty()) return;
    const int w=std::min(panelWidth,bounds.width());
    const int h=folded ? head : std::min(bounds.height(),head+rows+qRound((w-14)*.56));
    map->setVisible(!folded);
    controls->setVisible(!folded);
    fold->setIcon(workspaceIcon(folded ? Glyph::Down : Glyph::Up));
    fold->setToolTip(folded ? "Expand navigator" : "Collapse navigator");
    fold->setAccessibleName(fold->toolTip());
    const int x=bounds.left()+qRound(position.x()*(bounds.width()-w));
    const int y=bounds.top()+qRound(position.y()*(bounds.height()-h));
    setGeometry(x,y,w,h);
}

void NavigatorPanel::toggleFold() {
    folded=!folded;
    place();
    sync(true);
    if (placementChanged) placementChanged();
}

bool NavigatorPanel::eventFilter(QObject *source,QEvent *event) {
    if ((source==percent || source==degrees) &&
        (event->type()==QEvent::ShortcutOverride || event->type()==QEvent::KeyPress)) {
        const auto key=static_cast<QKeyEvent *>(event)->key();
        if (key==Qt::Key_Return || key==Qt::Key_Enter || key==Qt::Key_Escape) {
            if (event->type()==QEvent::KeyPress) {
                auto *box=static_cast<QAbstractSpinBox *>(source);
                if (key==Qt::Key_Escape) {
                    if (source==percent) percent->setValue(percent->value());
                    else degrees->setValue(degrees->value());
                } else box->interpretText();
                canvas->setFocus();
            }
            event->accept();
            return true;
        }
    }
    if (source==canvas && !isHidden() &&
        (event->type()==QEvent::Move || event->type()==QEvent::Resize || event->type()==QEvent::Show))
        place();
    return false;
}

void NavigatorPanel::showEvent(QShowEvent *e) {
    QWidget::showEvent(e);
    place();
    raise();
    sync(true);
}

void NavigatorPanel::hideEvent(QHideEvent *e) {
    if (holding.isValid()) restorePrevious();
    repaintTimer.stop();
    drag=Drag::None;
    QWidget::hideEvent(e);
}

void NavigatorPanel::paintEvent(QPaintEvent *e) {
    QWidget::paintEvent(e);
    if (folded) return;
    QPainter p(this);
    p.setPen(QPen(QColor(ui::dim),1.4));
    for (int d:{5,9}) {
        p.drawLine(5,height()-5-d,5+d,height()-5);
        p.drawLine(width()-5,height()-5-d,width()-5-d,height()-5);
    }
}

NavigatorPanel::Drag NavigatorPanel::hit(QPoint point) const {
    if (point.y()<head) return Drag::Move;
    if (folded || point.y()<height()-23) return Drag::None;
    if (point.x()<18) return Drag::Left;
    if (point.x()>width()-18) return Drag::Right;
    return Drag::None;
}

void NavigatorPanel::mousePressEvent(QMouseEvent *e) {
    if (e->button()!=Qt::LeftButton) return;
    drag=hit(e->pos());
    if (drag==Drag::None) return;
    startPointer=e->globalPosition().toPoint();
    startBox=geometry();
    startPosition=position;
    startWidth=panelWidth;
    if (drag==Drag::Move) setCursor(Qt::ClosedHandCursor);
    e->accept();
}

void NavigatorPanel::moveGrip(QPoint point) {
    const auto delta=point-startPointer;
    const auto bounds=area();
    auto origin=startBox.topLeft();
    if (drag==Drag::Move) origin+=delta;
    else {
        const bool left=drag==Drag::Left;
        const int space=left ? startBox.right()-bounds.left()+1 : bounds.right()-startBox.left()+1;
        panelWidth=std::clamp(startBox.width()+(left ? -delta.x() : delta.x()),248,std::clamp(space,248,380));
        if (left) origin.setX(startBox.right()-panelWidth+1);
        resize(panelWidth,std::min(bounds.height(),head+rows+qRound((panelWidth-14)*.56)));
    }
    const auto fraction=[](int offset,int range){return std::clamp(double(offset)/std::max(1,range),0.,1.);};
    position={fraction(origin.x()-bounds.left(),bounds.width()-width()),
              fraction(origin.y()-bounds.top(),bounds.height()-height())};
    place();
}

void NavigatorPanel::mouseMoveEvent(QMouseEvent *e) {
    if (drag!=Drag::None) moveGrip(e->globalPosition().toPoint());
    else {
        switch (hit(e->pos())) {
        case Drag::Move: setCursor(Qt::OpenHandCursor);break;
        case Drag::Left: setCursor(Qt::SizeBDiagCursor);break;
        case Drag::Right: setCursor(Qt::SizeFDiagCursor);break;
        case Drag::None: unsetCursor();break;
        }
    }
}

void NavigatorPanel::mouseReleaseEvent(QMouseEvent *e) {
    if (drag==Drag::None || e->button()!=Qt::LeftButton) return;
    moveGrip(e->globalPosition().toPoint());
    drag=Drag::None;
    unsetCursor();
    if (startWidth!=panelWidth) sync(true);
    if (placementChanged) placementChanged();
}

void NavigatorPanel::mouseDoubleClickEvent(QMouseEvent *e) {
    if (e->button()==Qt::LeftButton && hit(e->pos())==Drag::Move) toggleFold();
}

bool NavigatorPanel::cancel() {
    if (!isVisible()) return false;
    if (drag==Drag::None) return map->cancel();
    drag=Drag::None;
    position=startPosition;
    panelWidth=startWidth;
    unsetCursor();
    place();
    return true;
}

double NavigatorPanel::scaleAt(int v) const {
    const auto [low,high]=canvas->scaleRange();
    return low*std::pow(high/low,double(v)/steps);
}

int NavigatorPanel::sliderAt(double value) const {
    const auto [low,high]=canvas->scaleRange();
    return qRound(steps*std::log(value/low)/std::log(high/low));
}

void NavigatorPanel::sync(bool artworkChanged) {
    if (!isVisible() || folded) return;
    const bool enabled=canvas->acceptsNavigation();
    map->setView(canvas->navigationSize(),canvas->size(),canvas->sceneTransform(),enabled);
    controls->setEnabled(enabled);
    back->setEnabled(enabled && bool(previous));
    const bool allowTyping=!canvas->editingShape() && !canvas->polygonActive();
    degrees->setEnabled(allowTyping);
    percent->setEnabled(allowTyping);
    const QSignalBlocker a(angle),z(zoom),d(degrees),p(percent);
    const auto view=canvas->viewState();
    const double scale=canvas->viewScale();
    const bool output=canvas->fitOutput();
    const int turn=output ? 0 : int(std::remainder(view.angle,360.));
    angle->setValue(turn);
    degrees->setValue(turn);
    zoom->setValue(sliderAt(scale));
    const auto [min,max]=canvas->scaleRange();
    percent->setRange(std::min(scale,min)*100,std::max(scale,max)*100);
    percent->setValue(scale*100);
    automatic->setChecked(output || canvas->autoFit());
    horizontal->setChecked(!output && view.mirrorX);
    vertical->setChecked(!output && view.mirrorY);
    // Transform changes move the viewport immediately. Only new artwork
    // needs compositing, and fast input can share one pending preview.
    if (artworkChanged) queuePreview();
}

void NavigatorPanel::queuePreview() {
    if (isVisible() && !folded && !repaintTimer.isActive())
        repaintTimer.start(canvas->playing || canvas->tracing ? 75 : 32);
}

void NavigatorPanel::renderNow() {
    repaintTimer.stop();
    if (!isVisible() || folded) return;
    layout()->activate();
    const QSize pixels=(map->imageRect().size()*devicePixelRatioF()).toSize()
        .boundedTo({900,900}).expandedTo({1,1});
    map->setImage(canvas->navigatorPreview(pixels));
}

} // namespace cel
