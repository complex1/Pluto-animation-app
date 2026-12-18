#include "export_dialog.h"
#include <QtWidgets>
#include <iostream>
#include <stdexcept>

using namespace cel;
#define CHECK(expr) do { if (!(expr)) throw std::runtime_error("Line "+std::to_string(__LINE__)+" " #expr); } while (false)

namespace {
struct Controls {
    QDialog *dialog;
    template<class T> T *get(const char *name) const {
        auto *widget=dialog->findChild<T *>(name);
        CHECK(widget);
        return widget;
    }
    QSpinBox *spin(const char *name) const {return get<QSpinBox>(name);}
    QComboBox *combo(const char *name) const {return get<QComboBox>(name);}
    QCheckBox *box(const char *name) const {return get<QCheckBox>(name);}
    QPushButton *button(const char *name) const {return get<QPushButton>(name);}
    QSlider *scrub() const {return get<QSlider>("outputScrub");}
    QPushButton *save() const {return button("accent");}
    void accept() const {CHECK(save()->isEnabled());save()->click();}

    // The preview is debounced. Wait for its rendered content, not a fixed
    // number of paint events or an assumed refresh rate.
    void checkPreview(QColor expected) const {
        auto *preview=get<QWidget>("outputPreview");
        QEventLoop loop;
        QTimer poll;
        bool matched=false;
        QObject::connect(&poll,&QTimer::timeout,&loop,[&] {
            const auto image=preview->grab().toImage();
            if (!image.isNull() && image.pixelColor(image.rect().center())==expected) {
                matched=true;
                loop.quit();
            }
        });
        poll.start(20);
        QTimer::singleShot(3000,&loop,&QEventLoop::quit);
        loop.exec();
        CHECK(matched);
    }
};

std::optional<OutputSettings> visit(const Document &doc,QDir root,ExportKind kind,
                                    const std::function<void(Controls)> &test) {
    std::exception_ptr failure;
    QTimer::singleShot(0,[&] {
        auto *dialog=qobject_cast<QDialog *>(QApplication::activeModalWidget());
        try {
            CHECK(dialog && dialog->objectName()=="exportDialog");
            Controls ui{dialog};
            ui.get<QLineEdit>("outputDirectory")->setText(QDir::toNativeSeparators(root.path()));
            test(ui);
        } catch (...) {
            failure=std::current_exception();
            if (dialog) dialog->reject();
        }
    });
    auto result=chooseOutput(nullptr,doc,"Clouds",kind,3);
    if (failure) std::rethrow_exception(failure);
    return result;
}

void previewAndCancel(const Document &doc,QDir root) {
    auto result=visit(doc,root,ExportKind::Gif,[](Controls ui) {
        CHECK(ui.button("outputType0")->isChecked() && ui.scrub()->value()==3);
        CHECK(ui.combo("outputScope")->count()==2 && ui.scrub()->maximum()==11);
        ui.checkPreview(Qt::red);
        ui.combo("outputScope")->setCurrentIndex(1);
        CHECK(ui.scrub()->maximum()==17 && ui.scrub()->value()==0);
        ui.scrub()->setValue(12);
        ui.checkPreview(Qt::blue);
        ui.box("omitBackground")->setChecked(true);
        ui.combo("previewMatte")->setCurrentIndex(1);
        ui.checkPreview(Qt::white);
        ui.combo("previewMatte")->setCurrentIndex(2);
        ui.checkPreview(Qt::black);
        ui.box("gifLoop")->setChecked(false);
        ui.scrub()->setValue(ui.scrub()->maximum());
        auto *play=ui.button("outputPlay");
        play->click();
        CHECK(ui.scrub()->value()==0 && play->text()=="Pause");
        QEventLoop loop;
        QObject::connect(ui.scrub(),&QSlider::valueChanged,&loop,&QEventLoop::quit);
        QTimer::singleShot(3000,&loop,&QEventLoop::quit);
        loop.exec();
        CHECK(ui.scrub()->value()>0);
        if (play->text()=="Pause") play->click();
        CHECK(play->text()=="Play");
        ui.button("outputCancel")->click();
    });
    CHECK(!result && doc.activeScene==0 && doc.background==Qt::red);
}

void gif(const Document &doc,QDir root) {
    const auto result=visit(doc,root,ExportKind::Gif,[&](Controls ui) {
        auto *name=ui.get<QLineEdit>("outputName");
        auto *folder=ui.get<QLineEdit>("outputDirectory");
        CHECK(ui.save()->isEnabled());
        for (const auto bad:{"","../outside","CON","existing"}) {
            name->setText(bad);
            CHECK(!ui.save()->isEnabled());
        }
        name->setText("Lighting.GIF");
        folder->setText("relative");
        CHECK(!ui.save()->isEnabled());
        folder->setText(root.path());
        CHECK(ui.save()->isEnabled());
        ui.spin("outputWidth")->setValue(320);
        CHECK(ui.spin("outputHeight")->value()==180);
        ui.box("outputLock")->setChecked(false);
        ui.spin("outputHeight")->setValue(101);
        CHECK(ui.spin("outputWidth")->value()==320);
        ui.spin("outputFirst")->setValue(7);
        ui.spin("outputLast")->setValue(2);
        CHECK(ui.spin("outputLast")->value()==7 && !ui.button("outputPlay")->isEnabled());
        ui.box("gifTransparency")->setChecked(false);
        CHECK(!ui.spin("gifCutoff")->isEnabled() && ui.button("outputMatte")->isVisible());
        ui.button("outputReset")->click();
        CHECK(ui.spin("outputWidth")->value()==160 && ui.spin("outputHeight")->value()==90);
        CHECK(ui.box("outputLock")->isChecked() && ui.spin("outputFirst")->value()==1);
        CHECK(ui.spin("outputLast")->value()==12 && ui.scrub()->value()==3);
        CHECK(ui.box("gifTransparency")->isChecked() && !ui.button("outputMatte")->isVisible());
        CHECK(ui.spin("gifCutoff")->value()==128 && ui.spin("outputRate")->maximum()==MaxFps);
        ui.combo("outputScope")->setCurrentIndex(1);
        ui.spin("outputFirst")->setValue(9);
        ui.spin("outputLast")->setValue(16);
        ui.spin("outputRate")->setValue(12);
        CHECK(ui.scrub()->maximum()==3);
        CHECK(ui.get<QLabel>("stats")->text().contains("12.12 fps"));
        ui.combo("gifPalette")->setCurrentIndex(3);
        ui.spin("outputQuality")->setValue(74);
        ui.spin("gifCutoff")->setValue(91);
        ui.box("gifDither")->setChecked(false);
        ui.box("gifLoop")->setChecked(false);
        ui.box("omitBackground")->setChecked(true);
        ui.accept();
    });
    CHECK(result && std::holds_alternative<GifOptions>(*result));
    const auto &o=std::get<GifOptions>(*result);
    CHECK(o.path==root.absoluteFilePath("Lighting.GIF") && o.first==9 && o.last==16 && o.allScenes);
    CHECK(o.size==doc.size && o.fps==12 && o.depth==5 && o.quality==74);
    CHECK(o.cutoff==91 && !o.dither && !o.loop && o.omitBackground);
}

void images(const Document &doc,QDir root) {
    const auto result=visit(doc,root,ExportKind::Images,[](Controls ui) {
        CHECK(ui.button("outputType2")->isChecked() && ui.combo("imageFormat")->isVisible());
        CHECK(!ui.spin("outputRate")->isVisible() && !ui.combo("gifPalette")->isVisible());
        auto *name=ui.get<QLineEdit>("outputName");
        name->setText("used");
        CHECK(!ui.save()->isEnabled());
        name->setText("Shots");
        CHECK(ui.save()->isEnabled());
        ui.combo("imageContent")->setCurrentIndex(1);
        CHECK(!ui.spin("imageStep")->isEnabled() && !ui.box("omitBackground")->isEnabled());
        CHECK(ui.scrub()->maximum()==0);
        ui.combo("imageContent")->setCurrentIndex(0);
        CHECK(ui.spin("imageStep")->isEnabled() && ui.box("omitBackground")->isEnabled());
        for (int i=0;i<5;++i) {
            ui.combo("imageFormat")->setCurrentIndex(i);
            CHECK(ui.button("outputMatte")->isVisible()==(i==1 || i==3));
            CHECK(ui.spin("jpegQuality")->isVisible()==(i==1));
        }
        ui.combo("imageFormat")->setCurrentIndex(1);
        ui.spin("jpegQuality")->setValue(85);
        ui.spin("imageStep")->setValue(3);
        ui.spin("imageStart")->setValue(0);
        ui.spin("imagePadding")->setValue(6);
        ui.combo("imageSampling")->setCurrentIndex(1);
        CHECK(ui.scrub()->maximum()==3);
        ui.box("omitBackground")->setChecked(true);
        ui.button("outputType0")->click();
        CHECK(!ui.box("omitBackground")->isChecked() && ui.combo("gifPalette")->isVisible());
        ui.button("outputType2")->click();
        CHECK(ui.box("omitBackground")->isChecked());
        ui.accept();
    });
    CHECK(result && std::holds_alternative<ImageOptions>(*result));
    const auto &o=std::get<ImageOptions>(*result);
    CHECK(o.directory==root.path() && o.prefix=="Shots" && !o.allScenes && !o.drawingsOnly);
    CHECK(o.format==ImageFormat::Jpeg && o.quality==85 && o.step==3 && o.start==0 && o.padding==6);
    CHECK(o.nearest && o.omitBackground && o.matte==Qt::white);
    const auto plan=imagePlan(doc,o);
    CHECK(plan.firstName=="Shots-000000.jpg" && plan.lastName=="Shots-000003.jpg");
    const auto drawings=visit(doc,root,ExportKind::Gif,[](Controls ui) {
        ui.button("outputType2")->click();
        ui.combo("imageContent")->setCurrentIndex(1);
        ui.combo("outputScope")->setCurrentIndex(1);
        CHECK(ui.scrub()->maximum()==1);
        ui.accept();
    });
    CHECK(drawings && std::holds_alternative<ImageOptions>(*drawings));
    const auto &d=std::get<ImageOptions>(*drawings);
    CHECK(d.drawingsOnly && d.omitBackground && d.allScenes && d.start==-1);
}

// Go through the real Export button, background job and completion notice.
void dispatch(const Document &doc,QDir root,ExportKind kind,const QString &target) {
    std::exception_ptr failure;
    QWidget host;
    QTimer::singleShot(0,[&]{
        auto *dialog=qobject_cast<QDialog *>(QApplication::activeModalWidget());
        try {
            CHECK(dialog);
            Controls ui{dialog};
            ui.get<QLineEdit>("outputDirectory")->setText(root.path());
            ui.spin("outputLast")->setValue(3);
            ui.accept();
        } catch (...) {
            failure=std::current_exception();
            if (dialog) dialog->reject();
        }
    });
    exportAnimation(&host,doc,"Demo",kind,0);
    if (failure) std::rethrow_exception(failure);
    QEventLoop loop;
    QTimer poll;
    bool success=false;
    QObject::connect(&poll,&QTimer::timeout,&loop,[&] {
        if (auto *message=host.findChild<QMessageBox *>()) {
            success=message->icon()==QMessageBox::Information;
            if (!success) qWarning()<<message->informativeText();
            message->accept();
            loop.quit();
        }
    });
    poll.start(25);
    QTimer::singleShot(15000,&loop,&QEventLoop::quit);
    loop.exec();
    CHECK(success && QFileInfo(root.filePath(target)).size()>0);
}

void movie(const Document &doc,QDir root) {
    const bool available=alphaMovieError().isEmpty();
    const auto result=visit(doc,root,ExportKind::AlphaMovie,[&](Controls ui) {
        CHECK(ui.button("outputType1")->isChecked() && ui.box("outputSound")->isVisible());
        CHECK(ui.box("omitBackground")->isChecked() && !ui.box("gifLoop")->isVisible());
        CHECK(ui.save()->isEnabled()==available);
        if (!available) {
            ui.button("outputType0")->click();
            CHECK(ui.save()->isEnabled());
            ui.button("outputCancel")->click();
            return;
        }
        ui.box("outputSound")->setChecked(false);
        ui.spin("outputRate")->setValue(30);
        ui.spin("outputHeight")->setValue(180);
        ui.accept();
    });
    if (!available) {CHECK(!result);return;}
    CHECK(result && std::holds_alternative<MovieOptions>(*result));
    const auto &o=std::get<MovieOptions>(*result);
    CHECK(o.path==root.absoluteFilePath("Clouds.mov") && o.proResAlpha && o.omitBackground);
    CHECK(!o.sound && o.size==QSize(320,180) && o.fps==30 && o.first==1 && o.last==12);
}
}

int main(int argc,char **argv) {
    QApplication app(argc,argv);
    try {
        QTemporaryDir folder;
        CHECK(folder.isValid());
        QDir root(folder.path());
        CHECK(root.mkdir("used"));
        QFile existing(root.filePath("existing.gif"));
        CHECK(existing.open(QIODevice::WriteOnly|QIODevice::NewOnly));
        existing.close();
        const auto before=root.entryList(QDir::AllEntries|QDir::Hidden);
        auto doc=Document::create(false,{160,90},24,"Clouds",12);
        doc.background=Qt::red;
        CHECK(doc.addScene("Night"));
        doc.background=Qt::blue;
        doc.length=6;
        doc.layers[0].drawings[0].end=6;
        CHECK(doc.switchScene(0) && doc.valid());
        previewAndCancel(doc,root);
        gif(doc,root);
        images(doc,root);
        movie(doc,root);
        CHECK(root.entryList(QDir::AllEntries|QDir::Hidden)==before);
        dispatch(doc,root,ExportKind::Gif,"Demo.gif");
        dispatch(doc,root,ExportKind::Images,"Demo/Demo-0003.png");
        if (alphaMovieError().isEmpty()) dispatch(doc,root,ExportKind::AlphaMovie,"Demo.mov");
        std::cout<<"Export preview, background jobs, tabs, options, validation, reset, playback and cancellation passed\n";
    } catch (const std::exception &e) {std::cerr<<e.what()<<'\n';return 1;}
}
