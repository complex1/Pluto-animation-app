#include "title_editor.h"
#include "pen_text.h"
#include "pen_value.h"
#include <QtWidgets>
#include <algorithm>
#include <array>
#include <cmath>

namespace cel {
namespace {
class Preview final : public QWidget {
    const Title &title;
    const QSize page;
    const QImage background;
    int drag=-1;
    QPointF anchor;
    QRectF original;

    QRectF stage() const {
        auto size=QSizeF(page).scaled(QSizeF(sizeHintForStage()),Qt::KeepAspectRatio);
        return {{(width()-size.width())/2.,(height()-size.height())/2.},size};
    }
    QSize sizeHintForStage() const { return size()-QSize(30,30); }
    double zoom() const { return stage().width()/page.width(); }
    QRectF box() const { return {stage().topLeft()+title.box.topLeft()*zoom(),title.box.size()*zoom()}; }
    static std::array<QPointF,4> corners(const QRectF &b) {
        return {b.topLeft(),b.topRight(),b.bottomRight(),b.bottomLeft()};
    }
    int hit(QPointF p) const {
        const auto b=box();
        const auto nodes=corners(b);
        for (int i=0;i<4;++i) if (QLineF(p,nodes[i]).length()<=8) return i;
        return b.contains(p) ? 4 : -1;
    }
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        p.setBrush(QColor("#11131a"));
        p.setPen(QColor("#323545"));
        p.drawRoundedRect(QRectF(rect()).adjusted(.5,.5,-.5,-.5),8,8);
        const auto frame=stage();
        p.save();
        p.setClipRect(frame);
        p.fillRect(frame,QColor("#292c38"));
        for (int i=0;i<frame.height()/12;++i)
            for (int j=i%2;j<frame.width()/12;j+=2)
                p.fillRect(QRectF(frame.topLeft()+QPointF(12*j,12*i),QSizeF(12,12)),QColor("#343845"));
        p.setRenderHint(QPainter::SmoothPixmapTransform);
        if (!background.isNull()) p.drawImage(frame,background);
        p.translate(frame.topLeft());
        p.scale(zoom(),zoom());
        drawTitle(p,title,progress);
        p.restore();
        const auto b=box();
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(QColor(18,14,34,150),2));
        p.drawRect(b);
        p.setPen(QPen(QColor("#c5afff"),1,Qt::DashLine));
        p.drawRect(b);
        p.setPen(QPen(QColor("#272332"),1));
        p.setBrush(QColor("#d1bcff"));
        for (const auto &pt : corners(b))
            p.drawRoundedRect(QRectF(pt-QPointF(4,4),QSizeF(8,8)),1,1);
    }
    void mousePressEvent(QMouseEvent *event) override {
        if (event->button()!=Qt::LeftButton) return;
        drag=hit(event->position());
        anchor=event->position();
        original=title.box;
        if (drag==4) setCursor(Qt::ClosedHandCursor);
    }
    void mouseMoveEvent(QMouseEvent *event) override {
        if (drag<0 || !(event->buttons()&Qt::LeftButton)) {
            const int hot=hit(event->position());
            setCursor(hot<0 ? Qt::ArrowCursor : hot==4 ? Qt::OpenHandCursor :
                      hot%2 ? Qt::SizeBDiagCursor : Qt::SizeFDiagCursor);
            return;
        }
        auto b=original;
        const auto delta=(event->position()-anchor)/zoom();
        if (drag==4) b.translate(delta);
        else {
            if (drag==0 || drag==3) b.setLeft(std::min(original.left()+delta.x(),original.right()-1));
            else b.setRight(std::max(original.right()+delta.x(),original.left()+1));
            if (drag==0 || drag==1) b.setTop(std::min(original.top()+delta.y(),original.bottom()-1));
            else b.setBottom(std::max(original.bottom()+delta.y(),original.top()+1));
        }
        moved(b);
    }
    void mouseReleaseEvent(QMouseEvent *) override { drag=-1; unsetCursor(); }
public:
    Preview(const Title &title,QSize page,const QImage &background)
        :title(title),page(page),background(background) {
        setMouseTracking(true);
        setMinimumSize(300,215);
        setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Expanding);
    }
    double progress=1.;
    std::function<void(QRectF)> moved;
};

QPushButton *action(const QString &name) {
    auto *button=new QPushButton(name);
    button->setAccessibleName(name);
    button->setAutoDefault(false);
    button->setCursor(Qt::PointingHandCursor);
    return button;
}

QLabel *heading(const QString &text) {
    auto *caption=new QLabel(text);
    caption->setStyleSheet("color:#b9bbce;font-size:11px;font-weight:600;padding-top:3px");
    return caption;
}

QDoubleSpinBox *number(const QString &name,double min,double max,double value,double step=1) {
    auto *box=new QDoubleSpinBox;
    box->setObjectName(name);
    box->setAccessibleName(name);
    box->setDecimals(2);
    box->setRange(min,max);
    box->setValue(value);
    box->setSingleStep(step);
    box->setMinimumWidth(84);
    box->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Preferred);
    box->setKeyboardTracking(false);
    box->setButtonSymbols(QAbstractSpinBox::NoButtons);
    box->setMinimumHeight(34);
    penValue(box);
    return box;
}

void colorButton(QPushButton *button,QColor color) {
    QPixmap swatch(17,17);
    swatch.fill(Qt::transparent);
    QPainter p(&swatch);
    p.setPen(QColor("#9296ac"));
    p.setBrush(color);
    p.drawRoundedRect(0,0,16,16,3,3);
    p.end();
    button->setIcon(QIcon(swatch));
    button->setToolTip(color.name(QColor::HexArgb));
}
} // namespace

bool editTitle(QWidget *parent,Title &title,QSize page,const QImage &backdrop) {
    if (page.isEmpty()) return false;
    auto draft=title;
    if (draft.box.isEmpty()) {
        draft.size=std::clamp(page.height()*.13,1.,2048.);
        draft.box={page.width()*.1,page.height()*.39,page.width()*.8,page.height()*.36};
        if (draft.text.isEmpty()) draft.text="Your title";
    }
    QDialog dialog(parent);
    dialog.setWindowTitle("Text layer");
    dialog.resize(944,588);
    auto *root=new QVBoxLayout(&dialog);
    root->setContentsMargins(18,16,18,14);
    root->setSpacing(12);
    auto *body=new QHBoxLayout;
    root->addLayout(body,1);
    body->setSpacing(17);
    auto *stage=new QVBoxLayout;
    body->addLayout(stage,1);
    stage->setSpacing(10);
    auto *stageRow=new QHBoxLayout;
    auto *hint=heading(QString("PREVIEW    ·    %1 × %2").arg(page.width()).arg(page.height()));
    auto *center=action("Center box");
    stageRow->addWidget(hint);stageRow->addStretch();stageRow->addWidget(center);
    stage->addLayout(stageRow);
    auto *preview=new Preview(draft,page,backdrop);
    preview->setObjectName("titlePreview");
    stage->addWidget(preview,1);
    auto *tip=new QLabel("Drag to position the text. Pull a corner to change the wrapping.");
    tip->setStyleSheet("color:#b0b4c8;");
    tip->setWordWrap(true);
    stage->addWidget(tip);
    auto *scrub=new QHBoxLayout;
    auto *progress=new QSlider(Qt::Horizontal);
    progress->setRange(0,100);
    progress->setValue(100);
    progress->setObjectName("previewReveal");
    progress->setAccessibleName("Preview text reveal");
    progress->setToolTip("Preview the reveal without changing the layer timing");
    auto *percentage=new QLabel("100%");
    percentage->setMinimumWidth(40);
    percentage->setAlignment(Qt::AlignRight|Qt::AlignVCenter);
    scrub->addWidget(new QLabel("Preview reveal"));
    scrub->addWidget(progress,1);
    scrub->addWidget(percentage);
    stage->addLayout(scrub);

    auto *side=new QVBoxLayout;
    body->addLayout(side);
    side->setSpacing(7);
    auto *count=new QLabel;
    count->setStyleSheet("color:#a6abbf;font-size:11px;");
    auto *top=new QHBoxLayout;
    top->addWidget(heading("TEXT"));top->addStretch();top->addWidget(count);
    side->addLayout(top);
    auto *text=new QPlainTextEdit(draft.text);
    text->setObjectName("titleText");
    top->addWidget(penKeyboard(text));
    text->setAccessibleName("Text content");
    text->setMinimumSize(322,70);
    text->setMaximumHeight(140);
    text->setTabChangesFocus(true);
    text->setStyleSheet("QPlainTextEdit{border-radius:5px;border:1px solid #454858;background:#242730;"
                        "color:#f2f1fb;font-size:15px;selection-background-color:#66508c;padding:4px;}"
                        "QPlainTextEdit:focus{border-color:#9a82d5;}");
    side->addWidget(text,1);
    side->addWidget(heading("TYPEFACE"));
    auto *fontRow=new QHBoxLayout;
    side->addLayout(fontRow);
    auto *family=new QComboBox;
    family->setAccessibleName("Font family");
    family->setObjectName("titleFamily");
    family->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    family->setMinimumContentsLength(12);
    auto *load=action("Add font…");
    load->setToolTip("Open a TTF, OTF or TTC for this session. Projects store the family name.");
    fontRow->addWidget(family,1);fontRow->addWidget(load);
    auto *style=new QHBoxLayout;
    side->addLayout(style);
    auto *size=number("titleSize",1,2048,draft.size);
    size->setSuffix(" px");
    auto *bold=action("Bold");
    auto *italic=action("Italic");
    bold->setCheckable(true);bold->setChecked(draft.bold);
    italic->setCheckable(true);italic->setChecked(draft.italic);
    auto *align=new QComboBox;
    align->setObjectName("titleAlign");
    align->setAccessibleName("Alignment");
    align->addItem("Left",int(Qt::AlignLeft));
    align->addItem("Center",int(Qt::AlignHCenter));
    align->addItem("Right",int(Qt::AlignRight));
    align->setCurrentIndex(align->findData(int(draft.alignment)));
    style->addWidget(size,1);style->addWidget(bold);style->addWidget(italic);style->addWidget(align);
    auto *space=new QHBoxLayout;
    side->addLayout(space);
    auto *letters=number("letterSpacing",-1024,1024,draft.letterSpacing,.5);
    auto *lines=number("lineSpacing",.25,5,draft.lineSpacing,.05);
    letters->setSuffix(" px");lines->setSuffix(" ×");
    space->addWidget(new QLabel("Tracking"));space->addWidget(letters,1);
    space->addWidget(new QLabel("Line height"));space->addWidget(lines,1);
    side->addWidget(heading("APPEARANCE"));
    auto *appearance=new QHBoxLayout;
    side->addLayout(appearance);
    auto *fill=action("Fill");
    auto *stroke=action("Outline");
    auto *width=number("outlineWidth",0,256,draft.width,.5);
    width->setSuffix(" px");
    width->setToolTip("Outline thickness");
    appearance->addWidget(fill);appearance->addWidget(stroke);appearance->addWidget(width,1);
    side->addWidget(heading("TEXT BOX    ·    PX"));
    auto *grid=new QGridLayout;
    side->addLayout(grid);
    auto *x=number("boxX",-131072,131072,draft.box.x());
    auto *y=number("boxY",-131072,131072,draft.box.y());
    auto *w=number("boxWidth",.01,32768,draft.box.width());
    auto *h=number("boxHeight",.01,32768,draft.box.height());
    grid->addWidget(new QLabel("X"),0,0);grid->addWidget(x,0,1);
    grid->addWidget(new QLabel("Y"),0,2);grid->addWidget(y,0,3);
    grid->addWidget(new QLabel("Width"),1,0);grid->addWidget(w,1,1);
    grid->addWidget(new QLabel("Height"),1,2);grid->addWidget(h,1,3);
    grid->setColumnStretch(1,1);grid->setColumnStretch(3,1);

    auto *last=new QHBoxLayout;
    auto *status=new QLabel;
    status->setTextFormat(Qt::PlainText);
    status->setWordWrap(true);
    status->setMinimumHeight(32);
    auto *cancel=action("Cancel");
    auto *apply=action("Apply");
    apply->setObjectName("accent");
    last->addWidget(status,1);last->addWidget(cancel);last->addWidget(apply);
    root->addLayout(last);

    QString missing;
    QVector<int> loaded;
    auto fonts=[&] {
        const QSignalBlocker block(family);
        family->clear();
        family->addItem("System default",QString{});
        for (const auto &name : QFontDatabase::families()) family->addItem(name,name);
        int index=family->findData(draft.family);
        missing.clear();
        if (index<0) {
            const auto fallback=QFontInfo(QFont(draft.family)).family();
            missing=QString("Missing %1. Using %2 until you choose another font.").arg(draft.family,fallback);
            family->insertItem(0,draft.family+" (missing)",draft.family);
            index=0;
        }
        family->setCurrentIndex(index);
    };
    fonts();
    auto refresh=[&] {
        colorButton(fill,draft.fill);
        colorButton(stroke,draft.stroke);
        count->setText(QString("%1 / %2").arg(draft.text.size()).arg(MaxTitleLength));
        const bool valid=validTitle(draft);
        apply->setEnabled(valid);
        QString alert;
        if (draft.text.size()>MaxTitleLength) alert="Shorten the text to fit the character limit.";
        else if (!valid) alert="Enter text to continue.";
        else if (!missing.isEmpty() && draft.family==family->itemData(0).toString()) alert=missing;
        else if (!draft.box.intersects(QRectF(QPointF{},page))) alert="The text is off the page. Use Center box to bring it back.";
        else if (titleClipped(draft)) alert="Some text may be clipped. Enlarge the box or reduce the size.";
        else if (!loaded.isEmpty()) alert="Fonts added here last for this session. Install the font locally to keep using it.";
        status->setStyleSheet(alert.isEmpty() ? "color:#ababbd;" : "color:#f6c988;");
        status->setText(alert.isEmpty() ? "Text stays editable. The box clips overflow." : alert);
        preview->update();
    };
    auto place=[&](QRectF b) {
        QSignalBlocker a(x),b1(y),c(w),d(h);
        x->setValue(b.x());y->setValue(b.y());
        w->setValue(b.width());h->setValue(b.height());
        draft.box={x->value(),y->value(),w->value(),h->value()};
        refresh();
    };
    preview->moved=place;
    QObject::connect(center,&QPushButton::clicked,&dialog,[&] {
        auto b=draft.box;
        b.moveCenter({page.width()/2.,page.height()/2.});
        place(b);
    });
    QObject::connect(progress,&QSlider::valueChanged,&dialog,[&](int value) {
        preview->progress=value/100.;
        percentage->setText(QString::number(value)+"%");
        preview->update();
    });
    for (auto *field : {x,y,w,h})
        QObject::connect(field,&QDoubleSpinBox::valueChanged,&dialog,[&]{
            draft.box={x->value(),y->value(),w->value(),h->value()};refresh();
        });
    auto bind=[&](QDoubleSpinBox *box,double Title::*member) {
        QObject::connect(box,&QDoubleSpinBox::valueChanged,&dialog,[&,member](double value){
            draft.*member=value;refresh();
        });
    };
    bind(size,&Title::size);bind(letters,&Title::letterSpacing);bind(lines,&Title::lineSpacing);bind(width,&Title::width);
    QObject::connect(text,&QPlainTextEdit::textChanged,&dialog,[&] {draft.text=text->toPlainText();refresh();});
    QObject::connect(bold,&QPushButton::toggled,&dialog,[&](bool b){draft.bold=b;refresh();});
    QObject::connect(italic,&QPushButton::toggled,&dialog,[&](bool b){draft.italic=b;refresh();});
    QObject::connect(align,&QComboBox::currentIndexChanged,&dialog,[&]{
        draft.alignment=Qt::Alignment(align->currentData().toInt());refresh();
    });
    QObject::connect(family,&QComboBox::currentIndexChanged,&dialog,[&]{
        draft.family=family->currentData().toString();refresh();
    });
    QObject::connect(load,&QPushButton::clicked,&dialog,[&]{
        const auto path=QFileDialog::getOpenFileName(&dialog,"Load a font for this session",{},"Fonts (*.ttf *.otf *.ttc)");
        if (path.isEmpty()) return;
        const int id=QFontDatabase::addApplicationFont(path);
        const auto names=id<0 ? QStringList{} : QFontDatabase::applicationFontFamilies(id);
        if (names.isEmpty()) {
            if (id>=0) QFontDatabase::removeApplicationFont(id);
            QMessageBox::warning(&dialog,"Add font","Could not read this font. Choose a TTF, OTF or TTC file.");
            return;
        }
        loaded.append(id);
        draft.family=names.first();
        titleFontsChanged();
        fonts();
        refresh();
    });
    for (auto *button : {fill,stroke})
        QObject::connect(button,&QPushButton::clicked,&dialog,[&,button]{
            auto &color=button==fill ? draft.fill : draft.stroke;
            auto selected=QColorDialog::getColor(color,&dialog,button->text(),QColorDialog::ShowAlphaChannel);
            if (!selected.isValid()) return;
            color=selected.toRgb();
            if (button==stroke && !draft.width) width->setValue(std::max(1.,draft.size*.04));
            refresh();
        });
    QObject::connect(apply,&QPushButton::clicked,&dialog,&QDialog::accept);
    QObject::connect(cancel,&QPushButton::clicked,&dialog,&QDialog::reject);
    refresh();
    text->setFocus();
    if (title.text.isEmpty()) text->selectAll();
    if (dialog.exec()!=QDialog::Accepted || !validTitle(draft)) {
        for (const auto id : loaded) QFontDatabase::removeApplicationFont(id);
        if (!loaded.isEmpty()) titleFontsChanged();
        return false;
    }
    title=std::move(draft);
    return true;
}
} // namespace cel
