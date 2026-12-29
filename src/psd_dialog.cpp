#include "psd_dialog.h"
#include "psd_animation.h"
#include "ui_theme.h"
#include "psd_document.h"
#include <QtWidgets>

namespace cel {
namespace {
// Keep the native check model (including mixed group states and keyboard
// access), but let the pen lift anywhere on the row to toggle it.
class LayerTree final : public QTreeWidget {
    QPersistentModelIndex pressed;
    QPoint origin;
    int initialScroll=0;
    bool moved=false,branch=false;
    bool disclosure(const QModelIndex &first,int x) const {
        if (model()->rowCount(first)==0) return false;
        const auto r=visualRect(first);
        const int distance=isRightToLeft()?x-r.right():r.left()-x;
        return distance>0 && distance<=indentation();
    }
    QModelIndex rowAt(QPoint p) const {
        return indexAt(p).siblingAtColumn(0);
    }
public:
    LayerTree() {
        setVerticalScrollMode(ScrollPerPixel);
        setExpandsOnDoubleClick(false);
    }
protected:
    void mousePressEvent(QMouseEvent *e) override {
        const auto i=rowAt(e->pos());
        if (e->button()!=Qt::LeftButton || !i.data(Qt::CheckStateRole).isValid())
            return QTreeWidget::mousePressEvent(e);
        pressed=i;
        origin=e->pos();
        branch=disclosure(i,origin.x());
        moved=false;
        initialScroll=verticalScrollBar()->value();
        setCurrentIndex(i);
        e->accept();
    }
    void mouseMoveEvent(QMouseEvent *e) override {
        if (!pressed.isValid()) return QTreeWidget::mouseMoveEvent(e);
        const auto delta=e->pos()-origin;
        if (delta.manhattanLength()>6) moved=true;
        if (moved) verticalScrollBar()->setValue(initialScroll-delta.y());
        e->accept();
    }
    void mouseReleaseEvent(QMouseEvent *e) override {
        if (!pressed.isValid() || e->button()!=Qt::LeftButton)
            return QTreeWidget::mouseReleaseEvent(e);
        const QModelIndex i=pressed;
        pressed=QPersistentModelIndex{};
        e->accept();
        if (moved || (e->pos()-origin).manhattanLength()>6 || rowAt(e->pos())!=i ||
            branch!=disclosure(i,e->pos().x())) return;
        if (branch) setExpanded(i,!isExpanded(i));
        else if (auto *item=itemFromIndex(i))
            item->setCheckState(0,item->checkState(0)==Qt::Checked?Qt::Unchecked:Qt::Checked);
    }
    void mouseDoubleClickEvent(QMouseEvent *e) override {
        if (rowAt(e->pos()).data(Qt::CheckStateRole).isValid()) e->accept();
        else QTreeWidget::mouseDoubleClickEvent(e);
    }
};
class Preview : public QWidget {
public:
    QImage image;
    QSize canvas;
    bool fit=false;
    Preview() { setObjectName("psdPreview"); setMinimumSize(280,160); }
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.fillRect(rect(),QColor(ui::well));
        if (image.isNull()) return;
        QRect bounds(QPoint(),canvas.scaled(size(),Qt::KeepAspectRatio));
        bounds.moveCenter(rect().center());
        p.setClipRect(bounds);
        for (int y=bounds.y();y<=bounds.bottom();y+=12)
            for (int x=bounds.x();x<=bounds.right();x+=12)
                p.fillRect(x,y,12,12,QColor((x/12+y/12)%2?ui::control:ui::line));
        p.setRenderHint(QPainter::SmoothPixmapTransform);
        p.translate(bounds.topLeft());
        p.scale(double(bounds.width())/canvas.width(),double(bounds.height())/canvas.height());
        p.drawImage(psdPlacement(image.size(),canvas,fit).mapRect(QRectF(image.rect())),image);
    }
};

QIcon thumbnail(const PsdLayer &layer) {
    QPixmap tile(56,40);
    tile.setDevicePixelRatio(2);
    tile.fill(Qt::transparent);
    QPainter p(&tile);
    p.setRenderHint(QPainter::Antialiasing);
    if (layer.stack.group) {
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(ui::muted));
        p.drawRoundedRect(QRectF(3,2,10,7),2,2);
        p.drawRoundedRect(QRectF(3,5,22,13),2,2);
    } else {
        p.fillRect(0,0,28,20,QColor(ui::control));
        if (!layer.image.isNull()) {
            auto thumb=layer.image.scaled(tile.size(),Qt::KeepAspectRatio,Qt::SmoothTransformation);
            thumb.setDevicePixelRatio(2);
            p.drawImage((QPointF(28,20)-QPointF(thumb.width(),thumb.height())*.5)*.5,thumb);
        }
    }
    return QIcon(tile);
}

QStringList conversionNotes(const PsdLayer &row) {
    QStringList items;
    if (row.title || !row.spans.isEmpty()) items<<"Check text fonts, wrapping and spacing";
    if (!row.textWarp.isEmpty()) items<<"Compare text warp";
    if (row.vectorArt) items<<"Check path fills and strokes";
    if (row.vectorMask || !row.mask.isNull()) items<<"Inspect mask edges";
    if (row.smart) items<<(row.embedded.isEmpty()?"No embedded smart source":"Compare smart object placement");
    if (row.unsupportedFilters) items<<"Unsupported filters · compare saved pixels";
    else if (!row.filters.isEmpty()) items<<"Check converted filters";
    return items;
}

void showLayers(QTreeWidget *tree,const QVector<PsdLayer> &layers,const QVector<int> *checked) {
    const QSignalBlocker blocker(tree);
    tree->clear();
    QVector<QTreeWidgetItem *> parents{tree->invisibleRootItem()};
    for (int i=0;i<layers.size();++i) {
        const auto &row=layers[i];
        const int depth=std::clamp(row.stack.depth,0,int(parents.size()-1));
        parents.resize(depth+1);
        auto *item=new QTreeWidgetItem(parents.last());
        if (checked) {
            item->setSizeHint(0,{0,38});
            if (row.stack.group) item->setFlags(item->flags()|Qt::ItemIsAutoTristate);
            item->setCheckState(0,checked->contains(i)?Qt::Checked:Qt::Unchecked);
        }
        item->setIcon(0,thumbnail(row));
        auto text=(row.stack.clipped?QString("↳ "):QString{})+row.name;
        if (row.title) text+="  ·  Text";
        if (row.vectorArt) text+="  ·  Path";
        if (checked && (row.convertible() || row.unsupportedFilters)) text+="  ·  Review";
        if (row.locked) text+="  ·  Locked";
        else if (row.alphaLocked) text+="  ·  Alpha locked";
        item->setText(0,text);
        const QString mode=blendName(row.stack.blend);
        item->setText(1,row.visible?mode:"Hidden");
        item->setText(2,QString::number(qRound(100*row.opacity))+"%");
        item->setTextAlignment(2,Qt::AlignRight|Qt::AlignVCenter);
        QStringList info{row.name,mode};
        if (row.locked) info<<"Locked";
        if (row.alphaLocked) info<<"Alpha locked";
        if (row.stack.clipped) info<<"Clipped";
        if (checked) info+=conversionNotes(row);
        item->setToolTip(0,info.join(" · ").toHtmlEscaped());
        item->setForeground(1,QColor(row.stack.blend==Blend::Normal?ui::muted:ui::accent));
        if (row.stack.group) {
            parents.append(item);
            item->setForeground(0,QColor(ui::text));
        }
        if (!row.visible) for (int k=0;k<3;++k) item->setForeground(k,QColor(ui::dim));
    }
    tree->expandAll();
}

QString differenceText(PsdDifference d) {
    if (d.changed<0) return "Layer comparison unavailable.";
    if (!d.maximum) return "Layers match the merged image pixel for pixel.";
    if (!d.changed) return "Layers match within 2 levels per channel.";
    return QString("%1 pixels differ by more than 2 levels. Maximum difference is %2/255.")
        .arg(QLocale().toString(d.changed)).arg(d.maximum);
}
}

std::optional<PsdChoice> reviewPsd(QWidget *parent,const PsdFile &file,const QString &name,
                                   int frame,const Document *destination) {
    const bool importing=destination!=nullptr;
    QDialog dialog(parent);
    dialog.setWindowTitle(importing?"Import Photoshop document":"Export Photoshop document");
    dialog.setObjectName("psdReview");
    dialog.resize(942,592);
    dialog.setStyleSheet(ui::style(R"(
        QDialog#psdReview{background:@bg;color:@text;}
        QLabel#headline{font-size:20px;font-weight:600;color:@text;}
        QLabel#subtle{color:@muted;}
        QLabel#section{font-size:13px;font-weight:600;color:@text;}
        QPushButton{padding:5px 13px;}
        QTreeWidget,QPlainTextEdit{background:@well;color:@text;border:1px solid @line;border-radius:6px;}
        QPlainTextEdit{padding:6px;}
        QTreeWidget::item{padding:3px 2px;}
        QTreeWidget::item:!selected:hover{background:@hover;}
        QTreeWidget::item:selected{background:@selected;color:@onSelected;}
        QTreeWidget::indicator{width:19px;height:19px;}
        QTreeWidget::indicator:unchecked{background:@control;border:1px solid @dim;border-radius:3px;}
        QTreeWidget::indicator:unchecked:hover{border-color:@accent;}
        QHeaderView::section{background:@bar;color:@muted;font-size:11px;font-weight:600;padding:6px;border:none;}
    )"));
    auto *root=new QVBoxLayout(&dialog);
    root->setContentsMargins(22,18,22,18);
    root->setSpacing(12);
    auto label=[](const QString &text,const char *style) {
        auto *result=new QLabel;
        result->setTextFormat(Qt::PlainText);
        result->setText(text);
        result->setObjectName(style);
        return result;
    };
    auto *title=new QHBoxLayout;
    root->addLayout(title);
    title->addWidget(label(importing?"Import PSD":"Export PSD","headline"));
    auto *filename=label(dialog.fontMetrics().elidedText(name+".psd",Qt::ElideMiddle,270),"subtle");
    filename->setToolTip((name+".psd").toHtmlEscaped());
    title->addSpacing(8);
    title->addWidget(filename);
    title->addStretch();
    const QString dimensions=QString("%1 × %2 px    ·    RGB    ·    8 bits/channel")
        .arg(file.size.width()).arg(file.size.height());
    title->addWidget(label(dimensions,"subtle"));
    auto *body=new QHBoxLayout;
    body->setSpacing(18);
    root->addLayout(body,1);
    auto *left=new QVBoxLayout,*right=new QVBoxLayout;
    body->addLayout(left,6);
    body->addLayout(right,5);
    auto *toggle=new QHBoxLayout;
    left->addLayout(toggle);
    auto *choice=new QButtonGroup(&dialog);
    auto button=[&](const QString &name,const char *id) {
        auto *b=new QPushButton(name);
        b->setObjectName(id);
        b->setCheckable(true);
        b->setAutoDefault(false);
        choice->addButton(b);
        toggle->addWidget(b);
        return b;
    };
    auto *layers=button("Editable layers","psdLayers");
    auto *merged=button("Merged image","psdMerged");
    auto *source=button("Embedded snapshot","psdSource");
    source->setToolTip("Restore the project at PSD export time. Excludes later Photoshop edits.");
    source->setVisible(importing && !file.source.isEmpty());
    toggle->addStretch();
    auto *preview=new Preview;
    left->addWidget(preview,4);
    auto *where=new QComboBox(&dialog);
    where->setObjectName("psdDestination");
    if (importing) {
        where->addItem("New project at original size");
        const auto size=destination->size;
        const auto target=QString("%1  ·  frame %2  ·  %3 × %4").arg(
            where->fontMetrics().elidedText(destination->sceneName,Qt::ElideRight,125)).arg(frame+1).arg(size.width()).arg(size.height());
        where->setToolTip(destination->name+" / "+destination->sceneName);
        where->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Fixed);
        if (file.size==size) where->addItem(target);
        else {
            where->addItem(target+"  ·  Center and crop");
            where->addItem(target+"  ·  Fit inside");
        }
        where->setCurrentIndex(1);
        left->addWidget(where);
    } else where->hide();
    const bool convertible=importing && std::any_of(file.layers.cbegin(),file.layers.cend(),[](const auto &row) {
        return row.convertible();
    });
    auto *editable=new QCheckBox("Convert supported text, shapes, masks and objects", &dialog);
    editable->setObjectName("psdEditableGraphics");
    editable->setToolTip("Leave off for saved pixels. Enable to preview editable conversions, which may look different.");
    left->addWidget(editable);
    auto *reportTitle=new QHBoxLayout;
    left->addLayout(reportTitle);
    reportTitle->addWidget(label("Photoshop compatibility","section"));
    reportTitle->addStretch();
    auto *copy=new QPushButton("Copy report");
    copy->setAutoDefault(false);
    copy->setObjectName("psdCopy");
    reportTitle->addWidget(copy);
    auto *report=new QPlainTextEdit;
    report->setObjectName("psdReport");
    report->setReadOnly(true);
    report->setMinimumHeight(90);
    left->addWidget(report,2);
    auto *selectionBar=new QHBoxLayout;
    right->addLayout(selectionBar);
    auto *caption=label({},"section");
    caption->setMinimumHeight(30);
    selectionBar->addWidget(caption,1);
    auto *all=new QPushButton("All"),*none=new QPushButton("None");
    all->setObjectName("psdAll");
    none->setObjectName("psdNone");
    for (auto *b:{all,none}) {
        b->setAutoDefault(false);
        selectionBar->addWidget(b);
    }
    auto *tree=new LayerTree;
    tree->setObjectName("psdTree");
    tree->setSelectionMode(QAbstractItemView::NoSelection);
    tree->setColumnCount(3);
    tree->setHeaderLabels({"Layer","Mode","Opacity"});
    tree->setIconSize({28,20});
    tree->setIndentation(importing?26:15);
    tree->header()->setStretchLastSection(false);
    tree->header()->setSectionResizeMode(0,QHeaderView::Stretch);
    tree->header()->setSectionResizeMode(1,QHeaderView::ResizeToContents);
    tree->header()->setSectionResizeMode(2,QHeaderView::ResizeToContents);
    right->addWidget(tree,1);
    auto *bar=new QHBoxLayout;
    root->addLayout(bar);
    auto *description=label({},"subtle");
    description->setWordWrap(true);
    bar->addWidget(description,1);
    auto *cancel=new QPushButton("Cancel");
    auto *apply=new QPushButton;
    apply->setObjectName("accent");
    apply->setDefault(true);
    bar->addWidget(cancel);
    bar->addWidget(apply);
    QObject::connect(cancel,&QPushButton::clicked,&dialog,&QDialog::reject);
    QObject::connect(apply,&QPushButton::clicked,&dialog,&QDialog::accept);

    QVector<int> checked;
    int pixelLayers=0;
    for (int row=0;row<file.layers.size();++row) {
        checked.append(row);
        if (!file.layers[row].stack.group) ++pixelLayers;
    }
    const auto full=importing && !checked.isEmpty()?selectedPsdLayers(file,checked):file;
    auto selected=full;
    QString problem,selectionError;
    QImage reconstructed,selectionPreview;
    if (const auto doc=psdDocument(full,false,name,problem)) reconstructed=doc->image(0);
    auto diff=comparePsd(reconstructed,file.composite);
    // Even a PSD too large to import whole may have a usable subset.
    layers->setEnabled(!file.layers.isEmpty());
    merged->setEnabled(!file.composite.isNull());
    if (layers->isEnabled()) layers->setChecked(true);
    else if (merged->isEnabled()) merged->setChecked(true);
    auto update=[&] {
        const bool restoring=source->isChecked();
        where->setVisible(importing && !restoring);
        tree->setEnabled(!restoring);
        if (restoring) {
            editable->hide();
            caption->setText("PSD preview layers");
            preview->image=file.composite;
            preview->canvas=file.size;
            preview->fit=false;
            preview->update();
            report->setPlainText("Open the original embedded project, including all scenes, hidden layers, references, audio and frames outside the export range.\n\nLater Photoshop edits appear only in the PSD layers. Choose Editable layers instead to import those edits.");
            apply->setEnabled(importing && !file.source.isEmpty());
            apply->setText("Restore project");
            description->setText("Opens a new unsaved Pluto project. Preview shows the exported PSD.");
            return;
        }
        const bool flat=merged->isChecked();
        const bool place=importing && where->currentIndex()>0;
        const bool choosing=importing && layers->isChecked();
        const bool partial=choosing && checked.size()!=file.layers.size();
        editable->setVisible(convertible && choosing);
        const int count=flat?1:int(selected.layers.size());
        int groups=0;
        if (!flat) for (const auto &row:std::as_const(selected.layers)) groups+=row.stack.group;
        if (choosing) {
            caption->setText(QString("%1 of %2 selected").arg(count-groups).arg(pixelLayers));
            all->setEnabled(partial);
            none->setEnabled(!checked.isEmpty());
        } else {
            caption->setText(QString("%1 pixel %2    ·    %3 %4").arg(count-groups)
                .arg(count-groups==1?"layer":"layers").arg(groups).arg(groups==1?"group":"groups"));
        }
        preview->image=partial?selectionPreview:flat || reconstructed.isNull()?file.composite:reconstructed;
        preview->canvas=place?destination->size:file.size;
        preview->fit=place && where->currentIndex()==2;
        preview->update();
        bool ok=flat || layers->isChecked();
        QStringList notes;
        if (!layers->isEnabled()) notes<<problem;
        else if (flat) notes<<"One pixel layer preserves the merged appearance. Separate layers and groups are lost.";
        else if (partial) {
            if (!selectionError.isEmpty()) {
                notes<<selectionError;
                ok=false;
            } else notes<<"Only checked layers and their folders will be imported. Hidden layers stay hidden.";
        } else if (importing && reconstructed.isNull()) {
            notes<<problem;
            ok=false;
        } else {
            notes<<differenceText(diff);
            if (diff.changed>0 && merged->isEnabled()) notes<<"Choose Merged image to keep the composite.";
        }
        if (choosing && editable->isChecked()) {
            const auto count=std::count_if(selected.layers.cbegin(),selected.layers.cend(),[](const auto &layer){
                return layer.convertible();
            });
            for (const auto &row:std::as_const(selected.layers)) {
                const auto risks=conversionNotes(row);
                if (!risks.isEmpty()) notes<<row.name+" · "+risks.join(" · ");
            }
            notes.prepend(QString("%1 selected for conversion. Check fonts, spacing, masks and filters. Unsupported layers keep saved pixels.").arg(count));
        }
        if (importing || !flat) notes.append(flat?file.warnings:selected.warnings);
        if (!importing && !flat) notes<<"Transforms and animation are sampled at the playhead. Check blends in the receiving app.";
        const int required=separatePsdExposures(selected)?1:count+int(place && count>1);
        if (place && (frame<0 || frame>=destination->length)) {
            notes.prepend("Select a frame inside this scene before placing artwork.");
            ok=false;
        }
        const int available=place?MaxLayers-int(destination->layers.size()):MaxLayers;
        if (importing && required>available) {
            notes.prepend(QString("%1 free rows. This selection needs %2. Select fewer layers or choose a merged image.")
                          .arg(available).arg(required));
            ok=false;
        }
        if (place && where->currentIndex()==1 && (file.size.width()>destination->size.width() ||
            file.size.height()>destination->size.height()))
            notes.prepend("Center and crop discards artwork outside this scene. Fit inside keeps the full canvas.");
        report->setPlainText(notes.join("\n\n"));
        apply->setEnabled(ok);
        apply->setText(!importing?"Save PSD…":place?"Add to scene":"Create project");
        description->setText(!importing?QString("Frame %1 only. Your project stays editable.").arg(frame+1):
                             place?QString("%1 · frame %2 to end · Undo removes the import.").arg(
                                 description->fontMetrics().elidedText(destination->sceneName,Qt::ElideRight,150)).arg(frame+1):
                             "The source PSD stays unchanged. Save the new project as .celproj.");
    };
    // A folder toggle emits a change for every descendant. Coalesce expensive
    // recomposition while keeping the selection and import action synchronous.
    QTimer render;
    render.setSingleShot(true);
    QObject::connect(&render,&QTimer::timeout,&dialog,[&]{
        if (const auto doc=psdDocument(selected,false,name,selectionError,nullptr,0,false,{},editable->isChecked())) selectionPreview=doc->image(0);
        update();
    });
    auto checkRows=[&] {
        QVector<int> rows;
        int index=0;
        for (QTreeWidgetItemIterator it(tree);*it;++it,++index)
            if ((*it)->checkState(0)!=Qt::Unchecked) rows.append(index);
        if (rows==checked) return;
        checked=std::move(rows);
        render.stop();
        selectionPreview={};
        selectionError.clear();
        if (checked.size()==file.layers.size()) selected=full;
        else {
            selected=selectedPsdLayers(file,checked);
            selectionError=selected.layersError;
            if (selectionError.isEmpty() && selected.layers.size()<=MaxLayers) render.start(50);
        }
        update();
    };
    auto checkAll=[&](Qt::CheckState state) {
        const QSignalBlocker blocker(tree);
        for (int i=0;i<tree->topLevelItemCount();++i) tree->topLevelItem(i)->setCheckState(0,state);
        checkRows();
    };
    auto changeMode=[&] {
        const bool choosing=importing && layers->isChecked();
        all->setVisible(choosing);
        none->setVisible(choosing);
        showLayers(tree,merged->isChecked()?mergedPsd(file.composite,name).layers:file.layers,
                   choosing?&checked:nullptr);
        update();
    };
    QObject::connect(choice,&QButtonGroup::buttonClicked,&dialog,changeMode);
    if (importing) {
        QObject::connect(editable,&QCheckBox::toggled,&dialog,[&](bool enabled) {
            render.stop();
            reconstructed={};
            selectionPreview={};
            if (const auto doc=psdDocument(full,false,name,problem,nullptr,0,false,{},enabled))
                reconstructed=doc->image(0);
            diff=comparePsd(reconstructed,file.composite);
            if (!checked.isEmpty() && checked.size()!=file.layers.size()) render.start(0);
            update();
        });
        QObject::connect(tree,&QTreeWidget::itemChanged,&dialog,checkRows);
        QObject::connect(all,&QPushButton::clicked,&dialog,[&]{checkAll(Qt::Checked);});
        QObject::connect(none,&QPushButton::clicked,&dialog,[&]{checkAll(Qt::Unchecked);});
        QObject::connect(where,&QComboBox::currentIndexChanged,&dialog,update);
    }
    QObject::connect(copy,&QPushButton::clicked,&dialog,[&]{
        QApplication::clipboard()->setText(name+"\n"+dimensions+"\n"+caption->text()+"\n"+description->text()+
                                           "\n"+report->toPlainText());
    });
    changeMode();
    if (dialog.exec()!=QDialog::Accepted || !apply->isEnabled()) return {};
    if (source->isChecked()) {
        PsdChoice result;
        result.restore=true;
        return result;
    }
    PsdChoice result{merged->isChecked(),importing && where->currentIndex()>0,importing && where->currentIndex()==2,{}};
    if (importing && !result.merged) {
        result.selectedRows=std::move(checked);
        result.editable=convertible && editable->isChecked();
    }
    return result;
}
}
