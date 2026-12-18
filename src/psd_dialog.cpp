#include "psd_dialog.h"
#include "ui_theme.h"
#include "psd_document.h"
#include <QtWidgets>

namespace cel {
namespace {
class Preview : public QWidget {
public:
    QImage image;
    Preview() { setMinimumSize(280,160); }
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.fillRect(rect(),QColor(ui::well));
        if (image.isNull()) return;
        QRect bounds(QPoint(),image.size().scaled(size(),Qt::KeepAspectRatio));
        bounds.moveCenter(rect().center());
        p.setClipRect(bounds);
        for (int y=bounds.y();y<=bounds.bottom();y+=12)
            for (int x=bounds.x();x<=bounds.right();x+=12)
                p.fillRect(x,y,12,12,QColor((x/12+y/12)%2?ui::control:ui::line));
        p.setRenderHint(QPainter::SmoothPixmapTransform);
        p.drawImage(bounds,image);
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

void showLayers(QTreeWidget *tree,const QVector<PsdLayer> &layers) {
    tree->clear();
    QVector<QTreeWidgetItem *> parents{tree->invisibleRootItem()};
    for (const auto &row:layers) {
        const int depth=std::clamp(row.stack.depth,0,int(parents.size()-1));
        parents.resize(depth+1);
        auto *item=new QTreeWidgetItem(parents.last());
        item->setIcon(0,thumbnail(row));
        auto text=(row.stack.clipped?QString("↳ "):QString{})+row.name;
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
    toggle->addStretch();
    auto *preview=new Preview;
    left->addWidget(preview,4);
    auto *where=new QComboBox(&dialog);
    where->setObjectName("psdDestination");
    if (importing) {
        where->addItem("New project at original size");
        const auto size=destination->size;
        const auto target=QString("Current scene  ·  frame %1  ·  %2 × %3").arg(frame+1).arg(size.width()).arg(size.height());
        if (file.size==size) where->addItem(target);
        else {
            where->addItem(target+"  ·  Center and crop");
            where->addItem(target+"  ·  Fit inside");
        }
        left->addWidget(where);
    } else where->hide();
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
    auto *caption=label({},"section");
    caption->setMinimumHeight(30);
    right->addWidget(caption);
    auto *tree=new QTreeWidget;
    tree->setObjectName("psdTree");
    tree->setSelectionMode(QAbstractItemView::NoSelection);
    tree->setColumnCount(3);
    tree->setHeaderLabels({"Layer","Mode","Opacity"});
    tree->setIconSize({28,20});
    tree->setIndentation(15);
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

    QString problem;
    QImage reconstructed;
    if (const auto doc=psdDocument(file,false,name,problem)) reconstructed=doc->image(0);
    const auto diff=comparePsd(reconstructed,file.composite);
    layers->setEnabled(importing?!reconstructed.isNull():!file.layers.isEmpty());
    merged->setEnabled(!file.composite.isNull());
    if (layers->isEnabled()) layers->setChecked(true);
    else if (merged->isEnabled()) merged->setChecked(true);
    auto update=[&] {
        const bool flat=merged->isChecked();
        const bool place=importing && where->currentIndex()>0;
        auto rows=flat?mergedPsd(file.composite,name).layers:file.layers;
        showLayers(tree,rows);
        int groups=0;
        for (const auto &row:std::as_const(rows)) groups+=row.stack.group;
        caption->setText(QString("%1 pixel %2    ·    %3 %4").arg(rows.size()-groups)
            .arg(rows.size()-groups==1?"layer":"layers").arg(groups).arg(groups==1?"group":"groups"));
        preview->image=flat || reconstructed.isNull()?file.composite:reconstructed;
        preview->update();
        QStringList notes;
        if (!layers->isEnabled()) notes<<problem;
        else if (!flat) notes<<differenceText(diff);
        else notes<<"One pixel layer preserves the merged appearance. Separate layers and groups are lost.";
        if (importing || !flat) notes.append(file.warnings);
        if (!flat && diff.changed>0 && merged->isEnabled())
            notes<<"Choose Merged image to keep the composite.";
        if (!importing && !flat) notes<<"Transforms and animation are sampled at the playhead. Check blends in the receiving app.";
        int required=int(rows.size())+int(place && rows.size()>1);
        bool ok=flat || layers->isChecked();
        if (place && frame>=destination->length) {
            notes.prepend("Select a frame inside this scene before placing artwork.");
            ok=false;
        }
        if (place && required+destination->layers.size()>MaxLayers) {
            notes.prepend(QString("This scene has %1 free rows. Placing the PSD needs %2. Choose New project or a merged image.")
                          .arg(MaxLayers-destination->layers.size()).arg(required));
            ok=false;
        }
        if (place && where->currentIndex()==1 && (file.size.width()>destination->size.width() ||
            file.size.height()>destination->size.height()))
            notes.prepend("Center and crop discards artwork outside this scene. Fit inside keeps the full canvas.");
        report->setPlainText(notes.join("\n\n"));
        apply->setEnabled(ok);
        apply->setText(!importing?"Save PSD…":place?"Add to scene":"Create project");
        description->setText(!importing?QString("Frame %1 only. Your project stays editable.").arg(frame+1):
                             place?"Holds from the playhead to the end. Undo removes the import.":
                             "The source PSD stays unchanged. Save the new project as .celproj.");
    };
    QObject::connect(choice,&QButtonGroup::buttonClicked,&dialog,update);
    if (importing) QObject::connect(where,&QComboBox::currentIndexChanged,&dialog,update);
    QObject::connect(copy,&QPushButton::clicked,&dialog,[&]{
        QApplication::clipboard()->setText(name+"\n"+dimensions+"\n"+caption->text()+"\n"+description->text()+
                                           "\n"+report->toPlainText());
    });
    update();
    if (dialog.exec()!=QDialog::Accepted || !apply->isEnabled()) return {};
    return PsdChoice{merged->isChecked(),importing && where->currentIndex()>0,importing && where->currentIndex()==2};
}
}
