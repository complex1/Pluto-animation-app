#include "project_home.h"
#include "workspace_icons.h"
#include <QtWidgets>

namespace cel {
namespace {
QString displayPath(QString path) {
    const auto home=QDir::homePath();
    if (path.startsWith(home+"/")) path.replace(0,home.size(),"~");
    return QDir::toNativeSeparators(path);
}

QString dateLabel(const QDateTime &date) {
    if (!date.isValid()) return {};
    const int days=date.date().daysTo(QDate::currentDate());
    if (!days) return "Today, "+date.toString("HH:mm");
    if (days==1) return "Yesterday";
    return date.toString("d MMM yyyy");
}

QString details(const ProjectEntry &entry) {
    if (!entry.available) return "Unavailable";
    if (entry.folder) return "Folder";
    QStringList text;
    if (entry.size.isValid()) text<<QString("%1 × %2").arg(entry.size.width()).arg(entry.size.height());
    if (entry.fps>0) text<<QString::number(entry.fps)+" fps";
    return text.isEmpty() ? "Pluto project" : text.join("  ·  ");
}

// The view only decodes the small previews stored in the recent-project index.
class ProjectTile final : public QStyledItemDelegate {
    const QVector<ProjectEntry> &entries;
    QListWidget *view;
public:
    ProjectTile(const QVector<ProjectEntry> &entries,QListWidget *view)
        :QStyledItemDelegate(view),entries(entries),view(view) {}
    QSize sizeHint(const QStyleOptionViewItem &,const QModelIndex &) const override {
        return view->gridSize();
    }
    void paint(QPainter *p,const QStyleOptionViewItem &opt,const QModelIndex &index) const override {
        const auto &item=entries.at(index.data(Qt::UserRole).toInt());
        const bool grid=view->viewMode()==QListView::IconMode;
        const bool hovered=opt.state & QStyle::State_MouseOver;
        const bool selected=opt.state & QStyle::State_Selected;
        const QRect rect=opt.rect.adjusted(0,0,grid?-16:-2,grid?-18:-6);
        p->save();
        p->setRenderHints(QPainter::Antialiasing|QPainter::SmoothPixmapTransform);
        p->setPen(Qt::NoPen);
        p->setBrush(QColor(selected?ui::selected:hovered?ui::control:ui::panel));
        p->drawRoundedRect(rect,9,9);
        if (!item.available) p->setOpacity(.65);
        const QRect picture=grid ? rect.adjusted(0,0,0,-68) : QRect(rect.x()+10,rect.y()+8,96,54);
        QPainterPath crop;
        crop.addRoundedRect(picture,grid?9:5,grid?9:5);
        if (grid) crop.addRect(picture.left(),picture.bottom()-10,picture.width(),11);
        crop.setFillRule(Qt::WindingFill);
        p->save();
        p->setClipPath(crop,Qt::IntersectClip);
        p->fillRect(picture,QColor(ui::well));
        if (!item.thumbnail.isNull()) {
            p->drawImage(picture,item.thumbnail);
        } else {
            const auto glyph=item.folder ? Glyph::Open : item.recovery ? Glyph::Reset : Glyph::Drawing;
            const int size=grid?50:30;
            QRect icon(0,0,size,size);
            icon.moveCenter(picture.center());
            workspaceIcon(glyph,QColor(item.folder?ui::accent:ui::dim)).paint(p,icon);
        }
        p->restore();
        auto label=[&](QRect bounds,const QString &text,int px,const char *color,bool bold=false,int align=Qt::AlignLeft) {
            QFont font=opt.font;
            font.setPixelSize(px);
            font.setWeight(bold?QFont::DemiBold:QFont::Normal);
            p->setFont(font);
            p->setPen(QColor(color));
            p->drawText(bounds,align|Qt::AlignVCenter,p->fontMetrics().elidedText(text,Qt::ElideRight,bounds.width()));
        };
        const int x=grid?rect.x()+14:picture.right()+16;
        const int y=grid?picture.bottom()+10:rect.top()+11;
        const int room=rect.right()-x-13;
        if (grid) {
            label({x,y,room,22},item.name,15,ui::text,true);
            const auto date=dateLabel(item.modified);
            const int right=item.folder?24:(room>=200?73:0);
            label({x,y+25,room-right,18},details(item),12,item.available?ui::muted:ui::danger);
            if (item.folder) workspaceIcon(Glyph::Right).paint(p,{rect.right()-31,y+25,18,18});
            else if (right) label({rect.right()-right-13,y+25,right,18},date,11,ui::muted,false,Qt::AlignRight);
        } else {
            label({x,y,room-277,22},item.name,15,ui::text,true);
            label({x,y+25,room-277,18},displayPath(QFileInfo(item.path).absolutePath()),12,ui::muted);
            label({x+room-264,y,160,48},details(item),12,item.available?ui::muted:ui::danger);
            label({x+room-107,y,107,48},dateLabel(item.modified),12,ui::muted,false,Qt::AlignRight);
        }
        p->setBrush(Qt::NoBrush);
        p->setPen(QPen(QColor(selected?ui::accent:hovered?ui::dim:ui::bar),selected?2:1));
        p->drawRoundedRect(QRectF(rect).adjusted(1,1,-1,-1),9,9);
        p->restore();
    }
};

QPushButton *button(const QString &id,const QString &caption,Glyph glyph,const QString &tip={}) {
    auto *b=new QPushButton(workspaceIcon(glyph),caption);
    b->setObjectName(id);
    b->setIconSize({19,19});
    b->setCursor(Qt::PointingHandCursor);
    b->setAccessibleName(tip.isEmpty()?caption:tip);
    b->setToolTip(tip);
    b->setAutoDefault(false);
    if (caption.isEmpty()) b->setFixedSize(36,36);
    return b;
}

QLabel *textLabel(const QString &text,const QString &id={}) {
    auto *label=new QLabel(text);
    label->setTextFormat(Qt::PlainText);
    label->setObjectName(id);
    return label;
}

QPixmap illustration() {
    QPixmap art(440,280);
    art.setDevicePixelRatio(2);
    art.fill(Qt::transparent);
    QPainter p(&art);
    p.setRenderHint(QPainter::Antialiasing);
    p.translate(110,71);
    for (int angle:{-9,8}) {
        p.save();
        p.rotate(angle);
        p.setPen(QPen(QColor(ui::edge),1.2));
        p.setBrush(QColor(ui::panel));
        p.drawRoundedRect(-80,-48,160,96,9,9);
        p.restore();
    }
    QPainterPath frame;
    frame.addRoundedRect(-81,-48,162,96,9,9);
    p.setClipPath(frame);
    QLinearGradient sky(0,-48,0,36);
    sky.setColorAt(0,QColor("#355176"));
    sky.setColorAt(1,QColor("#A1C8DE"));
    p.fillPath(frame,sky);
    p.setPen(Qt::NoPen);
    p.setBrush(QColor("#FFCE90"));
    p.drawEllipse(QPoint(34,-16),16,16);
    p.setBrush(QColor("#50749B"));
    p.drawPolygon(QPolygon{{-85,8},{-34,-19},{7,6},{46,-4},{84,15},{84,52},{-85,52}});
    p.setBrush(QColor("#2B4564"));
    p.drawPolygon(QPolygon{{-85,30},{-54,10},{5,22},{63,-9},{85,2},{85,51},{-85,51}});
    p.setBrush(QColor("#1E324A"));
    p.drawPolygon(QPolygon{{-85,15},{-23,28},{28,39},{85,15},{85,51},{-85,51}});
    p.setClipping(false);
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(QColor("#AFD6FB"),1.5));
    p.drawPath(frame);
    return art;
}
}

ProjectHome::ProjectHome(ProjectLibrary &library,ProjectFolders &folders,QWidget *parent)
    :QWidget(parent),library(library),folders(folders),current(folders.root()) {
    setObjectName("projectHome");
    setAttribute(Qt::WA_StyledBackground);
    setFocusPolicy(Qt::StrongFocus);
    setStyleSheet(ui::style(R"(
        QWidget#projectHome,QWidget#projectHome QWidget { background:@bg; }
        QWidget#projectHome QWidget#homeSide { background:@panel; border-right:1px solid @bar; }
        QWidget#projectHome QLabel { background:transparent; font-size:14px; }
        QWidget#projectHome QLabel#brand { font-size:26px; font-weight:700; }
        QWidget#projectHome QLabel#heading { font-size:27px; font-weight:650; }
        QWidget#projectHome QLabel#subhead { font-size:19px; font-weight:600; }
        QWidget#projectHome QLabel#muted { color:@muted; font-size:13px; }
        QWidget#projectHome QLabel#count { background:@bar; color:@muted; padding:3px 8px; border-radius:10px; font-size:12px; }
        QWidget#projectHome QPushButton { background:@bar; border:1px solid transparent; font-size:14px; padding:7px 12px; border-radius:7px; }
        QWidget#projectHome QPushButton[side="true"] { min-height:24px; text-align:left; padding-left:15px; }
        QWidget#projectHome QPushButton[flat="true"] { background:transparent; }
        QWidget#projectHome QPushButton[iconOnly="true"] { padding:0; }
        QWidget#projectHome QPushButton#homeOpen { border-color:@line; }
        QWidget#projectHome QPushButton#homeNew { background:@accent; color:@well; font-weight:600; }
        QWidget#projectHome QPushButton#homeNew:hover { background:#B2D3F6; }
        QWidget#projectHome QPushButton:hover { background:@control; }
        QWidget#projectHome QPushButton:checked { background:@selected; color:@onSelected; }
        QWidget#projectHome QPushButton:focus { border-color:@accent; }
        QWidget#projectHome QPushButton:disabled { color:@dim; }
        QWidget#projectHome QLineEdit { background:@well; border:1px solid @line; border-radius:7px; padding:6px; font-size:14px; }
        QWidget#projectHome QLineEdit:focus { border-color:@accent; }
        QWidget#projectHome QWidget#location { background:@panel; border-radius:9px; }
        QWidget#projectHome QPushButton#homeChange { color:@accent; font-size:13px; }
        QWidget#projectHome QListWidget { border:none; outline:none; }
        QWidget#projectHome QScrollBar:vertical { background:@bg; border:none; margin:0; width:10px; }
        QWidget#projectHome QScrollBar::handle:vertical { background:#595E65; min-height:30px; border-radius:5px; }
        QWidget#projectHome QScrollBar::handle:vertical:hover { background:@dim; }
        QWidget#projectHome QScrollBar::add-line:vertical,QWidget#projectHome QScrollBar::sub-line:vertical { height:0; }
        QWidget#projectHome QScrollBar::add-page:vertical,QWidget#projectHome QScrollBar::sub-page:vertical { background:transparent; }
    )"));
    auto *layout=new QHBoxLayout(this);
    layout->setContentsMargins(0,0,0,0);
    layout->setSpacing(0);
    auto *side=new QWidget;
    side->setObjectName("homeSide");
    side->setFixedWidth(231);
    layout->addWidget(side);
    auto *nav=new QVBoxLayout(side);
    nav->setContentsMargins(19,28,19,23);
    nav->setSpacing(7);
    auto *brand=new QHBoxLayout;
    auto *mark=new QLabel;
    auto logo=QPixmap(":/assets/brand/pluto-mark.png").scaled(100,100,Qt::KeepAspectRatio,Qt::SmoothTransformation);
    logo.setDevicePixelRatio(2);
    mark->setPixmap(logo);
    brand->addSpacing(5);
    brand->addWidget(mark);
    brand->addWidget(textLabel("Pluto","brand"));
    brand->addStretch();
    nav->addLayout(brand);
    nav->addSpacing(23);
    auto sidebar=[&](QPushButton *b,bool flat=true) {
        b->setProperty("side",true);
        b->setFlat(flat);
        nav->addWidget(b);
        return b;
    };
    add=sidebar(button("homeNew","  New project",Glyph::Plus),false);
    add->setIcon(workspaceIcon(Glyph::Plus,QColor(ui::well)));
    auto *file=sidebar(button("homeOpen","  Open project…",Glyph::Open),false);
    connect(add,&QPushButton::clicked,this,[this]{create();});
    connect(file,&QPushButton::clicked,this,[this]{browse();});
    nav->addSpacing(24);
    pages[Recent]=sidebar(button("homeRecent","  Recent",Glyph::Back));
    QPixmap clock(48,48);
    clock.fill(Qt::transparent);
    QPainter face(&clock);
    face.setRenderHint(QPainter::Antialiasing);
    face.setPen(QPen(QColor(ui::text),3.5,Qt::SolidLine,Qt::RoundCap));
    face.drawEllipse(QPoint(24,24),18,18);
    face.drawPolyline(QPolygon{{24,13},{24,24},{32,30}});
    face.end();
    pages[Recent]->setIcon(clock);
    pages[Projects]=sidebar(button("homeProjects","  Projects",Glyph::Open));
    pages[Recovery]=sidebar(button("homeRecovery","  Recovery",Glyph::Reset));
    nav->addStretch();
    back=sidebar(button("homeResume","  Back to editor",Glyph::Left),false);
    connect(back,&QPushButton::clicked,this,[this]{resume();});
    auto *sample=sidebar(button("homeDemo","  Open demo",Glyph::Demo));
    connect(sample,&QPushButton::clicked,this,[this]{demo();});
    pages[Settings]=sidebar(button("homeSettings","  Settings",Glyph::Sliders));
    for (Page id:{Recent,Projects,Recovery,Settings}) {
        pages[id]->setCheckable(true);
        connect(pages[id],&QPushButton::clicked,this,[this,id]{select(id);});
    }

    auto *main=new QVBoxLayout;
    layout->addLayout(main,1);
    main->setContentsMargins(36,34,22,22);
    main->setSpacing(20);
    auto *top=new QHBoxLayout;
    top->setContentsMargins(0,0,16,0);
    top->setSpacing(8);
    title=textLabel({},"heading");
    count=textLabel({},"count");
    top->addWidget(title);
    top->addWidget(count,0,Qt::AlignVCenter);
    top->addStretch();
    search=new QLineEdit;
    search->setObjectName("homeSearch");
    search->setPlaceholderText("Search by name");
    search->setClearButtonEnabled(true);
    search->setFixedSize(218,36);
    search->addAction(workspaceIcon(Glyph::Search),QLineEdit::LeadingPosition);
    top->addWidget(search);
    top->addSpacing(5);
    grid=button("homeGrid",{},Glyph::Assets,"Grid view");
    list=button("homeList",{},Glyph::KeyList,"List view");
    reload=button("homeRefresh",{},Glyph::Reset,"Refresh");
    for (auto *b:{grid,list,reload}) {
        b->setProperty("iconOnly",true);
        b->setCheckable(b!=reload);
        top->addWidget(b);
    }
    connect(grid,&QPushButton::clicked,this,[this]{setGrid(true);});
    connect(list,&QPushButton::clicked,this,[this]{setGrid(false);});
    connect(reload,&QPushButton::clicked,this,&ProjectHome::refresh);
    main->addLayout(top);
    auto *strip=new QWidget;
    strip->setObjectName("location");
    auto *location=new QHBoxLayout(strip);
    location->setContentsMargins(16,9,10,9);
    location->setSpacing(10);
    auto *folderIcon=new QLabel;
    folderIcon->setPixmap(workspaceIcon(Glyph::Open,QColor(ui::accent)).pixmap(20,20));
    location->addWidget(folderIcon);
    location->addWidget(textLabel("Project folder"));
    pathLabel=textLabel({},"muted");
    pathLabel->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Preferred);
    pathLabel->installEventFilter(this);
    location->addWidget(pathLabel,1);
    auto *change=button("homeChange","Change folder…",Glyph::Edit);
    change->setFlat(true);
    location->addWidget(change);
    connect(change,&QPushButton::clicked,this,&ProjectHome::changeFolder);
    auto *stripRow=new QHBoxLayout;
    stripRow->setContentsMargins(0,0,16,0);
    stripRow->addWidget(strip);
    main->addLayout(stripRow);

    trail=new QWidget;
    auto *pathRow=new QHBoxLayout(trail);
    pathRow->setContentsMargins(0,0,16,0);
    crumbs=new QHBoxLayout;
    crumbs->setSpacing(3);
    pathRow->addLayout(crumbs);
    pathRow->addStretch();
    addFolder=button("homeNewFolder","New folder",Glyph::Plus);
    pathRow->addWidget(addFolder);
    connect(addFolder,&QPushButton::clicked,this,&ProjectHome::newFolder);
    main->addWidget(trail);

    body=new QStackedWidget;
    main->addWidget(body,1);
    items=new QListWidget;
    items->setObjectName("homeEntries");
    items->setItemDelegate(new ProjectTile(entries,items));
    items->setMouseTracking(true);
    items->setCursor(Qt::PointingHandCursor);
    items->setSelectionMode(QAbstractItemView::SingleSelection);
    items->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    items->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    items->setResizeMode(QListView::Adjust);
    items->setUniformItemSizes(true);
    items->setEditTriggers(QAbstractItemView::NoEditTriggers);
    items->viewport()->installEventFilter(this);
    items->installEventFilter(this);
    body->addWidget(items);
    connect(items,&QListWidget::itemClicked,this,[this](QListWidgetItem *row){activate(row->data(Qt::UserRole).toInt());});
    connect(search,&QLineEdit::textChanged,this,&ProjectHome::showEntries);
    connect(search,&QLineEdit::returnPressed,this,[this]{
        if (items->count()==1) activate(items->item(0)->data(Qt::UserRole).toInt());
        else if (items->count()) {items->setCurrentRow(0);items->setFocus();}
    });

    empty=new QWidget;
    auto *center=new QVBoxLayout(empty);
    center->setSpacing(12);
    center->addStretch();
    auto *art=new QLabel;
    art->setPixmap(illustration());
    center->addWidget(art,0,Qt::AlignHCenter);
    emptyTitle=textLabel({},"subhead");
    emptyHint=textLabel({},"muted");
    center->addWidget(emptyTitle,0,Qt::AlignHCenter);
    center->addWidget(emptyHint,0,Qt::AlignHCenter);
    emptyAction=new QPushButton;
    emptyAction->setCursor(Qt::PointingHandCursor);
    center->addWidget(emptyAction,0,Qt::AlignHCenter);
    connect(emptyAction,&QPushButton::clicked,this,[this]{
        if (!search->text().trimmed().isEmpty()) search->clear();
        else if (page==Projects && this->folders.accessible(current)) create();
        else if (page==Recent) select(Projects);
        else refresh();
    });
    center->addStretch();
    body->addWidget(empty);

    settings=new QWidget;
    auto *options=new QVBoxLayout(settings);
    options->setContentsMargins(0,10,16,0);
    options->setSpacing(12);
    options->addWidget(textLabel("Where projects are saved","subhead"));
    options->addWidget(textLabel("New projects go in the project folder above. Open a subfolder in Projects to save there instead.","muted"));
    options->addWidget(textLabel("Changing this folder leaves existing projects in place. Recent projects can be on any drive.","muted"));
    auto *reset=button("homeDefault","Use Documents",Glyph::Reset);
    options->addWidget(reset,0,Qt::AlignLeft);
    connect(reset,&QPushButton::clicked,this,[this]{
        QString error;
        if (!changeRoot(ProjectFolders::defaultRoot(),error)) QMessageBox::warning(this,"Project folder",error);
    });
    options->addStretch();
    options->addWidget(textLabel("Pluto "+QCoreApplication::applicationVersion(),"muted"));
    body->addWidget(settings);
    QSettings prefs(QSettings::IniFormat,QSettings::UserScope,"Pluto","projects");
    setGrid(prefs.value("grid",true).toBool());
}

void ProjectHome::present(const QString &activeName) {
    back->setVisible(!activeName.isEmpty());
    back->setToolTip(activeName);
    select(Recent);
    show();
    raise();
    setFocus();
}

bool ProjectHome::canResume() const {
    return !back->isHidden();
}

QString ProjectHome::destination() const {
    return page==Projects ? current : folders.root();
}

bool ProjectHome::changeRoot(const QString &path,QString &error) {
    if (!folders.setRoot(path,error)) return false;
    current=folders.root();
    select(page==Settings ? Settings : Projects);
    return true;
}

void ProjectHome::changeFolder() {
    const auto path=QFileDialog::getExistingDirectory(this,"Choose project folder",folders.root());
    if (path.isEmpty()) return;
    QString error;
    if (!changeRoot(path,error)) QMessageBox::warning(this,"Project folder",error);
}

void ProjectHome::newFolder() {
    bool ok=false;
    const auto name=QInputDialog::getText(this,"New folder","Folder name",QLineEdit::Normal,{},&ok);
    if (!ok) return;
    QString error;
    const auto path=folders.createFolder(current,name,error);
    if (path.isEmpty()) QMessageBox::warning(this,"New folder",error);
    else enter(path);
}

void ProjectHome::select(Page to) {
    page=to;
    search->clear();
    for (Page id:{Recent,Projects,Recovery,Settings}) pages[id]->setChecked(id==to);
    title->setText(to==Recent?"Recent projects":to==Projects?"Projects":to==Recovery?"Recovery":"Settings");
    for (QWidget *w:QWidgetList{count,search,grid,list,reload}) w->setVisible(to!=Settings);
    trail->setVisible(to==Projects);
    refresh();
}

void ProjectHome::enter(const QString &path) {
    current=path;
    select(Projects);
}

void ProjectHome::refresh() {
    const bool ready=folders.accessible(folders.root());
    pathLabel->setProperty("displayPath",(ready?QString{}:QString("Unavailable   ·   "))+displayPath(folders.root()));
    showPath();
    const auto dest=destination();
    add->setToolTip("Create in "+QDir::toNativeSeparators(dest));
    const bool online=dest==folders.root() ? ready : folders.accessible(dest);
    if (page==Projects) {
        while (auto *item=crumbs->takeAt(0)) {
            item->widget()->hide();
            item->widget()->deleteLater();
            delete item;
        }
        const auto root=folders.root();
        auto crumb=[this](QString path,const QString &name,Glyph glyph) {
            auto *b=button("homeCrumb",fontMetrics().elidedText(name,Qt::ElideMiddle,128),glyph,path);
            b->setFlat(true);
            connect(b,&QPushButton::clicked,this,[this,path]{enter(path);});
            crumbs->addWidget(b);
        };
        crumb(root,"Projects",Glyph::Open);
        if (current!=root) {
            const auto parent=QFileInfo(current).absolutePath();
            if (parent!=root) crumb(parent,QFileInfo(parent).fileName(),Glyph::Right);
            crumb(current,QFileInfo(current).fileName(),Glyph::Right);
        }
        addFolder->setEnabled(online && QFileInfo(current).isWritable());
    }
    pathLabel->setToolTip(QDir::toNativeSeparators(folders.root()));
    pathLabel->setStyleSheet(ready?QString{}:ui::style("color:@danger;"));
    if (page==Settings) {body->setCurrentWidget(settings);return;}
    if (page==Recent) entries=library.recent();
    else if (page==Recovery) entries=library.recoveries();
    else entries=online ? library.contents(current) : QVector<ProjectEntry>{};
    showEntries();
}

void ProjectHome::showPath() {
    pathLabel->setText(pathLabel->fontMetrics().elidedText(pathLabel->property("displayPath").toString(),
                                                           Qt::ElideMiddle,pathLabel->width()));
}

void ProjectHome::showEntries() {
    items->clear();
    const auto query=search->text().trimmed();
    for (int i=0;i<entries.size();++i) {
        const auto &entry=entries[i];
        if (!entry.name.contains(query,Qt::CaseInsensitive)) continue;
        auto *row=new QListWidgetItem;
        row->setText(entry.name);
        row->setData(Qt::UserRole,i);
        row->setFlags(Qt::ItemIsSelectable|Qt::ItemIsEnabled);
        auto hint=QDir::toNativeSeparators(entry.path);
        if (entry.frames>0) hint+=QString("\n%1 frames").arg(entry.frames);
        if (entry.modified.isValid()) hint+=QString(page==Recent?"\nLast used ":"\nModified ")+entry.modified.toString();
        row->setToolTip(hint);
        items->addItem(row);
    }
    count->setText(QString::number(items->count()));
    if (items->count()) {
        body->setCurrentWidget(items);
        layoutItems();
        items->scrollToTop();
        return;
    }
    body->setCurrentWidget(empty);
    auto message=[this](QString caption,QString hint,QString action) {
        emptyTitle->setText(caption);
        emptyHint->setText(hint);
        emptyAction->setText(action);
    };
    if (!query.isEmpty()) message("No matches","Try another project or folder name.","Clear search");
    else if (page==Recent) message("Start your first animation","Create a project or open an existing one to see it here.","Browse projects");
    else if (page==Recovery) message("No recovery copies","If a session is interrupted, available copies appear here.","Refresh");
    else if (!folders.accessible(current)) message("Folder unavailable","Reconnect the drive or choose another project folder.","Try again");
    else message("This folder is empty","Start a project here or add a subfolder to organize your work.","New project");
}

void ProjectHome::setGrid(bool enabled) {
    grid->setChecked(enabled);
    list->setChecked(!enabled);
    items->setViewMode(enabled?QListView::IconMode:QListView::ListMode);
    items->setMovement(QListView::Static);
    items->setFlow(enabled?QListView::LeftToRight:QListView::TopToBottom);
    items->setWrapping(enabled);
    items->setDragDropMode(QAbstractItemView::NoDragDrop);
    layoutItems();
    QSettings prefs(QSettings::IniFormat,QSettings::UserScope,"Pluto","projects");
    if (prefs.value("grid",true).toBool()!=enabled) prefs.setValue("grid",enabled);
}

void ProjectHome::layoutItems() {
    // Reserve the scrollbar before wrapping so a fourth column never drops
    // into a new row when Qt evaluates its vertical scroll range.
    const int width=std::max(1,items->width()-items->verticalScrollBar()->sizeHint().width()-2);
    const int columns=std::max(1,width/242);
    const int cell=std::max(32,width/columns);
    items->setGridSize(grid->isChecked()?QSize(cell,(cell-16)*9/16+86):QSize(width,76));
}

void ProjectHome::activate(int index) {
    const auto item=entries.at(index);
    if (!item.available) {
        QMessageBox::information(this,"Project unavailable","Reconnect the drive and refresh, or use Open project to locate the folder.\n\n"+item.path);
    } else if (item.folder) enter(item.path);
    else open(item.path);
}

bool ProjectHome::eventFilter(QObject *object,QEvent *event) {
    if (event->type()==QEvent::Resize) {
        if (object==pathLabel) showPath();
        else if (object==items->viewport()) layoutItems();
    }
    if (object==items && event->type()==QEvent::KeyPress) {
        const int key=static_cast<QKeyEvent *>(event)->key();
        if ((key==Qt::Key_Return || key==Qt::Key_Enter) && items->currentItem()) {
            activate(items->currentItem()->data(Qt::UserRole).toInt());
            return true;
        }
    }
    return QWidget::eventFilter(object,event);
}

void ProjectHome::keyPressEvent(QKeyEvent *event) {
    if (event->matches(QKeySequence::Find)) {
        if (page!=Settings) {search->setFocus();search->selectAll();}
    } else if (event->matches(QKeySequence::Refresh)) refresh();
    else if (event->key()==Qt::Key_Backspace && page==Projects && current!=folders.root())
        enter(QFileInfo(current).absolutePath());
    else QWidget::keyPressEvent(event);
}
}
