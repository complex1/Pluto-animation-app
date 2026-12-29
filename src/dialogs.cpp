#include "media_image.h"
#include "dialogs.h"
#include "project_folders.h"
#include "projects.h"
#include "canvas_size.h"
#include "expand_canvas.h"
#include "pen_value.h"
#include "pen_text.h"
#include <QtWidgets>

namespace cel {
namespace {
QSpinBox *spinBox(int minimum, int maximum, int value) {
    auto *box = new QSpinBox;
    box->setRange(minimum, maximum);
    box->setValue(value);
    box->setKeyboardTracking(false);
    box->setMinimumHeight(38);
    penValue(box,minimum>=0 && maximum>1024);
    return box;
}

QString suggestedProject(const QString &folder) {
    QString name="Untitled";
    if (folder.isEmpty()) return name;
    const QDir dir(folder);
    for (int n=2;dir.exists(name+".celproj");++n) name="Untitled "+QString::number(n);
    return name;
}

// Only offer previous destinations still inside the current project root.
// Do not follow a replaced folder link or descend into a project package.
bool reusableFolder(const QString &root,const QString &path) {
    if (root.isEmpty() || !QDir::isAbsolutePath(path) || path==root) return false;
    const auto relative=QDir(root).relativeFilePath(path);
    if (QDir::isAbsolutePath(relative)) return false;
    QDir dir(root);
    for (const auto &part:relative.split('/')) {
        if (part.isEmpty() || part=="." || part==".." || part.endsWith(".celproj",Qt::CaseInsensitive)) return false;
        const QFileInfo info(dir,part);
        if (info.isSymLink() || info.isJunction() || !info.isDir() || !info.isReadable()) return false;
        dir=QDir(info.absoluteFilePath());
    }
    return QFileInfo(dir.absolutePath()).isWritable();
}

QDialogButtonBox *buttons(QDialog &dialog, QFormLayout *form, const QString &label) {
    auto *controls = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    controls->button(QDialogButtonBox::Ok)->setText(label);
    QObject::connect(controls, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    QObject::connect(controls, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    form->addRow(controls);
    return controls;
}

QLineEdit *projectNameField(const QString &value) {
    auto *name=new QLineEdit(value);
    name->setObjectName("projectName");
    name->setAccessibleName("Project name");
    name->setMaxLength(120);
    name->setMinimumHeight(38);
    penText(name);
    name->selectAll();
    return name;
}

// Folder IDs are opaque. Keep them in item data, including when two
// destinations have the same last component.
QComboBox *libraryFolders(const ProjectFolders &library,const QString &folder) {
    auto *picker=new QComboBox;
    picker->setObjectName("projectDestination");
    picker->setAccessibleName("Save in");
    picker->setMinimumHeight(38);
    picker->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    picker->setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Fixed);
    picker->setPlaceholderText("Choose a folder");
    for (const auto &[token,label]:library.destinations()) {
        picker->addItem(label,token);
        picker->setItemData(picker->count()-1,label,Qt::ToolTipRole);
    }
    // A folder removed while Home was open must not silently become Projects.
    picker->setCurrentIndex(picker->findData(folder));
    picker->setToolTip(picker->currentText());
    QObject::connect(picker,&QComboBox::currentTextChanged,picker,&QWidget::setToolTip);
    return picker;
}

QPushButton *colorButton(QWidget *parent, QColor color) {
    auto *button = new QPushButton;
    auto apply = [button](QColor value) {
        button->setProperty("value", value);
        button->setText(value.name().toUpper());
        QPixmap tile(16, 16);
        tile.fill(value);
        button->setIcon(QIcon(tile));
    };
    apply(color);
    QObject::connect(button, &QPushButton::clicked, parent, [=] {
        auto value = QColorDialog::getColor(button->property("value").value<QColor>(), parent);
        if (value.isValid()) apply(value);
    });
    return button;
}

// The integer field is authoritative. Convert seconds once on commit,
// then show the duration at the nearest whole frame.
QSpinBox *durationFields(QDialog &dialog,QFormLayout *form,int frames,int fps,QSpinBox *rate=nullptr) {
    auto *count=spinBox(1,MaxFrames,frames);
    count->setAccessibleName("Scene length");
    count->setSuffix(" frames");
    auto *seconds=new QDoubleSpinBox;
    seconds->setAccessibleName("Duration in seconds");
    seconds->setDecimals(3);
    seconds->setSuffix(" s");
    seconds->setKeyboardTracking(false);
    seconds->setMinimumHeight(38);
    seconds->setObjectName("projectSeconds");
    penValue(seconds);
    auto *fields=new QHBoxLayout;
    fields->addWidget(count,1);
    fields->addWidget(seconds,1);
    form->addRow("Duration",fields);
    auto update=[=] {
        const double hz=rate ? rate->value() : fps;
        const QSignalBlocker guard(seconds);
        seconds->setRange(1./hz,MaxFrames/hz);
        seconds->setValue(count->value()/hz);
    };
    QObject::connect(count,&QSpinBox::valueChanged,&dialog,update);
    if (rate) QObject::connect(rate,&QSpinBox::valueChanged,&dialog,update);
    QObject::connect(seconds,&QDoubleSpinBox::valueChanged,&dialog,[=](double value){
        count->setValue(qRound(value*(rate ? rate->value() : fps)));
        update();
    });
    update();
    return count;
}
}

bool libraryDestination(QWidget *parent,const ProjectFolders &library,QString &folder,
                        QString &name,const QString &title) {
    QDialog dialog(parent);
    dialog.setObjectName("libraryDestination");
    dialog.setWindowTitle(title);
    dialog.setMinimumWidth(400);
    auto *form=new QFormLayout(&dialog);
    auto *field=projectNameField(name);
    auto *picker=libraryFolders(library,folder);
    form->addRow("Name",field);
    form->addRow("Save in",picker);
    auto *controls=buttons(dialog,form,"Save");
    const auto validate=[=] {
        controls->button(QDialogButtonBox::Ok)->setEnabled(
            picker->currentIndex()>=0 && !field->text().trimmed().isEmpty());
    };
    QObject::connect(field,&QLineEdit::textChanged,&dialog,validate);
    QObject::connect(picker,&QComboBox::currentIndexChanged,&dialog,validate);
    validate();
    while (dialog.exec()==QDialog::Accepted) {
        const auto token=picker->currentData().toString();
        const auto proposed=field->text().trimmed();
        const auto error=library.projectNameError(token,proposed);
        if (error.isEmpty()) {
            folder=token;
            name=proposed;
            return true;
        }
        QMessageBox::warning(parent,title,error);
        field->setFocus();
        field->selectAll();
    }
    return false;
}

std::optional<Document> newDocument(QWidget *parent,const QString &folder,
                                    const std::function<QString(const QString &)> &nameError,bool *startWithKeys,
                                    QString *selectedFolder,const QString &root,const ProjectFolders *library) {
    QDialog dialog(parent);
    dialog.setWindowTitle("New project");
    dialog.setMinimumWidth(430);
    auto *form = new QFormLayout(&dialog);
    QSettings prefs(QSettings::IniFormat,QSettings::UserScope,"Pluto","workspace");
    const bool remember=parent && !QCoreApplication::arguments().contains("--self-test");
    const auto folderKey=QStringLiteral("projects/recentFolders");
    QStringList destinations=remember && !library ? prefs.value(folderKey).toStringList().mid(0,8) : QStringList{};
    auto *name=projectNameField(library?library->suggestedName(folder,"Untitled"):suggestedProject(folder));
    QComboBox *picker=nullptr;
    if (library) {
        picker=libraryFolders(*library,folder);
        if (selectedFolder) {
            *selectedFolder=picker->currentData().toString();
            QObject::connect(picker,&QComboBox::currentIndexChanged,&dialog,[=,suggestion=name->text()]() mutable {
                *selectedFolder=picker->currentData().toString();
                if (!name->isModified() && name->text()==suggestion) {
                    suggestion=library->suggestedName(*selectedFolder,"Untitled");
                    name->setText(suggestion);
                    name->selectAll();
                }
            });
        } else picker->setEnabled(false);
        form->addRow("Save in",picker);
    } else if (!folder.isEmpty()) {
        auto *destination=new QPushButton;
        destination->setObjectName("projectDestination");
        destination->setAutoDefault(false);
        const auto display=[=](const QString &path) {
            const auto relative=root.isEmpty()?path:QDir(root).relativeFilePath(path);
            const auto label=root.isEmpty()?relative:relative=="." ? QString("Projects") :
                "Projects › "+QString(relative).replace("/"," › ");
            destination->setText(destination->fontMetrics().elidedText(label,Qt::ElideMiddle,258).replace("&","&&"));
            destination->setToolTip(QDir::toNativeSeparators(path));
            destination->setAccessibleName("Save in "+path);
        };
        display(folder);
        if (selectedFolder && !root.isEmpty()) {
            *selectedFolder=folder;
            auto *menu=new QMenu(destination);
            destination->setMenu(menu);
            QObject::connect(menu,&QMenu::aboutToShow,&dialog,[=] {
                menu->clear();
                const auto add=[=](QString path,QString title) {
                    auto *action=menu->addAction(title.replace("&","&&"));
                    action->setData(path);
                    action->setEnabled(path!=*selectedFolder);
                    QObject::connect(action,&QAction::triggered,destination,[=]{
                        if (path!=root && !reusableFolder(root,path)) return;
                        if (!name->isModified() && name->text()==suggestedProject(*selectedFolder)) {
                            name->setText(suggestedProject(path));
                            name->selectAll();
                        }
                        *selectedFolder=path;
                        display(path);
                    });
                };
                add(root,"Projects");
                bool first=true;
                for (const auto &path:destinations) {
                    if (path==*selectedFolder || !reusableFolder(root,path)) continue;
                    if (first) {menu->addSection("Recent folders");first=false;}
                    add(path,QDir(root).relativeFilePath(path));
                }
                if (!first) menu->addSeparator();
                QString parent=root;
                const auto trail=QDir(root).relativeFilePath(*selectedFolder);
                if (trail!=".") for (const auto &part:trail.split('/')) {
                    parent=QDir(parent).filePath(part);
                    add(parent,"› "+part);
                }
                menu->addSeparator();
                const QDir current(*selectedFolder);
                for (const auto &child:current.entryInfoList(QDir::Dirs|QDir::NoDotAndDotDot|QDir::NoSymLinks,QDir::Name))
                    if (!child.isJunction() && !child.fileName().endsWith(".celproj",Qt::CaseInsensitive))
                        add(child.absoluteFilePath(),"↳ "+child.fileName());
            });
        } else destination->setEnabled(false);
        form->addRow("Save in",destination);
    }
    form->addRow("Name", name);
    auto *preset = new QComboBox;
    preset->setObjectName("projectPreset");
    preset->addItem("HD landscape", QSize(1920, 1080));
    preset->addItem("HD portrait", QSize(1080, 1920));
    preset->addItem("Square", QSize(1080, 1080));
    preset->addItem("720p", QSize(1280, 720));
    preset->addItem("Ultra HD", QSize(3840, 2160));
    preset->addItem("Custom");
    form->addRow("Camera frame", preset);
    auto *width = spinBox(1, MaxDimension, Width);
    auto *height = spinBox(1, MaxDimension, Height);
    auto *fps = spinBox(1, MaxFps, Rate);
    width->setObjectName("projectWidth");
    height->setObjectName("projectHeight");
    width->setAccessibleName("Camera width");
    height->setAccessibleName("Camera height");
    fps->setAccessibleName("Frame rate");
    fps->setObjectName("projectFps");
    for (auto *box : {width, height}) {
        box->setSuffix(" px");
        QObject::connect(box, &QSpinBox::valueChanged, &dialog, [preset] {
            preset->setCurrentIndex(preset->count() - 1);
        });
    }
    QObject::connect(preset, &QComboBox::currentIndexChanged, &dialog, [=] {
        const auto size = preset->currentData().toSize();
        if (!size.isValid()) return;
        QSignalBlocker w(width), h(height);
        width->setValue(size.width());
        height->setValue(size.height());
    });
    form->addRow("Width", width);
    form->addRow("Height", height);
    form->addRow("Frame rate", fps);
    auto *length = durationFields(dialog,form,Frames,Rate,fps);
    length->setObjectName("projectLength");
    auto *opaque = new QCheckBox("Solid background");
    auto *color = colorButton(&dialog, Qt::white);
    color->setEnabled(false);
    QObject::connect(opaque, &QCheckBox::toggled, color, &QPushButton::setEnabled);
    form->addRow(opaque, color);
    auto *extend=new QCheckBox("Start with a larger drawing canvas");
    extend->setObjectName("startExpanded");
    form->addRow(extend);
    auto *workflow=new QComboBox;
    workflow->setObjectName("projectWorkflow");
    workflow->addItems({"Traditional · Drawings","Keyframing · Motion"});
    workflow->setToolTip("Traditional starts in drawing mode. Keyframing opens Motion with Auto key enabled.");
    form->addRow("Workflow",workflow);
    const auto recentKey=QStringLiteral("projects/recentSetups");
    auto *recent=new QComboBox;
    recent->setObjectName("recentSetups");
    recent->addItem("Choose a recent setup…");
    QVariantList history;
    if (remember) {
        const auto setups=prefs.value(recentKey).toList();
        for (const auto &entry:setups) {
            const auto item=entry.toMap();
            const auto size=item["size"].toSize();
            const int rate=item["fps"].toInt(),frames=item["frames"].toInt();
            if (!Document::supports(size,rate) || frames<1 || frames>MaxFrames) continue;
            recent->addItem(QString("%1 × %2 · %3 fps · %4 f · %5").arg(size.width()).arg(size.height())
                .arg(rate).arg(frames).arg(item["keys"].toBool()?"Keys":"Draw"),item);
            history.append(item);
            if (history.size()==8) break;
        }
    }
    if (recent->count()>1) form->insertRow(1,"Reuse",recent);
    else {recent->setParent(&dialog);recent->hide();}
    auto *summary=new QLabel;
    summary->setObjectName("projectSummary");
    summary->setAlignment(Qt::AlignRight);
    form->addRow(summary);
    auto *controls = buttons(dialog, form, "Create");
    auto validate = [=] {
        summary->setText(QString("%1 frames at %2 fps · %3 seconds").arg(length->value()).arg(fps->value())
                         .arg(double(length->value())/fps->value(),0,'g',7));
        const bool valid = (!picker || picker->currentIndex()>=0) && !name->text().trimmed().isEmpty() &&
            Document::supports({width->value(), height->value()}, fps->value());
        controls->button(QDialogButtonBox::Ok)->setEnabled(valid);
    };
    QMargins restored;
    QObject::connect(recent,&QComboBox::activated,&dialog,[=,&restored](int i){
        if (i<1) return;
        const auto data=recent->itemData(i).toMap();
        const auto size=data["size"].toSize();
        width->setValue(size.width());
        height->setValue(size.height());
        fps->setValue(data["fps"].toInt());
        length->setValue(data["frames"].toInt());
        workflow->setCurrentIndex(int(data["keys"].toBool()));
        const auto ink=data["background"].value<QColor>();
        opaque->setChecked(ink.isValid());
        if (ink.isValid()) {
            color->setProperty("value",ink);
            color->setText(ink.name().toUpper());
            QPixmap tile(16,16);tile.fill(ink);color->setIcon(QIcon(tile));
        }
        const auto edges=data["margins"].toList();
        restored=QMargins(edges.value(0).toInt(),edges.value(1).toInt(),edges.value(2).toInt(),edges.value(3).toInt());
        extend->setChecked(data["expanded"].toBool());
        recent->setCurrentIndex(0);
        validate();
    });
    QObject::connect(name, &QLineEdit::textChanged, &dialog, validate);
    if (picker) QObject::connect(picker,&QComboBox::currentIndexChanged,&dialog,validate);
    QObject::connect(width,&QSpinBox::valueChanged,&dialog,validate);
    QObject::connect(height,&QSpinBox::valueChanged,&dialog,validate);
    QObject::connect(preset,&QComboBox::currentIndexChanged,&dialog,validate);
    QObject::connect(fps, &QSpinBox::valueChanged, &dialog, validate);
    QObject::connect(length,&QSpinBox::valueChanged,&dialog,validate);
    validate();
    while (dialog.exec()==QDialog::Accepted) {
        if (nameError || library) {
            const auto error=nameError ? nameError(name->text()) :
                library->projectNameError(picker->currentData().toString(),name->text());
            if (!error.isEmpty()) {
                QMessageBox::warning(parent,"New project",error);
                name->setFocus();
                name->selectAll();
                continue;
            }
        }
        auto doc=Document::create(false,{width->value(),height->value()},fps->value(),name->text(),length->value());
        if (opaque->isChecked()) doc.background=color->property("value").value<QColor>();
        if (extend->isChecked()) {
            const auto extra=chooseCanvasExtension(parent,doc,0,false,restored);
            if (!extra) continue;
            QString error;
            if (!expandCanvas(doc,*extra,error)) {
                QMessageBox::warning(parent,"Extend canvas",error);
                continue;
            }
        }
        const bool keys=workflow->currentIndex()==1;
        if (startWithKeys) *startWithKeys=keys;
        if (remember) {
            const auto frame=doc.aperture();
            const QVariantList edges{frame.left(),frame.top(),doc.size.width()-frame.right()-1,doc.size.height()-frame.bottom()-1};
            const QVariantMap entry{{"margins",edges},{"size",doc.outputSize()},{"fps",doc.fps},{"frames",doc.length},
                {"background",doc.background},{"keys",keys},{"expanded",doc.expanded()}};
            history.removeAll(entry);
            history.prepend(entry);
            prefs.setValue(recentKey,history.mid(0,8));
            if (!library && selectedFolder && reusableFolder(root,*selectedFolder)) {
                destinations.removeAll(*selectedFolder);
                destinations.prepend(*selectedFolder);
                prefs.setValue(folderKey,destinations.mid(0,8));
            }
        }
        return doc;
    }
    return {};
}

namespace {
struct ProjectStorage {
    qint64 images=0,audio=0,metadata=0;
    bool available=false;
    qint64 total() const { return images+audio+metadata; }
};

// Only inspect files managed by the project writer. Older objects may be
// referenced by previous.json. None of these are disposable preview files.
ProjectStorage measureProject(const QString &path) {
    ProjectStorage result;
    if (path.isEmpty()) return result;
    QFileInfo root(path);
    if (!root.isDir() || root.isSymLink() || root.isJunction()) return result;
    const QDir dir(path);
    for (const auto name:{"manifest.json","previous.json"}) {
        const QFileInfo info(dir,name);
        if (info.isFile() && !info.isSymLink()) result.metadata+=info.size();
    }
    const QFileInfo objects(dir,"objects");
    if (!objects.isDir() || !objects.isReadable() || objects.isSymLink() || objects.isJunction()) return result;
    const auto files=QDir(objects.filePath()).entryInfoList({"*.png","*.jpg","*.pcm"},QDir::Files|QDir::NoSymLinks,QDir::Unsorted);
    for (const auto &file:files) {
        if (file.suffix()=="pcm") result.audio+=file.size();
        else result.images+=file.size();
    }
    result.available=result.metadata>0;
    return result;
}
}

void projectInformation(QWidget *parent,const Project &project,const QString &path,int frame,
                        qint64 cacheBytes,const std::function<void()> &releaseCache) {
    const auto &doc=project.doc;
    QDialog dialog(parent);
    dialog.setObjectName("projectInformation");
    dialog.setWindowTitle("Project information");
    auto *layout=new QVBoxLayout(&dialog);
    layout->setSpacing(14);
    const auto text=[](const QString &value) {
        auto *label=new QLabel(value);
        label->setTextFormat(Qt::PlainText);
        label->setTextInteractionFlags(Qt::TextSelectableByMouse);
        return label;
    };
    auto *title=text(doc.name);
    title->setObjectName("heading");
    title->setMaximumWidth(730);
    layout->addWidget(title);
    auto *body=new QHBoxLayout;
    body->setSpacing(22);
    layout->addLayout(body);
    auto *poster=new QVBoxLayout;
    body->addLayout(poster);
    auto *image=new QLabel;
    image->setFixedSize(320,180);
    image->setPixmap(QPixmap::fromImage(ProjectLibrary::preview(doc,frame)));
    poster->addWidget(image);
    auto *pin=new QPushButton(QString("Use frame %1 as Home thumbnail").arg(frame+1));
    auto *automatic=new QPushButton("Restore automatic thumbnail");
    pin->setObjectName("useHomeThumbnail");
    automatic->setObjectName("resetHomeThumbnail");
    poster->addWidget(pin);
    poster->addWidget(automatic);
    auto *note=text({});
    note->setFixedWidth(320);
    note->setWordWrap(true);
    poster->addWidget(note);
    poster->addStretch();
    const bool saved=!path.isEmpty() && !project.id.isEmpty() && !project.recovered;
    pin->setEnabled(saved);
    automatic->setEnabled(saved);
    note->setText(saved?"A snapshot for Recent and Projects.":"Save the project first to set a thumbnail.");
    auto setPoster=[&](int selected) {
        QString error;
        if (ProjectLibrary::setThumbnail(path,project,selected,error))
            note->setText(selected<0?"Automatic Home thumbnail restored.":"Home thumbnail updated.");
        else note->setText(error);
    };
    QObject::connect(pin,&QPushButton::clicked,&dialog,[&]{setPoster(frame);});
    QObject::connect(automatic,&QPushButton::clicked,&dialog,[&]{setPoster(-1);});

    auto *form=new QFormLayout;
    form->setVerticalSpacing(9);
    body->addLayout(form);
    const auto row=[&](const QString &key,const QString &value) {
        auto *label=text(value);
        label->setMaximumWidth(330);
        label->setToolTip(value);
        form->addRow(key,label);
    };
    const auto size=[](QSize s){return QString("%1 × %2 px").arg(s.width()).arg(s.height());};
    const auto bytes=[](qint64 n){return QLocale().formattedDataSize(n);};
    const auto timing=[&](int length) {
        return QString("%1 frames  ·  %2 s").arg(length).arg(double(length)/doc.fps,0,'f',2);
    };
    int totalFrames=0,drawings=0,clips=0,images=0,movies=0;
    for (int i=0;i<doc.sceneCount();++i) {
        totalFrames+=doc.sceneAt(i).length;
        clips+=doc.sceneAt(i).audio.size();
    }
    for (const auto &layer:doc.layers) drawings+=layer.drawings.size();
    for (const auto &asset:doc.symbols) {images+=asset.image;movies+=asset.video;}
    row("Scene",QString("%1 of %2  ·  %3").arg(doc.activeScene+1).arg(doc.sceneCount()).arg(doc.sceneName));
    row("Playhead",QString("%1 / %2  ·  %3 fps").arg(frame+1).arg(doc.length).arg(doc.fps));
    row("This scene",timing(doc.length));
    row("All scenes",timing(totalFrames));
    row("Stage",size(doc.size));
    row("Camera",size(doc.outputSize()));
    row("Timeline",QString("%1 rows  ·  %2 drawings").arg(doc.layers.size()).arg(drawings));
    row("Library",QString("%1 symbols  ·  %2 images  ·  %3 videos").arg(doc.symbols.size()-images-movies).arg(images).arg(movies));
    row("Sound",QString("%1 scene clips  ·  %2 assets").arg(clips).arg(doc.audioAssets.size()));
    row("References",QString("%1 boards").arg(doc.references.boards.size()));
    const auto storage=measureProject(path);
    row("Saved data",storage.available?bytes(storage.total()):path.isEmpty()?"Unsaved":"Unavailable");
    if (storage.available) {
        row("Images and video",bytes(storage.images));
        row("Audio files",bytes(storage.audio));
        row("Manifests",bytes(storage.metadata));
    }
    auto *cache=new QHBoxLayout;
    auto *meter=text(bytes(cacheBytes));
    auto *clear=new QPushButton("Clear previews");
    clear->setObjectName("clearProjectPreviews");
    clear->setEnabled(cacheBytes>0 && bool(releaseCache));
    clear->setToolTip("Releases temporary canvas previews from memory. Artwork, Undo, saved files and recovery copies stay intact.");
    cache->addWidget(meter);cache->addWidget(clear);
    form->addRow("Preview RAM",cache);
    QObject::connect(clear,&QPushButton::clicked,&dialog,[&]{
        releaseCache();
        meter->setText(bytes(0));
        clear->setEnabled(false);
    });
    if (!path.isEmpty()) {
        const ProjectFolders library;
        const auto folder=library.folderForProject(path);
        const auto label=!folder.isEmpty()?library.displayFolder(folder):
            ProjectFolders::inStorage(path)?QString("Pluto library"):QDir::toNativeSeparators(path);
        auto *location=new QLineEdit(label);
        location->setObjectName("projectLocation");
        location->setAccessibleName("Project folder");
        location->setReadOnly(true);
        location->setToolTip("Saved data includes project manifests and embedded media on disk. Backups and versions stored separately are excluded.");
        layout->addWidget(location);
    }
    auto *done=new QDialogButtonBox(QDialogButtonBox::Close);
    QObject::connect(done,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
    layout->addWidget(done);
    dialog.exec();
}

QImage placeImage(QWidget *parent, const QString &file, QSize size) {
    QString issue;
    QImage source=mediaImage(file,issue).value(0).image;
    if (source.isNull()) {QMessageBox::warning(parent,"Import image",issue);return {};}
    // Convert before placement. Painting onto a fresh image drops the input profile.
    if (source.colorSpace().isValid()) source.convertToColorSpace(QColorSpace::SRgb);
    else source.setColorSpace(QColorSpace::SRgb);
    QDialog dialog(parent);
    dialog.setWindowTitle("Place background");
    auto *form = new QFormLayout(&dialog);
    auto *preview = new QLabel;
    preview->setAlignment(Qt::AlignCenter);
    preview->setMinimumWidth(350);
    form->addRow(preview);
    auto *fit = new QComboBox;
    fit->addItems({"Fit inside canvas", "Fill canvas", "Original size"});
    auto *x = spinBox(-size.width(), size.width(), 0);
    auto *y = spinBox(-size.height(), size.height(), 0);
    x->setAccessibleName("X offset");
    y->setAccessibleName("Y offset");
    form->addRow("Scale", fit);
    form->addRow("X offset", x);
    form->addRow("Y offset", y);
    const auto target = [=] {
        QSize scaled = source.size();
        if (fit->currentIndex() < 2)
            scaled.scale(size, fit->currentIndex() ? Qt::KeepAspectRatioByExpanding : Qt::KeepAspectRatio);
        QRect rect({}, scaled);
        rect.moveCenter(QRect({}, size).center() + QPoint(x->value(), y->value()));
        return rect;
    };
    auto *controls = buttons(dialog, form, "Import");
    auto update = [=] {
        const QSize thumb = size.scaled(380, 240, Qt::KeepAspectRatio).expandedTo({1, 1});
        QPixmap pix(thumb);
        pix.fill(Qt::white);
        QPainter p(&pix);
        p.setRenderHint(QPainter::SmoothPixmapTransform);
        p.scale(double(thumb.width()) / size.width(), double(thumb.height()) / size.height());
        p.drawImage(target(), source);
        p.end();
        preview->setPixmap(pix);
        controls->button(QDialogButtonBox::Ok)->setEnabled(target().intersects(QRect({}, size)));
    };
    QObject::connect(fit, &QComboBox::currentIndexChanged, &dialog, update);
    QObject::connect(x, &QSpinBox::valueChanged, &dialog, update);
    QObject::connect(y, &QSpinBox::valueChanged, &dialog, update);
    update();
    if (dialog.exec() != QDialog::Accepted) return {};
    QImage image(size, QImage::Format_ARGB32_Premultiplied);
    image.setColorSpace(QColorSpace::SRgb);
    image.fill(Qt::transparent);
    QPainter p(&image);
    p.setRenderHint(QPainter::SmoothPixmapTransform);
    p.drawImage(target(), source);
    p.end();
    return image;
}
}
