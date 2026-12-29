#include "pen_text.h"
#include "brush_picker.h"
#include "brush_list.h"
#include "workspace_icons.h"
#include <QtWidgets>
#include <algorithm>

namespace cel {
QIcon brushWrenchIcon() {
    QPixmap tile(48,48);
    tile.fill(Qt::transparent);
    QPainter p(&tile);
    p.scale(2,2);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(QPen(QColor(ui::text),1.65,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));
    QPainterPath wrench({20.9,6.1});
    wrench.lineTo(17.4,9.6);
    wrench.lineTo(14.4,6.6);
    wrench.lineTo(17.9,3.1);
    wrench.cubicTo(13.1,1.8,9.8,5.3,11.2,9.9);
    wrench.lineTo(3.7,17.4);
    wrench.cubicTo(1.7,19.4,4.6,22.3,6.6,20.3);
    wrench.lineTo(14.1,12.8);
    wrench.cubicTo(18.7,14.2,22.2,10.9,20.9,6.1);
    p.drawPath(wrench);
    p.end();
    return QIcon(tile);
}

BrushPicker::BrushPicker() {
    setObjectName("brushPicker");
    setCursor(Qt::PointingHandCursor);
    setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Fixed);
    setFixedHeight(34);
    setAutoDefault(false);
    popup=new QFrame(this,Qt::Popup);
    popup->setObjectName("brushPickerPopup");
    popup->setAccessibleName("Choose brush");
    popup->setStyleSheet(ui::style(R"(
        QFrame#brushPickerPopup{background:@panel;border:1px solid @edge;}
        QLineEdit#brushPickerSearch{background:@well;color:@text;padding:4px;border:1px solid @line;border-radius:4px;}
        QLineEdit#brushPickerSearch:focus{border-color:@accent;}
        QListWidget#brushPickerList{background:@well;color:@text;border:0;outline:none;}
        QScrollBar:vertical{background:@well;width:12px;margin:0;}
        QScrollBar::handle:vertical{background:#626870;min-height:18px;border-radius:4px;}
        QScrollBar::handle:vertical:hover{background:@dim;}
        QScrollBar::add-line:vertical,QScrollBar::sub-line:vertical{height:0;}
        QScrollBar::add-page:vertical,QScrollBar::sub-page:vertical{background:none;}
    )"));
    auto *box=new QVBoxLayout(popup);
    box->setContentsMargins(5,5,5,5);
    box->setSpacing(5);
    search=new QLineEdit;
    penText(search);
    search->setObjectName("brushPickerSearch");
    search->setPlaceholderText("Search brushes");
    search->setAccessibleName("Search brushes");
    search->setClearButtonEnabled(true);
    search->addAction(workspaceIcon(Glyph::Search),QLineEdit::LeadingPosition);
    box->addWidget(search);
    collections=new QButtonGroup(this);
    auto *filters=new QHBoxLayout;
    filters->setSpacing(3);
    box->addLayout(filters);
    for (const auto &name:QStringList{"All","Recent","Favorites"}) {
        auto *item=new QPushButton(name);
        item->setObjectName("brushPicker"+name);
        item->setAccessibleName(name+" brushes");
        item->setCheckable(true);
        item->setAutoDefault(false);
        item->setMinimumHeight(34);
        item->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Fixed);
        collections->addButton(item,filters->count());
        filters->addWidget(item,1);
    }
    collections->button(0)->setChecked(true);
    connect(collections,&QButtonGroup::idClicked,this,[this]{
        filter(search->text());
        list->setFocus();
    });
    list=new BrushList;
    list->setObjectName("brushPickerList");
    list->setAccessibleName("Brush presets");
    list->editable=list->reorderable=false;
    list->setDragDropMode(QAbstractItemView::NoDragDrop);
    list->setContextMenuPolicy(Qt::NoContextMenu);
    list->emptyMessage="No matching brushes";
    // Render lazily through the same delegate as Brush Studio. Library indices
    // stay stable while filtering, so scrolling back never repaints a stroke.
    list->render=[this](int index){return brushpreview::thumbnail(library.entries.at(index).preset);};
    list->favorite=[this](int index){
        if (!writable || index<0 || index>=library.entries.size()) return;
        auto &entry=library.entries[index];
        entry.favorite=!entry.favorite;
        QString error;
        if (!saveBrushLibrary(library,error)) {
            entry.favorite=!entry.favorite;
            QToolTip::showText(list->mapToGlobal(list->rect().center()),error,list);
            return;
        }
        for (int i=0;i<list->count();++i) {
            auto *item=list->item(i);
            if (item->data(BrushList::Index).toInt()!=index) continue;
            if (collections->checkedId()==2 && !entry.favorite) delete list->takeItem(i);
            else item->setData(BrushList::Star,entry.favorite);
            break;
        }
        list->viewport()->update();
    };
    box->addWidget(list,1);
    popup->installEventFilter(this);
    search->installEventFilter(this);
    list->installEventFilter(this);
    connect(this,&QPushButton::clicked,this,&BrushPicker::open);
    connect(search,&QLineEdit::textChanged,this,&BrushPicker::filter);
    connect(list,&QListWidget::itemClicked,this,[this](QListWidgetItem *item){choose(list->row(item));});
    sync(Brush{});
}

void BrushPicker::sync(const Brush &brush,double width,double strength) {
    const Preset preset{brush,width,strength};
    if (!sample.isNull() && current==preset && lightSample==ui::lightMode) return;
    lightSample=ui::lightMode;
    current=preset;
    sample=brushpreview::thumbnail(current);
    setText(brush.name);
    setShortcut({});
    setAccessibleName("Brush: "+brush.name);
    setToolTip("Choose brush · "+brush.name.toHtmlEscaped());
    update();
}

void BrushPicker::paintEvent(QPaintEvent *) {
    QStylePainter p(this);
    QStyleOptionButton opt;
    initStyleOption(&opt);
    opt.text.clear();
    if (popup->isVisible()) opt.state|=QStyle::State_Sunken;
    p.drawControl(QStyle::CE_PushButton,opt);
    p.setPen(QColor(isEnabled() ? ui::text : ui::dim));
    const int split=std::min(width()/2,fontMetrics().horizontalAdvance(text())+16);
    const auto label=rect().adjusted(10,0,split-width(),0);
    p.drawText(label,Qt::AlignVCenter|Qt::AlignLeft,fontMetrics().elidedText(text(),Qt::ElideRight,label.width()));
    p.setRenderHint(QPainter::SmoothPixmapTransform);
    p.drawPixmap(rect().adjusted(split+3,5,-24,-5),sample);
    p.setRenderHint(QPainter::Antialiasing);
    const int x=width()-13,y=height()/2;
    p.setPen(QPen(QColor(ui::muted),1.5,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));
    p.drawPolyline(QPolygon{{x-4,y-2},{x,y+2},{x+4,y-2}});
}

void BrushPicker::open() {
    if (popup->isVisible()) {popup->close();return;}
    const bool isolated=BrushList::isolatedRun();
    auto loaded=isolated ? std::optional(BrushLibrary::defaults()) : loadBrushLibrary();
    writable=loaded.has_value() && !isolated;
    list->editable=writable;
    library=loaded ? std::move(*loaded) : BrushLibrary::defaults();
    search->setPlaceholderText(loaded ? "Search brushes" : "Library unavailable · built-ins only");
    {
        const QSignalBlocker block(search);
        search->clear();
    }
    filter({});
    const auto area=screen()->availableGeometry();
    const auto anchor=mapToGlobal(QPoint());
    const int top=anchor.y()+height()+3;
    const int below=area.bottom()+1-top,above=anchor.y()-3-area.top();
    const int w=std::min(area.width(),std::max(276,width()));
    const int h=std::min(7*std::max(52,list->sizeHintForRow(0))+search->sizeHint().height()+
                         collections->button(0)->height()+22,std::max(above,below));
    // Stay anchored to the button even for a left-handed workspace, and
    // align with the outer window edge if the row is narrower than the list.
    const auto visible=window()->geometry().intersected(area);
    const auto bounds=visible.width()>=w ? visible : area;
    const int x=std::clamp(anchor.x(),bounds.left(),bounds.right()+1-w);
    popup->setGeometry(x,below>=h ? top : anchor.y()-3-h,w,h);
    popup->show();
    list->setFocus(Qt::PopupFocusReason);
    if (list->currentItem()) list->scrollToItem(list->currentItem(),QAbstractItemView::PositionAtCenter);
    update();
}

void BrushPicker::filter(const QString &text) {
    const auto query=text.trimmed();
    list->clear();
    int active=-1;
    const int scope=collections->checkedId();
    list->emptyMessage=!query.isEmpty() ? "No matching brushes" :
        scope==1 ? "Apply a brush to see it here." : "Tap a star in All to favorite a brush.";
    QVector<int> matched;
    for (int i=0;i<library.entries.size();++i) {
        const auto &entry=library.entries.at(i);
        if ((scope==1 && !entry.recent) || (scope==2 && !entry.favorite)) continue;
        const auto &brush=entry.preset.brush;
        if (!brush.name.contains(query,Qt::CaseInsensitive) && !entry.folder.contains(query,Qt::CaseInsensitive)) continue;
        matched.append(i);
    }
    if (scope==1) std::sort(matched.begin(),matched.end(),[this](int a,int b){
        return library.entries.at(a).recent<library.entries.at(b).recent;
    });
    for (int i:std::as_const(matched)) {
        const auto &entry=library.entries.at(i);
        const auto &brush=entry.preset.brush;
        auto *item=new QListWidgetItem(brush.name,list);
        item->setData(BrushList::Index,i);
        item->setData(BrushList::Width,entry.preset.width);
        item->setData(BrushList::Star,entry.favorite);
        item->setData(BrushList::Custom,!entry.builtIn);
        item->setToolTip((entry.folder.isEmpty() ? brush.name : entry.folder+" · "+brush.name).toHtmlEscaped());
        if (brush==current.brush) active=list->row(item);
    }
    list->setCurrentRow(active>=0 || (!scope && query.isEmpty()) ? active : 0);
    list->viewport()->update();
}

void BrushPicker::choose(int row) {
    if (!popup->isVisible() || !list->item(row)) return;
    const int index=list->item(row)->data(BrushList::Index).toInt();
    const auto preset=library.entries.at(index).preset;
    QString error;
    // A recent-list write failure should not prevent using the chosen preset.
    if (writable && library.entries.at(index).recent!=1) {
        library.used(index);
        saveBrushLibrary(library,error);
    }
    popup->close();
    sync(preset.brush,preset.width,preset.strength);
    if (!error.isEmpty()) QToolTip::showText(mapToGlobal(rect().bottomLeft()),error,this);
    if (selected) selected(preset);
}

void BrushPicker::keyPressEvent(QKeyEvent *event) {
    if (event->key()==Qt::Key_Down || event->key()==Qt::Key_Return || event->key()==Qt::Key_Enter) open();
    else QPushButton::keyPressEvent(event);
}

bool BrushPicker::eventFilter(QObject *target,QEvent *event) {
    if (target==popup && event->type()==QEvent::Hide) {
        list->clear();
        list->previews.clear();
        library={};
        update();
    }
    if (target==popup && event->type()==QEvent::MouseButtonPress) {
        // Do not replay an outside click as a canvas stroke or a second open.
        popup->setAttribute(Qt::WA_NoMouseReplay);
    }
    if (event->type()==QEvent::ShortcutOverride || event->type()==QEvent::KeyPress) {
        auto *press=static_cast<QKeyEvent *>(event);
        const int key=press->key();
        const bool enter=key==Qt::Key_Return || key==Qt::Key_Enter || (key==Qt::Key_Space && target==list);
        const bool arrow=target!=popup && (key==Qt::Key_Up || key==Qt::Key_Down);
        const bool type=target==list && !press->text().isEmpty() && press->text().front().isPrint() &&
            !(press->modifiers() & (Qt::ControlModifier|Qt::MetaModifier));
        if (key==Qt::Key_Escape || enter || arrow || type) {
            event->accept();
            if (event->type()==QEvent::ShortcutOverride) return true;
            if (key==Qt::Key_Escape) popup->close();
            else if (enter) choose(list->currentRow());
            else if (arrow) {
                if (target==list) return false;
                list->setFocus();
                QApplication::sendEvent(list,event);
            } else {
                search->setFocus();
                search->insert(press->text());
            }
            return true;
        }
    }
    return QPushButton::eventFilter(target,event);
}
} // namespace cel
