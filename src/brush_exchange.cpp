#include "pen_text.h"
#include "brush_exchange.h"
#include "abr.h"
#include "ui_theme.h"
#include <QtWidgets>

namespace cel {
std::optional<BrushPack> importBrushPack(QWidget *parent,const QString &path,int room,
    const std::function<QPixmap(const Preset &)> &preview,QString &error,bool review,QStringList *conversionNotes) {
    error.clear();
    if (conversionNotes) conversionNotes->clear();
    if (room<1) {error="Remove a custom brush to make room for this pack.";return {};}
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly) || file.size()>MaxPackBytes) {
        error="Choose a readable brush pack or ABR file up to 64 MiB.";return {};
    }
    const auto bytes=file.read(MaxPackBytes+1);
    if (file.error()!=QFile::NoError || bytes.size()!=file.size()) {
        error="Could not read the whole brush file.";return {};
    }
    const bool abr=QFileInfo(path).suffix().compare("abr",Qt::CaseInsensitive)==0;
    BrushPack pack;
    QStringList warnings,losses;
    if (abr) {
        const auto result=readAbr(bytes,error);
        if (!result) return {};
        pack.name=QFileInfo(path).completeBaseName().trimmed().left(80);
        warnings=result->warnings;
        for (const auto &b:result->presets) {
            pack.presets.append({b.brush,b.width,b.strength});
            losses.append(b.warnings.join(" · "));
        }
    } else {
        auto result=decodePack(bytes,error);
        if (!result) return {};
        pack=std::move(*result);
        if (!review && pack.presets.size()<=room) return pack;
    }

    QDialog dialog(parent);
    dialog.setObjectName("brushPackReview");
    dialog.setWindowTitle(abr ? "Import Photoshop brushes" : "Import brush pack");
    dialog.setStyleSheet(ui::style(R"(
        QDialog#brushPackReview {background:@panel;color:@text;}
        QDialog#brushPackReview QLabel {background:transparent;color:@text;}
        QListWidget#brushChoices {background:@bg;color:@text;border:1px solid @line;border-radius:6px;}
        QListWidget#brushChoices::item {padding:4px;border-bottom:1px solid @bar;}
        QListWidget#brushChoices::item:selected {background:@selected;}
        QListWidget#brushChoices::indicator:unchecked {background:@well;border:1px solid @dim;border-radius:3px;}
        QDialog#brushPackReview QPushButton {padding:5px 10px;}
        QDialog#brushPackReview QPushButton#brushPackAdd:enabled {background:@accent;color:@well;}
    )"));
    auto *layout=new QVBoxLayout(&dialog);
    layout->setContentsMargins(18,16,18,16);
    layout->setSpacing(10);
    auto *top=new QHBoxLayout;
    top->addWidget(new QLabel("New folder"));
    auto *folder=new QLineEdit;
    penText(folder);
    folder->setObjectName("brushImportFolder");
    folder->setAccessibleName("New folder");
    folder->setMaxLength(80);
    folder->setText(pack.name);
    top->addWidget(folder,1);
    layout->addLayout(top);
    if (!warnings.isEmpty()) {
        auto *note=new QLabel;
        note->setObjectName("brushCompatibility");
        note->setTextFormat(Qt::PlainText);
        note->setWordWrap(true);
        note->setStyleSheet(ui::style("color:@playhead;background:@bg;padding:10px;border-radius:6px;"));
        note->setText(warnings.join("\n"));
        if (warnings.size()>4) {
            auto *scroll=new QScrollArea;
            scroll->setFrameShape(QFrame::NoFrame);
            scroll->setWidgetResizable(true);
            scroll->setWidget(note);
            scroll->setMinimumHeight(94);
            scroll->setMaximumHeight(154);
            note->setMinimumWidth(240);
            layout->addWidget(scroll);
        } else layout->addWidget(note);
    }
    auto *choices=new QListWidget;
    if (std::any_of(losses.cbegin(),losses.cend(),[](const QString &s){return !s.isEmpty();})) {
        auto *only=new QCheckBox("Show conversion warnings only");
        only->setObjectName("brushPackWarnings");
        layout->addWidget(only);
        QObject::connect(only,&QCheckBox::toggled,&dialog,[&](bool on){
            for (int i=0;i<choices->count();++i) choices->item(i)->setHidden(on && losses.at(i).isEmpty());
        });
    }
    choices->setObjectName("brushChoices");
    choices->setAccessibleName("Brush tips to import");
    choices->setIconSize({150,30});
    choices->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    choices->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    layout->addWidget(choices,1);
    for (int i=0;i<pack.presets.size();++i) {
        const auto &p=pack.presets.at(i);
        auto *item=new QListWidgetItem(QIcon(preview(p)),p.brush.name,choices);
        item->setCheckState(i<room ? Qt::Checked : Qt::Unchecked);
        QStringList details{p.brush.name,QString::number(qRound(p.width))+" px"};
        if (p.brush.dual.enabled) details<<"Dual Brush";
        if (!p.brush.grain.isNull()) details<<"Texture";
        if (p.brush.dynamics!=StampDynamics{}) details<<"Dynamics";
        if (!losses.value(i).isEmpty()) {
            item->setText("⚠  "+p.brush.name);
            details<<losses.at(i);
        }
        item->setToolTip(details.join("   ·   "));
    }
    auto *bar=new QHBoxLayout;
    layout->addLayout(bar);
    auto *count=new QLabel;
    bar->addWidget(count,1);
    auto action=[bar](QString id,QString text){
        auto *button=new QPushButton(text);
        button->setAutoDefault(false);
        button->setObjectName(id);
        bar->addWidget(button);
        return button;
    };
    auto *all=action("brushPackAll","All"),*none=action("brushPackNone","None");
    auto *cancel=action("brushPackCancel","Cancel"),*add=action("brushPackAdd","Add brushes");
    auto update=[&]{
        int n=0;
        for (int i=0;i<choices->count();++i) n+=choices->item(i)->checkState()==Qt::Checked;
        count->setText(QString("%1 of %2 selected  ·  %3 available").arg(n).arg(choices->count()).arg(room));
        count->setStyleSheet(ui::style(n>room ? "color:@danger;" : "color:@muted;"));
        add->setEnabled(n>0 && n<=room && !folder->text().trimmed().isEmpty());
    };
    auto select=[&](Qt::CheckState state){
        QSignalBlocker block(choices);
        for (int i=0;i<choices->count();++i) if (!choices->item(i)->isHidden()) choices->item(i)->setCheckState(state);
        update();
    };
    QObject::connect(choices,&QListWidget::itemChanged,&dialog,update);
    QObject::connect(folder,&QLineEdit::textChanged,&dialog,update);
    QObject::connect(all,&QPushButton::clicked,&dialog,[&]{select(Qt::Checked);});
    QObject::connect(none,&QPushButton::clicked,&dialog,[&]{select(Qt::Unchecked);});
    QObject::connect(cancel,&QPushButton::clicked,&dialog,&QDialog::reject);
    QObject::connect(add,&QPushButton::clicked,&dialog,&QDialog::accept);
    update();
    dialog.resize(QSize(620,550).boundedTo(dialog.screen()->availableGeometry().size()-QSize(48,72)));
    if (dialog.exec()!=QDialog::Accepted) return {};
    BrushPack selected{folder->text().trimmed(),{}};
    for (int i=0;i<choices->count();++i) {
        if (choices->item(i)->checkState()!=Qt::Checked) continue;
        selected.presets.append(pack.presets.at(i));
        if (conversionNotes) conversionNotes->append(losses.value(i));
    }
    return selected;
}

bool exportBrushFile(QWidget *parent,const QString &name,bool pack,const QByteArray &data,QString &error) {
    error.clear();
    auto stem=name.trimmed();
    stem.replace(QRegularExpression(R"([^\p{L}\p{N}_-]+)"),"_");
    const QString extension=pack ? ".celbrushes" : ".celbrush";
    auto path=QFileDialog::getSaveFileName(parent,pack ? "Export brush pack" : "Export brush",
        stem+extension,pack ? "Pluto brush pack (*.celbrushes)" : "Pluto brush (*.celbrush)");
    if (path.isEmpty()) return false;
    if (QFileInfo(path).suffix().isEmpty()) path+=extension;
    QSaveFile file(path);
    if (data.isEmpty() || !file.open(QIODevice::WriteOnly) || file.write(data)!=data.size() || !file.commit()) {
        error="Could not write the brush file.";return false;
    }
    return true;
}
}
