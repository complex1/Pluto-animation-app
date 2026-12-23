#include "dialogs.h"
#include "canvas_size.h"
#include "expand_canvas.h"
#include <QtWidgets>

namespace cel {
namespace {
QSpinBox *spinBox(int minimum, int maximum, int value) {
    auto *box = new QSpinBox;
    box->setRange(minimum, maximum);
    box->setValue(value);
    return box;
}

QDialogButtonBox *buttons(QDialog &dialog, QFormLayout *form, const QString &label) {
    auto *controls = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    controls->button(QDialogButtonBox::Ok)->setText(label);
    QObject::connect(controls, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    QObject::connect(controls, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    form->addRow(controls);
    return controls;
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

std::optional<Document> newDocument(QWidget *parent,const QString &folder,
                                    const std::function<QString(const QString &)> &nameError) {
    QDialog dialog(parent);
    dialog.setWindowTitle("New project");
    dialog.setMinimumWidth(430);
    auto *form = new QFormLayout(&dialog);
    QString suggested="Untitled";
    if (!folder.isEmpty()) {
        const QDir dir(folder);
        for (int n=2;dir.exists(suggested+".celproj");++n) suggested="Untitled "+QString::number(n);
        const auto location=QDir::toNativeSeparators(folder);
        auto *destination=new QLabel;
        destination->setTextFormat(Qt::PlainText);
        destination->setText(destination->fontMetrics().elidedText(location,Qt::ElideMiddle,292));
        destination->setToolTip(location);
        form->addRow("Save in",destination);
    }
    auto *name = new QLineEdit(suggested);
    name->setObjectName("projectName");
    name->selectAll();
    name->setMaxLength(120);
    form->addRow("Name", name);
    auto *preset = new QComboBox;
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
    auto *opaque = new QCheckBox("Solid background");
    auto *color = colorButton(&dialog, Qt::white);
    color->setEnabled(false);
    QObject::connect(opaque, &QCheckBox::toggled, color, &QPushButton::setEnabled);
    form->addRow(opaque, color);
    auto *extend=new QCheckBox("Start with a larger drawing canvas");
    extend->setObjectName("startExpanded");
    form->addRow(extend);
    auto *controls = buttons(dialog, form, "Create");
    auto validate = [=] {
        const bool valid = !name->text().trimmed().isEmpty() &&
            Document::supports({width->value(), height->value()}, fps->value());
        controls->button(QDialogButtonBox::Ok)->setEnabled(valid);
    };
    QObject::connect(name, &QLineEdit::textChanged, &dialog, validate);
    QObject::connect(fps, &QSpinBox::valueChanged, &dialog, validate);
    validate();
    while (dialog.exec()==QDialog::Accepted) {
        if (nameError) {
            const auto error=nameError(name->text());
            if (!error.isEmpty()) {
                QMessageBox::warning(parent,"New project",error);
                name->setFocus();
                name->selectAll();
                continue;
            }
        }
        auto doc=Document::create(false,{width->value(),height->value()},fps->value(),name->text(),length->value());
        if (opaque->isChecked()) doc.background=color->property("value").value<QColor>();
        if (!extend->isChecked()) return doc;
        const auto extra=chooseCanvasExtension(parent,doc,0);
        if (!extra) continue;
        QString error;
        if (expandCanvas(doc,*extra,error)) return doc;
        QMessageBox::warning(parent,"Extend canvas",error);
    }
    return {};
}

QImage placeImage(QWidget *parent, const QString &file, QSize size) {
    QImageReader reader(file);
    reader.setAutoTransform(true);
    const auto format = reader.format().toLower();
    if (format != "png" && format != "jpg" && format != "jpeg") {
        QMessageBox::warning(parent, "Import background", "Choose a PNG or JPEG image.");
        return {};
    }
    QImage source = reader.read();
    if (source.isNull()) {
        QMessageBox::warning(parent, "Import background", reader.errorString());
        return {};
    }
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
