#include "workspace_panel.h"
#include "ui_theme.h"
#include "shortcut_panel.h"
#include "workspace_icons.h"
#include "pen_text.h"
#include "pen_value.h"
#include <QSpinBox>
#include <QComboBox>
#include <QCheckBox>
#include <QLabel>
#include <QKeyEvent>
#include <QLineEdit>
#include <QListWidget>
#include <QScopedValueRollback>
#include <QSignalBlocker>
#include <QSlider>
#include <QStackedWidget>
#include <QVBoxLayout>

namespace cel {
namespace {
QWidget *workspaceValue(QSlider *slider,QString caption,QString suffix) {
    auto *amount=new QSpinBox;
    amount->setObjectName(slider->objectName()+"Value");
    amount->setAccessibleName(caption);
    amount->setRange(slider->minimum(),slider->maximum());
    amount->setSuffix(suffix);
    amount->setKeyboardTracking(false);
    amount->setValue(slider->value());
    QObject::connect(slider,&QSlider::valueChanged,amount,&QSpinBox::setValue);
    QObject::connect(amount,&QSpinBox::valueChanged,slider,&QSlider::setValue);
    return penRow(caption,amount,slider);
}
QHBoxLayout *line(QVBoxLayout *column,int gap=5) {
    auto *row=new QHBoxLayout;
    row->setSpacing(gap);column->addLayout(row);
    return row;
}
QLabel *label(QBoxLayout *row,QString text,bool muted=false) {
    auto *l=new QLabel(text);
    if (muted) l->setStyleSheet(ui::style("color:@muted;font-size:11px;"));
    row->addWidget(l);
    return l;
}
QPushButton *icon(QBoxLayout *row,QString id,Glyph glyph,QString hint) {
    auto *button=new QPushButton;
    button->setObjectName("workspace"+id);
    iconButton(button,glyph,hint,28);
    row->addWidget(button);
    return button;
}
QPushButton *textButton(QBoxLayout *row,QString id,QString text,Glyph glyph,bool toggle=false) {
    auto *button=new QPushButton(workspaceIcon(glyph),text);
    button->setObjectName("workspace"+id);
    button->setCheckable(toggle);
    button->setCursor(Qt::PointingHandCursor);
    button->setFocusPolicy(Qt::TabFocus);
    row->addWidget(button,1);
    return button;
}
QWidget *bar(QStackedWidget *stack) {
    auto *widget=new QWidget;
    auto *layout=new QHBoxLayout(widget);
    layout->setContentsMargins(0,0,0,0);
    layout->setSpacing(4);
    stack->addWidget(widget);
    return widget;
}

// All positions are relative to the preview, independent of monitor scale.
class LayoutPreview final : public QWidget {
    const WorkspaceLayout &layout;
public:
    explicit LayoutPreview(const WorkspaceLayout &l):layout(l) {
        setFixedHeight(114);
        setAccessibleName("Layout preview");
    }
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        auto block=[&](QRectF bounds,QColor color,double r=3){
            p.setPen(Qt::NoPen);p.setBrush(color);p.drawRoundedRect(bounds,r,r);
        };
        block(rect(),QColor(ui::well),9);
        const double w=std::min(width()-24,238),h=height()-14;
        QRectF area((width()-w)*.5,7,w,h);
        const QColor panel(ui::control),key(ui::waveform),accent(ui::accent);
        if (layout.inspector) {
            const double side=qRound(layout.inspectorWidth*w/1280.);
            const double x=layout.inspectorLeft?area.left():area.right()-side;
            block({x,area.top(),side,h},panel);
            block({x+5,area.top()+6,side-10,10},QColor(ui::selected));
            for (int i=0;i<3;++i) {
                const double y=area.top()+24+i*9;
                block({x+6,y,side-12,2},QColor(ui::dim));
                block({x+6,y,(side-12)*(.34+.22*i),2},key);
            }
            for (int i=0;i<4;++i) block({x+5,area.top()+54+11*i,side-10,8},QColor(i==1?ui::edge:ui::line));
            if (layout.inspectorLeft) area.setLeft(x+side+3);else area.setRight(x-3);
        }
        if (layout.header) {
            block({area.left(),area.top(),area.width(),8},panel);
            block({area.right()-10,area.top()+2,6,4},key,1);
            area.adjust(0,11,0,0);
        }
        if (layout.timeline) {
            const double th=std::min(area.height()*.56,std::max(18.,layout.timelineHeight*h/850.));
            const double y=area.bottom()-th;
            block({area.left(),y,area.width(),th},panel);
            for (int i=0;i<3;++i) {
                const double start=area.left()+6+(i*13);
                block({start,y+3+i*(th-4)/3,area.width()*(.62-.06*i),(th-4)/3-1.5},i==1?QColor(ui::edge):QColor(ui::dim),1);
            }
            block({area.center().x(),y,1.5,th},QColor(ui::playhead),0);
            area.setBottom(y-3);
        }
        if (layout.tools && layout.order.size()>layout.hidden.size()) {
            const double x=layout.toolsRight?area.right()-11:area.left();
            block({x,area.top(),11,area.height()},panel);
            for (int i=0;i<layout.order.size()-layout.hidden.size() && 8+i*7<area.height();++i)
                block({x+3,area.top()+3+i*7,5,5},i==0?accent:QColor(ui::dim),1);
            if (layout.toolsRight) area.setRight(x-3);else area.setLeft(x+14);
        }
        block(area,QColor(ui::panel));
        const auto size=std::min(54.,area.height()-8);
        QRectF film(0,0,size*1.48,size*.84);
        film.moveCenter(area.center());
        block(film,QColor(ui::selected));
        p.setBrush(accent);
        p.drawEllipse(film.topRight()+QPointF(-.28*size,.22*size),size*.084,size*.084);
        p.setBrush(key);
        p.drawPolygon(QPolygonF{film.bottomLeft(),film.center()+QPointF(-size*.24,-size*.12),
                                film.center()+QPointF(size*.08,size*.14),film.center()+QPointF(.29*size,0),
                                film.bottomRight()});
    }
};
}

WorkspacePanel::WorkspacePanel(WorkspaceProfiles &profiles,ShortcutMap &map,QWidget *parent)
    :QWidget(parent),profiles(profiles) {
    setObjectName("workspacePanel");
    setAttribute(Qt::WA_StyledBackground);
    setStyleSheet(ui::style(R"(
        QWidget#workspacePanel{background:@panel;border:1px solid @line;border-radius:12px;}
        QWidget#workspacePanel QStackedWidget,QWidget#layoutPage,QWidget#toolPage,QWidget#workspaceHeading{background:transparent;}
        QPushButton#workspaceLayout,QPushButton#workspaceShortcuts{font-weight:600;padding:7px;background:@control;}
        QPushButton#workspaceLayout:checked,QPushButton#workspaceShortcuts:checked{background:@selected;border:1px solid @edge;color:@onSelected;}
    )"));
    auto *column=new QVBoxLayout(this);
    column->setContentsMargins(13,12,13,12);column->setSpacing(12);
    auto *tabs=line(column,6);
    layouts=textButton(tabs,"Layout","Layout",Glyph::Workspace,true);
    keyboard=textButton(tabs,"Shortcuts","Shortcuts",Glyph::Keyboard,true);
    appearance=icon(tabs,"Appearance",Glyph::Colors,"Appearance and tool defaults");
    appearance->setCheckable(true);
    auto *close=icon(tabs,"Close",Glyph::Close,"Close workspace settings");
    pages=new QStackedWidget;
    column->addWidget(pages,1);
    buildLayout();
    buildTools();
    appearancePage=new QWidget;
    pages->addWidget(appearancePage);
    auto *settings=new QVBoxLayout(appearancePage);
    settings->setContentsMargins(2,2,2,2);
    settings->setSpacing(12);
    settings->addWidget(new QLabel("Appearance and tool defaults"));
    const auto toggle=[this,&settings](QString id,QString caption,bool WorkspaceLayout::*member) {
        auto *check=new QCheckBox(caption);
        check->setObjectName("workspace"+id);
        settings->addWidget(check);
        connect(check,&QCheckBox::clicked,this,[this,member](bool value) {
            this->profiles.current.*member=value;
            apply();
        });
        return check;
    };
    const auto slider=[this,settings](QString id,QString caption,int WorkspaceLayout::*member) {
        auto *field=new QSlider(Qt::Horizontal);
        field->setRange(0,100);
        field->setObjectName("workspace"+id);
        field->setAccessibleName(caption);
        settings->addWidget(workspaceValue(field,caption,"%"));
        connect(field,&QSlider::valueChanged,this,[this,member](int value){
            if (syncing) return;
            this->profiles.current.*member=value;
            apply();
        });
        return field;
    };
    auto *light=toggle("Light","Light workspace",&WorkspaceLayout::light);
    auto *context=slider("Context","Symbol context",&WorkspaceLayout::contextOpacity);
    auto *darkness=slider("Darkness","Outside camera",&WorkspaceLayout::cameraDarkness);
    auto *shade=toggle("AlwaysShade","Darken outside the camera while editing",&WorkspaceLayout::alwaysShade);
    auto *thumb=toggle("Thumbnails","Drawing thumbnails",&WorkspaceLayout::thumbnails);
    auto *wrap=toggle("Wrap","Wrap onion skins at range edges",&WorkspaceLayout::wrapOnions);
    auto *link=toggle("Link","Link onion skin opacity",&WorkspaceLayout::linkOnions);
    auto *keys=textButton(line(settings),"Keyframes","Keyframing preferences",Glyph::Key);
    settings->addStretch();
    auto *back=textButton(line(settings),"AppearanceBack","Back to layout",Glyph::Left);
    keyPage=new QWidget;
    pages->addWidget(keyPage);
    settings=new QVBoxLayout(keyPage);
    settings->setContentsMargins(2,2,2,2);
    settings->setSpacing(13);
    settings->addWidget(new QLabel("Keyframe insertion"));
    auto *autoKey=toggle("AutoKey","Auto key",&WorkspaceLayout::autoKey);
    auto *anchor=toggle("AnchorFirst","Anchor first on automatic edits",&WorkspaceLayout::anchorFirst);
    auto *manual=toggle("ManualFirst","Anchor manually inserted Motion keys",&WorkspaceLayout::manualFirst);
    manual->setToolTip("On the first Motion diamond or Key pose, also store the original value on the first frame.");
    settings->addSpacing(6);
    settings->addWidget(new QLabel("Timeline visibility"));
    auto *summary=toggle("SummaryAlways","Always show layer summary rows",&WorkspaceLayout::summaryAlways);
    summary->setToolTip("Turn off to hide the summary for a single unkeyed layer without effects.");
    auto *all=toggle("AllKeyLayers","Show all layers",&WorkspaceLayout::allKeyLayers);
    auto *keyed=toggle("KeyedOnly","Only keyed properties",&WorkspaceLayout::keyedOnly);
    auto *focus=toggle("SelectedEffectOnly","Only properties of the selected effect",&WorkspaceLayout::selectedEffectOnly);
    focus->setToolTip("Limit the selected layer to its active effect. The layer summary follows the same filter.");
    settings->addStretch();
    auto *done=textButton(line(settings),"KeysBack","Back to appearance",Glyph::Left);
    connect(keys,&QPushButton::clicked,this,[this]{showPage(keyPage);});
    connect(done,&QPushButton::clicked,this,[this]{showPage(appearancePage);});
    connect(back,&QPushButton::clicked,this,[this]{showPage(layoutPage);});
    connect(appearance,&QPushButton::clicked,this,[this]{showPage(appearancePage);});
    syncAppearance=[=,this]{
        const auto &l=this->profiles.current;
        light->setChecked(l.light);
        context->setValue(l.contextOpacity);
        darkness->setValue(l.cameraDarkness);
        shade->setChecked(l.alwaysShade);
        thumb->setChecked(l.thumbnails);
        wrap->setChecked(l.wrapOnions);
        link->setChecked(l.linkOnions);
        autoKey->setChecked(l.autoKey);
        anchor->setChecked(l.anchorFirst);
        manual->setChecked(l.manualFirst);
        summary->setChecked(l.summaryAlways);
        all->setChecked(l.allKeyLayers);
        keyed->setChecked(l.keyedOnly);
        focus->setChecked(l.selectedEffectOnly);
    };
    shortcuts=new ShortcutPanel(map,pages);
    pages->addWidget(shortcuts);
    connect(layouts,&QPushButton::clicked,this,[this]{showPage(layoutPage);});
    connect(keyboard,&QPushButton::clicked,this,[this]{showPage(shortcuts);});
    connect(close,&QPushButton::clicked,this,[this]{closeRequested();});
    hide();
}

void WorkspacePanel::buildLayout() {
    layoutPage=new QWidget;
    layoutPage->setObjectName("layoutPage");
    pages->addWidget(layoutPage);
    auto *column=new QVBoxLayout(layoutPage);
    column->setContentsMargins(0,0,0,0);column->setSpacing(7);
    title=new QStackedWidget;
    title->setFixedHeight(32);
    title->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Fixed);
    column->addWidget(title);
    auto *row=static_cast<QHBoxLayout *>(bar(title)->layout());
    selector=new QComboBox;
    selector->setObjectName("workspacePresets");
    selector->setAccessibleName("Layout preset");
    selector->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    selector->setFocusPolicy(Qt::NoFocus);
    row->addWidget(selector,1);
    save=icon(row,"SaveAs",Glyph::Plus,"Save as a new layout");
    overwrite=icon(row,"Save",Glyph::Save,"Update this saved layout");
    erase=icon(row,"Delete",Glyph::Trash,"Delete this saved layout");
    auto *input=static_cast<QHBoxLayout *>(bar(title)->layout());
    name=new QLineEdit;
    name->setObjectName("workspaceName");
    penText(name);
    name->installEventFilter(this);
    name->setMaxLength(40);name->setPlaceholderText("New layout name");
    name->setAccessibleName("New layout name");input->addWidget(name,1);
    auto *accept=icon(input,"Create",Glyph::Check,"Save layout");
    auto *dismiss=icon(input,"Cancel",Glyph::Close,"Cancel");
    auto *question=static_cast<QHBoxLayout *>(bar(title)->layout());
    confirm=label(question,{});
    confirm->setTextFormat(Qt::PlainText);
    confirm->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Fixed);
    question->setStretch(0,1);
    auto *remove=icon(question,"ConfirmDelete",Glyph::Trash,"Confirm deletion");
    remove->setIcon(workspaceIcon(Glyph::Trash,QColor(ui::danger)));
    auto *keep=icon(question,"Keep",Glyph::Close,"Keep layout");
    connect(selector,&QComboBox::activated,this,[this](int index){
        if (profiles.select(selector->itemData(index).toString())) apply();
    });
    connect(save,&QPushButton::clicked,this,[this]{
        QString suggested="My layout";
        const auto used=profiles.names();
        for (int i=2;used.contains(suggested,Qt::CaseInsensitive);++i) suggested=QString("My layout %1").arg(i);
        title->setCurrentIndex(1);
        name->setText(suggested);
        name->setFocus();
        name->selectAll();
    });
    connect(overwrite,&QPushButton::clicked,this,[this]{
        if (profiles.store(profiles.active)) apply();
    });
    connect(name,&QLineEdit::returnPressed,accept,&QPushButton::click);
    connect(accept,&QPushButton::clicked,this,[this]{
        const auto value=name->text().trimmed();
        if (value.isEmpty() || profiles.names().contains(value,Qt::CaseInsensitive)) {
            message->setText("Enter a unique layout name.");name->selectAll();name->setFocus();
        } else if (!profiles.store(value)) message->setText("Choose another name or remove an unused layout.");
        else {title->setCurrentIndex(0);apply();}
    });
    connect(erase,&QPushButton::clicked,this,[this]{
        confirm->setText(confirm->fontMetrics().elidedText("Delete “"+profiles.active+"”?",Qt::ElideMiddle,246));
        title->setCurrentIndex(2);
    });
    connect(remove,&QPushButton::clicked,this,[this]{
        title->setCurrentIndex(0);
        if (profiles.remove(profiles.active)) apply();
    });
    for (auto *b:{keep,dismiss}) connect(b,&QPushButton::clicked,this,[this]{cancel();});
    preview=new LayoutPreview(profiles.current);
    column->addWidget(preview);
    const auto toggle=[this](QHBoxLayout *row,QString id,QString text,bool WorkspaceLayout::*value){
        auto *b=icon(row,id,Glyph::Eye,"Show or hide "+text.toLower());
        b->setCheckable(true);
        label(row,text);
        row->addStretch();
        connect(b,&QPushButton::clicked,this,[this,value](bool on){
            profiles.current.*value=on;
            apply();
        });
        return b;
    };
    const auto side=[this](QHBoxLayout *row,QString id,bool WorkspaceLayout::*field,bool flag){
        auto *b=new QPushButton(id.endsWith("Left")?"Left":"Right");
        b->setCheckable(true);b->setFixedWidth(67);
        b->setCursor(Qt::PointingHandCursor);
        b->setObjectName("workspace"+id);
        row->addWidget(b);
        connect(b,&QPushButton::clicked,this,[this,field,flag]{
            profiles.current.*field=flag;
            apply();
        });
        return b;
    };
    const auto slider=[this,column](QString id,QString description,int low,int high,int WorkspaceLayout::*field){
        auto *s=new QSlider(Qt::Horizontal);
        s->setRange(low,high);s->setObjectName("workspace"+id);
        s->setAccessibleName(id);s->setFocusPolicy(Qt::NoFocus);
        column->addWidget(workspaceValue(s,description," px"));
        connect(s,&QSlider::valueChanged,this,[this,field](int v){
            if (syncing) return;
            profiles.current.*field=v;
            apply();
        });
        return s;
    };
    auto *strip=line(column);
    tools=toggle(strip,"Tools","Tool strip",&WorkspaceLayout::tools);
    toolsLeft=side(strip,"ToolsLeft",&WorkspaceLayout::toolsRight,false);
    toolsRight=side(strip,"ToolsRight",&WorkspaceLayout::toolsRight,true);
    auto *dock=line(column);
    inspector=toggle(dock,"Inspector","Inspector",&WorkspaceLayout::inspector);
    inspectorLeft=side(dock,"InspectorLeft",&WorkspaceLayout::inspectorLeft,true);
    inspectorRight=side(dock,"InspectorRight",&WorkspaceLayout::inspectorLeft,false);
    widthSlider=slider("InspectorWidth","Inspector width",285,440,&WorkspaceLayout::inspectorWidth);
    auto *tracks=line(column);
    timeline=toggle(tracks,"Timeline","Timeline",&WorkspaceLayout::timeline);
    heightSlider=slider("TimelineHeight","Timeline height",100,480,&WorkspaceLayout::timelineHeight);
    header=toggle(line(column),"Header","Top bar",&WorkspaceLayout::header);
    auto *controls=line(column);
    editTools=textButton(controls,"EditTools","Customize tools",Glyph::Sliders);
    auto *reset=icon(controls,"Restore",Glyph::Reset,"Restore selected preset");
    restore=reset;
    connect(editTools,&QPushButton::clicked,this,[this]{showPage(toolPage);});
    connect(reset,&QPushButton::clicked,this,[this]{
        if (profiles.select(profiles.active)) apply();
    });
    column->addStretch(1);
    message=label(line(column),"",true);
    message->setWordWrap(true);message->setTextFormat(Qt::PlainText);
}


bool WorkspacePanel::eventFilter(QObject *obj,QEvent *event) {
    // Return belongs to the name field even when it is a play shortcut.
    if (obj==name && event->type()==QEvent::ShortcutOverride) {
        const int key=static_cast<QKeyEvent *>(event)->key();
        if (key==Qt::Key_Return || key==Qt::Key_Enter) {
            event->accept();
            return true;
        }
    }
    return QWidget::eventFilter(obj,event);
}

void WorkspacePanel::buildTools() {
    toolPage=new QWidget;
    toolPage->setObjectName("toolPage");
    pages->addWidget(toolPage);
    auto *column=new QVBoxLayout(toolPage);
    column->setContentsMargins(0,0,0,0);column->setSpacing(8);
    auto *titleRow=line(column);
    auto *done=icon(titleRow,"Back",Glyph::Left,"Back to layout");
    label(titleRow,"Tool strip")->setStyleSheet("font-weight:600;font-size:14px;");
    titleRow->addStretch();
    earlier=icon(titleRow,"Earlier",Glyph::Up,"Move tool up");
    later=icon(titleRow,"Later",Glyph::Down,"Move tool down");
    connect(earlier,&QPushButton::clicked,this,[this]{move(-1);});
    connect(later,&QPushButton::clicked,this,[this]{move(1);});
    connect(done,&QPushButton::clicked,this,[this]{showPage(layoutPage);});
    list=new QListWidget;
    list->setObjectName("workspaceToolList");
    list->setAccessibleName("Tool order and visibility");
    list->setDragDropMode(QAbstractItemView::InternalMove);
    list->setDefaultDropAction(Qt::MoveAction);
    list->setSelectionMode(QAbstractItemView::SingleSelection);
    list->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    list->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    list->setIconSize({19,19});
    list->setStyleSheet(ui::style(R"(
        QListWidget{background:@well;border:1px solid @line;border-radius:7px;padding:3px;outline:none;}
        QListWidget::item{padding:4px 7px;border-radius:4px;}
        QListWidget::item:hover{background:@hover;}
        QListWidget::item:selected{background:@selected;color:@onSelected;}
        QListWidget::indicator{width:22px;height:22px;}
    )"));
    column->addWidget(list,1);
    connect(list,&QListWidget::currentRowChanged,this,[this](int i){
        earlier->setEnabled(i>0);later->setEnabled(i>=0 && i+1<list->count());
    });
    connect(list,&QListWidget::itemChanged,this,[this]{readTools();});
    connect(list->model(),&QAbstractItemModel::rowsMoved,this,[this]{readTools();});
    auto *footer=line(column);
    label(footer,"Drag to reorder  ·  Check to show",true);
    footer->addStretch();
    auto *reset=icon(footer,"ResetTools",Glyph::Reset,"Show all tools in standard order");
    connect(reset,&QPushButton::clicked,this,[this]{
        auto &l=profiles.current;
        l.order=workspaceTools();l.hidden.clear();l.tools=true;
        syncTools();apply();
    });
}

void WorkspacePanel::syncTools() {
    QScopedValueRollback<bool> guard(syncing,true);
    if (syncAppearance) syncAppearance();
    const auto &l=profiles.current;
    list->clear();
    for (const auto &id:l.order) {
        const auto key=toolShortcut(id);
        const auto caption=QString(id).remove("…");
        auto *item=new QListWidgetItem(toolIcon(id),caption,list);
        item->setData(Qt::UserRole,id);
        item->setToolTip(key.isEmpty()?caption:caption+"   "+key);
        item->setFlags((item->flags()|Qt::ItemIsUserCheckable|Qt::ItemIsDragEnabled)&~Qt::ItemIsDropEnabled);
        item->setCheckState(l.hidden.contains(id)?Qt::Unchecked:Qt::Checked);
    }
    list->setCurrentRow(0);
}

void WorkspacePanel::readTools() {
    if (syncing || list->count()!=workspaceTools().size()) return;
    auto &l=profiles.current;
    l.order.clear();l.hidden.clear();
    for (int i=0;i<list->count();++i) {
        const auto *item=list->item(i);
        const auto id=item->data(Qt::UserRole).toString();
        l.order.append(id);
        if (item->checkState()!=Qt::Checked) l.hidden.append(id);
    }
    l.tools=l.hidden.size()!=l.order.size();
    apply();
}

void WorkspacePanel::move(int step) {
    const int i=list->currentRow(),j=i+step;
    if (i<0 || j<0 || j>=list->count()) return;
    auto *item=list->takeItem(i);
    list->insertItem(j,item);
    list->setCurrentRow(j);
    readTools();
}

void WorkspacePanel::open(bool keys) {
    show();raise();
    showPage(keys?static_cast<QWidget *>(shortcuts):layoutPage);
}

void WorkspacePanel::focusShortcut(const QString &id) {
    if (pages->currentWidget()!=shortcuts) showPage(shortcuts);
    shortcuts->focusCommand(id);
}

int WorkspacePanel::preferredHeight() const {
    return pages->currentWidget()==layoutPage ? 490 : 588;
}

void WorkspacePanel::showPage(QWidget *page) {
    title->setCurrentIndex(0);
    pages->setCurrentWidget(page);
    if (pageChanged) pageChanged();
    layouts->setChecked(page==layoutPage || page==toolPage);
    appearance->setChecked(page==appearancePage || page==keyPage);
    keyboard->setChecked(page==shortcuts);
    if (page==shortcuts) {shortcuts->refresh();shortcuts->focusSearch();}
    else if (page==toolPage) syncTools();
    else sync();
}

bool WorkspacePanel::cancel() {
    if (pages->currentWidget()==shortcuts) return shortcuts->cancel();
    if (pages->currentWidget()==keyPage) {showPage(appearancePage);return true;}
    if (pages->currentWidget()==toolPage || pages->currentWidget()==appearancePage) {showPage(layoutPage);return true;}
    if (title->currentIndex()!=0) {title->setCurrentIndex(0);sync();return true;}
    return false;
}

void WorkspacePanel::sync() {
    QScopedValueRollback<bool> guard(syncing,true);
    if (syncAppearance) syncAppearance();
    const auto &l=profiles.current;
    const bool custom=profiles.custom(profiles.active),modified=profiles.modified();
    const auto names=profiles.names();
    if (selector->count()!=names.size() || selector->findData(profiles.active)<0) {
        selector->clear();
        for (const auto &id:names) selector->addItem(id,id);
    }
    for (int i=0;i<selector->count();++i)
        selector->setItemText(i,names.at(i)+(names.at(i)==profiles.active && modified?"  •":""));
    selector->setCurrentIndex(names.indexOf(profiles.active));
    overwrite->setVisible(custom);overwrite->setEnabled(modified);
    erase->setVisible(custom);restore->setEnabled(modified);
    const auto visibility=[](QPushButton *b,bool show){
        b->setChecked(show);
        b->setIcon(workspaceIcon(show ? Glyph::Eye : Glyph::EyeOff,QColor(show?ui::accent:ui::dim)));
    };
    visibility(header,l.header);visibility(tools,l.tools);visibility(timeline,l.timeline);
    visibility(inspector,l.inspector);
    inspectorLeft->setChecked(l.inspectorLeft);inspectorRight->setChecked(!l.inspectorLeft);
    toolsLeft->setChecked(!l.toolsRight);toolsRight->setChecked(l.toolsRight);
    widthSlider->setValue(l.inspectorWidth);widthSlider->parentWidget()->setEnabled(l.inspector);
    heightSlider->setValue(l.timelineHeight);heightSlider->parentWidget()->setEnabled(l.timeline);
    preview->update();
    message->setText(modified ? "Modified  ·  Save a preset to reuse this layout." :
        "Layout and shortcuts are saved on this device.");
}

void WorkspacePanel::apply() {
    if (profiles.current.tools && profiles.current.hidden.size()==profiles.current.order.size())
        profiles.current.hidden.clear();
    sync();
    if (changed) changed();
}

void WorkspacePanel::storeError() {
    message->setText("Could not save preferences on this device.");
}
} // namespace cel
