#pragma once
#include "graphic_tools.h"
#include "svg_import.h"
#include <QtWidgets>

namespace cel {
// Preview the editable paths that survived parsing, using the same renderer
// as a vector row. Never ask a browser to display the original SVG.
inline std::optional<bool> previewSvg(QWidget *parent,const Session &s,const SvgImport &file) {
    QDialog dialog(parent);
    dialog.setWindowTitle("Import SVG");
    dialog.setObjectName("reviewSvg");
    auto *box=new QVBoxLayout(&dialog);
    auto *target=new QLabel(s.artworkScope ? "Artwork in "+s.row().name+" · frame "+QString::number(s.target.frame+1)
        : "Timeline · "+s.project.doc.sceneName+" · above "+s.row().name);
    target->setTextFormat(Qt::PlainText);
    target->setWordWrap(true);
    box->addWidget(target);
    const auto page=s.project.doc.size;
    QPixmap pix(400,224);
    pix.fill(QColor("#232629"));
    QPainter p(&pix);
    p.setRenderHint(QPainter::Antialiasing);
    auto fitted=QSizeF(page).scaled(pix.size(),Qt::KeepAspectRatio);
    p.translate((pix.width()-fitted.width())*.5,(pix.height()-fitted.height())*.5);
    p.setClipRect(QRectF({},fitted));
    for(int y=0;y<fitted.height();y+=12) for(int x=0;x<fitted.width();x+=12)
        p.fillRect(x,y,12,12,(x+y)%24?QColor("#b1b5ba"):QColor("#d7dade"));
    p.scale(fitted.width()/page.width(),fitted.height()/page.height());
    drawVector(p,file.art);
    p.end();
    auto *image=new QLabel;
    image->setPixmap(pix);
    box->addWidget(image);
    const auto count=file.art.shapes.size();
    auto *split=new QCheckBox("Separate paths");
    split->setObjectName("svgSeparate");
    split->setFixedHeight(44);
    split->setStyleSheet("QCheckBox::indicator{width:22px;height:22px;}");
    const bool available=!s.artworkScope && count>1 && count+1+s.project.doc.layers.size()<=MaxLayers;
    split->setEnabled(available);
    if(!available) split->setToolTip(s.artworkScope?"Separate paths is available on the timeline.":
        count<=1?"This file has one path.":"There is not enough room for all paths in this timeline.");
    box->addWidget(split);
    auto *summary=new QLabel;
    summary->setObjectName("svgResult");
    summary->setWordWrap(true);
    box->addWidget(summary);
    auto update=[=](bool checked){
        QString text=count==1?"1 editable path":QString("%1 editable paths").arg(count);
        text+=checked?QString(" · %1 rows including the group").arg(count+1):" · One vector layer";
        if (!available) text+="\n"+split->toolTip();
        summary->setText(text);
    };
    update(false);
    QObject::connect(split,&QCheckBox::toggled,&dialog,update);
    if (!file.warnings.isEmpty()) {
        auto *warnings=new QPlainTextEdit(file.warnings.join("\n"));
        warnings->setReadOnly(true);
        warnings->setMaximumHeight(96);
        box->addWidget(warnings);
    }
    auto *buttons=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel);
    buttons->button(QDialogButtonBox::Ok)->setText("Import");
    for (auto *button:buttons->buttons()) button->setMinimumSize(104,44);
    QObject::connect(buttons,&QDialogButtonBox::accepted,&dialog,&QDialog::accept);
    QObject::connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
    box->addWidget(buttons);
    if(dialog.exec()!=QDialog::Accepted) return {};
    return split->isChecked();
}
}
