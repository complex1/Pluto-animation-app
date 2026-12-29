#include "project_home.h"
#include "project_import.h"
#include "workspace_icons.h"
#include "pen_text.h"
#include <QtWidgets>
#include <memory>

namespace cel {
namespace {
constexpr auto locationRole=Qt::UserRole+1;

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

bool hasMenu(const ProjectEntry &item) {
    return !item.recovery;
}

bool editable(const ProjectEntry &item,const QString &activePath) {
    if (item.folder) return item.available && !item.folderId.isEmpty();
    return hasMenu(item) && item.available && !item.manifestHash.isEmpty() &&
        item.path.endsWith(".celproj",Qt::CaseInsensitive) &&
        (activePath.isEmpty() || QFileInfo(item.path)!=QFileInfo(activePath));
}

QRect tileBounds(QRect bounds,bool grid) {
    return bounds.adjusted(0,0,grid?-16:-2,grid?-18:-6);
}

QRect menuButton(QRect tile,bool grid) {
    return {tile.right()-41,grid?tile.bottom()-64:tile.center().y()-17,34,34};
}

// Resolve virtual locations while refreshing Home, never while painting a tile.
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
        const QRect rect=tileBounds(opt.rect,grid);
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
        const int actions=hasMenu(item)?34:0;
        if (grid) {
            label({x,y,room-actions,22},item.name,15,ui::text,true);
            const auto date=dateLabel(item.modified);
            const int right=item.folder?24:(room>=200?73:0);
            label({x,y+25,room-right,18},details(item),12,item.available?ui::muted:ui::danger);
            if (item.folder) workspaceIcon(Glyph::Right).paint(p,{rect.right()-31,y+25,18,18});
            else if (right) label({rect.right()-right-13,y+25,right,18},date,11,ui::muted,false,Qt::AlignRight);
        } else {
            const int width=room-actions;
            label({x,y,width-277,22},item.name,15,ui::text,true);
            label({x,y+25,width-277,18},index.data(locationRole).toString(),12,ui::muted);
            label({x+width-264,y,160,48},details(item),12,item.available?ui::muted:ui::danger);
            label({x+width-107,y,107,48},dateLabel(item.modified),12,ui::muted,false,Qt::AlignRight);
        }
        if (actions) {
            const auto button=menuButton(rect,grid);
            p->setOpacity(1);
            workspaceIcon(Glyph::More,QColor(hovered || selected?ui::text:ui::muted)).paint(p,button.adjusted(6,6,-6,-6));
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

// Keep Home modal until the worker leaves the current package. Cancelling
// never abandons a live writer or lets a second import race the first.
class ImportProgress final : public QDialog {
    QLabel *label;
    QProgressBar *bar;
    QPushButton *cancel;
    std::unique_ptr<QThread> worker;
    void reject() override {
        worker->requestInterruption();
        cancel->setEnabled(false);
        label->setText(bar->maximum()?"Stopping after this project…":"Stopping scan…");
    }
public:
    explicit ImportProgress(QWidget *parent,const QString &message):QDialog(parent) {
        setObjectName("homeImportProgress");
        setWindowTitle("Import folder");
        setMinimumWidth(420);
        auto *layout=new QVBoxLayout(this);
        layout->setSpacing(12);
        label=textLabel(message);
        layout->addWidget(label);
        bar=new QProgressBar;
        bar->setRange(0,0);
        layout->addWidget(bar);
        cancel=new QPushButton("Cancel");
        cancel->setMinimumHeight(36);
        cancel->setObjectName("homeImportCancel");
        connect(cancel,&QPushButton::clicked,this,&ImportProgress::reject);
        layout->addWidget(cancel,0,Qt::AlignRight);
    }
    bool run(std::function<void()> work) {
        worker.reset(QThread::create(std::move(work)));
        connect(worker.get(),&QThread::finished,this,&QDialog::accept,Qt::QueuedConnection);
        worker->start();
        exec();
        worker->wait();
        return cancel->isEnabled();
    }
    void updateProgress(int done,int total,const QString &name) {
        if (!cancel->isEnabled()) return;
        label->setText(label->fontMetrics().elidedText(
            QString("%1 of %2   ·   %3").arg(done+1).arg(total).arg(name),Qt::ElideMiddle,380));
        bar->setRange(0,total);
        bar->setValue(done);
    }
};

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
    :QWidget(parent),library(library),folders(folders),current(folders.top()) {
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
    connect(add,&QPushButton::clicked,this,[this]{
        if (this->folders.configured() && this->folders.accessible(destination())) create();
        else if (page!=Settings) select(Settings);
        else changeFolder();
    });
    file->setToolTip("Open an existing project in place");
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
    penText(search);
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
    trail=new QWidget;
    auto *pathRow=new QHBoxLayout(trail);
    pathRow->setContentsMargins(0,0,16,0);
    crumbs=new QHBoxLayout;
    crumbs->setSpacing(3);
    pathRow->addLayout(crumbs);
    pathRow->addStretch();
    importCopy=button("homeImport","Import copy…",Glyph::Import,"Copy an existing .celproj into this folder");
    pathRow->addWidget(importCopy);
    connect(importCopy,&QPushButton::clicked,this,[this]{
        if (importProject) importProject();
        if (isVisible()) refresh();
    });
    importTree=button("homeImportFolder","Import folder…",Glyph::Open,
                      "Copy projects and their subfolders into this folder");
    pathRow->addWidget(importTree);
    connect(importTree,&QPushButton::clicked,this,&ProjectHome::importFolder);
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
    emptyHint->setWordWrap(true);
    emptyHint->setAlignment(Qt::AlignCenter);
    center->addWidget(emptyTitle,0,Qt::AlignHCenter);
    center->addWidget(emptyHint);
    emptyAction=new QPushButton;
    emptyAction->setCursor(Qt::PointingHandCursor);
    center->addWidget(emptyAction,0,Qt::AlignHCenter);
    connect(emptyAction,&QPushButton::clicked,this,[this]{
        if (!search->text().trimmed().isEmpty()) search->clear();
        else if (page==Projects && !this->folders.configured()) select(Settings);
        else if (page==Projects && libraryError.isEmpty() && this->folders.accessible(current)) create();
        else if (page==Recent && libraryError.isEmpty()) select(Projects);
        else refresh();
    });
    center->addStretch();
    body->addWidget(empty);

    settings=new QWidget;
    auto *options=new QVBoxLayout(settings);
    options->setContentsMargins(0,10,16,0);
    options->setSpacing(12);
    options->addWidget(textLabel("Project library","subhead"));
    auto explain=[&](QString text) {
        auto *label=textLabel(text,"muted");
        label->setWordWrap(true);
        options->addWidget(label);
    };
    explain("Choose one folder on your computer or an external drive. Pluto keeps your catalog and projects together there.");
    auto *strip=new QWidget;
    strip->setObjectName("location");
    auto *location=new QHBoxLayout(strip);
    location->setContentsMargins(16,9,10,9);
    location->setSpacing(10);
    auto *folderIcon=new QLabel;
    folderIcon->setPixmap(workspaceIcon(Glyph::Open,QColor(ui::accent)).pixmap(20,20));
    location->addWidget(folderIcon);
    pathLabel=textLabel({},"muted");
    pathLabel->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Preferred);
    pathLabel->installEventFilter(this);
    location->addWidget(pathLabel,1);
    change=button("homeChange","Choose folder…",Glyph::Open);
    location->addWidget(change);
    connect(change,&QPushButton::clicked,this,&ProjectHome::changeFolder);
    options->addWidget(strip);
    explain("Folders you create in Projects live only in Pluto. Switching libraries leaves existing projects in place.");
    auto *reset=button("homeDefault","Use Documents",Glyph::Reset);
    options->addWidget(reset,0,Qt::AlignLeft);
    connect(reset,&QPushButton::clicked,this,[this]{
        QString error;
        if (!changeRoot(ProjectFolders::defaultRoot(),error)) QMessageBox::warning(this,"Project library",error);
    });
    options->addStretch();
    options->addWidget(textLabel("Pluto "+QCoreApplication::applicationVersion(),"muted"));
    body->addWidget(settings);
    QSettings prefs(QSettings::IniFormat,QSettings::UserScope,"Pluto","projects");
    setGrid(prefs.value("grid",true).toBool());
}

void ProjectHome::present(const QString &activeName,const QString &path) {
    activePath=path;
    back->setVisible(!activeName.isEmpty());
    back->setToolTip(activeName);
    select(folders.configured()?Recent:Settings);
    show();
    raise();
    setFocus();
}

bool ProjectHome::canResume() const {
    return !back->isHidden();
}

QString ProjectHome::destination() const {
    return page==Projects ? current : folders.top();
}

bool ProjectHome::changeRoot(const QString &path,QString &error) {
    if (!folders.setRoot(path,error)) return false;
    enter(folders.top());
    return true;
}

void ProjectHome::changeFolder() {
    const auto path=QFileDialog::getExistingDirectory(this,"Choose a project library folder",folders.root());
    if (path.isEmpty()) return;
    QString error;
    if (!changeRoot(path,error)) QMessageBox::warning(this,"Project library",error);
}

void ProjectHome::newFolder() {
    bool ok=false;
    QString suggested="New Folder";
    QSet<QString> used;
    for (const auto &item:entries) used.insert(item.name.toCaseFolded());
    for (int i=2;used.contains(suggested.toCaseFolded());++i) suggested=QString("New Folder %1").arg(i);
    const auto name=penPrompt(this,"New folder","Folder name",QLineEdit::Normal,suggested,&ok);
    if (!ok) return;
    QString error;
    const auto path=folders.createFolder(current,name,error);
    if (path.isEmpty()) QMessageBox::warning(this,"New folder",error);
    else enter(path);
}

void ProjectHome::importFolder() {
    if (importing || page!=Projects || !folders.accessible(current)) return;
    QScopedValueRollback<bool> guard(importing,true);
    const auto target=current;
    const auto storage=folders;
    const auto source=QFileDialog::getExistingDirectory(this,"Choose a folder to import",storage.root());
    if (source.isEmpty()) return;
    ImportPlan plan;
    const bool scanned=ImportProgress(this,"Looking for Pluto projects…").run([&]{
        plan=scanProjects(source,[]{return !QThread::currentThread()->isInterruptionRequested();});
    });
    if (!scanned || plan.cancelled) return;

    const auto total=plan.sources.size();
    const auto quantity=QString::number(total)+(total==1?" project":" projects");
    const auto location=storage.displayFolder(target);
    if (location.isEmpty()) {
        refresh();
        QMessageBox::warning(this,"Import folder","Reconnect the library drive or choose another destination.");
        return;
    }
    QMessageBox prompt(total?QMessageBox::Question:QMessageBox::Information,"Import folder",{},
                       total?QMessageBox::Cancel:QMessageBox::Ok,this);
    prompt.setObjectName("homeImportConfirm");
    prompt.setTextFormat(Qt::PlainText);
    prompt.setText(total?"Import "+quantity+" into “"+location+"”?":"No projects found");
    prompt.setInformativeText(total?
        "Pluto copies projects and keeps their subfolders. Originals stay in place. "
        "Projects that haven’t changed since the last import are skipped.":
        "Choose a folder containing .celproj projects.");
    if (!plan.problems.isEmpty()) prompt.setDetailedText(plan.problems.join('\n'));
    if (!total) {prompt.exec();return;}
    auto *confirm=prompt.addButton("Import",QMessageBox::AcceptRole);
    confirm->setObjectName("homeImportConfirmButton");
    prompt.setDefaultButton(QMessageBox::Cancel);
    prompt.exec();
    if (prompt.clickedButton()!=confirm) return;

    ImportReport report;
    ImportProgress progress(this,"Preparing project copies…");
    progress.run([&]{
        report=importProjects(storage,target,plan,[&](int done,int total,const QString &name){
            if (QThread::currentThread()->isInterruptionRequested()) return false;
            QMetaObject::invokeMethod(&progress,[&progress,done,total,name]{
                progress.updateProgress(done,total,name);
            },Qt::QueuedConnection);
            return true;
        });
    });
    enter(target);
    QMessageBox summary(report.problems.isEmpty()?QMessageBox::Information:QMessageBox::Warning,
                         "Import folder",{},QMessageBox::Ok,this);
    summary.setObjectName("homeImportSummary");
    summary.setTextFormat(Qt::PlainText);
    summary.setText(report.cancelled?"Import stopped":"Import finished");
    auto result=QString("%1 imported   ·   %2 skipped").arg(report.imported).arg(report.skipped);
    if (!report.problems.isEmpty()) {
        result+=QString("   ·   %1 %2").arg(report.problems.size()).arg(report.problems.size()==1?"issue":"issues");
        summary.setDetailedText(report.problems.join('\n'));
    }
    if (report.cancelled) result+="\nCompleted copies remain in the library.";
    summary.setInformativeText(result);
    summary.exec();
}

void ProjectHome::select(Page to) {
    page=to;
    const QSignalBlocker block(search);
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
    const bool configured=folders.configured();
    const auto root=folders.top();
    const bool ready=configured && folders.accessible(root);
    const auto dest=destination();
    const bool online=ready && (dest==root || folders.accessible(dest));
    const auto location=online?folders.displayFolder(dest):QString{};
    add->setToolTip(online?"Create in "+location:"Choose a library in Settings");
    if (page==Settings) {
        change->setText(configured?"Switch library…":"Choose folder…");
        change->setAccessibleName(change->text());
        const QString path=configured ? (ready?QString{}:QString("Unavailable   ·   "))+displayPath(folders.root()) :
                                        QString("No library selected");
        pathLabel->setProperty("displayPath",path);
        pathLabel->setToolTip(configured?QDir::toNativeSeparators(folders.root()):QString{});
        pathLabel->setStyleSheet(configured && !ready?ui::style("color:@danger;"):QString{});
        body->setCurrentWidget(settings);
        showPath();
        return;
    }
    libraryError.clear();
    locations.clear();
    if (page==Projects) {
        while (auto *item=crumbs->takeAt(0)) {
            item->widget()->hide();
            item->widget()->deleteLater();
            delete item;
        }
        auto crumb=[this](QString path,const QString &name,Glyph glyph) {
            const auto label=fontMetrics().elidedText(name,Qt::ElideMiddle,width()<1180?60:92);
            auto *b=button("homeCrumb",QString(label).replace("&","&&"),glyph,name);
            b->setFlat(true);
            connect(b,&QPushButton::clicked,this,[this,path]{enter(path);});
            crumbs->addWidget(b);
        };
        crumb(root,"Projects",Glyph::Open);
        if (online && current!=root) {
            const auto parent=folders.parentFolder(current);
            if (parent!=root && !parent.isEmpty()) crumb(parent,folders.folderName(parent),Glyph::Right);
            crumb(current,folders.folderName(current),Glyph::Right);
        }
        entries=configured?folders.contents(current,libraryError):QVector<ProjectEntry>{};
        if (online) locations.insert(current,location);
        addFolder->setEnabled(online && libraryError.isEmpty());
        importCopy->setEnabled(addFolder->isEnabled());
        importTree->setEnabled(addFolder->isEnabled());
    } else if (page==Recent) {
        entries=library.recent();
        if (ready) {
            const auto paths=folders.destinations();
            for (const auto &[id,name]:paths) locations.insert(id,name);
        } else if (configured) libraryError="Reconnect the drive or switch libraries in Settings.";
    } else {
        entries=library.recoveries();
    }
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
        const bool managed=!entry.folderId.isEmpty() || entry.folder;
        const QString location=managed ? locations.value(entry.folderId,"Projects") :
                                        displayPath(QFileInfo(entry.path).absolutePath());
        row->setData(locationRole,location);
        auto hint=managed?location+" / "+entry.name:QDir::toNativeSeparators(entry.path);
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
    else if (!libraryError.isEmpty()) message("Library unavailable",libraryError,"Try again");
    else if (page==Recent) message("Start your first animation","Create a project or open an existing one to see it here.","Browse projects");
    else if (page==Recovery) message("No recovery copies","If a session is interrupted, available copies appear here.","Refresh");
    else if (!folders.configured()) message("Set up your library","Choose one folder for all your Pluto projects.","Open Settings");
    else if (!folders.accessible(current)) message("Folder unavailable","Reconnect the drive or switch libraries in Settings.","Try again");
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
        QMessageBox::information(this,"Project unavailable",item.folderId.isEmpty() && !item.folder ?
            "Reconnect the drive and refresh, or use Open project to locate the folder.\n\n"+item.path :
            QString("Reconnect the library drive and refresh Projects."));
    } else if (item.folder) enter(item.path);
    else open(item.path);
}

void ProjectHome::projectMenu(const ProjectEntry &item,QPoint position) {
    QMenu menu(this);
    const bool active=!item.folder && !activePath.isEmpty() && QFileInfo(item.path)==QFileInfo(activePath);
    const bool canChange=editable(item,activePath);
    auto *load=menu.addAction(workspaceIcon(Glyph::Open),item.folder?"Open folder":active?"Resume project":"Open project");
    load->setEnabled(item.available);
    const bool closeFirst=active && closeAndRename && editable(item,{});
    auto *rename=menu.addAction(workspaceIcon(Glyph::Edit),closeFirst?"Close and rename…":"Rename…");
    rename->setEnabled(canChange || closeFirst);
    auto *move=item.folderId.isEmpty()?nullptr:menu.addAction(workspaceIcon(Glyph::Move),"Move to folder…");
    if (move) move->setEnabled(item.available);
    auto *remove=page==Recent ? menu.addAction(workspaceIcon(Glyph::Minus),"Remove from Recent") : nullptr;
    menu.addSeparator();
    auto *trash=menu.addAction(workspaceIcon(Glyph::Trash,QColor(ui::danger)),item.folder?"Delete empty folder…":"Move to Trash…");
    trash->setEnabled(canChange);
    const auto *action=menu.exec(position);
    if (!action) return;
    if (action==load) item.folder?enter(item.path):open(item.path);
    else if (action==rename) item.folder?renameFolder(item):renameProject(item);
    else if (action==move) moveItem(item);
    else if (action==trash) item.folder?removeFolder(item):trashProject(item);
    else if (action==remove) {
        QString error;
        if (!library.forget(item.path,error)) QMessageBox::warning(this,"Remove from Recent",error);
        refresh();
    }
}

void ProjectHome::moveItem(const ProjectEntry &item) {
    auto choices=folders.destinations(item.folder?item.path:QString{});
    choices.removeIf([&](const auto &pair){return pair.first==item.folderId;});
    if (choices.isEmpty()) {
        QMessageBox::information(this,"Move to folder","Create another folder in Projects first.");
        return;
    }
    QDialog dialog(this);
    dialog.setWindowTitle("Move to folder");
    dialog.setMinimumWidth(400);
    dialog.resize(480,380);
    auto *layout=new QVBoxLayout(&dialog);
    auto *heading=textLabel("Move “"+item.name+"” to");
    heading->setWordWrap(true);
    layout->addWidget(heading);
    auto *list=new QListWidget;
    list->setObjectName("homeDestinations");
    list->setAccessibleName("Destination folder");
    list->setTextElideMode(Qt::ElideMiddle);
    list->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    list->setVerticalScrollMode(QListView::ScrollPerPixel);
    list->setCursor(Qt::PointingHandCursor);
    for (const auto &[id,name]:choices) {
        auto *row=new QListWidgetItem(workspaceIcon(Glyph::Open),name,list);
        row->setData(Qt::UserRole,id);
        row->setToolTip(name);
        row->setSizeHint({0,40});
    }
    layout->addWidget(list,1);
    auto *actions=new QDialogButtonBox(QDialogButtonBox::Cancel);
    auto *move=actions->addButton("Move",QDialogButtonBox::AcceptRole);
    move->setObjectName("homeMove");
    move->setEnabled(false);
    for (auto *action:actions->buttons()) action->setMinimumHeight(36);
    layout->addWidget(actions);
    connect(list,&QListWidget::itemSelectionChanged,&dialog,[=]{move->setEnabled(!list->selectedItems().isEmpty());});
    connect(actions,&QDialogButtonBox::accepted,&dialog,&QDialog::accept);
    connect(actions,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
    if (dialog.exec()!=QDialog::Accepted || list->selectedItems().isEmpty()) return;
    const auto target=list->selectedItems().first()->data(Qt::UserRole).toString();
    QString error;
    if (!folders.moveItem(item,target,error)) QMessageBox::warning(this,"Move to folder",error);
    else {
        enter(target);
        selectItem(item.path);
    }
}

void ProjectHome::renameFolder(const ProjectEntry &item) {
    bool ok=false;
    const auto name=penPrompt(this,"Rename folder","Folder name",QLineEdit::Normal,item.name,&ok);
    if (!ok || name==item.name) return;
    QString error;
    if (!folders.renameFolder(item.path,name,error)) QMessageBox::warning(this,"Rename folder",error);
    else search->clear();
    refresh();
    selectItem(item.path);
}

void ProjectHome::removeFolder(const ProjectEntry &item) {
    QMessageBox prompt(QMessageBox::Warning,"Delete empty folder",{},QMessageBox::Cancel,this);
    prompt.setTextFormat(Qt::PlainText);
    prompt.setText(QString("Delete “%1” from Projects?").arg(item.name));
    prompt.setInformativeText("Only empty folders can be deleted.");
    auto *confirm=prompt.addButton("Delete folder",QMessageBox::DestructiveRole);
    prompt.setDefaultButton(QMessageBox::Cancel);
    prompt.exec();
    if (prompt.clickedButton()!=confirm) return;
    QString error;
    if (!folders.removeFolder(item.path,error)) QMessageBox::warning(this,"Delete folder",error);
    refresh();
}

void ProjectHome::renameProject(const ProjectEntry &item) {
    bool ok=false;
    const bool active=!activePath.isEmpty() && QFileInfo(item.path)==QFileInfo(activePath);
    if (active && !closeAndRename) return;
    const auto name=penPrompt(this,active?"Close and rename":"Rename project",
                                          "Project name",QLineEdit::Normal,item.name,&ok);
    if (!ok || name==item.name) return;
    QString error;
    const auto path=active ? closeAndRename(item,name,error) : library.renameProject(item,name,activePath,error);
    if (path.isEmpty() && error.isEmpty()) return;
    if (!error.isEmpty()) QMessageBox::warning(this,"Rename project",error);
    if (!path.isEmpty()) search->clear();
    refresh();
    selectItem(path);
}

void ProjectHome::selectItem(const QString &path) {
    for (int i=0;i<items->count();++i) {
        if (entries.at(items->item(i)->data(Qt::UserRole).toInt()).path!=path) continue;
        items->setCurrentRow(i);
        items->scrollToItem(items->item(i));
        break;
    }
}

void ProjectHome::trashProject(const ProjectEntry &item) {
    QMessageBox prompt(QMessageBox::Warning,"Move project to Trash",{},QMessageBox::Cancel,this);
    prompt.setTextFormat(Qt::PlainText);
    prompt.setText(QString("Move “%1” to Trash?").arg(item.name));
    const auto location=item.folderId.isEmpty()?QDir::toNativeSeparators(item.path):
                        locations.value(item.folderId,"Projects")+" / "+item.name;
    prompt.setInformativeText("This moves the entire project and its contents to Trash.\n\n"+location);
    auto *confirm=prompt.addButton("Move to Trash",QMessageBox::DestructiveRole);
    prompt.setDefaultButton(QMessageBox::Cancel);
    prompt.exec();
    if (prompt.clickedButton()!=confirm) return;
    QString error;
    library.moveToTrash(item,activePath,error);
    if (!error.isEmpty()) QMessageBox::warning(this,"Move project to Trash",error);
    refresh();
}

bool ProjectHome::eventFilter(QObject *object,QEvent *event) {
    if (!items) return QWidget::eventFilter(object,event);
    if (event->type()==QEvent::Resize) {
        if (object==pathLabel) showPath();
        else if (object==items->viewport()) layoutItems();
    }
    if (object==items->viewport() && (event->type()==QEvent::MouseButtonPress ||
            event->type()==QEvent::ContextMenu || event->type()==QEvent::ToolTip)) {
        const bool context=event->type()==QEvent::ContextMenu;
        const bool hint=event->type()==QEvent::ToolTip;
        const auto pos=context?static_cast<QContextMenuEvent *>(event)->pos():
            hint?static_cast<QHelpEvent *>(event)->pos():static_cast<QMouseEvent *>(event)->position().toPoint();
        if (auto *row=items->itemAt(pos)) {
            const auto item=entries.at(row->data(Qt::UserRole).toInt());
            const auto button=menuButton(tileBounds(items->visualItemRect(row),grid->isChecked()),grid->isChecked());
            if (hasMenu(item) && (context || button.contains(pos))) {
                if (hint) {
                    QToolTip::showText(items->viewport()->mapToGlobal(pos),item.folder?"Folder actions":"Project actions",
                                       items->viewport(),button);
                    return true;
                }
                if (context || static_cast<QMouseEvent *>(event)->button()==Qt::LeftButton) {
                    items->setCurrentItem(row);
                    projectMenu(item,items->viewport()->mapToGlobal(context?pos:button.bottomLeft()));
                    return true;
                }
            }
        }
    }
    if (object==items && event->type()==QEvent::KeyPress) {
        const int key=static_cast<QKeyEvent *>(event)->key();
        if ((key==Qt::Key_Return || key==Qt::Key_Enter) && items->currentItem()) {
            activate(items->currentItem()->data(Qt::UserRole).toInt());
            return true;
        }
        if (items->currentItem() && (key==Qt::Key_F2 || key==Qt::Key_Delete || key==Qt::Key_Menu ||
            (key==Qt::Key_F10 && static_cast<QKeyEvent *>(event)->modifiers()==Qt::ShiftModifier))) {
            const auto item=entries.at(items->currentItem()->data(Qt::UserRole).toInt());
            if (!hasMenu(item) || static_cast<QKeyEvent *>(event)->isAutoRepeat()) return true;
            if ((editable(item,activePath) || (closeAndRename && editable(item,{}))) && key==Qt::Key_F2)
                item.folder?renameFolder(item):renameProject(item);
            else if (editable(item,activePath) && key==Qt::Key_Delete)
                item.folder?removeFolder(item):trashProject(item);
            else projectMenu(item,items->viewport()->mapToGlobal(items->visualItemRect(items->currentItem()).center()));
            return true;
        }
    }
    return QWidget::eventFilter(object,event);
}

void ProjectHome::keyPressEvent(QKeyEvent *event) {
    if (event->matches(QKeySequence::Find)) {
        if (page!=Settings) {search->setFocus();search->selectAll();}
    } else if (event->matches(QKeySequence::Refresh)) refresh();
    else if (event->key()==Qt::Key_Backspace && page==Projects && current!=folders.top()) {
        const auto parent=folders.parentFolder(current);
        enter(parent.isEmpty()?folders.top():parent);
    }
    else QWidget::keyPressEvent(event);
}
}
