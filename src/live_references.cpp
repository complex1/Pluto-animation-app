#include "pen_text.h"
#include "pen_value.h"
#include "live_references.h"
#include "ui_theme.h"
#include "canvas.h"
#include "reference_overlay.h"
#include "workspace_icons.h"
#include <QApplication>
#include <QClipboard>
#include <QColorSpace>
#include <QKeyEvent>
#include <QMenu>
#include <QComboBox>
#include <QDropEvent>
#include <QFileDialog>
#include <QImageReader>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMimeData>
#include <QScrollArea>
#include <QSignalBlocker>
#include <QScopedValueRollback>
#include <QSlider>
#include <QSpinBox>
#include <QStackedWidget>
#include <QVBoxLayout>
#include <algorithm>

namespace cel {
namespace {
QStringList localImages(const QMimeData *mime) {
    QStringList paths;
    for (const auto &url:mime->urls()) {
        if (!url.isLocalFile()) return {};
        paths.append(url.toLocalFile());
    }
    return paths;
}

QHBoxLayout *row(QVBoxLayout *column) {
    auto *bar=new QHBoxLayout;
    bar->setSpacing(4);
    column->addLayout(bar);
    return bar;
}

QPointF defaultPosition(int index) {
    // Start along the two sides, keeping the middle clear for drawing.
    return {index%2 ? .84 : .16, .22+.28*((index/2)%3)+.018*(index/6)};
}
}

LiveReferences::LiveReferences(Session &session,Canvas &stage)
    :s(session),canvas(stage),overlay(new ReferenceOverlay(&canvas)) {
    setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Preferred);
    setAcceptDrops(true);
    installEventFilter(this);
    canvas.installEventFilter(this);
    setObjectName("referenceBoards");
    auto *root=new QVBoxLayout(this);
    root->setContentsMargins(8,6,8,6);
    root->setSpacing(6);
    auto button=[this](QHBoxLayout *bar,QString id,Glyph icon,QString tip,auto action,bool check=false){
        auto *b=new QPushButton;
        b->setObjectName("ref"+id);
        iconButton(b,icon,tip,27);
        b->setCheckable(check);
        bar->addWidget(b);
        connect(b,&QPushButton::clicked,this,action);
        return b;
    };

    auto *header=row(root);
    auto *label=new QLabel("References");
    label->setStyleSheet("font-size:15px;font-weight:600;");
    header->addWidget(label,1);
    master=button(header,"Visible",Glyph::Eye,"Show or hide floating images  ·  Shift+Z",
                  [this]{toggleVisibility();});
    auto *done=button(header,"Close",Glyph::Check,"Keep images on canvas and close  ·  Shift+I",
                      [this]{closeRequested();});
    done->setIcon(workspaceIcon(Glyph::Check,QColor(ui::accent)));

    auto *choose=row(root);
    title=new QStackedWidget;
    boards=new QComboBox;
    boards->setObjectName("referenceBoardList");
    boards->setAccessibleName("Active board");
    boards->setPlaceholderText("Choose a board");
    boards->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    boards->setFocusPolicy(Qt::NoFocus);
    boardName=new QLineEdit;
    penText(boardName);
    boardName->setMaxLength(80);
    boardName->setAccessibleName("Board name");
    boardName->setObjectName("refBoardName");
    title->addWidget(boards);
    title->addWidget(boardName);
    title->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Fixed);
    choose->addWidget(title,1);
    connect(boards,&QComboBox::activated,this,[this](int i){
        auto next=data();
        if (i<0 || i>=next.boards.size() || i==next.active) return;
        next.active=i;
        apply(std::move(next),0);
    });
    auto renameBoard=[this]{
        boardName->setText(boards->currentText());
        title->setCurrentWidget(boardName);
        boardName->setFocus();
        boardName->selectAll();
    };
    connect(boardName,&QLineEdit::editingFinished,this,[this]{
        if (title->currentWidget()!=boardName) return;
        title->setCurrentWidget(boards);
        auto next=data();
        const QString name=boardName->text().trimmed();
        if (!next.boards.isEmpty() && !name.isEmpty()) {
            next.boards[next.active].name=name;
            apply(std::move(next),selected);
        }
    });
    rename=button(choose,"Rename",Glyph::Edit,"Rename board",renameBoard);
    add=button(choose,"New",Glyph::Plus,"New board",[this,renameBoard]{
        auto next=data();
        next.active=next.boards.size();
        next.boards.append({QString("Board %1").arg(next.active+1),{}});
        if (apply(std::move(next),-1)) renameBoard();
    });
    remove=button(choose,"Delete",Glyph::Trash,"Delete board and its references  ·  Undo to restore",[this]{
        auto next=data();
        next.boards.removeAt(next.active);
        if (next.boards.isEmpty()) next={};
        else next.active=std::min(next.active,int(next.boards.size())-1);
        apply(std::move(next),0);
    });

    auto *imports=row(root);
    auto *load=new QPushButton(" Add images");
    load->setObjectName("refImport");
    load->setIcon(workspaceIcon(Glyph::Plus));
    load->setToolTip("Add images from disk or drop them on the board");
    load->setStyleSheet(ui::style("QPushButton{background:@selected;border:1px solid @edge;font-weight:600;}"
                        "QPushButton:hover{background:@hover;}"));
    imports->addWidget(load,1);
    connect(load,&QPushButton::clicked,this,[this]{
        QStringList filters;
        for (const auto &format:QImageReader::supportedImageFormats())
            filters.append("*."+QString::fromLatin1(format));
        const auto paths=QFileDialog::getOpenFileNames(this,"Add reference images",{},
            "Images ("+filters.join(' ')+");;All files (*)");
        if (!paths.isEmpty()) importFiles(paths);
    });
    button(imports,"Paste",Glyph::Paste,"Paste image from clipboard  ·  "+QKeySequence(QKeySequence::Paste).toString(QKeySequence::NativeText),[this]{paste();});
    button(imports,"Capture",Glyph::Camera,"Add current frame as a reference",[this]{
        addImages({{QString("Frame %1").arg(s.target.frame+1),s.project.doc.image(s.target.frame)}});
    });

    auto *scroller=new QScrollArea;
    scroller->setFrameShape(QFrame::NoFrame);
    scroller->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroller->setWidgetResizable(true);
    root->addWidget(scroller,1);
    auto *body=new QWidget;
    scroller->setWidget(body);
    auto *column=new QVBoxLayout(body);
    column->setContentsMargins(0,2,0,0);
    column->setSpacing(7);
    empty=new QLabel("Drop images here or on the canvas");
    empty->setWordWrap(true);
    empty->setMinimumHeight(102);
    empty->setAlignment(Qt::AlignCenter);
    empty->setStyleSheet(ui::style("QLabel{border:1px dashed @line;border-radius:8px;color:@muted;padding:12px;}"));
    column->addWidget(empty);
    gallery=new QListWidget;
    gallery->setObjectName("refImages");
    gallery->setAccessibleName("Reference images");
    gallery->setViewMode(QListView::IconMode);
    gallery->setMovement(QListView::Static);
    gallery->setResizeMode(QListView::Adjust);
    gallery->setSelectionMode(QAbstractItemView::SingleSelection);
    gallery->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    gallery->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    gallery->setIconSize({102,64});
    gallery->setGridSize({119,89});
    gallery->setTextElideMode(Qt::ElideRight);
    gallery->setFocusPolicy(Qt::TabFocus);
    gallery->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(gallery,&QListWidget::customContextMenuRequested,this,[this](QPoint pos){
        auto *item=gallery->itemAt(pos);
        if (!item) return;
        gallery->setCurrentItem(item);
        const auto &state=data();
        const auto active=state.active;
        const auto index=selected;
        const auto version=s.version;
        QMenu menu(this);
        auto *toggle=menu.addAction(state.boards.at(active).images.at(index).visible ? "Hide on canvas" : "Show on canvas");
        auto *copy=menu.addAction("Duplicate");
        auto *move=menu.addMenu("Move to board");
        move->setEnabled(state.boards.size()>1);
        for (int i=0;i<state.boards.size();++i) {
            if (i==active) continue;
            auto *target=move->addAction(state.boards.at(i).name);
            target->setData(i);
            target->setEnabled(state.boards.at(i).images.size()<MaxBoardImages);
        }
        auto *choice=menu.exec(gallery->viewport()->mapToGlobal(pos));
        if (!choice || s.version!=version || selected!=index) return;
        if (choice==toggle) {eye->click();return;}
        auto next=data();
        auto &images=next.boards[active].images;
        if (choice==copy) {
            auto image=images.at(index);
            image.locked=false;
            image.visible=true;
            image.center+=QPointF(image.center.x()>.9?-.04:.04,image.center.y()>.9?-.06:.06);
            image.name=image.name.left(75)+" copy";
            images.append(std::move(image));
            const int duplicate=images.size()-1;
            apply(std::move(next),duplicate);
        } else if (choice->data().isValid()) {
            const int target=choice->data().toInt();
            next.boards[target].images.append(images.takeAt(index));
            apply(std::move(next),index);
        }
    });
    gallery->setStyleSheet(ui::style(R"(
        QListWidget{background:transparent;border:0;font-size:11px;color:@muted;}
        QListWidget::item{background:@bar;border-radius:6px;border:1px solid transparent;padding:3px;}
        QListWidget::item:hover{border-color:@edge;}
        QListWidget::item:selected{background:@selected;border:1px solid @accent;color:@onSelected;}
    )"));
    column->addWidget(gallery);
    connect(gallery,&QListWidget::currentRowChanged,this,[this](int i){
        if (updating || i<0) return;
        selected=i;
        sampling=false;
        sync(replay);
    });

    details=new QWidget;
    column->addWidget(details);
    auto *tools=new QVBoxLayout(details);
    tools->setContentsMargins(0,0,0,0);
    tools->setSpacing(7);
    auto *modes=row(tools);
    auto mode=[this,modes](QString name,Glyph icon,bool edit,QString tip){
        auto *b=new QPushButton(name);
        b->setObjectName("ref"+name);
        b->setCheckable(true);
        b->setIcon(workspaceIcon(icon));
        b->setToolTip(tip);
        modes->addWidget(b,1);
        connect(b,&QPushButton::clicked,this,[this,edit]{
            cancel();editing=edit;sync(replay);canvas.setFocus();
        });
        return b;
    };
    arrange=mode("Arrange",Glyph::Move,true,"Move, resize and rotate images on the canvas");
    ink=mode("Draw",Glyph::Pen,false,"Draw through images. Drag the top grip to reposition.");
    pick=button(modes,"Pick",Glyph::Picker,"Sample a reference color",[this]{
        sampling=!sampling;sync(replay);canvas.setFocus();
    },true);

    panImage=button(modes,"Pan",Glyph::Hand,"Pan inside the zoomed reference",[this]{
        editing=true;sampling=false;sync(replay);
    },true);
    auto *names=row(tools);
    imageName=new QLineEdit;
    penText(imageName);
    imageName->setMaxLength(80);
    imageName->setObjectName("refImageName");
    imageName->setAccessibleName("Image name");
    names->addWidget(imageName,1);
    connect(imageName,&QLineEdit::editingFinished,this,[this]{
        const auto value=imageName->text().trimmed();
        imageName->setModified(false);
        if (!value.isEmpty()) modify([&](auto &r){r.name=value;});
        else sync(replay);
    });
    button(names,"Remove",Glyph::Trash,"Remove image from board",[this]{
        auto next=data();
        next.boards[next.active].images.removeAt(selected);
        apply(std::move(next),selected);
    });
    auto *actions=row(tools);
    eye=button(actions,"Show",Glyph::Eye,"Show or hide selected image",[this]{
        modify([](auto &r){r.visible=!r.visible;});
    });
    lock=button(actions,"Lock",Glyph::Lock,"Lock placement and draw through",[this]{
        modify([](auto &r){r.locked=!r.locked;});
    },true);
    mirror=button(actions,"Mirror",Glyph::Symmetry,"Mirror horizontally",[this]{
        modify([](auto &r){r.mirror=!r.mirror;});
    },true);
    gray=button(actions,"Gray",Glyph::Grayscale,"Grayscale study",[this]{
        modify([](auto &r){r.gray=!r.gray;});
    },true);
    actions->addStretch();
    back=button(actions,"Back",Glyph::Down,"Move behind",[this]{reorder(-1);});
    front=button(actions,"Front",Glyph::Up,"Move in front",[this]{reorder(1);});
    reset=button(actions,"Reset",Glyph::Reset,"Reset placement, crop and appearance",[this]{
        modify([this](auto &r){r={r.name,r.pixels,defaultPosition(selected)};});
    });
    auto field=[this,tools](Property id,QString name,int low,int high,QString suffix){
        auto *slider=new QSlider(Qt::Horizontal);
        auto *spin=new QSpinBox;
        fields[id]={slider,spin};
        slider->setObjectName("ref"+name);
        slider->setRange(low,high);
        slider->setAccessibleName(name);
        slider->setFocusPolicy(Qt::NoFocus);
        spin->setRange(low,high);
        spin->setSuffix(suffix);
        spin->setFixedWidth(58);
        spin->setAlignment(Qt::AlignCenter);
        spin->setButtonSymbols(QAbstractSpinBox::NoButtons);
        spin->setKeyboardTracking(false);
        spin->setAccessibleName(name);
        spin->setStyleSheet("padding:3px;font-size:11px;");
        spin->setObjectName("ref"+name+"Value");
        tools->addWidget(penRow(name,spin,slider));
        penPreview(spin,[this,id](double n){adjust(id,qRound(n),false);},[this]{
            if (preview) {preview.reset();sync(replay);}
        });
        connect(spin,&QSpinBox::valueChanged,this,[this,id](int v){adjust(id,v,true);});
        connect(slider,&QSlider::valueChanged,this,[this,id,slider](int v){
            adjust(id,v,!slider->isSliderDown());
        });
        connect(slider,&QSlider::sliderReleased,this,[this,id,slider]{
            if (preview) adjust(id,slider->value(),true);
        });
    };
    field(Opacity,"Opacity",0,100,"%");
    field(Size,"Size",8,150,"%");
    field(Angle,"Angle",-180,180,"°");
    field(Zoom,"Zoom",100,1200,"%");
    hint=new QLabel;
    hint->setWordWrap(true);
    hint->setTextFormat(Qt::PlainText);
    hint->setStyleSheet(ui::style("color:@muted;font-size:11px;padding:3px 2px;"));
    column->addWidget(hint);
    column->addStretch();

    overlay->select=[this](int index){selected=index;sync(replay);};
    overlay->change=[this](int index,const ReferenceImage &image,bool final){
        if (!final) {showValues(image);return;}
        auto next=data();
        next.boards[next.active].images[index]=image;
        apply(std::move(next),index);
    };
    overlay->picked=[this](QColor c){
        sampling=false;
        if (c.isValid()) canvas.picked(c);
        sync(replay);
    };
    overlay->canceled=[this]{sampling=false;sync(replay);};
}

const ReferenceBoards &LiveReferences::data() const {return s.project.doc.references;}

void LiveReferences::setActionViewport(std::function<QRect()> area) {
    overlay->actionViewport=std::move(area);
}

void LiveReferences::open() {
    editing=true;
    sync(false);
}

void LiveReferences::draw() {
    cancel();
    editing=false;
    sync(replay);
}

bool LiveReferences::cancel() {
    const bool pending=preview.has_value() || sampling;
    preview.reset();sampling=false;
    if (overlay && overlay->cancel()) return true;
    if (pending) sync(replay);
    return pending;
}

void LiveReferences::resetProject() {
    cancel();
    selected=-1;editing=false;
    title->setCurrentWidget(boards);
}

void LiveReferences::showEvent(QShowEvent *event) {
    QWidget::showEvent(event);
    sync(replay);
}

void LiveReferences::hideEvent(QHideEvent *event) {
    QWidget::hideEvent(event);
    if (overlay) draw();
}

void LiveReferences::updateView() {
    if (!overlay) return;
    const bool hidden=canvas.playing || canvas.cameraPreview || replay || canvas.onions.flipFrame>=0;
    const bool active=isVisible() && !hidden;
    if (!active || !data().visible) sampling=false;
    if (panImage) {
        const auto &state=data();
        const bool enabled=active && editing && !sampling && !state.boards.isEmpty() && selected>=0 &&
            selected<state.boards[state.active].images.size() && !state.boards[state.active].images[selected].locked &&
            state.boards[state.active].images[selected].zoom>1;
        panImage->setEnabled(enabled);
        if (!enabled) panImage->setChecked(false);
        overlay->panInside=enabled && panImage->isChecked();
    }
    overlay->sync(preview ? *preview : data(),selected,active && editing,sampling,hidden);
}

void LiveReferences::updateGallery(const QVector<ReferenceImage> &images) {
    const QSignalBlocker block(gallery);
    while (gallery->count()>images.size()) delete gallery->takeItem(gallery->count()-1);
    for (int i=0;i<images.size();++i) {
        auto *item=gallery->item(i);
        if (!item) item=new QListWidgetItem(gallery);
        const auto &image=images.at(i);
        if (item->data(Qt::UserRole).toLongLong()!=image.pixels.cacheKey()) {
            QPixmap thumbnail=QPixmap::fromImage(image.pixels.scaled(204,128,Qt::KeepAspectRatio,Qt::SmoothTransformation));
            thumbnail.setDevicePixelRatio(2);
            QIcon icon(thumbnail);
            icon.addPixmap(thumbnail,QIcon::Selected);
            item->setIcon(icon);
            item->setData(Qt::UserRole,image.pixels.cacheKey());
        }
        item->setText(gallery->fontMetrics().elidedText(image.name,Qt::ElideRight,104));
        item->setForeground(image.visible?QColor(ui::text):QColor(ui::dim));
        item->setToolTip(image.name+QString("  ·  %1 × %2").arg(image.pixels.width()).arg(image.pixels.height())+
                         (image.visible?"":"  ·  Hidden")+(image.locked?"  ·  Locked":""));
    }
    const int rows=images.size()>2 ? 2 : 1;
    gallery->setFixedHeight(rows*gallery->gridSize().height()+2);
    gallery->setCurrentRow(selected);
    if (auto *item=gallery->currentItem()) gallery->scrollToItem(item);
}

void LiveReferences::showValues(const ReferenceImage &image) {
    const int values[]={image.opacity,qRound(image.size*100),qRound(image.angle),qRound(image.zoom*100)};
    for (int i=0;i<Count;++i) {
        auto [slider,spin]=fields[i];
        const QSignalBlocker a(slider),b(spin);
        slider->setValue(values[i]);
        spin->setValue(values[i]);
        slider->setEnabled(!image.locked || i==Opacity);
        spin->setEnabled(slider->isEnabled());
    }
}

void LiveReferences::sync(bool playingTrace) {
    replay=playingTrace;
    if (previewVersion!=s.version) preview.reset();
    const auto &state=data();
    const bool available=!state.boards.isEmpty();
    const QVector<ReferenceImage> images=available ? state.boards.at(state.active).images : QVector<ReferenceImage>{};
    const bool hasImage=!images.isEmpty();
    selected=hasImage ? std::clamp(selected,0,int(images.size())-1) : -1;
    if (!hasImage) sampling=false;
    updateView();
    if (!isVisible() || updating) return;
    QScopedValueRollback<bool> guard(updating,true);
    setEnabled(!canvas.playing && !canvas.cameraPreview && !replay);
    add->setEnabled(state.boards.size()<MaxReferenceBoards);
    for (auto *b:{rename,remove,master}) b->setEnabled(available);
    master->setIcon(workspaceIcon(state.visible ? Glyph::Eye : Glyph::EyeOff));
    while (boards->count()>state.boards.size()) boards->removeItem(boards->count()-1);
    for (int i=0;i<state.boards.size();++i) {
        const auto &name=state.boards.at(i).name;
        if (boards->count()<=i) boards->addItem(name);
        else if (boards->itemText(i)!=name) boards->setItemText(i,name);
    }
    boards->setCurrentIndex(available?state.active:-1);
    boards->setEnabled(available);
    empty->setVisible(!hasImage);
    gallery->setVisible(hasImage);
    details->setVisible(hasImage);
    if (!hasImage) {
        hint->setText("References stay in this project and out of exports.");
        return;
    }
    updateGallery(images);
    const auto &r=images.at(selected);
    if (!imageName->hasFocus() || !imageName->isModified()) imageName->setText(r.name);
    arrange->setChecked(editing);ink->setChecked(!editing);
    pick->setEnabled(state.visible && std::any_of(images.begin(),images.end(),[](auto &v){return v.visible;}));
    if (!pick->isEnabled()) sampling=false;
    pick->setChecked(sampling);
    eye->setIcon(workspaceIcon(r.visible?Glyph::Eye:Glyph::EyeOff));
    lock->setChecked(r.locked);mirror->setChecked(r.mirror);gray->setChecked(r.gray);
    reset->setEnabled(!r.locked);
    back->setEnabled(selected>0);front->setEnabled(selected+1<images.size());
    showValues(preview ? preview->boards.at(state.active).images.at(selected) : r);
    hint->setText(!state.visible ? "Floating images hidden  ·  Use the top eye to show" :
                  sampling ? "Click a reference to sample  ·  Esc to cancel" :
                  !r.visible ? "Hidden on canvas  ·  Click the eye to show" :
                  r.locked ? "Placement locked  ·  Draw through the image" :
                  editing ? "Drag to move  ·  Scroll to zoom inside\nUse Hand to pan inside" :
                  "Draw through images  ·  Drag a top grip to move");
}

bool LiveReferences::fail(const QString &message) {
    sync(replay);
    hint->setText(message);
    return false;
}

bool LiveReferences::apply(ReferenceBoards state,int index) {
    preview.reset();sampling=false;
    if (state==data()) {sync(replay);return true;}
    if (canvas.tracing || canvas.playing || replay || canvas.cameraPreview)
        return fail("Finish drawing or stop playback first.");
    auto next=s.project.doc;
    next.references=std::move(state);
    QString error;
    if (!fitsStorage(next,error) || !s.commit(std::move(next),s.target))
        return fail(error.isEmpty()?"Could not update the board.":error);
    selected=index;
    if (changed) changed();
    else sync(replay);
    return true;
}

void LiveReferences::toggleVisibility() {
    if (data().boards.isEmpty()) return;
    cancel();
    auto next=data();
    next.visible=!next.visible;
    apply(std::move(next),selected);
}

void LiveReferences::modify(std::function<void(ReferenceImage &)> edit) {
    if (updating || selected<0 || data().boards.isEmpty()) return;
    auto next=data();
    auto &images=next.boards[next.active].images;
    if (selected>=images.size()) return;
    edit(images[selected]);
    apply(std::move(next),selected);
}

void LiveReferences::reorder(int delta) {
    auto next=data();
    next.boards[next.active].images.move(selected,selected+delta);
    apply(std::move(next),selected+delta);
}

void LiveReferences::adjust(Property property,int value,bool final) {
    if (updating || selected<0) return;
    auto next=data();
    auto &r=next.boards[next.active].images[selected];
    switch (property) {
    case Opacity:r.opacity=value;break;
    case Angle:r.angle=value;break;
    case Size:r.size=value/100.;break;
    case Zoom:
        r.zoom=value/100.;
        if (r.zoom==1) r.focus={.5,.5};
        break;
    case Count:return;
    }
    if (final) {apply(std::move(next),selected);return;}
    showValues(r);
    preview=std::move(next);
    previewVersion=s.version;
    updateView();
}


bool LiveReferences::addImages(QVector<ReferenceImage> images) {
    if (images.isEmpty()) return false;
    auto next=data();
    if (next.boards.isEmpty()) next.boards.append(ReferenceBoard{"Board 1",{}});
    auto &board=next.boards[next.active];
    const int first=board.images.size();
    if (first+images.size()>MaxBoardImages) return fail("A board holds up to 32 images.");
    for (auto &image:images) {
        if (image.pixels.isNull()) return fail("This image could not be read.");
        if (std::max(image.pixels.width(),image.pixels.height())>MaxReferenceSide)
            image.pixels=image.pixels.scaled(MaxReferenceSide,MaxReferenceSide,Qt::KeepAspectRatio,Qt::SmoothTransformation);
        if (image.pixels.colorSpace().isValid()) image.pixels.convertToColorSpace(QColorSpace::SRgb);
        image.pixels=image.pixels.convertToFormat(QImage::Format_ARGB32_Premultiplied);
        image.pixels.setDevicePixelRatio(1.);
        image.center=defaultPosition(board.images.size());
        board.images.append(std::move(image));
    }
    next.visible=true;
    if (!validReferences(next)) return fail("Project limit reached. Use fewer or smaller images (96 images, 32 MP total).");
    editing=true;
    return apply(std::move(next),first);
}

bool LiveReferences::importFiles(const QStringList &paths) {
    if (paths.isEmpty()) return false;
    int used=0,count=0;
    for (const auto &b:data().boards) for (const auto &r:b.images) {
        used+=r.pixels.width()*r.pixels.height();++count;
    }
    const int onBoard=data().boards.isEmpty()?0:data().boards.at(data().active).images.size();
    if (onBoard+paths.size()>MaxBoardImages) return fail("A board holds up to 32 images.");
    if (count+paths.size()>MaxReferenceImages) return fail("A project holds up to 96 images.");
    QVector<ReferenceImage> images;
    for (const auto &path:paths) {
        QImageReader reader(path);
        reader.setAutoTransform(true);
        const auto size=reader.size();
        if (size.isValid() && std::max(size.width(),size.height())>MaxReferenceSide)
            reader.setScaledSize(size.scaled(MaxReferenceSide,MaxReferenceSide,Qt::KeepAspectRatio).expandedTo({1,1}));
        auto pixels=reader.read();
        const QFileInfo info(path);
        if (pixels.isNull()) return fail("Could not read "+info.fileName()+". "+reader.errorString());
        if (used+qint64(pixels.width())*pixels.height()>MaxReferencePixels)
            return fail("These images exceed the 32 MP project limit. Try smaller images.");
        used+=pixels.width()*pixels.height();
        const auto name=info.completeBaseName().left(80).trimmed();
        images.append({name.isEmpty()?"Image":name,std::move(pixels)});
    }
    return addImages(std::move(images));
}

void LiveReferences::paste() {
    const auto *mime=QApplication::clipboard()->mimeData();
    if (mime && mime->hasImage()) {
        addImages({{"Clipboard",QApplication::clipboard()->image()}});
        return;
    }
    if (mime && !localImages(mime).isEmpty()) importFiles(localImages(mime));
    else fail("Copy an image or image file first.");
}

bool LiveReferences::eventFilter(QObject *object,QEvent *event) {
    if (!isVisible() || !isEnabled()) return false;
    if (object==this || object==&canvas) {
        const auto type=event->type();
        if (type==QEvent::ShortcutOverride || type==QEvent::KeyPress) {
            auto *key=static_cast<QKeyEvent *>(event);
            if (key->matches(QKeySequence::Paste)) {
                if (type==QEvent::KeyPress) paste();
                key->accept();
                return true;
            }
        }
        if (type==QEvent::DragEnter || type==QEvent::DragMove || type==QEvent::Drop) {
            auto *e=static_cast<QDropEvent *>(event);
            const auto *mime=e->mimeData();
            const auto files=localImages(mime);
            if (files.isEmpty() && !mime->hasImage()) return false;
            e->setDropAction(Qt::CopyAction);
            e->accept();
            if (type==QEvent::Drop) {
                if (!files.isEmpty()) importFiles(files);
                else addImages({{"Dropped image",qvariant_cast<QImage>(mime->imageData())}});
            }
            return true;
        }
    }
    return false;
}
} // namespace cel
