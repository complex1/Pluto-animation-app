#include "dialogs.h"
#include "canvas_size.h"
#include "projects.h"
#include "project_home.h"
#include "project_import.h"
#include <QLockFile>
#include <QtWidgets>
#include <iostream>
#include <stdexcept>

using namespace cel;

namespace {
void check(bool ok, const char *reason) {
    if (!ok) throw std::runtime_error(reason);
}

// Exercise the production modal dialogs, keeping exceptions inside Qt's nested event loop.
template<class Open, class Interact>
auto modal(Open open, Interact interact) {
    QObject lifetime;
    std::exception_ptr failure;
    bool shown = false;
    QTimer::singleShot(0, &lifetime, [&] {
        auto *dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget());
        try {
            check(dialog, "Expected a modal dialog");
            shown = true;
            interact(*dialog);
            check(!dialog->isVisible(), "Dialog failed to close");
        } catch (...) {
            failure = std::current_exception();
            if (dialog) dialog->reject();
        }
    });
    auto result = open();
    if (failure) std::rethrow_exception(failure);
    check(shown, "Dialog was skipped");
    return result;
}

QPushButton *button(QDialog &dialog, QDialogButtonBox::StandardButton which = QDialogButtonBox::Ok) {
    auto *box = dialog.findChild<QDialogButtonBox *>();
    check(box && box->button(which), "Missing dialog button");
    return box->button(which);
}

void creation() {
    QTemporaryDir location;
    check(location.isValid(),"Temporary location");
    const auto base=location.path();
    const auto shot=location.filePath("Episode/Sequence");
    check(QDir().mkpath(shot) && QDir().mkpath(location.filePath("Episode/Ignore.celproj")),"Sequence folders");
    QString destination;
    const auto nested=modal([&]{return newDocument(nullptr,shot,{},nullptr,&destination,base);},[&](QDialog &d){
        auto *crumb=d.findChild<QPushButton *>("projectDestination");
        auto *rate=d.findChild<QSpinBox *>("projectFps");
        auto *length=d.findChild<QSpinBox *>("projectLength");
        auto *summary=d.findChild<QLabel *>("projectSummary");
        check(crumb && crumb->menu() && rate && length && summary,"Destination or summary missing");
        rate->setValue(12);length->setValue(36);
        check(summary->text().contains("36 frames at 12 fps · 3 seconds"),"Wrong duration summary");
        auto pick=[&](const QString &path) {
            auto *menu=crumb->menu();
            menu->aboutToShow();
            QAction *target=nullptr;
            for (auto *item:menu->actions()) {
                check(!item->data().toString().endsWith(".celproj"),"Offered a project as a folder");
                if (item->data().toString()==path) target=item;
            }
            check(target && target->isEnabled(),"Breadcrumb missing");
            target->trigger();
            check(destination==path && crumb->toolTip()==QDir::toNativeSeparators(path),"Wrong destination");
        };
        pick(location.filePath("Episode"));
        pick(shot);
        button(d)->click();
    });
    check(nested && nested->fps==12 && nested->length==36 && destination==shot,"Lost settings on folder change");
    QWidget host;
    const auto repeat=[&](QString folder){
        return newDocument(&host,folder,{},nullptr,&destination,base);
    };
    const auto first=modal([&]{return repeat(shot);},[&](QDialog &d){
        auto *name=d.findChild<QLineEdit *>("projectName");
        check(name && name->findChild<QAction *>("penTextEntry"),"Missing name keyboard");
        auto *width=d.findChild<QSpinBox *>("projectWidth");
        check(width,"Missing camera width");
        const QPoint point=width->rect().center();
        for (auto type:{QEvent::MouseButtonPress,QEvent::MouseButtonRelease}) {
            QMouseEvent e(type,point,width->mapToGlobal(point),Qt::LeftButton,
                          type==QEvent::MouseButtonPress ? Qt::LeftButton : Qt::NoButton,Qt::NoModifier);
            QApplication::sendEvent(width,&e);
        }
        auto *pad=QApplication::activePopupWidget();
        check(pad && pad->objectName()=="penPad","Missing dimension pad");
        for (QString key:QStringList{"1","2","8","0","Apply"}) {
            auto *digit=pad->findChild<QPushButton *>("pen"+key);
            check(digit && digit->isEnabled(),"Unavailable camera value");
            digit->click();
        }
        check(width->value()==1280,"Camera width not applied");
        button(d)->click();
    });
    check(first && first->outputSize().width()==1280,"Exact camera width lost");
    QSettings settings(QSettings::IniFormat,QSettings::UserScope,"Pluto","workspace");
    const auto folderKey=QStringLiteral("projects/recentFolders");
    auto recent=settings.value(folderKey).toStringList();
    check(recent.contains(shot),"Previous destination missing");
    recent.append(location.filePath("Episode/Ignore.celproj"));
    recent.append(QDir(base).absoluteFilePath(".."));
    settings.setValue(folderKey,recent);
    check(QDir().mkpath(QDir(shot).filePath("Untitled.celproj")),"Name collision fixture");
    const auto again=modal([&]{return repeat(base);},[&](QDialog &d){
        auto *path=d.findChild<QPushButton *>("projectDestination");
        auto *setups=d.findChild<QComboBox *>("recentSetups");
        check(path && setups && setups->count()>1,"Missing reuse controls");
        auto *menu=path->menu();
        menu->aboutToShow();
        bool found=false;
        for (auto *action:menu->actions()) {
            auto target=action->data().toString();
            check(!target.endsWith(".celproj") && !target.endsWith(".."),"Unsafe folder offered");
            if (target==shot) {action->trigger();found=true;}
        }
        check(found && destination==shot && d.findChild<QLineEdit *>("projectName")->text()=="Untitled 2",
              "Recent folder or collision-free suggestion failed");
        setups->activated(1);
        button(d)->click();
    });
    check(again && again->outputSize()==first->outputSize(),"Lost recent dimensions");
    bool keys=false;
    auto open = [&] { return newDocument(nullptr,{},{},&keys); };
    check(!modal(open, [](QDialog &dialog) { dialog.reject(); }), "Cancel created a project");
    const auto defaults = modal(open, [](QDialog &dialog) { button(dialog)->click(); });
    check(defaults && defaults->size == QSize(1920, 1080) && defaults->fps == 12 &&
          !defaults->background.isValid(), "Incorrect default project");

    check(!keys,"Drawing workflow should be the default");
    const auto custom = modal(open, [](QDialog &dialog) {
        auto *mode=dialog.findChild<QComboBox *>("projectWorkflow");
        check(mode,"Missing workflow");
        mode->setCurrentIndex(1);
        auto *name = dialog.findChild<QLineEdit *>(QString(), Qt::FindDirectChildrenOnly);
        auto *preset = dialog.findChild<QComboBox *>();
        auto *solid = dialog.findChild<QCheckBox *>();
        const auto fields = dialog.findChildren<QSpinBox *>();
        check(name && preset && solid && fields.size() == 4, "Missing project settings");
        auto *create = button(dialog);
        name->setText("  ");
        check(!create->isEnabled(), "Blank project name allowed");
        name->setText("  Portrait study  ");
        preset->setCurrentIndex(preset->findData(QSize(1080, 1920)));
        check(fields[0]->value() == 1080 && fields[1]->value() == 1920, "Portrait preset failed");
        fields[0]->setValue(369);
        fields[1]->setValue(271);
        check(fields[2]->minimum() == 1 && fields[2]->maximum() == 36, "Wrong frame rate range");
        fields[2]->setValue(24);
        auto *seconds=dialog.findChild<QDoubleSpinBox*>();
        check(seconds && fields[3]->value()==36 && seconds->value()==1.5,"Incorrect default duration");
        seconds->setValue(10.);
        check(fields[3]->value()==240,"Seconds must convert to frames");
        fields[3]->setValue(2400);
        check(seconds->value()==100.,"Frames must update duration");
        check(!preset->currentData().isValid(), "Manual size left the preset selected");
        solid->click();
        create->click();
    });
    check(keys && custom && custom->valid() && custom->name == "Portrait study" &&
          custom->size == QSize(369, 271) && custom->fps == 24 && custom->background == Qt::white &&
          custom->length==2400 && custom->layers[0].at(2399),
          "Custom project settings lost");
}

void canvasCreation() {
    const auto doc=Document::create(false,{1280,720});
    auto open=[&]{return chooseCanvasExtension(nullptr,doc,0);};
    check(!modal(open,[](QDialog &dialog){
        auto *button=dialog.findChild<QPushButton *>("accent");
        check(button && !button->isEnabled(),"No-op extension was enabled");
        dialog.findChild<QSpinBox *>("canvasWidth")->setValue(16384);
        dialog.findChild<QSpinBox *>("canvasHeight")->setValue(4096);
        check(!button->isEnabled(),"Oversized canvas accepted");
        dialog.findChild<QPushButton *>("canvasReset")->click();
        check(!button->isEnabled(),"Reset failed");
        dialog.reject();
    }),"Cancel applied extension");
    const auto margins=modal(open,[](QDialog &dialog) {
        auto *plan=dialog.findChild<QWidget *>("canvasPlan");
        auto *left=dialog.findChild<QSpinBox *>("extraLeft");
        check(plan && left,"Canvas preview missing");
        auto width=QSizeF(1280,720).scaled(QSizeF(plan->width()-76,plan->height()-76),
                                            Qt::KeepAspectRatio).width();
        const QPointF start((plan->width()-width)/2,plan->height()/2.);
        auto mouse=[&](QEvent::Type action,QPointF pt,Qt::MouseButton key,Qt::MouseButtons state){
            QMouseEvent event(action,pt,plan->mapToGlobal(pt),key,state,Qt::NoModifier);
            QApplication::sendEvent(plan,&event);
        };
        mouse(QEvent::MouseButtonPress,start,Qt::LeftButton,Qt::LeftButton);
        mouse(QEvent::MouseMove,start-QPointF(width*.25,0),Qt::NoButton,Qt::LeftButton);
        mouse(QEvent::MouseButtonRelease,start-QPointF(width*.25,0),Qt::LeftButton,Qt::NoButton);
        check(left->value()==320,"Drag did not add a quarter frame on the left");
        dialog.findChild<QSpinBox *>("extraTop")->setValue(103);
        dialog.findChild<QPushButton *>("addFrameWidth")->click();
        check(left->value()==320,"Custom margin was moved");
        dialog.findChild<QPushButton *>("accent")->click();
    });
    check(margins==QMargins(320,103,1280,0),"Lost manual margins");
    const auto crop=modal([&]{return chooseCanvasExtension(nullptr,doc,0,true);},[](QDialog &dialog){
        dialog.findChild<QComboBox *>("canvasAnchor")->setCurrentIndex(1);
        dialog.findChild<QSpinBox *>("canvasWidth")->setValue(900);
        dialog.findChild<QSpinBox *>("extraBottom")->setValue(10);
        dialog.findChild<QPushButton *>("accent")->click();
    });
    check(crop==QMargins(190,0,190,10),"Incorrect crop insets");
    auto pan=doc;
    pan.frameRect={0,0,640,360};
    Layer camera{pan.nextId++,"Camera",true,false,{}};
    camera.camera=true;
    camera.motion.tracks[PositionX].keys={{0,Key{0}},{9,Key{480}}};
    pan.layers.prepend(camera);
    check(pan.addScene("Still") && pan.switchScene(0),"Second shot");
    check(!modal([&]{return chooseCanvasExtension(nullptr,pan,0,true);},[](QDialog &dialog){
        dialog.findChild<QSpinBox *>("canvasWidth")->setValue(900);
        auto *scenes=dialog.findChild<QComboBox *>("cropScenes");
        check(scenes && scenes->count()==2 && scenes->itemText(0).contains("Outside at F6") &&
              scenes->itemText(1).contains("Inside"),"Camera footprint review");
        dialog.findChild<QCheckBox *>("cameraTravel")->click();
        dialog.reject();
    }) && pan.size==doc.size && pan.layers.first().motion==camera.motion,"Cancel changed pan");
    const QMargins reused(23,11,30,9);
    const auto restored=modal([&]{return chooseCanvasExtension(nullptr,doc,0,false,reused);},[](QDialog &dialog){
        auto *apply=dialog.findChild<QPushButton *>("accent");
        check(apply->isEnabled(),"Pre-filled canvas margins must be applicable");
        apply->click();
    });
    check(restored==reused,"Recent canvas margins were lost");

    QObject lifetime;
    QTimer::singleShot(0,&lifetime,[&]{
        auto *dialog=QApplication::activeModalWidget();
        if (!dialog) return;
        dialog->findChild<QCheckBox *>("startExpanded")->click();
        QTimer::singleShot(0,&lifetime,[]{
            auto *size=QApplication::activeModalWidget();
            if (!size) return;
            size->findChild<QComboBox *>("canvasAnchor")->setCurrentIndex(1);
            size->findChild<QPushButton *>("addFrameHeight")->click();
            size->findChild<QPushButton *>("accent")->click();
        });
        dialog->findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Ok)->click();
    });
    const auto created=newDocument(nullptr);
    check(created && created->size==QSize(1920,2160) && created->aperture()==QRect(0,540,1920,1080),
          "New project did not preserve the camera frame");
}

void placement(const QDir &root) {
    const QSize size(24, 24);
    for (auto profile : {QColorSpace::SRgb, QColorSpace::SRgbLinear}) {
        const auto path = root.filePath(profile == QColorSpace::SRgb ? "srgb.png" : "linear.png");
        QImage source(8, 4, QImage::Format_RGBA8888);
        source.setColorSpace(profile);
        source.fill(QColor(128, 128, 128));
        check(source.save(path), "Cannot create tagged PNG");
        auto open = [&] { return placeImage(nullptr, path, size); };
        check(modal(open, [](QDialog &dialog) { dialog.reject(); }).isNull(), "Cancel placed an image");
        const auto placed = modal(open, [&](QDialog &dialog) {
            auto *scale = dialog.findChild<QComboBox *>();
            const auto offsets = dialog.findChildren<QSpinBox *>();
            check(scale && offsets.size() == 2, "Missing placement controls");
            scale->setCurrentIndex(scale->findText("Original size"));
            offsets[0]->setValue(size.width());
            check(!button(dialog)->isEnabled(), "Entirely off-canvas placement allowed");
            offsets[0]->setValue(2);
            offsets[1]->setValue(-3);
            button(dialog)->click();
        });
        check(placed.size() == size && placed.colorSpace() == QColorSpace::SRgb &&
              placed.depth() == 32, "Placement lost canvas size or 8-bit sRGB");
        const QColor center = placed.pixelColor(14, 9);
        const int expected = profile == QColorSpace::SRgb ? 128 : 188;
        check(center.alpha() == 255 && std::abs(center.red() - expected) <= 1 &&
              center.green() == center.red() && center.blue() == center.red(), "Incorrect profile conversion");
        for (int y = 0; y < size.height(); ++y)
            for (int x = 0; x < size.width(); ++x)
                check(placed.pixelColor(x, y).alpha() == (QRect(10, 7, 8, 4).contains(x, y) ? 255 : 0),
                      "Placement offset, scale or transparency changed");
    }
}

void library(const QDir &root, const QDir &data) {
    auto backups = [&] {
        return QDir(data.filePath("Recovery")).entryInfoList({"*.celproj"}, QDir::Dirs);
    };
    ProjectLibrary first, second;
    Project a{Document::create(false, {123, 96}, 24, "Twin"), {}, 0, false};
    Project b = a;
    a.doc.background = Qt::red;
    b.doc.background = Qt::blue;
    QString error;
    const auto pathA = root.filePath("one.celproj");
    const auto pathB = root.filePath("two.celproj");
    check(save(pathA, a, error) && save(pathB, b, error) && a.id != b.id, "Independent saves failed");
    first.remember(pathA, a);
    first.remember(pathB, b);
    first.remember(pathA, a);
    const auto recent=second.recent();
    check(recent.size()==2 && recent[0].path==QFileInfo(pathA).canonicalFilePath() &&
          recent[1].path==QFileInfo(pathB).canonicalFilePath() && recent[0].modified>recent[1].modified &&
          !recent[0].thumbnail.isNull() && recent[0].size==a.doc.outputSize(),
          "Recent projects were not persisted in last-used order");
    check(first.backup(a.doc, error) && backups().size() == 1, "Initial autosave failed");
    const auto path = backups().first().absoluteFilePath();
    auto copy = load(path, error);
    check(first.isBackup(path) && second.isBackup(path) && !first.isBackup(pathA) &&
          copy && copy->id != a.id && copy->revision == 1, "Invalid recovery identity");
    const auto id = copy->id;
    a.doc.background = Qt::green;
    check(first.backup(a.doc, error), "Repeat autosave failed");
    check(second.backup(b.doc, error) && backups().size() == 2, "Session backups collided");
    const auto recoveries=second.recoveries();
    check(recoveries.size()==1 && recoveries[0].path==path && recoveries[0].recovery &&
          recoveries[0].name=="Twin" && recoveries[0].fps==24 && recoveries[0].thumbnail.isNull(),
          "Recovery listing must skip the active session and avoid rendering snapshots");

    auto open = [&] { return second.choose(nullptr); };
    const auto selected = modal(open, [&](QDialog &dialog) {
        auto *list = dialog.findChild<QListWidget *>();
        check(list && list->count() == 3, "Expected two recents and the other session's backup");
        QMap<QString, QColor> expected{{QFileInfo(pathA).canonicalFilePath(), Qt::red},
                                       {QFileInfo(pathB).canonicalFilePath(), Qt::blue}, {path, Qt::green}};
        for (int i = 0; i < list->count(); ++i) {
            auto *item = list->item(i);
            const auto location = item->data(Qt::UserRole).toString();
            check(expected.contains(location) && item->text().contains("Twin") &&
                  item->text().contains(QDir::toNativeSeparators(location)), "Ambiguous project listing");
            const auto preview = item->icon().pixmap(160, 90).toImage();
            check(!preview.isNull() && preview.pixelColor(preview.rect().center()) == expected.take(location),
                  "Incorrect project thumbnail");
            if (location == path) {
                check(item->text().contains("Recovery copy"), "Unmarked recovery copy");
                list->setCurrentItem(item);
            }
        }
        button(dialog, QDialogButtonBox::Open)->click();
    });
    check(selected == path, "Wrong project opened");
    copy = load(selected, error);
    check(copy && copy->id == id && copy->revision == 2 && copy->doc.background == Qt::green,
          "Latest autosave was not restored");
    check(modal(open, [](QDialog &dialog) { dialog.reject(); }).isEmpty(), "Cancel opened a project");
    second.clearBackup();
    check(backups().size() == 1 && QFileInfo::exists(path), "Cleared another session's work");
    first.clearBackup();
    check(backups().isEmpty(), "Recovery copy left behind");
    check(first.backup(b.doc, error) && backups().size() == 1, "Cannot reuse autosave after clearing");
    copy = load(backups().first().absoluteFilePath(), error);
    check(copy && copy->id != id && copy->revision == 1, "New backup reused old project state");
    first.clearBackup();
    const auto originalA = load(pathA, error);
    const auto originalB = load(pathB, error);
    check(originalA && originalB && originalA->doc.background == Qt::red &&
          originalB->doc.background == Qt::blue, "Autosave modified a named project");
}

void interruptedAutosave(const QDir &data) {
    const QDir recovery(data.filePath("Recovery"));
    auto entries=[&]{return recovery.entryList({"*.celproj"},QDir::Dirs);};
    auto only=[&]{
        const auto dirs=entries();
        check(dirs.size()==1,"Expected one autosave");
        return recovery.filePath(dirs.first());
    };
    ProjectLibrary library;
    QString error;
    auto doc=Document::create(false,{120,90},24,"First");
    check(entries().isEmpty() && library.backup(doc,error),"Initial recovery snapshot");
    check(library.hasBackup(),"Verified initial autosave");
    const auto initial=only();
    doc.name="Second";
    check(library.backup(doc,error),"Recovery checkpoint");
    {
        QLockFile busy(initial+"/writer.lock");
        check(busy.tryLock(0) && !library.backup(doc,error) && !error.isEmpty(),"Writer lock lost");
        check(only()==initial,"Busy backup was duplicated");
    }
    QFile corrupt(initial+"/manifest.json");
    check(corrupt.open(QIODevice::WriteOnly) && corrupt.write("{")==1,"Damaged recovery fixture");
    corrupt.close();
    check(!library.hasBackup(),"Reported a corrupt snapshot as current");
    const auto recoveries=ProjectLibrary{}.recoveries();
    check(recoveries.size()==1 && recoveries[0].name=="First","Previous recovery revision missing from Home");
    doc.name="Third";
    check(library.backup(doc,error) && error.isEmpty(),"A corrupt checkpoint disabled autosave");
    auto folders=entries();
    check(folders.removeOne(QFileInfo(initial).fileName()) && folders.size()==1,"Recovery rollover");
    const auto old=load(initial,error);
    const auto fresh=load(recovery.filePath(folders.first()),error);
    check(old && old->recovered && old->doc.name=="First" && fresh && !fresh->recovered &&
          fresh->doc.name=="Third" && fresh->id!=old->id,"Lost previous or current snapshot");
    library.clearBackup();
    check(only()==initial,"Cleanup discarded an independent recovery checkpoint");
    check(QDir(initial).removeRecursively(),"Recovery test cleanup");

    check(library.backup(doc,error),"New autosave");
    const auto missing=only();
    check(QDir(missing).removeRecursively(),"Missing recovery fixture");
    check(!library.hasBackup(),"Reported a missing snapshot as current");
    doc.name="Fourth";
    check(library.backup(doc,error) && only()!=missing,"Missing recovery folder disabled autosave");
    const auto path=only();
    const auto fourth=load(path,error);
    check(fourth && fourth->doc.name=="Fourth" && fourth->revision==1,"Bad replacement snapshot");
    auto external=*fourth;
    external.doc.name="External";
    check(save(path,external,error),"External replacement fixture");
    library.clearBackup();
    check(only()==path && matchesSavedManifest(path,external.manifestHash),"Cleared another writer's revision");
    check(QDir(path).removeRecursively(),"Replacement test cleanup");

    check(library.backup(doc,error),"Writer cleanup fixture");
    const auto locked=only();
    QLockFile writer(locked+"/writer.lock");
    check(writer.tryLock(0),"Writer cleanup lock");
    library.clearBackup();
    check(only()==locked && load(locked,error).has_value(),"Removed a live writer's backup");
    writer.unlock();
    check(QDir(locked).removeRecursively(),"Writer test cleanup");
}

Project posterProject(const QString &name) {
    Project project{Document::create(false,{64,48},12,name,3),{},0};
    project.doc.background=Qt::red;
    auto &drawing=project.doc.layers.first().drawings.first();
    drawing.begin=1;
    QImage paint(64,48,QImage::Format_ARGB32_Premultiplied);
    paint.fill(Qt::blue);
    drawing.artwork.first().pixels.importImage(paint);
    return project;
}

void information(const QDir &root) {
    ProjectLibrary library;
    auto project=posterProject("Poster");
    const auto path=root.filePath("Poster.celproj");
    QString error;
    check(save(path,project,error),"Poster fixture was not saved");
    library.remember(path,project);
    auto color=[&] {return library.recent().first().thumbnail.pixelColor(160,90);};
    check(color()==Qt::blue,"Automatic thumbnail missed the artwork");
    int released=0;
    auto open=[&] {
        projectInformation(nullptr,project,path,0,4096,[&]{++released;});
        return true;
    };
    modal(open,[](QDialog &dialog){
        auto *pin=dialog.findChild<QPushButton *>("useHomeThumbnail");
        auto *clear=dialog.findChild<QPushButton *>("clearProjectPreviews");
        check(pin && clear && clear->isEnabled(),"Missing project information actions");
        pin->click();
        clear->click();
        check(!clear->isEnabled(),"Preview meter did not reset");
        dialog.reject();
    });
    check(released==1 && color()==Qt::red && matchesSavedManifest(path,project.manifestHash),
          "Setting the cover or clearing previews changed the saved project");
    check(save(path,project,error),"Poster re-save failed");
    library.remember(path,project);
    check(color()==Qt::red,"A subsequent save lost the pinned thumbnail");
    check(ProjectLibrary::setThumbnail(path,project,-1,error) && color()==Qt::blue,
          "Could not restore automatic selection");
    check(!ProjectLibrary::setThumbnail(path,project,3,error),"Out of range thumbnail accepted");
}

void dashboard(const QDir &root,const QDir &data) {
    ProjectLibrary library;
    QDir folder(root.filePath("Dashboard"));
    check(folder.mkpath("Shots/001") && folder.mkpath("Broken.CELPROJ/objects") &&
          folder.mkpath(".scratch"),"Cannot create project browser fixtures");
    QFile note(folder.filePath("ignore.txt"));
    check(note.open(QIODevice::WriteOnly),"Cannot create unrelated file");
    note.close();
#ifdef Q_OS_UNIX
    check(QFile::link(folder.filePath("Shots"),folder.filePath("Shortcut")),"Cannot create linked folder");
#endif
    auto doc=Document::create(false,{320,180},24,"Opening",13);
    doc.frameRect=QRect(10,10,256,144);
    Project project{doc,{},0},external{doc,{},0};
    QString error;
    const auto path=folder.filePath("A.celproj");
    const auto plain=folder.filePath("Legacy");
    check(save(path,project,error) && save(plain,external,error),"Failed to save project browser fixtures");
    const auto items=library.contents(folder.path());
    check(items.size()==4 && items[0].folder && items[0].name=="Shots" &&
          items[1].path==path && !items[1].folder && items[1].available &&
          items[1].name=="Opening" && items[1].size==doc.outputSize() && items[1].fps==24 &&
          items[1].frames==13 && items[1].modified.isValid() && items[1].thumbnail.isNull(),
          "Home must list folders first and read only camera and active scene metadata");
    check(!items[2].folder && !items[2].available && items[3].path==plain && items[3].available &&
          !items[3].folder && items[3].name=="Opening","Damaged or suffixless projects listed as folders");
    const auto shots=library.contents(items[0].path);
    check(shots.size()==1 && shots[0].name=="001" && shots[0].folder &&
          library.contents(path).isEmpty() && library.contents(plain).isEmpty() &&
          library.contents(items[2].path+"/").isEmpty(),"Navigation exposed project internals");

    library.remember(path,project);
    const auto canonical=QFileInfo(path).canonicalFilePath();
    const auto cached=ProjectLibrary{}.contents(folder.path());
    check(cached.size()==items.size() && !cached[1].thumbnail.isNull(),"Folder listing lost cached preview");
    project.doc.name="New opening title";
    check(save(path,project,error),"External edit fixture failed");
    const auto changed=ProjectLibrary{}.recent();
    check(!changed.isEmpty() && changed[0].name==project.doc.name && changed[0].thumbnail.isNull(),
          "An external save left stale cached metadata or preview");
    library.remember(path,project);
    // Simulate a recent.ini from versions storing just name, path, time and thumbnail.
    {
        QSettings index(data.filePath("recent.ini"),QSettings::IniFormat);
        for (const auto &key:index.childGroups()) {
            if (index.value(key+"/path").toString()!=canonical) continue;
            for (const auto field:{"size","fps","frames","stamp","bytes"}) index.remove(key+"/"+field);
        }
    }
    const auto legacy=ProjectLibrary{}.recent();
    check(!legacy.isEmpty() && legacy[0].path==canonical && legacy[0].size==doc.outputSize() &&
          legacy[0].fps==24 && legacy[0].frames==13 && !legacy[0].thumbnail.isNull(),
          "Legacy recent-project entries should keep their preview and gain manifest metadata");
    check(folder.rename("A.celproj","Moved.celproj"),"Cannot simulate a missing project");
    const auto missing=ProjectLibrary{}.recent();
    check(!missing.isEmpty() && missing[0].path==canonical && missing[0].name==project.doc.name &&
          !missing[0].available && !missing[0].folder && !missing[0].thumbnail.isNull(),
          "Missing projects lost their history or were reported as available");
    // The preview budget is separate from the history of project locations.
    {
        QSettings index(data.filePath("recent.ini"),QSettings::IniFormat);
        for (int n=0;n<67;++n) {
            const auto key="archived"+QString::number(n);
            index.setValue(key+"/path",folder.filePath(key+".celproj"));
            index.setValue(key+"/time",n+1);
            index.setValue(key+"/thumbnail",QByteArray("expired"));
        }
    }
    library.remember(plain,external);
    QSettings history(data.filePath("recent.ini"),QSettings::IniFormat);
    check(library.recent().size()==missing.size()+68 && history.contains("archived0/path") &&
          !history.contains("archived0/thumbnail"),"Older projects vanished when preview cache filled");
}

void manageProjects(const QDir &root) {
    QString error;
    QSettings::setPath(QSettings::IniFormat,QSettings::UserScope,root.filePath("settings"));
    ProjectLibrary library;
    ProjectFolders folders;
    const auto base=root.filePath("Home");
    check(root.mkpath("Home/Sequence") && folders.setRoot(base,error),"Cannot prepare Home");
    const QDir sequence(base+"/Sequence");
    Project project{Document::create(false,{160,90},12,"Opening",12),{},0};
    // These are external files, including a same-ID physical copy. Two saves
    // leave a checkpoint so we can check that rename preserves it.
    const auto original=sequence.filePath("Opening.celproj");
    check(save(original,project,error) && save(original,project,error),"Cannot save Home test project");
    const auto twin=sequence.filePath("Copy.celproj");
    check(sequence.mkpath("Copy.celproj/objects") &&
          QFile::copy(original+"/manifest.json",twin+"/manifest.json"),"Cannot create same-ID copy");
    library.remember(twin,project);
    library.remember(original,project);
    check(library.setThumbnail(original,project,3,error),"Cannot choose poster before rename");
    const auto entry=library.recent().first();
    check(entry.path==original && entry.manifestHash==project.manifestHash,"Incorrect project identity");
    int moves=0;
    const auto trashPath=root.filePath("Mock Trash.celproj");
    auto move=[&](const QString &path){++moves;return QDir().rename(path,trashPath);};
    check(!library.moveToTrash(entry,original,error,move) &&
          library.renameProject(entry,"New",original,error).isEmpty(),"Changed the active project");
    check(library.renameProject(entry,"Copy",{},error).isEmpty() &&
          library.renameProject(entry,"../Escape",{},error).isEmpty(),"Unsafe rename");
    check(!library.moveToTrash(library.contents(base).first(),{},error,move),"Moved a regular folder");
    auto fake=entry;
    fake.path=sequence.filePath("Empty.celproj");
    check(sequence.mkdir("Empty.celproj") && !library.moveToTrash(fake,{},error,move),
          "Moved a directory disguised as a project");
#ifdef Q_OS_UNIX
    fake.path=sequence.filePath("Link.celproj");
    check(QFile::link(original,fake.path) && !library.moveToTrash(fake,{},error,move) &&
          library.renameProject(fake,"Moved",{},error).isEmpty(),"Followed a linked package");
#endif
    QLockFile lock(original+"/writer.lock");
    check(lock.tryLock() && !library.moveToTrash(entry,{},error,move) &&
          library.renameProject(entry,"Locked",{},error).isEmpty() && !moves,"Changed a busy project");
    lock.unlock();

    ProjectHome home(library,folders,nullptr);
    home.resize(1120,720);
    home.present("Opening",twin);
    QApplication::processEvents();
    auto *rows=home.findChild<QListWidget *>("homeEntries");
    auto send=[&](int key) {
        QKeyEvent press(QEvent::KeyPress,key,Qt::NoModifier);
        return QApplication::sendEvent(rows,&press);
    };
    check(rows && rows->count()>=2,"No recent projects in Home");
    bool opened=false;
    home.open=[&](const QString &){opened=true;};
    auto menuAt=[&](int row,bool grid,bool editable) {
        home.findChild<QPushButton *>(grid?"homeGrid":"homeList")->click();
        QApplication::processEvents();
        const auto tile=rows->visualItemRect(rows->item(row));
        const QPoint pos=grid?tile.bottomRight()-QPoint(40,65):QPoint(tile.right()-26,tile.center().y());
        QObject lifetime;
        bool inspected=false;
        QTimer::singleShot(0,&lifetime,[&] {
            auto *menu=qobject_cast<QMenu *>(QApplication::activePopupWidget());
            if (!menu) return;
            int actions=0;
            for (const auto *action:menu->actions()) {
                if ((action->text()=="Rename…" || action->text()=="Move to Trash…") &&
                    action->isEnabled()==editable) ++actions;
                if (action->text()=="Remove from Recent" && action->isEnabled()) ++actions;
            }
            inspected=actions==3;
            menu->close();
        });
        auto *viewport=rows->viewport();
        for (auto type:{QEvent::MouseButtonPress,QEvent::MouseButtonRelease}) {
            QMouseEvent event(type,pos,viewport->mapToGlobal(pos),Qt::LeftButton,
                              type==QEvent::MouseButtonPress?Qt::LeftButton:Qt::NoButton,Qt::NoModifier);
            QApplication::sendEvent(viewport,&event);
        }
        check(inspected && !opened,"Project menu opened the project or exposed unsafe controls");
    };
    menuAt(0,true,true);
    menuAt(1,false,false);
    rows->setCurrentRow(0);
    modal([&]{return send(Qt::Key_F2);},[](QDialog &dialog){
        auto *editor=qobject_cast<QInputDialog *>(&dialog);
        check(editor && editor->textValue()=="Opening","Missing current title");
        editor->setTextValue("  Shot 01.celproj  ");
        editor->accept();
    });
    const auto path=sequence.filePath("Shot 01.celproj");
    const auto renamed=load(path,error);
    const auto recent=library.recent();
    check(renamed && !QFileInfo::exists(original) && renamed->doc.name=="Shot 01" &&
          renamed->id==project.id && renamed->revision==project.revision &&
          QFileInfo::exists(path+"/previous.json") && matchesSavedManifest(twin,project.manifestHash) &&
          folders.root()==base,"Rename damaged the project, checkpoint, copy or root");
    check(recent.first().path==path && recent.first().name=="Shot 01" && recent[1].path==twin &&
          recent.first().thumbnail==entry.thumbnail && recent.first().modified==entry.modified &&
          recent.first().manifestHash==renamed->manifestHash && rows->currentItem() && rows->currentItem()->text()=="Shot 01",
          "Rename lost the preview, selection, order or recent identity");
    modal([&]{return send(Qt::Key_Delete);},[&](QDialog &dialog){
        auto *prompt=qobject_cast<QMessageBox *>(&dialog);
        check(prompt && prompt->defaultButton()==prompt->button(QMessageBox::Cancel) &&
              prompt->informativeText().contains(QDir::toNativeSeparators(path)),"Unsafe confirmation");
        prompt->reject();
    });
    check(matchesSavedManifest(path,renamed->manifestHash),"Cancel changed the project");
    check(!library.moveToTrash(recent.first(),{},error,[](const QString &){return false;}) &&
          library.recent().first().path==path && QFileInfo::exists(path),"Trash failure lost the project");
    auto changed=*renamed;
    changed.doc.background=Qt::cyan;
    check(save(path,changed,error) && !library.moveToTrash(recent.first(),{},error,move) && !moves,
          "Stale tile moved an externally changed project");
    const auto entries=library.contents(sequence.path());
    const auto found=std::find_if(entries.cbegin(),entries.cend(),[&](const auto &item){return item.path==path;});
    check(found!=entries.cend() && library.moveToTrash(*found,twin,error,move) && moves==1 &&
          !QFileInfo::exists(path) && matchesSavedManifest(trashPath,changed.manifestHash) &&
          library.recent().first().path==twin,"Trash lost data or removed the wrong recent");
    check(library.forget(twin,error) && library.recent().first().path!=twin &&
          matchesSavedManifest(twin,project.manifestHash),"Removing from Recent changed the file");
    const auto remaining=library.contents(sequence.path());
    const auto copy=std::find_if(remaining.cbegin(),remaining.cend(),[&](const auto &item){return item.path==twin;});
    check(copy!=remaining.cend(),"Missing external copy before rename");
    const auto lower=sequence.filePath("copy.celproj");
    if (!QFileInfo::exists(lower)) {
        check(sequence.mkdir("copy.celproj") && library.renameProject(*copy,"copy",{},error).isEmpty() &&
              matchesSavedManifest(twin,project.manifestHash) && sequence.rmdir("copy.celproj"),
              "Case-only rename replaced another directory");
    }
    const auto result=library.renameProject(*copy,"copy",{},error);
    check(result==lower,qPrintable("Folder-only case change failed. "+error));
    const auto renamedCopy=load(lower,error);
    const auto names=QDir(sequence.path()).entryList(QDir::Dirs);
    check(names.contains("copy.celproj") && !names.contains("Copy.celproj") &&
          renamedCopy && renamedCopy->doc.name=="copy" && renamedCopy->id==project.id,
          "Case-only rename lost the folder spelling or title");
}

void managedProjects(const QDir &root) {
    QSettings::setPath(QSettings::IniFormat,QSettings::UserScope,root.filePath("library-settings"));
    QString error;
    ProjectFolders folders;
    const auto base=root.filePath("Archive");
    check(root.mkdir("Archive") && folders.setRoot(base,error),"Cannot choose a project library");
    const auto top=folders.top();
    const auto episode=folders.createFolder(top,"Episode 1",error);
    const auto nested=folders.createFolder(episode,"Shots",error);
    const auto other=folders.createFolder(top,"Shots",error);
    check(!nested.isEmpty() && !other.isEmpty() && !QDir(base).exists("Episode 1") &&
          !QDir(base).exists("Shots"),"Virtual folders should exist only inside Pluto");

    ProjectLibrary library;
    auto project=posterProject("Untitled");
    const auto path=folders.createProject(nested,project,error);
    check(!path.isEmpty() && folders.managedPath(path) && folders.folderForProject(path)==nested &&
          matchesSavedManifest(path,project.manifestHash),"Managed package cannot be reopened");
    library.remember(path,project);
    const QDir data(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation));
    QSettings oldIndex(data.filePath("recent.ini"),QSettings::IniFormat);
    for (const auto &key:oldIndex.childGroups())
        check(oldIndex.value(key+"/path").toString()!=path,"Managed package leaked into the external history");
    auto entry=[&] {
        const auto items=ProjectLibrary{}.recent();
        for (const auto &item:items) if (item.path==path) return item;
        throw std::runtime_error("Managed project missing from Home");
    };
    const auto original=entry();
    check(original.folderId==nested && original.name=="Untitled" && original.fps==12 &&
          original.frames==3 && original.thumbnail.pixelColor(160,90)==Qt::blue,
          "Managed project lost its preview, timing or folder");

    QString destination;
    const auto draft=modal([&]{
        return newDocument(nullptr,top,{},nullptr,&destination,top,&folders);
    },[&](QDialog &dialog){
        auto *picker=dialog.findChild<QComboBox *>("projectDestination");
        auto *name=dialog.findChild<QLineEdit *>("projectName");
        check(picker && name && picker->currentData().toString()==top && picker->findData(nested)>=0 &&
              picker->findData(other)>=0,"Missing virtual destination");
        picker->setCurrentIndex(picker->findData(nested));
        check(destination==nested && name->text()==folders.suggestedName(nested,"Untitled") &&
              name->text()!="Untitled" && picker->currentText().contains("Episode 1") &&
              !picker->currentText().contains(base),"Destination or suggestion exposes the storage layout");
        name->setText("Moonrise");
        picker->setCurrentIndex(picker->findData(other));
        check(name->text()=="Moonrise" && !picker->currentText().contains("Episode 1"),
              "Folder change lost the title or confused two folders named Shots");
        button(dialog)->click();
    });
    check(draft && draft->name=="Moonrise" && destination==other,"New project ignored the selected virtual folder");

    QString name="Moonrise";
    auto saveCopy=[&]{return libraryDestination(nullptr,folders,destination,name,"Save as");};
    auto editCopy=[&](QDialog &dialog){
        auto *picker=dialog.findChild<QComboBox *>("projectDestination");
        auto *field=dialog.findChild<QLineEdit *>("projectName");
        check(picker && picker->currentData().toString()==other && field && field->findChild<QAction *>("penTextEntry"),
              "Save as lost its initial folder or pen input");
        picker->setCurrentIndex(picker->findData(nested));
        field->clear();
        check(!button(dialog)->isEnabled(),"Empty copy name accepted");
        field->setText("  Moonrise copy  ");
    };
    check(!modal(saveCopy,[&](QDialog &dialog){editCopy(dialog);dialog.reject();}) &&
          destination==other && name=="Moonrise","Cancelled Save as changed the destination");
    check(modal(saveCopy,[&](QDialog &dialog){editCopy(dialog);button(dialog)->click();}) &&
          destination==nested && name=="Moonrise copy","Save as did not return the chosen name and folder");

    modal([&]{projectInformation(nullptr,project,path,0,0,{});return true;},[&](QDialog &dialog){
        auto *location=dialog.findChild<QLineEdit *>("projectLocation");
        auto *pin=dialog.findChild<QPushButton *>("useHomeThumbnail");
        check(location && location->text()==folders.displayFolder(nested) && !location->text().contains(base) &&
              pin && pin->isEnabled(),"Project information did not resolve its virtual location");
        pin->click();
        dialog.reject();
    });
    check(save(path,project,error),"Managed save failed");
    library.remember(path,project);
    check(entry().thumbnail.pixelColor(160,90)==Qt::red,"Managed save replaced the custom cover");

    ProjectHome home(library,folders,nullptr);
    home.resize(1120,720);
    home.present({});
    QApplication::processEvents();
    auto *rows=home.findChild<QListWidget *>("homeEntries");
    check(rows,"Missing Home list");
    auto menu=[&](const QString &title,bool folder){
        const auto matches=rows->findItems(title,Qt::MatchExactly);
        check(matches.size()==1 && !matches.first()->toolTip().contains(base),"Home revealed a package path");
        rows->setCurrentItem(matches.first());
        QObject lifetime;
        bool move=false,remove=false;
        QTimer::singleShot(0,&lifetime,[&]{
            auto *popup=qobject_cast<QMenu *>(QApplication::activePopupWidget());
            if (!popup) return;
            for (const auto *action:popup->actions()) {
                if (!action->isEnabled()) continue;
                if (action->text()=="Move to folder…") move=true;
                if (action->text()==(folder?"Delete empty folder…":"Move to Trash…")) remove=true;
            }
            popup->close();
        });
        QKeyEvent press(QEvent::KeyPress,Qt::Key_Menu,Qt::NoModifier);
        QApplication::sendEvent(rows,&press);
        check(move && remove,"Missing managed move or delete action");
    };
    menu("Untitled",false);
    home.findChild<QPushButton *>("homeProjects")->click();
    menu("Episode 1",true);
    home.findChild<QPushButton *>("homeRecent")->click();
    const auto matches=rows->findItems("Untitled",Qt::MatchExactly);
    check(matches.size()==1,"Missing project to move");
    rows->setCurrentItem(matches.first());
    QObject lifetime;
    bool moved=false;
    QTimer::singleShot(0,&lifetime,[&]{
        auto *popup=qobject_cast<QMenu *>(QApplication::activePopupWidget());
        if (!popup) return;
        for (auto *action:popup->actions()) if (action->text()=="Move to folder…") {
            QTimer::singleShot(0,&lifetime,[&]{
                auto *d=qobject_cast<QDialog *>(QApplication::activeModalWidget());
                if (!d) return;
                auto *list=d->findChild<QListWidget *>("homeDestinations");
                auto *move=d->findChild<QPushButton *>("homeMove");
                if (list && move) for (int i=0;i<list->count();++i) {
                    if (list->item(i)->data(Qt::UserRole).toString()!=other) continue;
                    list->setCurrentRow(i);
                    moved=move->isEnabled();
                    if (moved) {move->click();return;}
                }
                d->reject();
            });
            popup->setActiveAction(action);
            QKeyEvent key(QEvent::KeyPress,Qt::Key_Return,Qt::NoModifier);
            QApplication::sendEvent(popup,&key);
            return;
        }
        popup->close();
    });
    QKeyEvent key(QEvent::KeyPress,Qt::Key_Menu,Qt::NoModifier);
    QApplication::sendEvent(rows,&key);
    check(moved && home.destination()==other && rows->count()==1 && rows->currentRow()==0,
          "Move dialog did not follow the project to its destination");
    home.hide();

    check(entry().folderId==other &&
          matchesSavedManifest(path,project.manifestHash),"Virtual move changed the package or lost Recent");
    check(library.renameProject(entry(),"Opening",{},error)==path,"Managed rename relocated the package");
    const auto renamed=load(path,error);
    const auto updated=entry();
    check(renamed && renamed->id==project.id && renamed->doc.name=="Opening" && updated.name=="Opening" &&
          updated.manifestHash==renamed->manifestHash && updated.thumbnail.pixelColor(160,90)==Qt::red,
          "Rename broke package identity, metadata or pinned cover");
    check(library.forget(path,error) && folders.recent(error).isEmpty() &&
          ProjectFolders{}.contents(other,error).size()==1 && matchesSavedManifest(path,renamed->manifestHash),
          "Removing from Recent removed the managed project");
    library.remember(path,*renamed);
    check(!library.moveToTrash(updated,{},error,[](const QString &){return false;}) &&
          folders.contents(other,error).size()==1 && entry().path==path,"Failed Trash lost the catalog entry");
    const auto trash=root.filePath("Managed Trash.celproj");
    check(library.moveToTrash(entry(),{},error,[&](const QString &source){
        return source==path && QDir().rename(source,trash);
    }) && folders.contents(other,error).isEmpty() && folders.recent(error).isEmpty() &&
          matchesSavedManifest(trash,renamed->manifestHash),"Trash did not move exactly one managed package");
}
void bulkImport(const QDir &root) {
    QSettings::setPath(QSettings::IniFormat,QSettings::UserScope,root.filePath("batch-settings"));
    ProjectFolders folders;
    QString error;
    const QDir source(root.filePath("Originals"));
    check(source.mkpath("Series/Day") && folders.setRoot(source.path(),error),"Batch library");
    const auto top=folders.top();
    auto original=posterProject("Pose");
    const auto hero=source.filePath("Series/Day/Pose.celproj");
    check(save(hero,original,error),"Original pose");
    const auto hash=original.manifestHash;
    ProjectLibrary library;
    library.remember(hero,original);
    check(library.setThumbnail(hero,original,0,error),"Custom source cover");
    auto nested=posterProject("Pose");
    check(save(hero+"/Child.celproj",nested,error),"Nested source");
    auto other=posterProject("Pose");
    check(save(source.filePath("Other/Pose.celproj"),other,error),"Another source with the same title");
    const auto copy=source.filePath("Series/Day/Copy.celproj");
    check(QDir().mkpath(copy) && QFile::copy(hero+"/manifest.json",copy+"/manifest.json") &&
        QDir().mkpath(copy+"/objects"),"Same-ID package");
    for (const auto &object:QDir(hero+"/objects").entryList(QDir::Files))
        check(QFile::copy(hero+"/objects/"+object,copy+"/objects/"+object),"Same-ID objects");
    auto existing=posterProject("Series");
    const auto existingPath=folders.createProject(top,existing,error);
    check(!existingPath.isEmpty(),"Existing project conflicting with a directory");
    check(source.mkpath("Reserved.celproj") && source.mkpath("broken/Bad.celproj") &&
          source.mkpath("locked/Busy.celproj"),"Bad fixtures");
    QFile marker(source.filePath("Reserved.celproj/.pluto-version"));
    check(marker.open(QIODevice::WriteOnly),"Marker");
    marker.close();
    QLockFile lock(source.filePath("locked/Busy.celproj/writer.lock"));
    check(lock.tryLock(),"Busy source");
#ifdef Q_OS_UNIX
    check(QFile::link(hero,source.filePath("Alias.celproj")),"Package alias");
    check(QFile::link(source.path(),source.filePath("Loop")),"Folder loop");
#endif
    check(scanProjects(source.path(),[]{return false;}).cancelled,"Scan cancellation failed");
    const auto plan=scanProjects(source.path());
    check(plan.problems.isEmpty() && plan.sources.size()==6,"Scanner descended into storage, aliases or a version");
    const auto partial=importProjects(folders,top,plan,[](int done,int,const QString &){return done<1;});
    check(partial.cancelled && partial.imported+partial.problems.size()==1,"Cancel left a partial package");
    auto result=importProjects(folders,top,plan);
    check(result.imported+partial.imported==4 && result.skipped==partial.imported &&
          result.problems.size()==2,"Bad projects blocked good imports, or a duplicate appeared");
    check(folders.contents(top,error).size()==3 && matchesSavedManifest(hero,hash) &&
          matchesSavedManifest(existingPath,existing.manifestHash),"Import changed originals or created empty folders");
    check(scanProjects(source.path()).sources.size()==6,"Rescan included the storage pool");
    const auto repeated=importProjects(folders,top,plan);
    check(repeated.skipped==4 && !repeated.imported && repeated.problems.size()==2,"Reimport duplicates");
    QString day,series;
    for (const auto &[id,path]:folders.destinations()) {
        if (path=="Projects / Series (folder) / Day") day=id;
        if (path=="Projects / Series (folder)") series=id;
    }
    const auto entries=folders.contents(day,error);
    check(!day.isEmpty() && entries.size()==3 && entries[0].folder &&
          folders.contents(entries[0].path,error).first().name=="Child","Subfolder hierarchy lost");
    const auto item=entries.last();
    const auto managed=load(item.path,error);
    check(managed && managed->id!=original.id && managed->doc.name=="Pose" &&
          item.thumbnail.pixelColor(160,90)==Qt::red && matchesSavedManifest(item.path,item.manifestHash),
          "Independent copy or custom thumbnail lost");
    for (const auto &entry:library.recent()) check(entry.path!=hero,"Unchanged external source duplicated in Recent");
    check(folders.moveItem(item,top,error) && folders.renameFolder(series,"Renamed",error),"Organize imports");
    check(importProjects(folders,top,plan).skipped==4 && folders.contents(top,error).size()==4,
          "Renamed folders or moved copies reimported");
    check(save(hero,original,error),"Save a newer source");
    const auto newer=importProjects(folders,top,plan);
    check(newer.imported==1 && newer.skipped==3 && matchesSavedManifest(item.path,item.manifestHash),
          "Changed original overwrote a library copy");

    // Exercise the actual asynchronous Home flow with a selected directory.
    const QDir incoming(root.filePath("Incoming"));
    auto fresh=posterProject("Fresh");
    check(save(incoming.filePath("Nested/Fresh.celproj"),fresh,error),"Home source");
    ProjectHome home(library,folders,nullptr);
    home.resize(1060,700);
    home.present({});
    home.findChild<QPushButton *>("homeProjects")->click();
    QApplication::processEvents();
    bool chose=false,confirmed=false,finished=false;
    QTimer driver;
    driver.setInterval(20);
    QObject::connect(&driver,&QTimer::timeout,&home,[&] {
        auto *active=QApplication::activeModalWidget();
        if (auto *file=qobject_cast<QFileDialog *>(active);file && !chose) {
            chose=true;
            file->setDirectory(incoming.absolutePath());
            static_cast<QDialog *>(file)->accept();
        } else if (auto *box=qobject_cast<QMessageBox *>(active)) {
            if (box->objectName()=="homeImportConfirm" && !confirmed) {
                auto *action=box->findChild<QPushButton *>("homeImportConfirmButton");
                if (!action) {box->reject();return;}
                confirmed=true;
                action->click();
            } else if (box->objectName()=="homeImportSummary") {
                finished=box->informativeText().contains("1 imported");
                box->accept();
            }
        }
    });
    driver.start();
    home.findChild<QPushButton *>("homeImportFolder")->click();
    driver.stop();
    check(chose && confirmed && finished && folders.contents(top,error).size()==6,
          "The Home folder import failed to refresh with the imported branch");
}

}

int main(int argc, char **argv) {
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QApplication::setAttribute(Qt::AA_DontUseNativeDialogs);
    QApplication app(argc, argv);
    QStandardPaths::setTestModeEnabled(true);
    app.setApplicationName("CelStudio-test-" + QUuid::createUuid().toString(QUuid::WithoutBraces));
    try {
        QTemporaryDir root;
        check(root.isValid(), "Cannot create temporary projects folder");
        QSettings::setPath(QSettings::IniFormat,QSettings::UserScope,root.filePath("settings"));
        QSettings::setPath(QSettings::IniFormat,QSettings::SystemScope,root.filePath("system-settings"));
        const QDir data(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation));
        check(!data.exists() && data.dirName() == app.applicationName(), "Test data folder is not isolated");
        const auto cleanup = qScopeGuard([&] { QDir(data).removeRecursively(); });
        // Simulate a rename with an isolated test profile. Both names
        // must resolve the same recovery folder and recent-project index.
        const auto profile=app.applicationName();
        app.setOrganizationName(profile);
        app.setApplicationName("Cel Studio");
        const QDir original(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation));
        check(!original.exists() && original.absolutePath().contains(profile+"/Cel Studio"),
              "Compatibility check must stay inside the test profile");
        const auto removeProfile=qScopeGuard([&]{QDir(original).removeRecursively();});
        const auto projectDir=root.filePath("Before.celproj");
        Project oldProject{Document::create(false,{120,90}),{},0};
        QString error;
        check(save(projectDir,oldProject,error),"Could not write earlier project");
        ProjectLibrary previous;
        previous.remember(projectDir,oldProject);
        check(previous.backup(oldProject.doc,error),"Could not save earlier recovery data");
        app.setApplicationName("Pluto");
        ProjectLibrary renamed;
        check(renamed.isBackup(original.filePath("Recovery/Example.celproj")),"Lost earlier recovery location");
        modal([&]{return renamed.choose(nullptr);},[&](QDialog &d){
            auto *list=d.findChild<QListWidget *>();
            check(list && list->count()==2 && list->item(0)->text().contains("Recovery copy"),
                  "Pluto lost a recent project or recovery copy");
            d.reject();
        });
        previous.clearBackup();
        app.setApplicationName(profile);
        app.setOrganizationName({});
        creation();
        canvasCreation();
        placement(QDir(root.path()));
        library(QDir(root.path()), data);
        interruptedAutosave(data);
        dashboard(QDir(root.path()), data);
        manageProjects(QDir(QFileInfo(root.path()).canonicalFilePath()));
        information(QDir(root.path()));
        const auto id=QUuid::createUuid().toString(QUuid::WithoutBraces);
        auto doc=Document::create(false,{80,64},12,"Snapshot",12);
        check(doc.addScene("Final scene",true),"Could not add version scene");
        doc.audio={{"Stereo",QByteArray::fromHex("ff001100").repeated(48),0,0,48,0,false,{},2}};
        check(ProjectLibrary::keepVersion(doc,id,0,2,error),"First version failed");
        doc.background=Qt::yellow;
        check(ProjectLibrary::keepVersion(doc,id,20,2,error) && ProjectLibrary::versions(id).size()==1,
              "Automatic versions ignored interval");
        QThread::msleep(3);
        check(ProjectLibrary::keepVersion(doc,id,0,2,error),"Second version failed");
        QThread::msleep(3);
        doc.background=Qt::red;
        check(ProjectLibrary::keepVersion(doc,id,0,2,error),"Third version failed");
        const auto versions=ProjectLibrary::versions(id);
        check(versions.size()==2,"Wrong retained version count");
        const auto details=ProjectLibrary::versionLabel(versions.first());
        check(details.contains("Final scene · 2/2") && details.contains("12 frames at 12 fps"),
              "Version missing its active scene or timing");
        const auto latest=load(versions.first(),error);
        const auto older=load(versions.last(),error);
        check(latest && latest->doc.sceneCount()==2 && latest->doc.audio==doc.audio,
              "Version lost scenes or stereo audio");
        check(latest && older && latest->doc.background==Qt::red && older->doc.background==Qt::yellow,
              "Version recovery lost order or content");
        check(!ProjectLibrary::keepVersion(doc,"../invalid",0,2,error),"Invalid version identity");
        managedProjects(QDir(QFileInfo(root.path()).canonicalFilePath()));
        bulkImport(QDir(QFileInfo(root.path()).canonicalFilePath()));
        std::cout << "Project library, recovery and placement checks passed.\n";
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
