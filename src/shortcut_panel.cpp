#include "shortcut_panel.h"
#include "pen_text.h"
#include "ui_theme.h"
#include "shortcut_map.h"
#include "workspace_icons.h"
#include <QComboBox>
#include <QHideEvent>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMouseEvent>
#include <QScrollBar>
#include <QSignalBlocker>
#include <QStyledItemDelegate>
#include <QVBoxLayout>
#include <algorithm>

namespace cel {
namespace {
enum Role { Command=Qt::UserRole, Heading, KeyLabels, Modified };

QStringList labels(const QList<QKeySequence> &keys,QKeySequence::SequenceFormat format=QKeySequence::NativeText) {
    QStringList result;
    for (const auto &key:keys) result.append(key.toString(format));
    return result;
}

// Category headings are decorations on the first command in each group.
// Every row remains a command when navigating with the keyboard.
class CommandDelegate final : public QStyledItemDelegate {
public:
    using QStyledItemDelegate::QStyledItemDelegate;
    static constexpr int rowHeight=34,headingHeight=24;
    QSize sizeHint(const QStyleOptionViewItem &,const QModelIndex &i) const override {
        return {160,rowHeight+(i.data(Heading).toString().isEmpty()?0:headingHeight)};
    }
    static QFont keyFont(QFont font) {
        font.setPixelSize(12);
        font.setWeight(QFont::Medium);
        return font;
    }
    static QList<std::pair<QRect,QString>> caps(QRect row,QStringList keys,const QFont &font) {
        if (keys.isEmpty()) keys.append("+");
        const QFontMetrics fm(font);
        const int limit=std::min(136,row.width()*2/5)-10;
        const auto width=[&](const QString &key){return std::max(25,fm.horizontalAdvance(key)+14);};
        int total=0;
        for (const auto &key:keys) total+=width(key)+4;
        if (total-4>limit && keys.size()>1)
            keys={keys.first(),"+"+QString::number(keys.size()-1)};
        QList<std::pair<QRect,QString>> result;
        int right=row.right()-10;
        for (auto k=keys.crbegin();k!=keys.crend();++k) {
            const int w=std::min(width(*k),limit-(row.right()-10-right));
            if (w<1) break;
            const QRect box(right-w+1,row.bottom()-rowHeight+7,w,22);
            result.emplaceBack(box,fm.elidedText(*k,Qt::ElideMiddle,w-6));
            right-=w+4;
        }
        return result;
    }
    void paint(QPainter *p,const QStyleOptionViewItem &o,const QModelIndex &i) const override {
        const bool selected=o.state & QStyle::State_Selected;
        const bool changed=i.data(Modified).toBool();
        const auto bounds=o.rect;
        const QString group=i.data(Heading).toString();
        auto row=bounds;
        row.setTop(row.bottom()+1-rowHeight);
        p->save();
        p->setClipRect(bounds);
        p->setRenderHint(QPainter::Antialiasing);
        auto font=o.font;
        if (!group.isEmpty()) {
            font.setPixelSize(10);
            font.setWeight(QFont::DemiBold);
            p->setFont(font);
            p->setPen(QColor(ui::muted));
            auto banner=bounds.adjusted(11,2,-10,-rowHeight);
            const auto name=group.toUpper();
            p->drawText(banner,Qt::AlignLeft|Qt::AlignVCenter,name);
            const int start=banner.left()+p->fontMetrics().horizontalAdvance(name)+9;
            p->setPen(QColor(ui::line));
            p->drawLine(start,banner.center().y(),banner.right(),banner.center().y());
        }
        if (selected || (o.state & QStyle::State_MouseOver)) {
            p->setBrush(QColor(selected?ui::selected:ui::bar));
            p->setPen(Qt::NoPen);
            p->drawRoundedRect(row.adjusted(3,1,-3,-1),5,5);
        }
        if (changed) {
            p->setPen(Qt::NoPen);
            p->setBrush(QColor(ui::accent));
            p->drawEllipse(QPointF(row.left()+9,row.center().y()+.5),2.25,2.25);
        }
        const auto keys=i.data(KeyLabels).toStringList();
        const bool assigned=!keys.isEmpty();
        font=keyFont(o.font);
        p->setFont(font);
        int right=row.right()-10;
        for (const auto &[rect,key]:caps(row,keys,font)) {
            p->setBrush(QColor(selected?ui::panel:ui::control));
            p->setPen(QPen(QColor(selected?ui::edge:ui::line),1));
            p->drawRoundedRect(rect.adjusted(0,0,-1,-1),5,5);
            p->setPen(QColor(!assigned ? ui::muted : changed ? ui::accent : selected ? ui::onSelected:ui::text));
            p->drawText(rect,Qt::AlignCenter,key);
            right=rect.left()-5;
        }
        font.setWeight(selected?QFont::DemiBold:QFont::Normal);
        p->setFont(font);
        p->setPen(QColor(selected?ui::onSelected:ui::text));
        auto name=row.adjusted(16,0,0,0);
        name.setRight(right-4);
        p->drawText(name,Qt::AlignLeft|Qt::AlignVCenter,
                    p->fontMetrics().elidedText(i.data().toString(),Qt::ElideRight,name.width()));
        p->restore();
    }
};
}

ShortcutPanel::ShortcutPanel(ShortcutMap &shortcuts,QWidget *parent):QWidget(parent),map(shortcuts) {
    setObjectName("shortcutPanel");
    setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Ignored);
    auto *layout=new QVBoxLayout(this);
    layout->setContentsMargins(0,0,0,0);
    layout->setSpacing(7);
    auto bar=[layout]{
        auto *line=new QHBoxLayout;
        line->setSpacing(5);
        layout->addLayout(line);
        return line;
    };
    search=new QLineEdit;
    search->setObjectName("shortcutSearch");
    penText(search);
    search->setPlaceholderText("Search commands or keys");
    search->setAccessibleName(search->placeholderText());
    search->setClearButtonEnabled(true);
    search->setMaxLength(100);
    search->setFixedHeight(31);
    search->addAction(workspaceIcon(Glyph::Search,QColor(ui::muted)),QLineEdit::LeadingPosition);
    search->setStyleSheet(ui::style("QLineEdit{background:@well;border:1px solid @line;border-radius:6px;padding:4px;}"
                         "QLineEdit:focus{border-color:@accent;}"));
    layout->addWidget(search);

    auto *filters=bar();
    category=new QComboBox;
    category->setObjectName("shortcutCategory");
    category->setAccessibleName("Command category");
    category->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    category->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Fixed);
    category->setFixedHeight(27);
    filters->addWidget(category,1);
    modified=new QPushButton("Modified");
    modified->setObjectName("shortcutModified");
    modified->setToolTip("Only commands with custom shortcuts");
    modified->setCheckable(true);
    modified->setFixedHeight(27);
    modified->setStyleSheet(ui::style("QPushButton{font-size:11px;padding:2px 9px;border-radius:5px;background:@bar;}"
                            "QPushButton:hover{background:@hover;}"
                            "QPushButton:checked{background:@selected;color:@onSelected;border:1px solid @edge;}"));
    filters->addWidget(modified);
    count=new QLabel;
    count->setStyleSheet(ui::style("font-size:11px;color:@muted;padding:0 3px;"));
    filters->addWidget(count);

    list=new QListWidget;
    list->setObjectName("shortcutList");
    list->setAccessibleName("Commands and shortcuts");
    list->setSelectionMode(QAbstractItemView::SingleSelection);
    list->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    list->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    list->setItemDelegate(new CommandDelegate(list));
    list->setMouseTracking(true);
    list->setStyleSheet(ui::style(R"(
        QListWidget{outline:none;background:@well;border:1px solid @line;border-radius:7px;padding:3px;}
        QScrollBar:vertical{width:7px;background:transparent;margin:2px 0;}
        QScrollBar::handle:vertical{background:@hover;min-height:22px;border-radius:3px;}
        QScrollBar::add-line:vertical,QScrollBar::sub-line:vertical{height:0;}
        QScrollBar::add-page:vertical,QScrollBar::sub-page:vertical{background:transparent;}
    )"));
    layout->addWidget(list,1);
    empty=new QLabel;
    empty->setAlignment(Qt::AlignCenter);
    empty->setStyleSheet(ui::style("font-size:12px;color:@muted;background:@well;border-radius:7px;"));
    layout->addWidget(empty,1);

    hint=new QLabel;
    hint->setObjectName("shortcutHint");
    hint->setTextFormat(Qt::PlainText);
    hint->setWordWrap(true);
    hint->setMinimumHeight(22);
    hint->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Preferred);
    layout->addWidget(hint);
    auto *buttons=bar();
    auto button=[buttons](QString id,QString text,QString help) {
        auto *b=new QPushButton(text);
        b->setObjectName("shortcut"+id);
        b->setToolTip(help);
        b->setAccessibleName(help);
        b->setFixedHeight(31);
        b->setCursor(Qt::PointingHandCursor);
        buttons->addWidget(b);
        return b;
    };
    record=button("Record","Record shortcut","Assign a new shortcut to the selected command");
    record->setIcon(workspaceIcon(Glyph::Edit));
    record->setFocusPolicy(Qt::StrongFocus);
    record->setCheckable(true);
    record->setStyleSheet(ui::style("QPushButton{background:@selected;border:1px solid @edge;border-radius:6px;"
                          "padding:3px 5px;color:@onSelected;font-weight:600;}"
                          "QPushButton:hover{background:@hover;}QPushButton:checked{background:@selected;"
                          "border-color:@accent;color:@onSelected;}QPushButton:disabled{background:@bar;color:@dim;}"));
    buttons->setStretchFactor(record,1);
    clear=button("Clear",{},"Clear the selected shortcut");
    iconButton(clear,Glyph::Close,{},30);
    reset=button("Reset",{},"Restore the selected command’s default shortcuts");
    iconButton(reset,Glyph::Reset,{},30);
    resetAll=button("ResetAll","Reset all","Restore all default shortcuts");
    confirm=button("Confirm","Reassign","Confirm shortcut change");
    confirm->setStyleSheet(ui::style("QPushButton{background:@accent;color:@well;border-radius:6px;"
                           "font-weight:600;padding:3px;}QPushButton:hover{background:@onSelected;}"));
    buttons->setStretchFactor(confirm,1);
    dismiss=button("Cancel","Cancel","Cancel  ·  Esc");

    search->installEventFilter(this);
    list->installEventFilter(this);
    list->viewport()->installEventFilter(this);
    record->installEventFilter(this);
    connect(search,&QLineEdit::textChanged,this,[this]{filter(false);});
    connect(category,&QComboBox::currentIndexChanged,this,[this]{filter(false);});
    connect(modified,&QPushButton::clicked,this,[this]{filter(false);});
    connect(list,&QListWidget::currentRowChanged,this,[this]{
        mode=Mode::Idle;
        updateControls();
    });
    connect(list,&QListWidget::itemDoubleClicked,this,[this]{startRecording();});
    connect(record,&QPushButton::clicked,this,[this]{
        if (mode==Mode::Recording) cancel();
        else startRecording();
    });
    connect(clear,&QPushButton::clicked,this,[this]{propose({},false);});
    connect(reset,&QPushButton::clicked,this,[this]{propose({},true);});
    connect(resetAll,&QPushButton::clicked,this,[this]{
        mode=Mode::RestoreAll;
        updateControls("Restore every default shortcut?");
    });
    connect(confirm,&QPushButton::clicked,this,[this]{apply(true);});
    connect(dismiss,&QPushButton::clicked,this,[this]{cancel();});
    refresh();
}

int ShortcutPanel::selected() const {
    const auto *item=list->currentItem();
    return item ? item->data(Command).toInt() : -1;
}

void ShortcutPanel::refresh() {
    const QSignalBlocker blocked(category);
    const auto previous=category->currentText();
    category->clear();
    category->addItem("All categories");
    for (const auto &action:map.entries())
        if (category->findText(action.category)<0) category->addItem(action.category);
    category->setCurrentIndex(std::max(0,category->findText(previous)));
    filter(true);
}

void ShortcutPanel::filter(bool keepSelection) {
    const QSignalBlocker blocked(list);
    const int previous=keepSelection ? selected() : -1;
    const int scroll=keepSelection ? list->verticalScrollBar()->value() : 0;
    const QString query=search->text().trimmed();
    auto shortcutQuery=query;
#ifdef Q_OS_MACOS
    // Portable Qt labels spell the Mac Command and Option modifiers Ctrl and Alt.
    shortcutQuery.replace("Command+","Ctrl+",Qt::CaseInsensitive).replace("Cmd+","Ctrl+",Qt::CaseInsensitive)
                 .replace("Option+","Alt+",Qt::CaseInsensitive).replace("Opt+","Alt+",Qt::CaseInsensitive)
                 .replace("Control+","Meta+",Qt::CaseInsensitive);
#endif
    list->clear();
    mode=Mode::Idle;
    QString lastGroup;
    int row=0,edits=0;
    const auto &entries=map.entries();
    for (int i=0;i<entries.size();++i) {
        const auto &action=entries.at(i);
        const bool edited=action.defaults!=action.keys;
        if (edited) ++edits;
        if (modified->isChecked() && !edited) continue;
        if (category->currentIndex()>0 && action.category!=category->currentText()) continue;
        const auto keys=labels(action.keys);
        if (!query.isEmpty() && !action.id.contains(query,Qt::CaseInsensitive) &&
            !action.category.contains(query,Qt::CaseInsensitive) &&
            !keys.join(" ").contains(query,Qt::CaseInsensitive) &&
            !labels(action.keys,QKeySequence::PortableText).join(" ").contains(shortcutQuery,Qt::CaseInsensitive)) continue;
        if (i==previous) row=list->count();
        auto *item=new QListWidgetItem(action.id,list);
        item->setData(Command,i);
        item->setData(KeyLabels,keys);
        item->setData(Modified,edited);
        if (!category->currentIndex() && action.category!=lastGroup) {
            item->setData(Heading,action.category);
            lastGroup=action.category;
        }
        const QString shown=keys.isEmpty()?"Unassigned":keys.join("  ·  ");
        item->setData(Qt::AccessibleDescriptionRole,action.category+", "+shown);
        item->setToolTip(action.id+"  ·  "+shown);
    }
    const bool found=list->count()>0;
    list->setVisible(found);
    empty->setVisible(!found);
    empty->setText(modified->isChecked() && !edits ? "All shortcuts use their defaults" : "No matching commands");
    count->setText(QString::number(list->count())+(list->count()==1?" command":" commands"));
    modified->setText(edits ? QString("Modified  %1").arg(edits) : "Modified");
    resetAll->setEnabled(edits>0);
    if (found) {
        list->setCurrentRow(row);
        list->verticalScrollBar()->setValue(scroll);
        list->scrollToItem(list->currentItem());
    }
    updateControls();
}

void ShortcutPanel::updateControls(const QString &message) {
    const int index=selected();
    const bool idle=mode==Mode::Idle, recording=mode==Mode::Recording;
    record->setVisible(idle || recording);
    record->setEnabled(index>=0);
    record->setChecked(recording);
    record->setText(recording?"Press a shortcut…":"Record shortcut");
    for (auto *b:{clear,reset,resetAll}) b->setVisible(idle);
    dismiss->setVisible(!idle);
    confirm->setVisible(!idle && !recording);
    confirm->setText(mode==Mode::RestoreAll?"Reset all":"Reassign");
    clear->setEnabled(index>=0 && !map.entries().at(index).keys.isEmpty());
    reset->setEnabled(index>=0 && map.entries().at(index).defaults!=map.entries().at(index).keys);
    QString text=message;
    if (text.isEmpty() && index>=0) {
        const auto &action=map.entries().at(index);
        const auto defaults=labels(action.defaults);
        text=action.id+ (recording ? "  ·  Esc to cancel" : "  ·  Default  "+
              (defaults.isEmpty() ? "Unassigned" : defaults.join("  /  ")));
    }
    hint->setText(text);
    const auto color=!message.isEmpty()?ui::playhead:recording?ui::accent:ui::muted;
    hint->setStyleSheet(QString("font-size:11px;color:%1;").arg(color));
}

void ShortcutPanel::focusSearch() {
    cancel();
    search->setFocus(Qt::ShortcutFocusReason);
    search->selectAll();
}

bool ShortcutPanel::focusCommand(const QString &id) {
    const int target=map.indexOf(id);
    if (target<0) return false;
    cancel();
    {
        const QSignalBlocker group(category),query(search);
        category->setCurrentIndex(0);
        modified->setChecked(false);
        search->setText(id);
    }
    filter(false);
    // Other command names can contain the same word, for instance
    // Select, Select all and Selection settings.
    for (int i=0;i<list->count();++i) if (list->item(i)->data(Command).toInt()==target) {
        list->setCurrentRow(i);
        list->scrollToItem(list->currentItem());
        record->setFocus(Qt::ShortcutFocusReason);
        return true;
    }
    return false;
}

bool ShortcutPanel::cancel() {
    if (mode==Mode::Idle) return false;
    mode=Mode::Idle;
    updateControls();
    return true;
}

void ShortcutPanel::startRecording() {
    if (selected()<0) return;
    mode=Mode::Recording;
    updateControls();
    record->setFocus(Qt::ShortcutFocusReason);
}

void ShortcutPanel::propose(const QKeySequence &key,bool restore) {
    const int index=selected();
    if (index<0) return;
    if (!restore) {
        const auto error=map.problem(index,key);
        if (!error.isEmpty()) {updateControls(error);return;}
    }
    pending=key;
    mode=restore ? Mode::Restore : Mode::Transfer;
    const auto &action=map.entries().at(index);
    const auto proposed=restore ? action.defaults : QList<QKeySequence>{key};
    QStringList owners;
    for (const auto &chord:proposed) {
        const auto conflicts=map.conflicts(index,chord);
        if (!conflicts.isEmpty())
            owners.append(chord.toString(QKeySequence::NativeText)+" from "+conflicts.join(", "));
    }
    if (owners.isEmpty()) {apply(false);return;}
    updateControls(QString("Move %1 to %2?").arg(owners.join(" and "),action.id));
}

void ShortcutPanel::apply(bool replace) {
    const auto operation=mode;
    mode=Mode::Idle;
    if (operation==Mode::RestoreAll) map.resetAll();
    else if (operation==Mode::Restore) map.reset(selected(),replace);
    else if (operation==Mode::Transfer) map.assign(selected(),pending,replace);
    filter(true);
}

void ShortcutPanel::hideEvent(QHideEvent *event) {
    heldKey=0;
    cancel();
    QWidget::hideEvent(event);
}

bool ShortcutPanel::eventFilter(QObject *obj,QEvent *event) {
    const auto type=event->type();
    if (obj==list->viewport() && type==QEvent::MouseButtonRelease) {
        const auto *mouse=static_cast<QMouseEvent *>(event);
        const auto pt=mouse->position().toPoint();
        if (auto *item=list->itemAt(pt);item && item==list->currentItem() && mouse->button()==Qt::LeftButton) {
            const auto caps=CommandDelegate::caps(list->visualItemRect(item),
                item->data(KeyLabels).toStringList(),CommandDelegate::keyFont(list->font()));
            for (const auto &cap:caps)
                if (cap.first.adjusted(-2,-2,2,2).contains(pt)) {startRecording();break;}
        }
    }
    if (obj==record && (type==QEvent::FocusOut || type==QEvent::WindowDeactivate)) {
        heldKey=0;
        if (mode==Mode::Recording) cancel();
    }
    if (type!=QEvent::ShortcutOverride && type!=QEvent::KeyPress && type!=QEvent::KeyRelease)
        return false;
    auto *eventKey=static_cast<QKeyEvent *>(event);
    const auto key=eventKey->key();
    const bool press=type==QEvent::KeyPress;
    if (obj==record) {
        // Keep the newly assigned command from firing on key repeat.
        if (type==QEvent::KeyRelease && heldKey==key && !eventKey->isAutoRepeat()) heldKey=0;
        if (mode==Mode::Recording || (heldKey==key && eventKey->isAutoRepeat())) {
            eventKey->accept();
            if (!press || eventKey->isAutoRepeat()) return true;
            if ((key>=Qt::Key_Shift && key<=Qt::Key_ScrollLock) || key==Qt::Key_AltGr ||
                key==Qt::Key_unknown || key==0) return true;
            heldKey=key;
            if (key==Qt::Key_Escape) cancel();
            else propose(QKeySequence(eventKey->keyCombination()),false);
            return true;
        }
    }
    if (type==QEvent::KeyRelease || eventKey->modifiers()!=Qt::NoModifier) return false;
    if (obj==search || obj==list) {
        if (key==Qt::Key_Return || key==Qt::Key_Enter) {
            if (press) startRecording();
        } else if (key==Qt::Key_Up || key==Qt::Key_Down) {
            if (press && list->count()) list->setCurrentRow(std::clamp(list->currentRow()+
                (key==Qt::Key_Up?-1:1),0,list->count()-1));
        } else if (obj==search && key==Qt::Key_Escape && !search->text().isEmpty()) {
            if (press) search->clear();
        } else return false;
        eventKey->accept();
        return true;
    }
    return false;
}

} // namespace cel
