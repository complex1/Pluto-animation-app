#include "pen_text.h"
#include "layers.h"
#include "key_intent.h"
#include "composite.h"
#include "layer_move.h"
#include "layer_bake.h"
#include "group_transform.h"
#include "workspace_icons.h"
#include "direct_slider.h"
#include "pen_value.h"
#include <QSpinBox>
#include <QButtonGroup>
#include <QCheckBox>

#include <QHeaderView>
#include <QApplication>
#include <QTabletEvent>
#include <QKeyEvent>
#include <QLineEdit>
#include <QScrollBar>
#include <QTimer>
#include <QLabel>
#include <QMenu>
#include <QMessageBox>
#include <QPushButton>
#include <QProgressDialog>
#include <QElapsedTimer>
#include <QSlider>
#include <QTreeWidget>
#include <QWidgetAction>
#include <QVBoxLayout>
#include <algorithm>

namespace cel {
namespace {
template<class Item> bool writeOpacity(Item &item,int frame,int percent) {
    auto &track=item.motion.tracks[Opacity];
    if (track.keys.isEmpty()) {
        if (item.opacity==percent/100. && track.base==100.) return false;
        track.base=100.;
        item.opacity=percent/100.;
        return true;
    }
    if (item.opacity*item.motion.value(Opacity,frame)==percent) return false;
    normalizeOpacity(item);
    return item.motion.setValue(Opacity,frame,percent,true,false);
}

QIcon stateIcon(bool lock, bool on) {
    QPixmap icon(44, 44);
    icon.setDevicePixelRatio(2);
    icon.fill(Qt::transparent);
    QPainter p(&icon);
    p.setRenderHint(QPainter::Antialiasing);
    p.translate(3, 3);
    p.setPen(QPen(on ? QColor(lock ? ui::accent : ui::text) : QColor(ui::dim), 1.4));
    if (lock) {
        p.drawArc(QRectF(on ? 5 : 8, 2, 6, 9), 0, 180 * 16);
        p.drawRoundedRect(QRectF(3.5, 6.5, 9, 7), 1, 1);
    } else {
        p.drawEllipse(QRectF(1.5, 4, 13, 8));
        p.setBrush(p.pen().color());
        p.drawEllipse(QPointF(8, 8), 1.5, 1.5);
        if (!on) p.drawLine(2, 14, 14, 2);
    }
    return QIcon(icon);
}

QIcon transformIcon() {
    QPixmap icon(72,44);
    icon.setDevicePixelRatio(2);
    icon.fill(QColor(ui::control));
    QPainter p(&icon);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(QPen(QColor(ui::muted),1.5));
    p.drawEllipse(QPointF(18,11),5,5);
    p.drawLine(18,2,18,20);
    p.drawLine(9,11,27,11);
    return QIcon(icon);
}

QIcon cameraIcon() {
    QPixmap icon(72,44);
    icon.setDevicePixelRatio(2);
    icon.fill(QColor(ui::control));
    QPainter p(&icon);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(QPen(QColor(ui::text),1.35));
    p.drawRoundedRect(QRectF(7,4,22,14),2,2);
    p.drawEllipse(QPointF(18,11),4,4);
    p.drawLine(24,7,26,7);
    return QIcon(icon);
}

QIcon linkedThumbnail(const Symbol &source,int frame,const QVector<Symbol> &library) {
    QPixmap image(72,44);
    image.fill(QColor(ui::bar));
    if (frame>=0) {
        QPainter p(&image);
        p.setRenderHint(QPainter::SmoothPixmapTransform);
        const auto fit=QSizeF(source.size).scaled(image.size(),Qt::KeepAspectRatio);
        p.translate((image.width()-fit.width())/2,(image.height()-fit.height())/2);
        p.scale(fit.width()/source.size.width(),fit.height()/source.size.height());
        symbolDocument(source,library).render(p,frame);
    }
    image.setDevicePixelRatio(2);
    return QIcon(image);
}

QIcon graphicThumbnail(const Layer &row,int frame) {
    QPixmap icon(72,44);
    icon.fill(QColor(ui::bar));
    QPainter painter(&icon);
    // Sample an animated path once for both its bounds and its ink.
    const auto shape=row.vectorArt ? row.vectorAt(frame) : VectorArt{};
    const QRectF bounds=row.title ? row.title->box : vectorBounds(shape);
    const double scale=std::min(64./std::max(1.,bounds.width()),36./std::max(1.,bounds.height()));
    painter.translate(36,22);
    painter.scale(scale,scale);
    painter.translate(-bounds.center());
    if (row.title) drawTitle(painter,*row.title);
    else drawVector(painter,shape);
    painter.end();
    icon.setDevicePixelRatio(2);
    return QIcon(icon);
}

template<class Key,class Render>
void cachedThumbnail(QTreeWidgetItem *item,QCache<Key,QIcon> &cache,Key key,Render render) {
    item->setData(0,Qt::UserRole,QVariant());
    if (const auto *icon=cache.object(key)) {
        if (item->icon(0).cacheKey()!=icon->cacheKey()) item->setIcon(0,*icon);
    } else {
        const auto fresh=render();
        item->setIcon(0,fresh);
        cache.insert(key,new QIcon(fresh));
    }
}

QIcon folderIcon() {
    QPixmap icon(72, 44);
    icon.setDevicePixelRatio(2);
    icon.fill(Qt::transparent);
    QPainter p(&icon);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(ui::dim));
    p.drawRoundedRect(QRectF(7, 3, 10, 9), 2, 2);
    p.drawRoundedRect(QRectF(7, 5, 22, 13), 2, 2);
    p.setBrush(QColor(ui::muted));
    p.drawRoundedRect(QRectF(7, 8, 22, 11), 2, 2);
    return QIcon(icon);
}

// A held pose and its copy share QImage storage until a tile is painted.
// Use the image keys so a stroke also invalidates its thumbnail before save.
void thumbnail(QTreeWidgetItem *item,const Document &doc,const Drawing *pose,const Artwork *child,
               int frame,quint64 revision) {
    const auto size=doc.size;
    size_t key = qHash(size);
    auto include = [&](const Artwork &art) {
        key = qHashMulti(key, art.opacity, art.visible, art.stack.depth, art.stack.group,
                         art.stack.blend, art.stack.mask, art.stack.clipped);
        for (auto it = art.pixels.tiles.cbegin(); it != art.pixels.tiles.cend(); ++it)
            key = qHashMulti(key, it.key(), it.value().cacheKey());
    };
    const bool sample=!child && needsArtworkSampling(pose);
    if (sample) key=qHashMulti(key,revision,pose->id,frame);
    if (child) include(*child);
    else if (pose) for (const auto &art : pose->artwork) include(art);
    if (item->data(0, Qt::UserRole).toULongLong() == key) return;
    item->setData(0, Qt::UserRole, qulonglong(key));
    QPixmap image(72, 44);
    image.fill(QColor(ui::control));
    QPainter p(&image);
    for (int y = 0; y < image.height(); y += 8)
        for (int x = y % 16; x < image.width(); x += 16)
            p.fillRect(x, y, 8, 8, QColor(ui::line));
    const auto fit = QSizeF(size).scaled(image.size(), Qt::KeepAspectRatio);
    p.translate((image.width() - fit.width()) / 2, (image.height() - fit.height()) / 2);
    p.scale(fit.width() / size.width(), fit.height() / size.height());
    if (child) child->pixels.composite(p);
    else if (sample) sampledDrawing(doc,*pose,frame).composite(p);
    else if (pose) pose->composite(p);
    p.end();
    image.setDevicePixelRatio(2);
    item->setIcon(0, QIcon(image));
}
}

// The document owns the hierarchy. Never let the generic tree move or
// delete its own items before the complete stack operation is validated.
class LayerTree final : public QTreeWidget {
    using Drop=layerops::DropPosition;
    std::optional<QPoint> anchor;
    QPoint cursor;
    bool moving=false,allowed=false;
    QTreeWidgetItem *target=nullptr;
    Drop position=Drop::Before;
    QTimer scroll;
    int step=0;
    int hoveredChain=0;
    QPersistentModelIndex pressed;
    QPoint origin;
    int scrollStart=0;
    bool scrolling=false,tablet=false;
    void hoverChain(int id) {
        if (hoveredChain==id) return;
        hoveredChain=id;
        viewport()->update();
    }
    void aim(QPoint at) {
        cursor=at;
        target=itemAt(at);
        step=at.y()<16 ? -1 : at.y()>viewport()->height()-16 ? 1 : 0;
        if (!step) scroll.stop();
        else if (!scroll.isActive()) scroll.start();
        if (target) {
            const auto rect=visualItemRect(target);
            const bool group=target->childIndicatorPolicy()==QTreeWidgetItem::ShowIndicator;
            position=group && std::abs(at.y()-rect.center().y())<=rect.height()/4 ? Drop::Inside :
                     at.y()<rect.center().y()? Drop::Before:Drop::After;
        }
        allowed=target && relocate(target,position,false);
        viewport()->setCursor(allowed ? Qt::ClosedHandCursor : Qt::ForbiddenCursor);
        viewport()->update();
    }
    bool viewportEvent(QEvent *e) override {
        if (e->type()==QEvent::Leave || e->type()==QEvent::Hide) hoverChain(0);
        if (e->type()==QEvent::WindowDeactivate || e->type()==QEvent::Hide ||
            e->type()==QEvent::UngrabMouse) cancelMove();
        if (marking) {
            const auto type=e->type();
            const bool pen=type==QEvent::TabletPress || type==QEvent::TabletMove || type==QEvent::TabletRelease;
            const bool down=type==QEvent::MouseButtonPress || type==QEvent::MouseButtonDblClick || type==QEvent::TabletPress;
            const bool up=type==QEvent::MouseButtonRelease || type==QEvent::TabletRelease;
            if (type==QEvent::TouchCancel || type==QEvent::TabletLeaveProximity) cancelMove();
            if (pen || down || up || type==QEvent::MouseMove) {
                auto *pointer=static_cast<QSinglePointEvent *>(e);
                const auto pos=pointer->position().toPoint();
                if (pressed.isValid() && pen!=tablet) {e->accept();return true;}
                if (down && pointer->button()==Qt::LeftButton) {
                    origin=pos;
                    pressed=indexAt(pos);
                    tablet=pen;
                    scrolling=false;
                    scrollStart=verticalScrollBar()->value();
                } else if (pressed.isValid() && !down) {
                    const auto delta=pos-origin;
                    scrolling|=QPoint::dotProduct(delta,delta)>25;
                    if (scrolling) verticalScrollBar()->setValue(scrollStart-delta.y());
                    if (up) {
                        const auto index=pressed;
                        pressed=QPersistentModelIndex();
                        if (!scrolling && indexAt(pos)==index) {
                            auto *item=itemFromIndex(index);
                            if (index.column()==0 && pos.x()<visualItemRect(item).left() && item->childCount())
                                item->setExpanded(!item->isExpanded());
                            else mark(item,index.column());
                        }
                    }
                } else if (!down && !up && !pointer->buttons()) return QTreeWidget::viewportEvent(e);
                e->accept();
                return true;
            }
        }
        return QTreeWidget::viewportEvent(e);
    }
    void mousePressEvent(QMouseEvent *e) override {
        cancelMove();
        QTreeWidget::mousePressEvent(e);
        auto *item=itemAt(e->pos());
        if (item && e->button()==Qt::LeftButton && !e->modifiers() && columnAt(e->pos().x())==0 &&
            visualItemRect(item).contains(e->pos()) && item->isSelected()) anchor=e->pos();
    }
    void mouseMoveEvent(QMouseEvent *e) override {
        const auto *under=e->buttons()==Qt::NoButton ? itemAt(e->pos()) : nullptr;
        hoverChain(under ? std::abs(under->data(0,Qt::UserRole+3).toInt()) : 0);
        if (!anchor || !(e->buttons() & Qt::LeftButton)) return QTreeWidget::mouseMoveEvent(e);
        if (moving || (e->pos()-*anchor).manhattanLength()>=QApplication::startDragDistance()) {
            moving=true;
            aim(e->pos());
        }
    }
    void mouseReleaseEvent(QMouseEvent *e) override {
        anchor.reset();
        if (!moving || e->button()!=Qt::LeftButton) return QTreeWidget::mouseReleaseEvent(e);
        aim(e->pos());
        auto *dest=allowed?target:nullptr;
        const auto where=position;
        cancelMove();
        {
            QSignalBlocker block(this);
            const auto marked=selectedItems();
            QTreeWidget::mouseReleaseEvent(e);
            clearSelection();
            for (auto *item:marked) item->setSelected(true);
        }
        if (dest) relocate(dest,where,true);
    }
    void paintEvent(QPaintEvent *e) override {
        QTreeWidget::paintEvent(e);
        if (hoveredChain && !moving) {
            QPainter pen(viewport());
            const QColor tint(ui::accent);
            for (QTreeWidgetItemIterator it(this,QTreeWidgetItemIterator::NotHidden);*it;++it) {
                const int role=(*it)->data(0,Qt::UserRole+3).toInt();
                if (std::abs(role)!=hoveredChain) continue;
                const auto rect=visualItemRect(*it);
                if (!rect.intersects(e->rect())) continue;
                pen.fillRect(rect,ui::alpha(tint,role>0?56:26));
                pen.fillRect(QRect(rect.left(),rect.top(),role>0?5:2,rect.height()),tint);
            }
        }
        if (!moving || !target || !allowed) return;
        auto rect=visualItemRect(target);
        QPainter p(viewport());
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(QPen(QColor(ui::accent),2));
        if (position==Drop::Inside) {
            p.setBrush(QColor(98,220,194,54));
            p.drawRoundedRect(rect.adjusted(1,1,-2,-2),4,4);
        } else {
            if (position==Drop::After && target->isExpanded() && target->childCount()) {
                auto *last=target;
                while (last->isExpanded() && last->childCount()) last=last->child(last->childCount()-1);
                rect.setBottom(visualItemRect(last).bottom());
            }
            const int y=position==Drop::Before ? rect.top()+1 : rect.bottom()-1;
            p.drawLine(rect.left()+3,y,viewport()->width()-2,y);
            p.drawEllipse(QPoint(rect.left(),y),2,2);
        }
    }
public:
    bool marking=false;
    std::function<void(QTreeWidgetItem *,int)> mark;
    std::function<bool(QTreeWidgetItem *,Drop,bool)> relocate;
    LayerTree() {
        setMouseTracking(true);
        scroll.setInterval(65);
        connect(&scroll,&QTimer::timeout,this,[this] {
            auto *bar=verticalScrollBar();
            bar->setValue(bar->value()+step);
            aim(cursor);
        });
    }
    bool cancelMove() {
        pressed=QPersistentModelIndex();
        anchor.reset();
        if (!moving) return false;
        scroll.stop();
        moving=false;
        target=nullptr;
        viewport()->unsetCursor();
        viewport()->update();
        return true;
    }
};

Layers::Layers(Session &session) : s(session) {
    auto *column = new QVBoxLayout(this);
    column->setContentsMargins(0, 0, 0, 0);
    column->setSpacing(5);
    auto *tabs = new QHBoxLayout;
    tabs->setSpacing(2);
    column->addLayout(tabs);
    auto chip=[tabs](QString id,QString caption) {
        auto *button=new QPushButton(caption);
        button->setObjectName(id);
        button->setStyleSheet("QPushButton{padding:0 3px;font-size:12px;}");
        button->setFixedSize(51,32);
        tabs->addWidget(button);
        return button;
    };
    selectLayers=chip("layerSelect","Select");
    selectLayers->setAccessibleName("Select multiple layers");
    selectionCount=new QLabel;
    selectionCount->setObjectName("layerSelectionCount");
    selectionCount->setAlignment(Qt::AlignCenter);
    selectionCount->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Fixed);
    tabs->addWidget(selectionCount,1);
    clearMarks=chip("layerSelectClear","Clear");
    doneMarks=chip("layerSelectDone","Done");
    for (auto *b:{clearMarks,doneMarks}) b->hide();
    selectionCount->hide();
    connect(selectLayers,&QPushButton::clicked,this,[this]{
        if (!canChange()) return;
        cancel();
        selectMode(true);
        if (list->selectedItems().size()==1) list->clearSelection();
        updateActions();
    });
    connect(clearMarks,&QPushButton::clicked,this,[this]{
        cancel();
        list->clearSelection();
        updateActions();
    });
    connect(doneMarks,&QPushButton::clicked,this,[this]{
        cancel();
        selectMode(false);
        sync();
    });
    auto *scope=new QButtonGroup(this);
    rowsTab = new QPushButton("Timeline");
    artworkTab = new QPushButton("Artwork");
    rowsTab->setObjectName("layerTimeline");
    artworkTab->setObjectName("layerArtwork");
    rowsTab->setToolTip("Animation layers for the whole scene");
    artworkTab->setToolTip("Artwork layers in the current drawing");
    for (auto *tab : {rowsTab, artworkTab}) {
        tab->setCheckable(true);
        scope->addButton(tab);
        tab->setCursor(Qt::PointingHandCursor);
        tab->setFocusPolicy(Qt::TabFocus);
        tab->setFixedHeight(26);
        tab->setStyleSheet(ui::style(R"(
            QPushButton{min-height:24px;padding:0 4px;color:@muted;background:@bg;border-radius:4px;}
            QPushButton:hover{background:@hover;color:@text;}
            QPushButton:checked{background:@selected;color:@onSelected;border-color:@edge;}
            QPushButton:disabled{color:@dim;}
            QPushButton:focus{border-color:@accent;}
        )"));
        tabs->addWidget(tab,1);
    }
    rowsTab->setChecked(true);
    connect(artworkTab, &QPushButton::toggled, this, [this](bool checked) {
        if (!canChange()) {
            const QSignalBlocker block(artworkTab);
            (children ? artworkTab : rowsTab)->setChecked(true);
            return;
        }
        cancel();
        children = checked;
        s.artworkScope=children;
        const QSignalBlocker guard(search);
        search->clear();
        list->clearSelection();
        sync();
        if (scopeChanged) scopeChanged();
    });

    searchButton=new QPushButton;
    searchButton->setObjectName("layerFind");
    iconButton(searchButton,Glyph::Search,"Find layers",26);
    searchButton->setCheckable(true);
    tabs->addWidget(searchButton);

    selectionTools=new QWidget;
    auto *shortcuts=new QHBoxLayout(selectionTools);
    shortcuts->setContentsMargins(0,0,0,0);
    shortcuts->setSpacing(3);
    auto contextButton=[shortcuts](QString name,QString label,QString hint) {
        auto *b=new QPushButton(label);
        b->setObjectName(name);
        b->setToolTip(hint);
        b->setCursor(Qt::PointingHandCursor);
        b->setFixedHeight(24);
        b->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Fixed);
        b->setStyleSheet("QPushButton{font-size:11px;padding:0 2px;}");
        shortcuts->addWidget(b,1);
        return b;
    };
    trackPreview=contextButton("artworkHold","","Preview separate artwork tracks");
    groupPreview=contextButton("groupPreview","Group…","Nest siblings together in the layer stack");
    parentPreview=contextButton("parentPreview","Parent…","Inherit movement without restacking layers");
    connect(trackPreview,&QPushButton::clicked,this,[this]{showSelectionPlan(true);});
    connect(groupPreview,&QPushButton::clicked,this,[this]{showSelectionPlan(false);});
    connect(parentPreview,&QPushButton::clicked,this,[this]{if (hierarchy) hierarchy(false);});
    column->addWidget(selectionTools);
    selectionTools->hide();

    auto *fields=new QGridLayout;
    fields->setVerticalSpacing(5);
    fields->setHorizontalSpacing(8);
    fields->setColumnMinimumWidth(0,54);
    fields->setColumnStretch(1,1);
    column->addLayout(fields);
    auto field=[fields](int row,QString text,QWidget *buddy) {
        auto *label=new QLabel(text);
        label->setBuddy(buddy);
        label->setStyleSheet(ui::style("color:@muted;"));
        fields->addWidget(label,row,0);
    };

    search=new QLineEdit;
    penText(search);
    search->setObjectName("layerSearch");
    search->setAccessibleName("Find layers");
    search->setToolTip("Filter by layer name. Return selects the first match. Escape clears the filter.");
    search->setClearButtonEnabled(true);
    search->hide();
    connect(searchButton,&QPushButton::toggled,this,[this](bool open) {
        search->setVisible(open);
        if (open) {
            search->setFocus(Qt::ShortcutFocusReason);
            search->selectAll();
        } else search->clear();
    });
    search->installEventFilter(this);
    column->addWidget(search);
    connect(search,&QLineEdit::textChanged,this,[this] {
        cancel();
        if (!search->text().isEmpty() && search->isHidden()) searchButton->setChecked(true);
        filter();
        updateActions();
    });
    connect(search,&QLineEdit::returnPressed,this,[this] {
        for (auto *item:nodes) {
            if (item->isHidden() || !item->data(0,Qt::UserRole+1).toString()
                .contains(search->text().trimmed(),Qt::CaseInsensitive)) continue;
            if (list->marking) markLayer(item,0);
            else {
                list->setCurrentItem(item,0,QItemSelectionModel::ClearAndSelect|QItemSelectionModel::Rows);
                choose(item,0);
            }
            search->clearFocus();
            return;
        }
    });

    list = new LayerTree;
    list->mark=[this](auto *item,int column){markLayer(item,column);};
    list->setObjectName("layerTree");
    list->relocate=[this](auto *item,auto where,bool apply){return moveLayers(item,where,apply);};
    list->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(list,&QTreeWidget::customContextMenuRequested,this,&Layers::contextMenu);
    rename=new QLineEdit(list->viewport());
    penText(rename);
    rename->setObjectName("layerRename");
    rename->setAccessibleName("Rename layer");
    rename->hide();
    rename->installEventFilter(this);
    connect(rename,&QLineEdit::editingFinished,this,&Layers::finishRename);
    connect(list->verticalScrollBar(),&QScrollBar::valueChanged,this,[this] {
        if (!rename->isHidden()) cancel();
    });
    list->setAccessibleName("Layers");
    list->setHeaderHidden(true);
    list->setColumnCount(3);
    list->setExpandsOnDoubleClick(false);
    list->setSelectionMode(QAbstractItemView::ExtendedSelection);
    list->setFocusPolicy(Qt::NoFocus);
    list->setIconSize(QSize(36, 22));
    list->setMinimumHeight(72);
    list->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    list->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    list->header()->setStretchLastSection(false);
    list->header()->setMinimumSectionSize(22);
    list->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    for (int i : {1, 2}) {
        list->header()->setSectionResizeMode(i, QHeaderView::Fixed);
        list->setColumnWidth(i, 31);
    }
    list->setStyleSheet(ui::style(R"(
        QTreeWidget{background:@well;border:1px solid @line;border-radius:4px;show-decoration-selected:1;}
        QTreeWidget::item{height:32px;padding:0 3px;}
        QTreeWidget::indicator{width:18px;height:18px;}
        QTreeWidget::indicator:unchecked{background:@control;border:1px solid @dim;border-radius:4px;}
        QTreeWidget::item:hover:!selected{background:@bar;}
        QTreeWidget::item:selected,QTreeWidget::branch:selected{background:@selected;color:@onSelected;}
        QScrollBar:vertical{background:@well;width:7px;margin:0;}
        QScrollBar::handle:vertical{background:#626870;min-height:18px;border-radius:3px;}
        QScrollBar::add-line:vertical,QScrollBar::sub-line:vertical{height:0;}
        QScrollBar::add-page:vertical,QScrollBar::sub-page:vertical{background:none;}
    )"));
    empty = new QLabel("No drawing at this frame");
    empty->setAlignment(Qt::AlignCenter);
    empty->setStyleSheet(ui::style("color:@muted;background:transparent;"));
    auto *placeholder = new QVBoxLayout(list->viewport());
    placeholder->addWidget(empty);
    column->addWidget(list, 1);
    connect(list, &QTreeWidget::itemSelectionChanged, this, &Layers::updateActions);
    connect(list, &QTreeWidget::itemClicked,this,&Layers::choose);
    connect(list, &QTreeWidget::itemDoubleClicked, this, [this](QTreeWidgetItem *, int column) {
        if (column == 0 && actions[Edit::Rename]->isEnabled()) edit(Edit::Rename);
    });
    connect(list, &QTreeWidget::itemExpanded, this, [this](QTreeWidgetItem *item){ disclosure(item, false); });
    connect(list, &QTreeWidget::itemCollapsed, this, [this](QTreeWidgetItem *item){ disclosure(item, true); });

    auto *tools = new QHBoxLayout;
    tools->setSpacing(2);
    column->addLayout(tools);
    auto tool=[&](QString name,Glyph glyph,QString help) {
        auto *b=new QPushButton;
        iconButton(b,glyph,help,28);
        b->setObjectName(name);
        tools->addWidget(b);
        return b;
    };
    auto command = [&](QString name, Glyph glyph, QString help, Edit action) {
        auto *b = tool(name,glyph,help);
        connect(b, &QPushButton::clicked, this, [this, action]{ edit(action); });
        buttons.insert(action, b);
    };
    auto menu = [this](QPushButton *b, bool maskDrawer=false) {
        auto *popup = new QMenu(this);
        connect(b, &QPushButton::clicked, this, [this,popup,b,maskDrawer]{
            if (maskDrawer && openMasks) {openMasks();return;}
            popup->popup(b->mapToGlobal(QPoint(0, b->height())));
        });
        return popup;
    };
    auto option = [this](QMenu *popup, QString name, Edit action, bool check = false) {
        auto *item = popup->addAction(name, this, [this, action]{ edit(action); });
        item->setCheckable(check);
        actions.insert(action, item);
    };
    command("layerAdd", Glyph::Plus, "Add layer above or inside an expanded group", Edit::Add);
    command("layerDuplicate", Glyph::Duplicate, "Duplicate selected layers", Edit::Duplicate);
    command("layerUp", Glyph::Up, "Move up", Edit::Up);
    command("layerDown", Glyph::Down, "Move down", Edit::Down);
    tools->addStretch();
    auto *group = menu(tool("layerGroup",Glyph::Layers,"Group and move layers"));
    option(group, "Group selected siblings", Edit::Group);
    option(group, "Ungroup", Edit::Ungroup);
    option(group, "Collapse group", Edit::Collapse);
    layerCommands(group,-1,true);
    group->addSeparator();
    option(group, "Move into group above", Edit::IntoAbove);
    option(group, "Move into group below", Edit::IntoBelow);
    option(group, "Move out of group", Edit::Out);
    group->addSeparator();
    auto *addTransform=group->addAction("New transform layer…",this,[this]{ if (hierarchy) hierarchy(true); });
    auto *setParent=group->addAction("Set parent…",this,[this]{ if (hierarchy) hierarchy(false); });
    connect(group,&QMenu::aboutToShow,this,[this,addTransform,setParent] {
        const bool visible=!children && !batch().roots.isEmpty();
        addTransform->setEnabled(visible && s.project.doc.layers.size()<MaxLayers);
        setParent->setEnabled(visible);
    });
    auto *maskTool=tool("layerMask",Glyph::Clip,"Masks · Preview source and affected layers");
    auto *mask = menu(maskTool,true);
    maskTool->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(maskTool,&QWidget::customContextMenuRequested,this,[maskTool,mask](QPoint pos) {
        mask->popup(maskTool->mapToGlobal(pos));
    });
    option(mask, "Clip to layer below", Edit::Clip, true);
    option(mask, "Make artwork mask from selection", Edit::SelectionMask);
    mask->addSeparator();
    option(mask, "Show mask artwork", Edit::MaskShow, true);
    option(mask, "Hide mask artwork", Edit::MaskHide, true);
    option(mask, "Invert and hide mask", Edit::MaskInvert, true);
    command("layerDelete", Glyph::Trash, "Delete selected layers", Edit::Remove);
    auto *more = menu(tool("layerMore",Glyph::More,"More layer actions"));
    option(more, "Rename…", Edit::Rename);
    option(more, "Duplicate layers", Edit::Duplicate);
    option(more, "Copy layers", Edit::Copy);
    option(more, "Paste above", Edit::Paste);
    layerCommands(more);

    blend = new QPushButton;
    blend->setObjectName("layerBlend");
    blend->setAccessibleName("Layer blend mode");
    blend->setCursor(Qt::PointingHandCursor);
    blend->setFocusPolicy(Qt::TabFocus);
    blend->setFixedHeight(27);
    blend->setStyleSheet(ui::style(R"(
        QPushButton{min-height:25px;background:@bar;border:1px solid @line;border-radius:4px;
                    text-align:left;padding:0 26px 0 9px;}
        QPushButton:hover{background:@control;border-color:@dim;}
        QPushButton:focus{border-color:@accent;}
        QPushButton:disabled{background:@bg;color:@dim;}
    )"));
    auto *arrow=new QLabel(blend);
    arrow->setAttribute(Qt::WA_TransparentForMouseEvents);
    arrow->setPixmap(workspaceIcon(Glyph::Down,QColor(ui::muted)).pixmap(16,16));
    auto *inside=new QHBoxLayout(blend);
    inside->setContentsMargins(0,0,6,0);
    inside->addWidget(arrow,0,Qt::AlignRight);
    field(0,"Blend",blend);
    fields->addWidget(blend,0,1,1,3);
    auto *modes=menu(blend);
    modes->setObjectName("layerBlendMenu");
    // Preview only after the pointer settles. Even expensive stacks should not
    // render every intermediate entry while the user moves down the menu.
    auto *dwell=new QTimer(modes);
    dwell->setSingleShot(true);
    dwell->setInterval(90);
    connect(modes,&QMenu::aboutToShow,this,[this,modes] {
        if (prepare) prepare();
        modes->setMinimumWidth(blend->width());
        gesture=Gesture{s.version,s.target,batch().roots,children};
    });
    connect(modes,&QMenu::hovered,dwell,[dwell]{dwell->start();});
    connect(dwell,&QTimer::timeout,this,[this,modes] {
        const auto *entry=modes->activeAction();
        if (!preview || !modes->isVisible() || !matches()) return;
        if (!entry || !entry->isEnabled() || !entry->data().isValid()) {
            preview(nullptr);
            return;
        }
        const auto mode=Blend(entry->data().toInt());
        auto next=s.project.doc;
        for (int i:gesture->roots) {
            if (children) {
                auto &row=next.layers[s.target.row];
                row.drawings[row.indexAt(s.target.frame)].artwork[i].stack.blend=mode;
            } else next.layers[i].stack.blend=mode;
        }
        preview(&next);
    });
    connect(modes,&QMenu::aboutToHide,this,[this,dwell] {
        dwell->stop();
        cancel();
    });
    auto category=[&](std::initializer_list<Blend> entries) {
        if (!modes->isEmpty()) modes->addSeparator();
        for (auto mode : entries) {
            const auto action=layerops::blendEdit(mode);
            option(modes,blendName(mode),action,true);
            actions[action]->setData(int(mode));
        }
    };
    category({Blend::Normal,Blend::PassThrough});
    category({Blend::Darken,Blend::Multiply,Blend::ColorBurn,Blend::LinearBurn,Blend::DarkerColor});
    category({Blend::Lighten,Blend::Screen,Blend::ColorDodge,Blend::Add,Blend::LighterColor});
    category({Blend::Overlay,Blend::SoftLight,Blend::HardLight,Blend::VividLight,Blend::LinearLight,Blend::PinLight,Blend::HardMix});
    category({Blend::Difference,Blend::Exclusion,Blend::Subtract,Blend::Divide});
    category({Blend::Hue,Blend::Saturation,Blend::Color,Blend::Luminosity});
    opacity = new DirectSlider;
    opacity->setRange(0,100);
    opacity->setObjectName("layerOpacity");
    opacity->installEventFilter(this);
    opacity->setAccessibleName("Layer opacity");
    opacity->setToolTip("Drag to preview opacity. Escape cancels the drag.");
    opacity->setMinimumHeight(24);
    value = new QSpinBox;
    value->setObjectName("layerOpacityValue");
    value->setAccessibleName("Layer opacity percent");
    value->setToolTip("Drag to preview or tap to enter 0–100%. A dash means mixed values or no selection.");
    value->setRange(0,100);
    value->setSuffix("%");
    value->setKeyboardTracking(false);
    value->setButtonSymbols(QAbstractSpinBox::NoButtons);
    value->installEventFilter(this);
    fields->addWidget(penRow("Opacity",value,opacity),1,0,1,3);
    penPreview(value,[this](double level) {
        if (!value->isEnabled() || level<0) return;
        if (!gesture) beginOpacity(true);
        if (gesture && gesture->penOpacity) previewOpacity(qRound(level));
    },[this] {
        if (gesture && gesture->penOpacity) cancel();
    });
    opacityKey=new QPushButton;
    opacityKey->setObjectName("layerOpacityKey");
    iconButton(opacityKey,Glyph::Key,"Add opacity key",26);
    opacityKey->setCheckable(true);
    connect(opacityKey,&QPushButton::clicked,this,&Layers::toggleOpacity);
    fields->addWidget(opacityKey,1,3);
    opacityIntent=new QLabel;
    opacityIntent->setObjectName("opacityIntent");
    opacityIntent->setAlignment(Qt::AlignRight);
    opacityIntent->setStyleSheet(ui::style("color:@accent;font-size:11px;"));
    fields->addWidget(opacityIntent,2,0,1,4);
    connect(value,&QSpinBox::valueChanged,this,[this](int percent) {
        if (percent<0) return;
        // An explicit percentage resolves a mixed selection, even at the current thumb position.
        if (percent==opacity->value()) edit(Edit::Opacity);
        else opacity->setValue(percent);
    });
    connect(opacity,&QSlider::sliderPressed,this,[this]{beginOpacity(false);});
    connect(opacity,&QSlider::valueChanged,this,&Layers::setOpacity);
    connect(opacity,&QSlider::sliderReleased,this,[this]{
        if (!gesture || !rename->isHidden()) return;
        const bool apply=matches();
        gesture.reset();
        if (preview) preview(nullptr);
        if (apply) edit(Edit::Opacity);
        else displayOpacity(batch().roots);
    });
    sync();
}

void Layers::focusSearch() {
    cancel();
    searchButton->setChecked(true);
    search->setFocus(Qt::ShortcutFocusReason);
    search->selectAll();
}

bool Layers::matches() const {
    return gesture && displayedScene==s.project.doc.activeScene && gesture->version==s.version && children==gesture->artwork &&
        s.target.frame==gesture->target.frame && s.target.row==gesture->target.row &&
        s.target.art==gesture->target.art && batch().roots==gesture->roots;
}

bool Layers::cancel() {
    const bool moved=list->cancelMove();
    if (!gesture) return moved;
    const bool pen=gesture->penOpacity;
    gesture.reset();
    if (pen) cancelPenEdit();
    if (!rename->isHidden()) {
        rename->hide();
    } else {
        const QSignalBlocker guard(opacity);
        opacity->setSliderDown(false);
        if (preview) preview(nullptr);
        displayOpacity(batch().roots);
    }
    return true;
}

bool Layers::eventFilter(QObject *watched,QEvent *event) {
    if (watched==value) {
        if (event->type()==QEvent::Wheel) return true;
        if ((event->type()==QEvent::ShortcutOverride || event->type()==QEvent::KeyPress) &&
            static_cast<QKeyEvent *>(event)->key()==Qt::Key_Escape) {
            event->accept();
            if (event->type()==QEvent::KeyPress) {
                value->setValue(value->value()); // discard any uncommitted text before focus-out
                value->clearFocus();
                displayOpacity(batch().roots);
            }
            return true;
        }
        return false;
    }
    if (watched==rename && event->type()==QEvent::FocusOut &&
        static_cast<QFocusEvent *>(event)->reason()!=Qt::PopupFocusReason) finishRename();
    // Escape may end a slider drag while the mouse is still held down.
    if (watched==opacity && event->type()==QEvent::MouseMove && !opacity->isSliderDown() &&
        static_cast<QMouseEvent *>(event)->buttons().testFlag(Qt::LeftButton)) return true;
    if (event->type()==QEvent::KeyPress || event->type()==QEvent::ShortcutOverride) {
        const int key=static_cast<QKeyEvent *>(event)->key();
        const bool accept=key==Qt::Key_Return || key==Qt::Key_Enter;
        if (key==Qt::Key_Escape || accept) {
            event->accept();
            if (event->type()==QEvent::ShortcutOverride) return true;
            if (watched==search) {
                if (accept) return false;
                searchButton->setChecked(false);
            } else if (watched==rename && accept) finishRename();
            else cancel();
            return true;
        }
    }
    return QWidget::eventFilter(watched,event);
}

void Layers::renameCurrent() {
    if (!canChange()) return;
    if (prepare) prepare();
    auto selection=batch();
    if (!selection.can(Edit::Rename) || gesture) return;
    const int i=selection.roots.first();
    if (i>=nodes.size() || nodes[i]->isHidden()) return;
    list->scrollToItem(nodes[i]);
    const auto rect=list->visualItemRect(nodes[i]);
    if (rect.isEmpty()) return;
    gesture=Gesture{s.version,s.target,selection.roots,children};
    rename->setText(nodes[i]->data(0,Qt::UserRole+1).toString());
    rename->setGeometry(3,rect.top(),list->viewport()->width()-6,rect.height());
    rename->show();
    rename->raise();
    rename->setFocus(Qt::ShortcutFocusReason);
    rename->selectAll();
}

void Layers::finishRename() {
    if (!gesture || rename->isHidden()) return;
    const auto name=rename->text().trimmed();
    const auto i=gesture->roots.first();
    const bool valid=matches();
    gesture.reset();
    rename->hide();
    if (!valid || name.isEmpty() || !name.isValidUtf16() || name.contains(QChar::Null) ||
        nodes[i]->data(0,Qt::UserRole+1).toString()==name || !batch().can(Edit::Rename)) return;
    auto next=s.project.doc;
    auto target=s.target;
    if (children) {
        target.art=i;
        auto &row=next.layers[target.row];
        row.drawings[row.indexAt(target.frame)].artwork[i].name=name;
    } else {
        target.row=i;
        next.layers[i].name=name;
    }
    QString error;
    if (!fitsStorage(next,error) || !s.commit(std::move(next),target)) return;
    if (!name.contains(search->text().trimmed(),Qt::CaseInsensitive)) search->clear();
    if (changed) changed();
    else sync();
}

void Layers::toggleOpacity() {
    if (!canChange()) {sync();return;}
    if (prepare) prepare();
    const auto selection=batch();
    if (!selection.can(Edit::Opacity) || selection.roots.isEmpty() ||
        (children && (!s.drawing() || s.drawing()->id!=displayedDrawing))) {sync();return;}
    const int frame=s.target.frame;
    for (int i:selection.roots) {
        const auto warning=frameEditWarning(s.project.doc,children?s.target.row:i,frame);
        if (!warning.isEmpty()) {if (notice) notice(warning);sync();return;}
    }
    auto next=s.project.doc;
    auto toggle=[&](auto &items){
        const bool remove=std::all_of(selection.roots.cbegin(),selection.roots.cend(),
            [&](int i){return items.at(i).motion.tracks[Opacity].keys.contains(frame);});
        for (int i:selection.roots) {
            auto &item=items[i];
            if (remove) {
                item.motion.deleteKey(Opacity,frame);
                auto &track=item.motion.tracks[Opacity];
                if (track.keys.isEmpty()) {
                    item.opacity*=track.base/100.;
                    track.base=100.;
                }
            } else if (!item.motion.tracks[Opacity].keys.contains(frame)) {
                normalizeOpacity(item);
                item.motion.setKey(Opacity,frame);
            }
        }
    };
    if (children) {
        auto &row=next.layers[s.target.row];
        toggle(row.drawings[row.indexAt(frame)].artwork);
    } else toggle(next.layers);
    if (!s.commit(std::move(next),s.target) && notice) notice("Unable to change opacity key.");
    if (changed) changed();
    else sync();
}

void Layers::beginOpacity(bool fromPen) {
    if (prepare) prepare();
    const auto selected=batch();
    if (selected.can(Edit::Opacity))
        gesture=Gesture{s.version,s.target,selected.roots,children,fromPen};
}

void Layers::setOpacity(int level) {
    const QSignalBlocker block(value);
    value->setSpecialValueText({});
    value->setMinimum(0);
    value->setValue(level);
    if (!opacity->isSliderDown()) {edit(Edit::Opacity);return;}
    previewOpacity(level);
}

void Layers::previewOpacity(int level) {
    if (!matches()) {cancel();return;}
    if (!preview) return;
    auto next=s.project.doc;
    for (int i:gesture->roots) {
        if (children) {
            auto &row=next.layers[s.target.row];
            writeOpacity(row.drawings[row.indexAt(s.target.frame)].artwork[i],s.target.frame,level);
        } else writeOpacity(next.layers[i],s.target.frame,level);
    }
    preview(&next);
}

void Layers::displayOpacity(const QVector<int> &roots) {
    if (gesture) return;
    const QSignalBlocker guard(opacity), block(value);
    const auto frame=[this](int i){return children?s.target.frame:layerFrame(s.project.doc,i,s.target.frame);};
    const auto motion=[this](int i)->const Motion & {
        return children?s.drawing()->artwork.at(i).motion:s.project.doc.layers.at(i).motion;
    };
    const auto percent=[&](int i) {
        const double base=children?s.drawing()->artwork.at(i).opacity:s.project.doc.layers.at(i).opacity;
        return qRound(base*motion(i).value(Opacity,std::max(0,frame(i))));
    };
    bool keyed=!roots.isEmpty(),animated=false,source=true;
    for (int i:roots) {
        const auto &keys=motion(i).tracks[Opacity].keys;
        keyed&=keys.contains(frame(i));
        animated|=!keys.isEmpty();
        source&=frame(i)==s.target.frame;
    }
    const bool enabled=batch().can(Edit::Opacity);
    opacityIntent->setVisible(animated);
    if (animated) {
        const int i=roots.first();
        opacityIntent->setText(!enabled?"Locked":!source?"Edit on the original frame":
            roots.size()!=1 ? QString("Opacity · %1 layers").arg(roots.size()) :
            keyIntent(motion(i),Opacity,frame(i),false));
    }
    opacityKey->setChecked(keyed);
    opacityKey->setEnabled(enabled && source);
    opacityKey->setIcon(workspaceIcon(keyed?Glyph::Keyed:animated?Glyph::KeyBetween:Glyph::Key,
                                       QColor(animated?ui::accent:ui::text)));
    opacityKey->setToolTip(!source?"Choose a source frame to key opacity":keyed?"Remove opacity key":
                           "Add opacity key here. Subsequent changes add keys at the playhead.");
    opacityKey->setAccessibleName(opacityKey->toolTip());
    opacity->setEnabled(enabled && (!animated || source));
    value->setEnabled(opacity->isEnabled());
    const int first=roots.isEmpty()?0:percent(roots.first());
    const bool mixed=roots.isEmpty() || std::any_of(roots.cbegin(),roots.cend(),
        [&](int i){return percent(i)!=first;});
    opacity->setValue(first);
    value->setSpecialValueText(mixed ? "—" : "");
    value->setMinimum(mixed ? -1 : 0);
    value->setValue(mixed ? -1 : first);
}

void Layers::filter() {
    const QSignalBlocker guard(list);
    const auto query=search->text().trimmed();
    QSet<QTreeWidgetItem *> visible, expanded;
    if (!query.isEmpty()) {
        for (auto *node:nodes) {
            if (!node->data(0,Qt::UserRole+1).toString().contains(query,Qt::CaseInsensitive)) continue;
            visible.insert(node);
            for (auto *p=node->parent();p;p=p->parent()) {
                visible.insert(p);
                expanded.insert(p);
            }
        }
    }
    const bool found=query.isEmpty() ? !nodes.isEmpty() : !visible.isEmpty();
    for (auto *node:nodes) {
        node->setHidden(!query.isEmpty() && !visible.contains(node));
        node->setExpanded(query.isEmpty() ? node->data(0,Qt::UserRole+2).toBool() : expanded.contains(node));
        if (node->isHidden() && node->isSelected()) node->setSelected(false);
    }
    const int i=children?s.target.art:s.target.row;
    if (!list->marking && i<nodes.size() && nodes.at(i)->isHidden()) list->clearSelection();
    if (!list->marking && i<nodes.size() && !nodes.at(i)->isHidden() && !nodes.at(i)->isSelected()) {
        list->setCurrentItem(nodes.at(i),0,QItemSelectionModel::ClearAndSelect|QItemSelectionModel::Rows);
        list->scrollToItem(nodes.at(i));
    }
    empty->setText(query.isEmpty() ? "No drawing at this frame" : "No matching layers");
    empty->setVisible(!found);
}

void Layers::selectMode(bool on) {
    if (list->marking==on) return;
    list->cancelMove();
    list->marking=on;
    list->setVerticalScrollMode(on ? QAbstractItemView::ScrollPerPixel : QAbstractItemView::ScrollPerItem);
    selectLayers->setVisible(!on);
    rowsTab->setVisible(!on);
    artworkTab->setVisible(!on);
    selectionCount->setVisible(on);
    clearMarks->setVisible(on);
    doneMarks->setVisible(on);
    if (!on) for (auto *node:nodes) node->setData(0,Qt::CheckStateRole,{});
}

void Layers::markLayer(QTreeWidgetItem *item,int column) {
    const int index=int(nodes.indexOf(item));
    const auto revision=s.version;
    if (index<0 || !canChange()) return;
    if (prepare) prepare();
    if (revision!=s.version || !list->marking || nodes.value(index)!=item ||
        (children && (!s.drawing() || displayedDrawing!=s.drawing()->id))) return sync();
    if (column==1 || column==2) {
        // Eye and lock always address just the touched row, even if the
        // active row or the batch contains other layers.
        const auto one=children ? artworkBatch({index}) : timelineBatch({index});
        if (!one.can(column==1 ? Edit::Show : Edit::Lock)) return;
        auto next=s.project.doc;
        auto toggle=[column](auto &layer){
            if (column==1) layer.visible=!layer.visible;
            else layer.locked=!layer.locked;
        };
        if (children) {
            auto &row=next.layers[s.target.row];
            toggle(row.drawings[row.indexAt(s.target.frame)].artwork[index]);
        } else toggle(next.layers[index]);
        if (s.commit(std::move(next),s.target) && changed) changed();
        else sync();
        return;
    }
    {
        const QSignalBlocker guard(list);
        const bool add=!item->isSelected();
        if (add) {
            // Batch operations consume a whole subtree once. Keep the
            // checkmarks and count consistent with those effective roots.
            for (auto *p=item->parent();p;p=p->parent()) p->setSelected(false);
            for (int i=index+1;i<depths.size() && depths.at(i)>depths.at(index);++i)
                nodes.at(i)->setSelected(false);
        }
        item->setSelected(add);
    }
    const auto roots=batch().roots;
    if (!roots.isEmpty() && !roots.contains(children?s.target.art:s.target.row))
        choose(nodes.at(roots.first()),0);
    else updateActions();
}

bool Layers::canChange() {
    if (!resolveTransform || resolveTransform()) return true;
    // Qt changes the highlighted row before delivering itemClicked. Stay
    // must restore that highlight as well as preserving the canvas target.
    clearSelection();
    sync();
    return false;
}

bool Layers::choose(QTreeWidgetItem *item,int column) {
    if (!item || item->isHidden()) return false;
    if (children && (!s.drawing() || displayedDrawing!=s.drawing()->id)) {
        sync();
        return false;
    }
    if (!item->isSelected() && list->selectedItems().isEmpty()) item->setSelected(true);
    if (!item->isSelected()) item=list->selectedItems().first();
    const int index=int(nodes.indexOf(item));
    if (index<0) return false;
    if ((index!=(children?s.target.art:s.target.row) || column!=0) && !canChange()) return false;
    if (prepare) prepare();
    Selection target=s.target;
    if (children) target.art=index;
    else if (index!=s.target.row) target={index,s.target.frame,0};
    // Search expands the visible path without touching the project. Only
    // entering a result under a closed folder opens its actual ancestors.
    const bool hidden=children ? stackHidden(s.drawing()->artwork,index) :
                                stackHidden(s.project.doc.layers,index);
    if (hidden) {
        auto next=s.project.doc;
        auto open=[index](auto &items){
            for (int p=stackParent(items,index);p>=0;p=stackParent(items,p))
                items[p].stack.collapsed=false;
        };
        if (children) {
            auto &row=next.layers[target.row];
            open(row.drawings[row.indexAt(target.frame)].artwork);
        } else open(next.layers);
        if (!s.commit(std::move(next),target)) {sync();return false;}
    } else s.select(target);
    if (column==1 || column==2) edit(column==1 ? Edit::Show : Edit::Lock);
    else if (changed) changed();
    else sync();
    return true;
}

bool Layers::moveLayers(QTreeWidgetItem *item,layerops::DropPosition where,bool apply) {
    if (list->marking || !search->text().trimmed().isEmpty() || gesture) return false;
    if (children && (!s.drawing() || displayedDrawing!=s.drawing()->id ||
        stackLocked(s.project.doc.layers,s.target.row))) return false;
    const auto roots=batch().roots;
    const int destination=int(nodes.indexOf(item));
    if (roots.isEmpty() || destination<0) return false;
    // Apply can commit a pixel transform. Copy the document only afterwards.
    if (apply && !canChange()) return false;
    auto next=s.project.doc;
    auto target=s.target;
    QVector<int> moved;
    auto reorder=[&](auto &items,int &index){
        int at=layerops::moveBlock(items,roots,destination,where);
        if (at<0) return false;
        index=at;
        for (int i:roots) {
            if (i==(children?s.target.art:s.target.row)) index=at;
            moved.append(at);
            at=stackEnd(items,at);
        }
        return true;
    };
    if (children) {
        auto &row=next.layers[target.row];
        if (!reorder(row.drawings[row.indexAt(target.frame)].artwork,target.art)) return false;
    } else {
        if (!reorder(next.layers,target.row)) return false;
        if (!roots.contains(s.target.row)) target.art=0;
    }
    if (!apply) return true;
    if (prepare) prepare();
    if (!s.commit(std::move(next),target)) return false;
    clearSelection();
    if (changed) changed();
    sync();
    const QSignalBlocker block(list);
    for (int i:moved) nodes.at(i)->setSelected(true);
    updateActions();
    return true;
}

bool Layers::canMaskSelection() const {
    return s.artwork() && s.blocked().isEmpty() &&
        artworkBatch({s.target.art}).can(Edit::SelectionMask);
}
void Layers::maskSelection() {
    if (!canMaskSelection() || !canChange()) return;
    if (!children) artworkTab->click();
    if (!children || !canMaskSelection()) return;
    clearSelection();
    sync();
    if (batch().roots==QVector<int>{s.target.art}) edit(Edit::SelectionMask);
}

void Layers::clearSelection() {
    const QSignalBlocker block(list);
    selectMode(false);
    list->clearSelection();
}

void Layers::disclosure(QTreeWidgetItem *item, bool collapsed) {
    const int index = int(nodes.indexOf(item));
    if (index < 0) return;
    if (!search->text().trimmed().isEmpty()) {
        // Keep every matching path open while filtering. A collapsed path
        // could leave a selected child invisible but still editable.
        filter();
        return;
    }
    if (!canChange()) return;
    if (prepare) prepare();
    const auto &state = children ? s.drawing()->artwork.at(index).stack : s.project.doc.layers.at(index).stack;
    if (!state.group || state.collapsed == collapsed) return;
    list->setCurrentItem(nodes.at(index), 0, QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
    if (children) s.select({s.target.row, s.target.frame, index});
    else s.select({index, s.target.frame, 0});
    edit(Edit::Collapse);
}

void Layers::showEvent(QShowEvent *event) {
    QWidget::showEvent(event);
    if (thumbnailsDeferred) sync();
}

void Layers::hideEvent(QHideEvent *event) {
    // An inspector can stay hidden while another project replaces the
    // session. Release its shared inputs so it cannot pin the old artwork.
    thumbnailLibrary={};
    graphicSources.clear();
    symbolIcons.clear();
    graphicIcons.clear();
    QWidget::hideEvent(event);
}

void Layers::syncThumbnails() {
    const auto &doc=s.project.doc;
    // The library snapshot guards against pointer reuse and covers edits
    // anywhere below a linked instance. Keep only the current generation.
    if (!thumbnailLibrary.isSharedWith(doc.symbols)) {
        thumbnailLibrary=doc.symbols;
        symbolIcons.clear();
    }
    const auto *pose=children?s.drawing():nullptr;
    const int size=pose?pose->artwork.size():doc.layers.size();
    if (graphicSources.size()!=size || (pose && displayedDrawing!=pose->id)) {
        graphicSources.resize(size);
        graphicIcons.clear();
    }
    for (int i=0;i<size;++i) {
        const auto snapshot=[](const auto &row){return GraphicSource{row.title,row.vectorArt,row.morph};};
        auto source=pose?snapshot(pose->artwork.at(i)):snapshot(doc.layers.at(i));
        if (graphicSources.at(i)==source) continue;
        graphicSources[i]=std::move(source);
        graphicIcons.clear();
    }
}

void Layers::sync() {
    if (gesture && !matches()) cancel();
    const QSignalBlocker blockList(list);
    if (s.project.doc.activeScene!=displayedScene) {
        clearSelection();
        const QSignalBlocker guard(search);
        search->clear();
        displayedScene=s.project.doc.activeScene;
    }
    // A nested symbol owns a separate Session. Restore the parent's scope
    // when it returns, even when the source contained only vector rows.
    if (children!=s.artworkScope) {
        selectMode(false);
        const QSignalBlocker suppress(artworkTab);
        children=s.artworkScope;
        (children?artworkTab:rowsTab)->setChecked(true);
        list->clearSelection();
    }
    if (children && (!s.atSource() || s.row().stack.group || s.row().special())) {
        selectMode(false);
        const QSignalBlocker blockTab(artworkTab);
        rowsTab->setChecked(true);
        children = false;
        s.artworkScope=false;
        list->clearSelection();
    }
    s.artworkScope=children;
    artworkTab->setEnabled(s.atSource() && !s.row().stack.group && !s.row().special());
    const auto *drawing = s.drawing();
    const auto &doc = s.project.doc;
    thumbnailsDeferred=!isVisible();
    if (!thumbnailsDeferred) syncThumbnails();
    const int count = children ? (drawing ? int(drawing->artwork.size()) : 0) : int(doc.layers.size());
    search->setPlaceholderText(children ? "Search artwork" : "Search layers");
    const int drawingId = children && drawing ? drawing->id : 0;
    if (displayedDrawing != drawingId) clearSelection();
    displayedDrawing = drawingId;
    auto stackAt = [&](int i) -> const Stack & {
        return children ? drawing->artwork.at(i).stack : doc.layers.at(i).stack;
    };
    QVector<int> structure;
    for (int i = 0; i < count; ++i) structure.append(stackAt(i).depth);
    if (depths != structure) {
        selectMode(false);
        list->cancelMove();
        depths = structure;
        list->clear();
        nodes.clear();
        QVector<QTreeWidgetItem *> parents{list->invisibleRootItem()};
        int maxDepth = 0;
        for (int depth : depths) {
            parents.resize(depth + 1);
            auto *item = new QTreeWidgetItem(parents.last());
            parents.append(item);
            nodes.append(item);
            maxDepth = std::max(maxDepth, depth);
        }
        list->setIndentation(std::min(14, 80 / (maxDepth + 1)));
    }
    struct StateIcons {
        QIcon eyes[2]={stateIcon(false,false),stateIcon(false,true)};
        QIcon locks[2]={stateIcon(true,false),stateIcon(true,true)};
        QIcon folder=folderIcon(),camera=cameraIcon(),control=transformIcon();
    };
    static std::optional<StateIcons> icons[2];
    auto &theme=icons[ui::lightMode];
    if (!theme) theme.emplace();
    const auto &[eyes,locks,folder,camera,control]=*theme;
    for (int i = 0; i < count; ++i) {
        auto *item = nodes[i];
        const auto &row = children ? s.row() : doc.layers.at(i);
        const auto *art = children ? &drawing->artwork.at(i) : nullptr;
        const auto &name = art ? art->name : row.name;
        const auto &state = stackAt(i);
        const bool visible = art ? art->visible : row.visible;
        const bool locked = art ? art->locked : row.locked;
        const bool inherited = children ? stackLocked(doc.layers, s.target.row) ||
            stackLocked(drawing->artwork, stackParent(drawing->artwork, i)) :
            stackLocked(doc.layers, stackParent(doc.layers, i));
        QString prefix, hint;
        if (state.clipped) { prefix = "↳ "; hint = " · Clipped to layer below"; }
        else if (state.mask == Mask::Hide) { prefix = "◐ "; hint = " · Hidden mask artwork"; }
        else if (state.mask == Mask::Invert) { prefix = "◑ "; hint = " · Inverted hidden mask"; }
        if (art && art->puppet) {
            prefix+="◇ ";
            hint+=QString(" · Puppet Warp · %1 pins").arg(art->puppet->pins.size());
        }
        if (!art && row.camera) { prefix = "▣  "; hint = " · K to animate · J to preview"; }
        if ((art && art->graphic()) || (!art && row.graphic())) {
            const bool title=bool(art?art->title:row.title);
            prefix+=title ? "T  " : "⌁  ";
            hint+=title ? " · Editable text" : " · Editable paths";
        }
        if (!art && row.video) { prefix += "▸  "; hint += " · Video frames"; }
        if (!(art?art->instance:row.instance).source.isEmpty()) {
            prefix += row.referenceOnly ? "◌  " : "◇  ";
            hint += row.referenceOnly ? " · Reference only (excluded from export)" : " · Linked symbol";
        }
        if (!art && row.audioMuted) { prefix += "×♪  "; hint += " · Audio muted"; }
        if (!art && row.transformOnly) hint += " · Transform layer · K to animate";
        if (!art && row.parentId>0) {
            const int parent=transformParent(doc,i);
            if (parent>=0) {
                prefix += "↗ ";
                hint += " · Parent · "+doc.layers[parent].name;
            }
        }
        item->setData(0,Qt::UserRole+1,name);
        item->setData(0,Qt::UserRole+2,state.group && !state.collapsed);
        item->setData(0,Qt::UserRole+3,0);
        item->setText(0, prefix + name);
        item->setToolTip(0, name + hint + " · Double-click to rename");
        item->setForeground(0, QBrush(inherited || !visible ? QColor(ui::dim) :
                                     state.group ? QColor(ui::onSelected) : QColor(ui::text)));
        item->setIcon(1, eyes[visible]);
        item->setToolTip(1, row.camera ? "Show or hide the camera guide" : row.transformOnly ? "Show or hide transform guides" : visible ? "Hide layer" : "Show layer");
        item->setIcon(2, locks[locked || inherited]);
        item->setToolTip(2, inherited ? "Locked by parent" : locked ? "Unlock layer" : "Lock layer");
        item->setChildIndicatorPolicy(state.group ? QTreeWidgetItem::ShowIndicator :
                                                  QTreeWidgetItem::DontShowIndicator);
        if (thumbnailsDeferred) continue;
        if (state.group) {
            item->setIcon(0, folder);
            item->setData(0, Qt::UserRole, QVariant());
        } else if (!art && (row.camera || row.transformOnly)) {
            item->setIcon(0,row.camera ? camera : control);
            item->setData(0,Qt::UserRole,QVariant());
        } else if (art && art->graphic()) {
            const int frame=art->morph.isEmpty()?0:s.target.frame;
            cachedThumbnail(item,graphicIcons,qMakePair(-1-i,frame),[&]{return graphicThumbnail(artworkLayer(*art),frame);});
        } else if (!art && row.graphic()) {
            const int frame=row.morph.isEmpty() ? 0 : layerFrame(doc,i,s.target.frame);
            cachedThumbnail(item,graphicIcons,qMakePair(i,frame),[&]{return graphicThumbnail(row,frame);});
        } else if (!(art?art->instance:row.instance).source.isEmpty()) {
            const auto &instance=art?art->instance:row.instance;
            if (const auto *source=doc.symbol(instance.source)) {
                const int frame=symbolFrame(*source,instance,art?s.target.frame:layerFrame(doc,i,s.target.frame),doc.fps);
                cachedThumbnail(item,symbolIcons,qMakePair(source->id,frame),
                                [&]{return linkedThumbnail(*source,frame,doc.symbols);});
            }
        } else {
            const int local=children?s.target.frame:layerFrame(doc,i,s.target.frame);
            thumbnail(item,doc,row.at(local),art,local,s.version);
        }
    }
    // Positive IDs mark source rows. Negative IDs point to the same source
    // from all of its dependents, skipping transform guides and child stacks.
    auto markChains=[this](const auto &items){
        for (int i=0;i<items.size();++i) {
            if (items.at(i).stack.clipped || stackGuide(items.at(i))) continue;
            int j=previousPaint(items,i);
            if (j<0 || !items.at(j).stack.clipped) continue;
            nodes.at(i)->setData(0,Qt::UserRole+3,i+1);
            for (;j>=0 && items.at(j).stack.clipped;j=previousPaint(items,j))
                nodes.at(j)->setData(0,Qt::UserRole+3,-(i+1));
        }
    };
    if (!children) markChains(doc.layers);
    else if (drawing) markChains(drawing->artwork);
    filter();
    updateActions();
}

layerops::Batch Layers::batch() const {
    QVector<int> indices;
    for (int i = 0; i < nodes.size(); ++i)
        if (!nodes[i]->isHidden() && nodes[i]->isSelected()) indices.append(i);
    return children ? artworkBatch(indices) : timelineBatch(indices);
}

bool Layers::clipboardFits() const {
    const auto &doc=s.project.doc;
    return clipboardSize==doc.size && std::all_of(clipboardSymbols.cbegin(),clipboardSymbols.cend(),[&](const QString &id) {
        return doc.symbol(id)!=nullptr;
    });
}

layerops::Batch Layers::artworkBatch(const QVector<int> &indices) const {
    const auto &doc = s.project.doc;
    const bool fits = !artClipboard.isEmpty() && clipboardFits();
    const auto *drawing = s.drawing();
    static const QVector<Artwork> none;
    return {drawing ? drawing->artwork : none, indices, fits ? int(artClipboard.size()) : 0,
            !s.atSource() || s.row().stack.group || stackLocked(doc.layers, s.target.row), selectionMask && !selectionMask().isNull()};
}

layerops::Batch Layers::timelineBatch(const QVector<int> &indices) const {
    const auto &doc=s.project.doc;
    const bool fits=!rowClipboard.isEmpty() && clipboardFits();
    return {doc.layers,indices,fits ? int(rowClipboard.size()):0,false,false};
}

// The selected row can be the subject of a clip or its alpha source. Resolve
// the latter without changing the user's selection, including grouped stacks.
class Layers::MaskPanel final : public QWidget {
    Layers &owner;
    Session &s;
    QLabel *name,*swatch,*hint;
    QPushButton *showMask,*hideMask,*fromSelection,*release;
    QCheckBox *invert,*clip;
    struct Target {
        quint64 version;
        int scene,rowId,drawingId,frame,art;
        bool artwork;
        QVector<int> roots;
        qint64 alpha;
        bool operator==(const Target &) const = default;
    };
    Target displayed{},pressed{};
    int base=-1;
    struct Preview {
        int index;
        qint64 thumbnail;
        bool selection,inverse;
        bool operator==(const Preview &) const = default;
    };
    std::optional<Preview> lastPreview;
    Target target(const QVector<int> &roots) const {
        const auto *drawing=s.drawing();
        return {s.version,s.project.doc.activeScene,s.row().id,drawing?drawing->id:0,
                s.target.frame,s.target.art,owner.children,roots,
                owner.selectionMask?owner.selectionMask().cacheKey():0};
    }

    void preview(int index,bool selection,bool inverse) {
        const auto &doc=s.project.doc;
        const auto *drawing=s.drawing();
        const auto *art=owner.children?&drawing->artwork.at(index):nullptr;
        const auto &row=owner.children?s.row():doc.layers.at(index);
        const auto size=doc.size.scaled(436,212,Qt::KeepAspectRatio).expandedTo({2,2});
        QImage alpha(size,QImage::Format_ARGB32_Premultiplied);
        alpha.fill(0);
        QPainter p(&alpha);
        p.setRenderHint(QPainter::SmoothPixmapTransform);
        p.setRenderHint(QPainter::Antialiasing);
        p.scale(double(size.width())/doc.size.width(),double(size.height())/doc.size.height());
        if (selection) p.drawImage(0,0,owner.selectionMask());
        else if (art && !art->stack.group) artworkPixels(*art,s.target.frame,doc.fps,&doc).composite(p);
        else if (art || row.stack.group || !row.instance.source.isEmpty() || row.video) {
            // Groups and linked sources may require full-resolution compositing.
            // Reuse the layer tree icon instead of rendering another whole scene.
            p.end();
            swatch->setPixmap(owner.nodes.at(index)->icon(0).pixmap(72,44));
            return;
        } else if (row.title) drawTitle(p,*row.title);
        else if (row.vectorArt) drawVector(p,row.vectorAt(layerFrame(doc,index,s.target.frame)));
        else if (const auto *pose=row.at(layerFrame(doc,index,s.target.frame)))
            sampledDrawing(doc,*pose,layerFrame(doc,index,s.target.frame)).composite(p);
        if (!inverse && std::none_of(alpha.constBits(),alpha.constBits()+alpha.sizeInBytes(),
                                     [](uchar value){return value!=0;})) {
            swatch->setText("No ink at this frame");
            return;
        }
        p.resetTransform();
        p.setCompositionMode(QPainter::CompositionMode_SourceIn);
        p.fillRect(alpha.rect(),inverse ? Qt::black : Qt::white);
        p.setCompositionMode(QPainter::CompositionMode_DestinationOver);
        p.fillRect(alpha.rect(),inverse ? Qt::white : Qt::black);
        p.end();
        alpha.setDevicePixelRatio(2);
        swatch->setPixmap(QPixmap::fromImage(alpha));
    }

    void refresh() {
        if (owner.changed) owner.changed();
        else owner.sync();
    }

    void apply(QAbstractButton *control) {
        if (owner.prepare) owner.prepare();
        const auto selected=owner.batch();
        // Finishing a stroke, a frame switch, or releasing after another edit
        // can change the target between pointer down and button activation.
        if (pressed!=displayed || pressed!=target(selected.roots) || selected.roots.isEmpty()) {
            owner.sync();
            return;
        }
        if (control==clip || control==fromSelection) {
            if (control==fromSelection && !owner.children) {
                if (!owner.artworkTab->isEnabled()) {owner.sync();return;}
                owner.artworkTab->click();
            }
            owner.applyEdit(control==clip ? Edit::Clip : Edit::SelectionMask,-1,0);
            return;
        }
        if (base<0 || !control->isEnabled()) {owner.sync();return;}
        const auto allowed=owner.children ? owner.artworkBatch({base}) : owner.timelineBatch({base});
        if (!allowed.can(Edit::MaskShow)) {owner.sync();return;}
        auto next=s.project.doc;
        auto change=[&](auto &items) {
            auto &source=items[base];
            auto &mode=source.stack.mask;
            if (control==release) {
                // A shared mask must be released as one chain. Keep its paint,
                // leaving hidden mask artwork hidden after the unlink.
                for (int i=previousPaint(items,base);i>=0 && items.at(i).stack.clipped;i=previousPaint(items,i)) {
                    if (stackLocked(items,i)) return false;
                    items[i].stack.clipped=false;
                }
                if (mode!=Mask::Show) source.visible=false;
                mode=Mask::Show;
                return true;
            }
            const auto requested=control==showMask ? Mask::Show :
                control==invert && invert->isChecked() ? Mask::Invert : Mask::Hide;
            if (requested==mode) return false;
            mode=requested;
            return true;
        };
        auto &row=next.layers[s.target.row];
        const bool changed=owner.children ? change(row.drawings[row.indexAt(s.target.frame)].artwork) : change(next.layers);
        if (changed) s.commit(std::move(next),s.target);
        refresh();
    }

    void showEvent(QShowEvent *event) override {
        QWidget::showEvent(event);
        sync(owner.batch());
    }

public:
    explicit MaskPanel(Layers &layers) : QWidget(&layers),owner(layers),s(layers.s) {
        setObjectName("layerMasks");
        setAccessibleName("Layer mask settings");
        auto *column=new QVBoxLayout(this);
        column->setContentsMargins(12,10,12,12);
        column->setSpacing(10);
        name=new QLabel;
        name->setTextFormat(Qt::PlainText);
        name->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Fixed);
        name->setStyleSheet("font-weight:600;");
        column->addWidget(name);
        swatch=new QLabel;
        swatch->setObjectName("maskPreview");
        swatch->setFixedHeight(116);
        swatch->setAlignment(Qt::AlignCenter);
        swatch->setStyleSheet(ui::style("background:@well;border:1px solid @line;border-radius:4px;color:@muted;"));
        column->addWidget(swatch);
        auto *pair=new QHBoxLayout;
        pair->setSpacing(4);
        column->addLayout(pair);
        showMask=new QPushButton(workspaceIcon(Glyph::Eye),"Show");
        hideMask=new QPushButton(workspaceIcon(Glyph::EyeOff),"Hide");
        for (auto *button:{showMask,hideMask}) {
            button->setCheckable(true);
            pair->addWidget(button,1);
        }
        invert=new QCheckBox("Invert");
        clip=new QCheckBox("Clip to layer below");
        fromSelection=new QPushButton(workspaceIcon(Glyph::Clip),"From selection");
        release=new QPushButton("Release mask");
        column->addWidget(invert);
        column->addWidget(clip);
        column->addWidget(fromSelection);
        column->addWidget(release);
        auto bind=[this](QAbstractButton *b,const char *id,QString help) {
            b->setObjectName(id);
            b->setToolTip(help);
            b->setAccessibleName(help);
            b->setCursor(Qt::PointingHandCursor);
            connect(b,&QAbstractButton::pressed,this,[this]{pressed=displayed;});
            connect(b,&QAbstractButton::clicked,this,[this,b]{apply(b);});
        };
        bind(showMask,"maskShow","Show mask artwork and use its alpha");
        bind(hideMask,"maskHide","Hide mask artwork and use its alpha");
        bind(invert,"maskInvert","Invert the mask and hide its artwork");
        bind(clip,"maskClip","Clip selected layers to the next painted layer below");
        bind(fromSelection,"maskSelection","Create an editable artwork mask from the pixel selection");
        bind(release,"maskClear","Detach every layer using this mask and keep the mask artwork");
        hint=new QLabel;
        hint->setWordWrap(true);
        hint->setStyleSheet(ui::style("color:@muted;font-size:11px;"));
        column->addWidget(hint);
        column->addStretch();
        hide();
    }

    void sync(const layerops::Batch &selected) {
        const auto &roots=selected.roots;
        const auto current=target(roots);
        if (displayed!=current) lastPreview.reset();
        displayed=current;
        const bool single=roots.size()==1;
        base=-1;
        Mask mode=Mask::Show;
        bool editable=false,canRelease=false;
        int dependents=0;
        auto inspect=[&](const auto &items) {
            clip->setChecked(!roots.isEmpty() && std::all_of(roots.cbegin(),roots.cend(),
                [&](int i){return items.at(i).stack.clipped;}));
            if (!single || stackGuide(items.at(roots.first()))) return;
            int i=roots.first();
            while (i>=0 && items.at(i).stack.clipped) i=nextPaint(items,i);
            if (i<0) return;
            const int previous=previousPaint(items,i);
            if (items.at(i).stack.mask==Mask::Show && (previous<0 || !items.at(previous).stack.clipped)) return;
            base=i;
            mode=items.at(i).stack.mask;
            editable=!stackLocked(items,i) && (!owner.children || !stackLocked(s.project.doc.layers,s.target.row));
            canRelease=editable;
            for (int j=previous;j>=0 && items.at(j).stack.clipped;j=previousPaint(items,j)) {
                ++dependents;
                if (stackLocked(items,j)) canRelease=false;
            }
        };
        if (!owner.children) inspect(s.project.doc.layers);
        else if (s.drawing()) inspect(s.drawing()->artwork);
        else clip->setChecked(false);
        const bool canCreate=owner.children ? selected.can(Edit::SelectionMask) :
            single && roots.first()==s.target.row && owner.artworkTab->isEnabled() &&
            owner.artworkBatch({s.target.art}).can(Edit::SelectionMask);
        const int index=base>=0 ? base : single ? roots.first() : -1;
        const auto text=index<0 ? (roots.isEmpty()?QString("No layer selected"):QString("%1 layers").arg(roots.size())) :
            (owner.children?s.drawing()->artwork.at(index).name:s.project.doc.layers.at(index).name);
        const auto label=(base>=0 ? "Mask  /  " : owner.children ? "Artwork  /  " : "Timeline  /  ")+text;
        name->setText(name->fontMetrics().elidedText(label,Qt::ElideMiddle,224));
        name->setToolTip(label);
        const bool selection=base<0 && canCreate;
        const bool guide=index>=0 && !owner.children && stackGuide(s.project.doc.layers.at(index));
        if (index>=0 && !guide) {
            // Reuse the tree's tile-aware thumbnail key. It changes during
            // painting even before the session publishes another version.
            const Preview key{index,owner.nodes.at(index)->icon(0).cacheKey(),selection,mode==Mask::Invert};
            if (key!=lastPreview) {
                preview(index,selection,key.inverse);
                lastPreview=key;
            }
        } else {
            lastPreview.reset();
            swatch->setText(guide?"Guide layer":roots.isEmpty()?"No mask":"Multiple layers");
        }
        swatch->setToolTip(selection?"Selected pixels":base>=0?"Mask source":"Selected layer");
        showMask->setEnabled(editable);
        hideMask->setEnabled(editable);
        invert->setEnabled(editable);
        showMask->setChecked(base>=0 && mode==Mask::Show);
        hideMask->setChecked(mode!=Mask::Show);
        invert->setChecked(mode==Mask::Invert);
        clip->setEnabled(selected.can(Edit::Clip));
        clip->setText(!clip->isChecked() ? "Clip to layer below" :
                      single ? "Detach this layer" : QString("Detach %1 layers").arg(roots.size()));
        clip->setToolTip(clip->isChecked() ?
            "Detach only the selection. Move it above the chain if needed to keep the other layers linked." :
            "Clip selected layers to the next painted layer below");
        clip->setAccessibleName(clip->text());
        release->setText(QString("Release all (%1)").arg(dependents));
        release->setAccessibleName(release->text());
        fromSelection->setEnabled(canCreate);
        release->setEnabled(canRelease);
        hint->setText(!single ? "Select one layer to edit its mask." :
            guide ? "Select a layer that contains artwork." :
            base>=0 ? (!editable ? "The mask is locked." : !canRelease ? "A clipped layer is locked." :
                dependents==1 ? "Release detaches one layer and keeps the mask artwork." :
                QString("Release detaches %1 layers and keeps the mask artwork.").arg(dependents)) :
            canCreate ? "Uses the current artwork layer." :
            selected.can(Edit::Clip) ? "Clip to the layer below or select pixels to create a mask." :
            "Select pixels on an unlocked artwork layer to create a mask.");
    }
};

QWidget *Layers::maskPanel() {
    if (!masks) masks=new MaskPanel(*this);
    return masks;
}

void Layers::showSelectionPlan(bool separate) {
    const auto roots=batch().roots;
    const auto *drawing=s.drawing();
    if (roots.isEmpty() || (separate && (!children || !drawing || !separateArtwork))) return;
    auto *button=separate?trackPreview:groupPreview;
    auto *menu=new QMenu(button);
    menu->setAttribute(Qt::WA_DeleteOnClose);
    menu->setObjectName("layerStackPlan");
    const auto where=s.target;
    const auto version=s.version;
    const bool art=children;
    const int id=drawing?drawing->id:0;
    auto line=[menu](const QString &name){
        auto *item=menu->addAction(name.isEmpty()?QString("Untitled"):QString(name).replace("&","&&"));
        item->setEnabled(false);
    };
    if (separate) {
        line(QString("%1  ·  F%2–%3").arg(s.row().name).arg(drawing->begin+1).arg(drawing->end));
        for (const auto &part:drawing->artwork) {
            const QString type=part.stack.group?"Group":part.title?"Text":part.vectorArt?"Paths":
                               !part.instance.source.isEmpty()?"Symbol":"Paint";
            line(QString(part.stack.depth*2,QChar(' '))+type+"   ·   "+part.name);
        }
        if (s.row().drawings.size()>1) line(s.row().name+" · Other drawings");
    } else {
        line("New group  ·  Keep this stacking order");
        for (int index:roots)
            line("    ↳  "+(children?drawing->artwork.at(index).name:s.project.doc.layers.at(index).name));
    }
    menu->addSeparator();
    auto *apply=menu->addAction(separate?"Separate artwork into tracks":"Group selected layers");
    connect(apply,&QAction::triggered,this,[=,this]{
        if (version!=s.version || s.target.frame!=where.frame || s.target.row!=where.row ||
            s.target.art!=where.art || children!=art || batch().roots!=roots) return;
        if (!separate) edit(Edit::Group);
        else if (s.drawing() && s.drawing()->id==id && separateArtwork) separateArtwork(id);
    });
    menu->addAction("Cancel");
    menu->popup(button->mapToGlobal(QPoint(0,button->height())));
}

void Layers::updateActions() {
    const auto selection = batch();
    if (list->marking) {
        selectionCount->setText(QString("%1 selected").arg(selection.roots.size()));
        clearMarks->setEnabled(!selection.roots.isEmpty());
        const QSignalBlocker block(list);
        for (int i=0;i<nodes.size();++i)
            nodes.at(i)->setCheckState(0,selection.roots.contains(i) ? Qt::Checked : Qt::Unchecked);
    }
    const auto *pose=children?s.drawing():nullptr;
    const bool multiple=selection.roots.size()>1;
    const bool group=multiple && selection.can(Edit::Group);
    const bool parent=(multiple || (list->marking && !selection.roots.isEmpty())) && !children && bool(hierarchy);
    const bool hold=pose && !selection.roots.isEmpty();
    selectionTools->setVisible(hold || group || parent);
    groupPreview->setVisible(group);
    parentPreview->setVisible(parent);
    trackPreview->setVisible(hold);
    if (hold) {
        const QString range=QString("F%1–%2").arg(pose->begin+1).arg(pose->end);
        const QString name=pose->artwork.at(selection.roots.first()).name;
        const bool canSplit=pose->artwork.size()>1 && separateArtwork && !stackLocked(s.project.doc.layers,s.target.row);
        trackPreview->setText((multiple?QString{}:trackPreview->fontMetrics().elidedText(name,Qt::ElideRight,75).replace("&","&&")+"  ·  ")+
                               range+(canSplit?"  ·  Separate…":""));
        trackPreview->setEnabled(canSplit);
        trackPreview->setToolTip(s.row().name+"  /  "+name+"  ·  "+range+
            (canSplit?"\nPreview the tracks that will share this hold.":"\nChoose an unlocked drawing with multiple artwork layers."));
    }
    if (masks && masks->isVisible()) masks->sync(selection);
    const bool valid = !selection.roots.isEmpty();
    const auto state = !valid ? Stack{} : children ? s.drawing()->artwork.at(selection.roots.first()).stack :
                                                   s.project.doc.layers.at(selection.roots.first()).stack;
    for (auto it = buttons.cbegin(); it != buttons.cend(); ++it) it.value()->setEnabled(selection.can(it.key()));
    for (auto it = actions.cbegin(); it != actions.cend(); ++it) it.value()->setEnabled(selection.can(it.key()));
    if (list->marking) {
        for (auto action:{Edit::Up,Edit::Down}) buttons[action]->setEnabled(false);
        for (auto action:{Edit::IntoAbove,Edit::IntoBelow,Edit::Out}) actions[action]->setEnabled(false);
    }
    actions[Edit::Clip]->setChecked(state.clipped);
    actions[Edit::Collapse]->setText(state.collapsed ? "Expand group" : "Collapse group");
    actions[Edit::Paste]->setText(state.group && !state.collapsed ? "Paste into group" : "Paste above");
    actions[Edit::MaskShow]->setChecked(selection.can(Edit::MaskShow) && state.mask == Mask::Show);
    actions[Edit::MaskHide]->setChecked(state.mask == Mask::Hide);
    actions[Edit::MaskInvert]->setChecked(state.mask == Mask::Invert);
    const bool mixed=std::any_of(selection.roots.cbegin(),selection.roots.cend(),[&](int i) {
        return state.blend!=(children ? s.drawing()->artwork.at(i).stack.blend :
                                       s.project.doc.layers.at(i).stack.blend);
    });
    for (int n=0;n<int(Blend::Count);++n)
        actions[layerops::blendEdit(Blend(n))]->setChecked(valid && !mixed && Blend(n)==state.blend);
    blend->setText(!valid ? QStringLiteral("—") : mixed ? QStringLiteral("Mixed") : blendName(state.blend));
    blend->setEnabled(selection.can(Edit::Normal));
    blend->setToolTip(state.group ? "Normal isolates the group. Pass through lets children blend with layers below."
                                  : "Point to a mode to preview it. Click to apply or press Escape to cancel.");
    displayOpacity(selection.roots);
}

void Layers::rasterizeEffects() {
    if (!canChange()) return;
    if (prepare) prepare();
    bake(s.artworkScope,Bake::Effects);
}

void Layers::bake(bool artwork,Bake operation,QVector<int> roots) {
    QProgressDialog progress(operation==Bake::MergeDown ? "Merging layers…" : "Rasterizing…","Cancel",0,100,window());
    progress.setWindowModality(Qt::WindowModal);
    progress.setMinimumDuration(350);
    progress.setAutoReset(false);
    const auto version=s.version;
    const auto target=s.target;
    const auto scene=s.project.doc.activeScene;
    QElapsedTimer updates;
    updates.start();
    const auto updateProgress=[&](int done,int total) {
        if (done==0 || updates.elapsed()>=40) {
            progress.setMaximum(total);
            progress.setValue(done);
            updates.restart();
        }
        return !progress.wasCanceled() && s.version==version && s.target.row==target.row &&
               s.target.art==target.art && s.target.frame==target.frame && s.project.doc.activeScene==scene;
    };
    if (operation==Bake::Visible) {
        const auto &rows=s.project.doc.layers;
        for (int i=0;i<rows.size();++i)
            if (!rows[i].stack.depth && rows[i].visible && !stackGuide(rows[i]) && !rows[i].referenceOnly)
                roots.append(i);
    }
    const auto error=operation==Bake::Copy || operation==Bake::Visible ?
        layerops::rasterizeCopy(s,roots,updateProgress) : operation==Bake::Effects ? layerops::rasterizeEffects(s,updateProgress,artwork)
        : layerops::bake(s,artwork,operation==Bake::MergeDown,updateProgress);
    progress.hide();
    if (error.isEmpty()) {
        clearSelection();
        const QSignalBlocker block(search);
        search->clear();
    }
    if (changed) changed();
    else sync();
    if (!error.isEmpty() && notice) notice(error);
}

// The context menus and the persistent More menu use the same commands.
// Resolve the target on opening, then guard against a changed scene while
// the menu is up. The timeline always addresses rows, even in Artwork view.
void Layers::layerCommands(QMenu *menu,int timelineRow,bool groupsOnly) {
    const QString prefix=timelineRow>=0 ? "timelineLayer" : groupsOnly ? "groupMenu" : "layer";
    auto *divider=menu->addSeparator();
    auto make=[&](QString id,QString label,Glyph icon) {
        auto *a=menu->addAction(workspaceIcon(icon),label);
        a->setObjectName(prefix+id);
        return a;
    };
    auto *draw=make("NewPaths","Add vector paths",Glyph::Path);
    auto *text=make("NewText","Add text",Glyph::Text);
    auto *place=menu->addMenu(workspaceIcon(Glyph::Symbols),"Place symbol");
    place->setObjectName(prefix+"PlaceSymbol");
    auto *edit=make("EditGraphic","Edit artwork",Glyph::Edit);
    connect(draw,&QAction::triggered,this,[this]{if (children && newArtworkPaths) newArtworkPaths();});
    connect(text,&QAction::triggered,this,[this]{if (children && newArtworkText) newArtworkText();});
    auto *symbol=make("EditSymbol","Edit symbol",Glyph::Symbols);
    auto *puppet=make("AnimateArtwork","Animate with Puppet Warp",Glyph::Pin);
    auto *transform=make("TransformGroup","Transform group",Glyph::Transform);
    auto *impact=new QWidgetAction(menu);
    auto *details=new QLabel;
    details->setObjectName(prefix+"RasterImpact");
    details->setWordWrap(true);
    details->setTextFormat(Qt::PlainText);
    details->setFixedWidth(268);
    details->setStyleSheet(ui::style("background:@well;color:@muted;padding:6px;font-size:11px;"));
    impact->setDefaultWidget(details);
    menu->addAction(impact);
    auto *copy=make("RasterCopy","Make raster copy",Glyph::Drawing);
    auto *merge=make("MergeDown","Merge down",Glyph::Down);
    auto *effects=make("RasterizeEffects","Rasterize effects",Glyph::Effects);
    auto *raster=make("Rasterize","Rasterize",Glyph::Drawing);
    auto *visible=make("MergeVisible","Merge all visible to new layer",Glyph::Down);
    connect(menu,&QMenu::hovered,this,[=](QAction *action) {
        if (action==merge || action==effects || action==raster || action==copy || action==visible)
            details->setText(action->toolTip());
    });
    menu->setToolTipsVisible(true);
    connect(menu,&QMenu::aboutToShow,this,[=,this] {
        const bool artwork=timelineRow<0 && children;
        const auto selection=timelineRow<0 ? batch() : timelineBatch({timelineRow});
        const bool mixed=artwork && !groupsOnly;
        draw->setVisible(mixed && bool(newArtworkPaths));
        text->setVisible(mixed && bool(newArtworkText));
        place->menuAction()->setVisible(mixed && bool(placeArtworkSymbol));
        place->clear();
        if (mixed && placeArtworkSymbol) {
            for (const auto &clip:s.project.doc.symbols) {
                if (clip.video) continue;
                auto *entry=place->addAction(clip.scene.sceneName);
                entry->setData(clip.id);
                connect(entry,&QAction::triggered,this,[this,id=clip.id]{if (children) placeArtworkSymbol(id);});
            }
            place->setEnabled(!place->isEmpty());
        }
        for (auto *a:{edit,symbol,puppet,transform,merge,effects,raster}) {
            a->setVisible(false);
            a->disconnect(this);
        }
        const bool canCopy=!artwork && !groupsOnly;
        impact->setVisible(canCopy);
        details->setText("Raster copies keep the original layers hidden and editable. Sound stays linked.");
        QString copyWarning;
        if (canCopy) for (int i:selection.roots) {
            const auto &source=s.project.doc.layers.at(i);
            if (source.stack.depth || stackGuide(source) || source.locked || !source.visible || source.referenceOnly)
                copyWarning="Select visible, unlocked top-level artwork or groups to make a copy.";
        }
        for (auto *action:{copy,visible}) {
            action->disconnect(this);
            action->setVisible(canCopy);
            action->setToolTip(action==visible ? "Render visible layers to pixels and keep the sources hidden. Sound stays linked." :
                !copyWarning.isEmpty()?copyWarning:QString("Render %1 selected layers to pixels. Originals stay editable and hidden. Sound stays linked.").arg(selection.roots.size()));
            action->setEnabled(action==visible || (!selection.roots.isEmpty() && copyWarning.isEmpty()));
            const auto version=s.version;
            const auto roots=selection.roots;
            connect(action,&QAction::triggered,this,[=,this]{
                if (s.version!=version || !canChange()) return;
                if (prepare) prepare();
                bake(false,action==visible?Bake::Visible:Bake::Copy,action==visible?QVector<int>{}:roots);
            });
        }
        divider->setVisible(canCopy);
        if (selection.roots.size()!=1) return;
        const int index=selection.roots.first();
        auto at=s.target;
        if (artwork) at.art=index;
        else if (at.row!=index) at={index,at.frame,0};
        const auto &row=s.project.doc.layers.at(at.row);
        const bool folder=artwork ? s.drawing()->artwork.at(index).stack.group : row.stack.group;
        if ((groupsOnly && !folder) || (!artwork && stackGuide(row))) return;
        const auto version=s.version;
        const int scene=s.project.doc.activeScene;
        const int id=row.id;
        auto enable=[=,this](QAction *a,QString warning,QString help) {
            divider->setVisible(true);
            a->setVisible(true);
            a->setEnabled(warning.isEmpty());
            a->setToolTip(warning.isEmpty() ? help : warning);
            connect(a,&QAction::triggered,this,[=,this] {
                if (version!=s.version || scene!=s.project.doc.activeScene ||
                    at.row>=s.project.doc.layers.size() || s.project.doc.layers.at(at.row).id!=id ||
                    s.target.frame!=at.frame || !canChange()) return;
                if (prepare) prepare();
                s.select(at);
                if (a==edit) { if (editArtwork) editArtwork(); }
                else if (a==symbol) { if (editSymbol) editSymbol(); }
                else if (a==puppet) { if (animateArtwork) animateArtwork(); }
                else if (a==transform) { if (transformGroup) transformGroup(); }
                else bake(artwork,a==merge ? Bake::MergeDown : a==effects ? Bake::Effects : Bake::Rasterize);
            });
        };
        if (artwork && s.drawing()->artwork.at(index).graphic() && editArtwork)
            enable(edit,{},"Edit text or paths directly on the canvas.");
        if (!(artwork?s.drawing()->artwork.at(index).instance:row.instance).source.isEmpty() && editSymbol)
            enable(symbol,{},"Edit the shared source on the canvas. Changes affect all its instances.");
        if (folder && transformGroup)
            enable(transform,canTransformGroup(s,artwork,index) ? "" : "Choose a visible, unlocked group with artwork on an original frame.",
                   artwork ? "Transform every layer in this artwork group." : "Transform the group across all frames and keep its layers.");
        const Session probe{s.project,at,{},{},{},{}};
        if (artwork && !folder && animateArtwork && probe.artwork()) {
            const auto &art=*probe.artwork();
            puppet->setText(art.puppet ? "Edit Puppet Warp pins" : "Animate with Puppet Warp");
            enable(puppet,art.pixels.tiles.isEmpty() ? "Paint this artwork layer first." : probe.blocked(),
                   "Animate this artwork independently on the current drawing.");
        }
        const auto source=artwork?probe.artwork()->name:row.name;
        if (!groupsOnly) {
            const auto warning=layerops::bakeWarning(probe,artwork,true);
            const auto dest=warning.isEmpty() ? (artwork ?
                probe.drawing()->artwork.at(stackEnd(probe.drawing()->artwork,index)).name :
                probe.project.doc.layers.at(stackEnd(probe.project.doc.layers,index)).name) : QString{};
            enable(merge,warning,QString("%1 + %2 → %2. Combine both stacks into pixels %3.")
                .arg(source,dest,artwork?"in this drawing":"across the timeline. Sound stays linked"));
        }
        if (artwork && !folder && probe.artwork() && !probe.artwork()->effects.isEmpty())
            enable(effects,layerops::rasterizeEffectsWarning(probe,true),
                "Render this artwork’s pixel effects only. Animated effects split its hold. Other artwork stays editable.");
        if (!artwork && !folder && (!row.special() || row.graphic()) && !row.effects.isEmpty())
            enable(effects,layerops::rasterizeEffectsWarning(probe),
                "Flatten artwork and static effects on each drawing. Keep layer motion, opacity and timing.");
        raster->setText(folder ? "Rasterize group" : "Rasterize");
        if (artwork && !folder && probe.artwork() && probe.artwork()->special())
            enable(raster,layerops::bakeWarning(probe,true,false),
                "Convert this artwork to pixels. Animated content splits its hold. Other artwork stays editable.");
        if (folder || !artwork)
            enable(raster,layerops::bakeWarning(probe,artwork,false),artwork ?
                "Replace this group with one pixel layer in the current drawing." :
                "Replace with editable pixel drawings across the timeline.");
        impact->setVisible(canCopy || merge->isVisible() || raster->isVisible() || effects->isVisible());
        const auto *focus=effects->isVisible()?effects:merge->isEnabled() && merge->isVisible()?merge:raster;
        details->setText(source+"  ·  "+focus->text()+"\n"+focus->toolTip());
    });
}

void Layers::contextMenu(QPoint pos) {
    if (list->marking) return;
    auto *item=list->itemAt(pos);
    if (!item) return;
    if (!item->isSelected()) list->setCurrentItem(item,0,QItemSelectionModel::ClearAndSelect|QItemSelectionModel::Rows);
    if (!choose(item,0)) return;
    updateActions();
    auto *menu=new QMenu(this);
    menu->setObjectName("layerContextMenu");
    menu->setAttribute(Qt::WA_DeleteOnClose);
    auto direct=[&](QString name,Glyph icon,Edit action) {
        auto *a=menu->addAction(workspaceIcon(icon),name,this,[this,action]{edit(action);});
        a->setEnabled(batch().can(action));
    };
    menu->addAction(actions[Edit::Rename]);
    direct("Add layer",Glyph::Plus,Edit::Add);
    menu->addAction(actions[Edit::Duplicate]);
    menu->addAction(actions[Edit::Copy]);
    menu->addAction(actions[Edit::Paste]);
    layerCommands(menu);
    menu->addSeparator();
    menu->addAction(actions[Edit::Group]);
    menu->addAction(actions[Edit::Ungroup]);
    menu->addAction(actions[Edit::Clip]);
    menu->addSeparator();
    direct("Delete selected",Glyph::Trash,Edit::Remove);
    menu->popup(list->viewport()->mapToGlobal(pos));
}

void Layers::showTimelineMenu(int row,QPoint globalPosition) {
    const auto &doc=s.project.doc;
    if (row<0 || row>=doc.layers.size() || stackHidden(doc.layers,row)) return;
    const auto &layer=doc.layers.at(row);
    auto *menu=new QMenu(this);
    menu->setObjectName("timelineLayerMenu");
    menu->setAttribute(Qt::WA_DeleteOnClose);
    const auto selection=timelineBatch({row});
    auto add=[&](QString id,QString text,Glyph glyph,Edit action) {
        auto *a=menu->addAction(workspaceIcon(glyph),text,this,[this,row,action,version=s.version,id=layer.id]{
            const auto &rows=s.project.doc.layers;
            if (version!=s.version || row>=rows.size() || rows.at(row).id!=id || !canChange()) return;
            if (row!=s.target.row) s.select({row,s.target.frame,0});
            if (action==Edit::Rename && renameTimeline) renameTimeline(row);
            else edit(action,row);
        });
        a->setObjectName("timelineLayer"+id);
        a->setEnabled(selection.can(action) && (action!=Edit::Rename || bool(renameTimeline)));
    };
    add("Rename","Rename layer",Glyph::Edit,Edit::Rename);
    add("Add","Add layer",Glyph::Plus,Edit::Add);
    add("Duplicate","Duplicate layer",Glyph::Duplicate,Edit::Duplicate);
    add("Copy","Copy layer",Glyph::Copy,Edit::Copy);
    add("Paste",layer.stack.group && !layer.stack.collapsed?"Paste into group":"Paste above",Glyph::Paste,Edit::Paste);
    layerCommands(menu,row);
    menu->addSeparator();
    add("Visibility",layer.visible?"Hide layer":"Show layer",layer.visible?Glyph::EyeOff:Glyph::Eye,Edit::Show);
    add("Lock",layer.locked?"Unlock layer":"Lock layer",layer.locked?Glyph::Unlock:Glyph::Lock,Edit::Lock);
    add("Up","Move up",Glyph::Up,Edit::Up);
    add("Down","Move down",Glyph::Down,Edit::Down);
    if (layer.stack.group) {
        add("Collapse",layer.stack.collapsed?"Expand group":"Collapse group",Glyph::Layers,Edit::Collapse);
        add("Ungroup","Ungroup",Glyph::Layers,Edit::Ungroup);
    } else add("Group","Group layer",Glyph::Layers,Edit::Group);
    if (layer.stack.depth>0) add("Out","Move out of group",Glyph::Left,Edit::Out);
    add("Clip",layer.stack.clipped?"Release clipping":"Clip to layer below",Glyph::Clip,Edit::Clip);
    menu->addSeparator();
    add("Delete","Delete layer",Glyph::Trash,Edit::Remove);
    menu->popup(globalPosition);
}

void Layers::edit(Edit action,int timelineRow) {
    if (action==Edit::Rename) {renameCurrent();return;}
    const int level = opacity->value();
    if (action!=Edit::Copy && !canChange()) return;
    if ((timelineRow>=0 || (action != Edit::Show && action != Edit::Lock)) && prepare) prepare();
    applyEdit(action,timelineRow,level);
}

void Layers::applyEdit(Edit action,int timelineRow,int level) {
    const bool artwork=children && timelineRow<0;
    if (artwork && displayedDrawing != (s.drawing() ? s.drawing()->id : 0)) {
        sync();
        return;
    }
    const auto selection = timelineRow<0?batch():timelineBatch({timelineRow});
    if (!selection.can(action)) {
        sync();
        if (changed) changed();
        return;
    }
    if (action == Edit::Copy) {
        rowClipboard.clear();
        artClipboard.clear();
        clipboardSymbols.clear();
        clipboardSize = s.project.doc.size;
        if (artwork) artClipboard = selection.collect(s.drawing()->artwork);
        else {
            const auto &doc=s.project.doc;
            rowClipboard = selection.collect(doc.layers);
            // Clipboard rows can outlive this scene. Freeze external links
            // here so coincident IDs in another scene cannot attach them.
            QSet<int> included;
            for (const auto &row : std::as_const(rowClipboard)) included.insert(row.id);
            for (auto &row : rowClipboard) {
                if (row.parentId<=0 || included.contains(row.parentId)) continue;
                for (int i=0;i<doc.layers.size();++i) {
                    if (doc.layers[i].id!=row.id) continue;
                    row.parentOffset=parentSpace(doc,doc.size,i,s.target.frame);
                    row.parentId=-1;
                    break;
                }
            }
        }
        // The clipboard can cross projects. Collect nested links once so
        // refreshing action state never scans thousands of copied drawings.
        const auto remember=[this](const Instance &instance) {
            if (!instance.source.isEmpty()) clipboardSymbols.insert(instance.source);
        };
        for (const auto &art:std::as_const(artClipboard)) remember(art.instance);
        for (const auto &row:std::as_const(rowClipboard)) {
            remember(row.instance);
            for (const auto &drawing:row.drawings)
                for (const auto &art:drawing.artwork) remember(art.instance);
        }
        if (timelineRow<0) updateActions();
        return;
    }
    if (action == Edit::Add && !artwork) {
        if (s.addRow("Layer " + QString::number(s.project.doc.layers.size() + 1)) && timelineRow<0) {
            const QSignalBlocker guard(search);
            search->clear();
        }
        if (changed) changed();
        else sync();
        return;
    }
    if (action == Edit::Ungroup &&
        !(artwork ? s.drawing()->artwork.at(selection.roots.first()).motion :
                    s.project.doc.layers.at(selection.roots.first()).motion).empty() &&
        QMessageBox::question(this,"Ungroup animated layers",
            "Ungrouping removes this group’s transform and keyframes. Each child keeps its own motion. Continue?",
            QMessageBox::Yes | QMessageBox::Cancel,QMessageBox::Cancel) != QMessageBox::Yes) return;
    auto next = s.project.doc;
    auto target = s.target;
    QVector<int> moved;
    auto apply = [&](auto &items, auto &clipboard, int &index) {
        const auto &roots = selection.roots;
        if (!roots.contains(index)) index = roots.first();
        const bool visible = !items.at(index).visible;
        const bool locked = !items.at(index).locked;
        const bool clip = !std::all_of(roots.cbegin(), roots.cend(),
                                      [&](int i){ return items.at(i).stack.clipped; });
        if (action==Edit::Clip && !clip) {
            // A clipping chain is contiguous. Leaving a detached layer
            // midway through it would make it the new base for every layer
            // above. Lift the complete selected subtrees above the chain.
            const int first=roots.first();
            int top=first;
            for (int i=previousPaint(items,first);i>=0 && items.at(i).stack.clipped;i=previousPaint(items,i)) top=i;
            if (top!=first) {
                const int end=stackEnd(items,roots.last());
                for (int i:roots) {items[i].stack.clipped=false;moved.append(top+i-first);}
                std::rotate(items.begin()+top,items.begin()+first,items.begin()+end);
                index+=top-first;
                return true;
            }
        }
        switch (action) {
        case Edit::Duplicate: case Edit::Paste: case Edit::Remove: case Edit::Up: case Edit::Down:
        case Edit::Group: case Edit::Ungroup: case Edit::IntoAbove: case Edit::IntoBelow: case Edit::Out:
            index = selection.restructure(action, items, next, clipboard);
            if (action == Edit::Up || action == Edit::Down || action == Edit::IntoAbove ||
                action == Edit::IntoBelow || action == Edit::Out)
                for (int i : roots) moved.append(index + i - roots.first());
            return true;
        default: break;
        }
        bool modified = false;
        for (int i : roots) {
            auto &item = items[i];
            const auto before = item.stack;
            switch (action) {
            case Edit::Lock: item.locked = locked; modified = true; break;
            case Edit::Show: item.visible = visible; modified = true; break;
            case Edit::Opacity:
                modified |= writeOpacity(item,target.frame,level);
                break;
            case Edit::Collapse: item.stack.collapsed = !before.collapsed; break;
            case Edit::Clip: item.stack.clipped = clip; break;
            case Edit::MaskShow: item.stack.mask = Mask::Show; break;
            case Edit::MaskHide: item.stack.mask = Mask::Hide; break;
            case Edit::MaskInvert: item.stack.mask = Mask::Invert; break;
            default:
                if (action<Edit::Normal || layerops::editBlend(action)>=Blend::Count) return false;
                item.stack.blend=layerops::editBlend(action);
            }
            modified |= item.stack != before;
        }
        return modified;
    };
    bool modified = false;
    if (!artwork) {
        modified = apply(next.layers, rowClipboard, target.row);
        if (action == Edit::Remove || action == Edit::Paste || action == Edit::Ungroup) target.art = 0;
    } else {
        auto &row = next.layers[target.row];
        const int index = row.indexAt(target.frame);
        if (index < 0) {
            if (action == Edit::Add) modified = row.insert(next.blankDrawing(target.frame, target.frame + 1));
        } else {
            auto &art = row.drawings[index].artwork;
            if (action == Edit::Add) {
                target.art = selection.roots.first();
                const auto base = art.at(target.art).stack;
                const bool inside = base.group && !base.collapsed;
                Artwork added;
                added.pixels.size = next.size;
                added.stack.depth = base.depth + inside;
                added.name = "Artwork " + QString::number(art.size() + 1);
                target.art = inside ? target.art + 1 : stackInsertionPoint(art, target.art);
                art.insert(target.art, std::move(added));
                modified = true;
            } else if (action == Edit::SelectionMask) {
                target.art = selection.roots.first();
                modified = layerops::addMask(art, target.art, selectionMask(), next.size);
                if (!modified) QMessageBox::information(this, "Selection mask", "Select an area with nonzero coverage.");
            } else modified = apply(art, artClipboard, target.art);
        }
    }
    QString error;
    if (modified && (action == Edit::Paste || action == Edit::SelectionMask || action == Edit::Duplicate) &&
        !fitsStorage(next, error)) {
        QMessageBox::warning(this, "Layer limit", error);
        modified = false;
    }
    if (modified && !validHierarchy(next)) {
        QMessageBox::information(this,"Layer parenting",
            "Use Motion → Set parent… to detach linked children before removing a parent. "
            "Group changes must also keep the parent chain free of cycles.");
        modified=false;
    }
    if (modified && !validRigs(next)) {
        QMessageBox::information(this,"Character rig",
            "Reset custom bindings in Rig → Bind artwork before moving artwork outside its rig.");
        modified=false;
    }
    if (modified && s.commit(std::move(next), target)) {
        if (timelineRow>=0) moved.clear();
        else if (action==Edit::Add || action==Edit::Paste || action==Edit::Group) {
            const QSignalBlocker guard(search);
            search->clear();
        }
        if (!moved.isEmpty() || timelineRow>=0) clearSelection();
    } else moved.clear();
    if (changed) changed();
    else sync();
    if (!moved.isEmpty()) {
        const QSignalBlocker block(list);
        for (int i : moved) if (!nodes.at(i)->isHidden()) nodes.at(i)->setSelected(true);
        updateActions();
    }
}
} // namespace cel
