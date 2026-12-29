#include "brush_list.h"
#include "brush_pack.h"
#include "model.h"
#include "ui_theme.h"
#include <QtWidgets>
#include <cmath>
#include <numbers>

namespace cel {
bool BrushList::isolatedRun() {
    const auto args=QCoreApplication::arguments();
    return args.contains("--check-project") || args.contains("--self-test");
}

namespace brushpreview {
Stroke pen(const Preset &p,QColor primary,QColor secondary,quint32 serial) {
    Stroke trace;
    trace.width=p.width;
    trace.color=primary;
    trace.color.setAlphaF(primary.alphaF()*p.strength/100.);
    trace.device="pen";
    trace.brush=p.brush;
    trace.secondary=secondary;
    trace.secondary.setAlphaF(secondary.alphaF()*p.strength/100.);
    trace.variant=serial;
    return trace;
}
void trail(Surface &surface,Stroke s,const QPainterPath &path,int samples) {
    const bool dynamic=s.brush.dynamics!=StampDynamics{} ||
        (s.brush.dual.enabled && s.brush.dual.secondary.dynamics!=StampDynamics{});
    quint64 time=0;
    for (int i=0;i<=samples;++i) {
        const double t=double(i)/samples;
        const double pressure=.1+.9*std::pow(std::sin(std::numbers::pi*t),.57);
        // Sweep the stylus inputs at different rates so a change to any
        // one mapping is visible without a physical tablet.
        if (i) time+=dynamic ? qRound(7.+5.*std::cos(4*std::numbers::pi*t)) : 5;
        Sample sample{time,path.pointAtPercent(t),pressure,0,0,{}};
        if (dynamic) {
            sample.tiltX=30.*(1.-std::cos(2*std::numbers::pi*t));
            sample.rotation=180.*(2.*t-1.);
        }
        s.points.append(sample);
    }
    surface.replay(s);
}
// The wet preview crosses actual paint on this surface. The paper color is
// decorative and stays outside of the pigment samples.
void swatches(Surface &surface,QSize area,QColor other) {
    const auto w=area.width(),h=area.height();
    other.setAlpha(255);
    const QColor accent=qGray(other.rgb())>135 ? QColor("#3978c9") : QColor("#f7aa54");
    const auto gouache=defaultBrush(4);
    for (int i=0;i<2;++i) {
        auto ink=i ? accent : other;
        Stroke stripe=pen({gouache,std::clamp(w*.135,6.,100.),100},ink,ink,i);
        QPainterPath path(QPointF(w*(.23+.35*i),.84*h));
        path.lineTo(w*(.34+.35*i),.13*h);
        trail(surface,stripe,path,30);
    }
}
QPixmap thumbnail(const Preset &p) {
    Surface swatch;
    swatch.size={210,33};
    auto s=pen(p,QColor(ui::text),QColor(ui::accent),0);
    s.width=std::clamp(p.width*.45,7.,18.);
    if (p.brush.wetActive()) swatches(swatch,swatch.size,QColor(ui::accent));
    QPainterPath path(QPointF(6,22));
    path.cubicTo(56,-9,135,43,203,9);
    trail(swatch,s,path,70);
    QPixmap tile(swatch.size);
    tile.fill(Qt::transparent);
    QPainter painter(&tile);
    swatch.composite(painter);
    return tile;
}
} // namespace brushpreview

namespace {
constexpr int starWidth=40,gripWidth=36;
QRect starBox(QRect rect) {return {rect.right()+1-starWidth,rect.top(),starWidth,rect.height()};}
QRect gripBox(QRect rect) {return {rect.left(),rect.top(),gripWidth,rect.height()};}
class Delegate final : public QStyledItemDelegate {
    BrushList &list;
public:
    explicit Delegate(BrushList &owner):QStyledItemDelegate(&owner),list(owner) {}
    QSize sizeHint(const QStyleOptionViewItem &,const QModelIndex &) const override {return {180,60};}
    void paint(QPainter *p,const QStyleOptionViewItem &option,const QModelIndex &index) const override {
        const auto bounds=option.rect;
        const bool selected=option.state & QStyle::State_Selected;
        p->save();
        p->setClipRect(bounds);
        p->fillRect(bounds,QColor(selected ? ui::selected : option.state & QStyle::State_MouseOver ? ui::hover : ui::well));
        if (selected) p->fillRect(bounds.adjusted(0,0,3-bounds.width(),0),QColor(ui::accent));
        p->setPen(QColor(ui::bar));
        p->drawLine(bounds.bottomLeft(),bounds.bottomRight());
        const bool filled=index.data(BrushList::Star).toBool();
        const bool showStar=list.editable || filled;
        const bool showGrip=list.editable && list.reorderable;
        const int left=showGrip ? gripWidth : 11,right=showStar ? starWidth : 11;
        const auto label=bounds.adjusted(left,2,-right,-34);
        auto font=option.font;
        font.setPixelSize(12);
        font.setWeight(QFont::Medium);
        p->setFont(font);
        const auto size=QString::number(qRound(index.data(BrushList::Width).toDouble()))+" px";
        const int hintWidth=p->fontMetrics().horizontalAdvance(size)+12;
        const auto name=label.adjusted(0,0,-hintWidth,0);
        const bool custom=index.data(BrushList::Custom).toBool();
        p->setPen(QColor(selected ? ui::onSelected : custom ? ui::accent : ui::text));
        p->drawText(name,Qt::AlignLeft|Qt::AlignVCenter,p->fontMetrics().elidedText(index.data().toString(),Qt::ElideRight,name.width()));
        font.setPixelSize(11);p->setFont(font);
        p->setPen(QColor(selected ? ui::onSelected : ui::muted));
        p->drawText(label,Qt::AlignRight|Qt::AlignVCenter,size);
        const int key=index.data(BrushList::Index).toInt();
        if (!list.previews.contains(key)) list.previews.insert(key,list.render(key));
        p->setRenderHint(QPainter::SmoothPixmapTransform);
        p->drawPixmap(bounds.adjusted(left,23,-right,-4),list.previews.value(key));
        p->setRenderHint(QPainter::Antialiasing);
        if (showGrip) {
            p->setPen(Qt::NoPen);
            p->setBrush(QColor(selected ? ui::onSelected : ui::muted));
            for (int x:{-3,3}) for (int y:{-6,0,6})
                p->drawEllipse(gripBox(bounds).center()+QPoint(x,y),2,2);
        }
        if (!showStar) {p->restore();return;}
        const auto star=starBox(bounds);
        QPolygonF shape;
        for (int i=0;i<10;++i) {
            const double angle=i*std::numbers::pi/5;
            shape<<QPointF(star.center())+QPointF(std::sin(angle),-std::cos(angle))*(i%2 ? 4.7 : 9.5);
        }
        p->setPen(QPen(QColor(filled ? ui::text : selected ? ui::muted : ui::dim),1.25,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));
        p->setBrush(filled ? QBrush(QColor(ui::text)) : QBrush(Qt::NoBrush));
        p->drawPolygon(shape);
        p->restore();
    }
};
QString filePath(const QMimeData *mime) {
    const auto urls=mime->urls();
    if (urls.size()!=1 || !urls.first().isLocalFile()) return {};
    const auto path=urls.first().toLocalFile();
    const auto suffix=QFileInfo(path).suffix().toLower();
    if (suffix!="abr" && suffix!="celbrush" && suffix!="celbrushes") return {};
    return path;
}
}
BrushList::BrushList() {
    setObjectName("brushPresets");
    setAccessibleName("Brush library");
    setItemDelegate(new Delegate(*this));
    setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    setMouseTracking(true);
    setUniformItemSizes(true);
    setDragDropMode(QAbstractItemView::DropOnly);
    setDropIndicatorShown(false);
    setContextMenuPolicy(Qt::CustomContextMenu);
    connect(this,&QWidget::customContextMenuRequested,this,[this](QPoint pos){
        if (auto *item=itemAt(pos); item && editable && menu) menu(item->data(Index).toInt(),viewport()->mapToGlobal(pos));
    });
}
void BrushList::invalidate(int index) {
    previews.remove(index);
    viewport()->update();
}
// Selection changes the active brush in Studio. Defer it until lift so a
// scroll can start over any sample, including an unselected preset or a star.
void BrushList::cancelGesture() {
    intent=Intent::Idle;
    pressed=QPersistentModelIndex();
    setInsertion(-1);
}
void BrushList::moveGesture(QPoint pos) {
    if (!pressed.isValid()) return cancelGesture();
    const QPoint delta=pos-origin;
    if (intent!=Intent::Scroll && intent!=Intent::Reorder) {
        if (QPoint::dotProduct(delta,delta)<=25) return;
        intent=intent==Intent::Grip ? Intent::Reorder : Intent::Scroll;
    }
    auto *scroll=verticalScrollBar();
    if (intent==Intent::Scroll) {
        scroll->setValue(scrollStart-delta.y());
        return;
    }
    if (!viewport()->rect().contains(pos)) return setInsertion(-1);
    if (pos.y()<16 || pos.y()>viewport()->height()-16)
        scroll->setValue(scroll->value()+(pos.y()<16 ? -12 : 12));
    auto *target=itemAt(pos);
    setInsertion(target ? row(target)+int(pos.y()>visualItemRect(target).center().y()) : count());
}
void BrushList::releaseGesture(QPoint pos) {
    moveGesture(pos);
    const auto index=pressed;
    const int slot=insertion;
    const auto action=intent;
    cancelGesture();
    if (!index.isValid() || !viewport()->rect().contains(pos)) return;
    const int source=index.data(Index).toInt();
    if (action==Intent::Reorder && editable && reorderable && reorder && slot>=0 && slot<=count()) {
        if (slot==index.row() || slot==index.row()+1) return;
        const int before=slot<count() ? item(slot)->data(Index).toInt() : item(count()-1)->data(Index).toInt()+1;
        reorder(source,before);
    } else if (indexAt(pos)==index) {
        if (action==Intent::Favorite && editable && favorite) favorite(source);
        else if (action==Intent::Choose) {
            setCurrentRow(index.row());
            if (index.isValid()) emit itemClicked(item(index.row()));
        }
    }
}
bool BrushList::viewportEvent(QEvent *e) {
    const auto type=e->type();
    if (type==QEvent::Hide || type==QEvent::WindowDeactivate || type==QEvent::UngrabMouse ||
        type==QEvent::TabletLeaveProximity || type==QEvent::TouchCancel) cancelGesture();
    const bool stylus=type==QEvent::TabletPress || type==QEvent::TabletMove || type==QEvent::TabletRelease;
    const bool down=type==QEvent::TabletPress || type==QEvent::MouseButtonPress || type==QEvent::MouseButtonDblClick;
    const bool up=type==QEvent::TabletRelease || type==QEvent::MouseButtonRelease;
    if (down || up || type==QEvent::MouseMove || type==QEvent::TabletMove) {
        auto *event=static_cast<QSinglePointEvent *>(e);
        const auto pos=event->position().toPoint();
        if (intent!=Intent::Idle && stylus!=tablet) {e->accept();return true;}
        if (down && event->button()==Qt::LeftButton && itemAt(pos)) {
            cancelGesture();
            tablet=stylus;
            origin=pos;
            pressed=indexAt(pos);
            scrollStart=verticalScrollBar()->value();
            const auto rect=visualRect(pressed);
            intent=editable && starBox(rect).contains(pos) ? Intent::Favorite :
                editable && reorderable && gripBox(rect).contains(pos) ? Intent::Grip : Intent::Choose;
            setFocus(Qt::MouseFocusReason);
            e->accept();
            return true;
        }
        if (intent!=Intent::Idle && !down) {
            e->accept();
            if (up) releaseGesture(pos);
            else moveGesture(pos);
            return true;
        }
    }
    return QListWidget::viewportEvent(e);
}
void BrushList::keyPressEvent(QKeyEvent *e) {
    if (editable && reorderable && reorder && currentItem() && e->modifiers()==Qt::AltModifier &&
        (e->key()==Qt::Key_Up || e->key()==Qt::Key_Down)) {
        const bool down=e->key()==Qt::Key_Down;
        const int neighbor=currentRow()+(down ? 1 : -1);
        if (neighbor>=0 && neighbor<count())
            reorder(currentItem()->data(Index).toInt(),item(neighbor)->data(Index).toInt()+int(down));
        return;
    }
    if (editable && favorite && currentItem() && e->key()==Qt::Key_Space) {
        favorite(currentItem()->data(Index).toInt());
        return;
    }
    QListWidget::keyPressEvent(e);
}
void BrushList::setInsertion(int row) {
    if (insertion!=row) {insertion=row;viewport()->update();}
}
void BrushList::dragEnterEvent(QDragEnterEvent *e) {
    if (importFile && !filePath(e->mimeData()).isEmpty()) e->acceptProposedAction();
}
void BrushList::dragMoveEvent(QDragMoveEvent *e) {
    if (importFile && !filePath(e->mimeData()).isEmpty()) e->acceptProposedAction();
}
void BrushList::dropEvent(QDropEvent *e) {
    if (const auto path=filePath(e->mimeData());importFile && !path.isEmpty()) {
        e->setDropAction(Qt::CopyAction);
        e->accept();
        QTimer::singleShot(0,this,[this,path]{importFile(path);});
    }
}
void BrushList::paintEvent(QPaintEvent *e) {
    QListWidget::paintEvent(e);
    if (count() && (insertion<0 || !pressed.isValid())) return;
    QPainter p(viewport());
    if (!count()) {
        p.setPen(QColor(ui::muted));
        p.drawText(viewport()->rect().adjusted(15,6,-15,-6),Qt::AlignCenter|Qt::TextWordWrap,emptyMessage);
    } else {
        const int y=insertion>=count() ? visualItemRect(item(count()-1)).bottom() : visualItemRect(item(insertion)).top();
        p.fillRect(0,y,viewport()->width(),3,QColor(ui::accent));
    }
}
}
