#include "dialogs.h"
#include "canvas_size.h"
#include "projects.h"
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
    auto open = [] { return newDocument(nullptr); };
    check(!modal(open, [](QDialog &dialog) { dialog.reject(); }), "Cancel created a project");
    const auto defaults = modal(open, [](QDialog &dialog) { button(dialog)->click(); });
    check(defaults && defaults->size == QSize(1920, 1080) && defaults->fps == 12 &&
          !defaults->background.isValid(), "Incorrect default project");

    const auto custom = modal(open, [](QDialog &dialog) {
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
    check(custom && custom->valid() && custom->name == "Portrait study" &&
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
        std::cout << "Project library, recovery and placement checks passed.\n";
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
