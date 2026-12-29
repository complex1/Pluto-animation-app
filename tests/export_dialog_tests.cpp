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
    void checkPreview(QColor expected,double horizontal=.5) const {
        auto *preview=get<QWidget>("outputPreview");
        QEventLoop loop;
        QTimer poll;
        bool matched=false;
        QObject::connect(&poll,&QTimer::timeout,&loop,[&] {
            const auto image=preview->grab().toImage();
            if (!image.isNull() && image.pixelColor(int(image.width()*horizontal),image.height()/2)==expected) {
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
                                    const std::function<void(Controls)> &test,int begin=0,int end=-1) {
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
    auto result=chooseOutput(nullptr,doc,"Clouds",kind,3,begin,end);
    if (failure) std::rethrow_exception(failure);
    return result;
}

void penRanges(const Document &doc,QDir root) {
    const auto result=visit(doc,root,ExportKind::Gif,[](Controls ui) {
        auto *first=ui.spin("outputFirst"),*last=ui.spin("outputLast");
        for (const auto *id:{"outputName","outputDirectory"})
            CHECK(ui.get<QLineEdit>(id)->findChild<QAction *>("penTextEntry"));
        ui.button("outputLoopRange")->click();
        CHECK(first->value()==3 && last->value()==9 && ui.scrub()->maximum()==6);
        ui.button("outputFull")->click();
        CHECK(first->value()==1 && last->value()==12);
        ui.spin("outputRate")->setValue(12);
        ui.button("outputNext")->click();
        ui.button("outputIn")->click();
        CHECK(first->value()==3 && ui.scrub()->value()==0);
        ui.scrub()->setValue(4);
        ui.button("outputPrevious")->click();
        ui.button("outputOut")->click();
        CHECK(last->value()==9);
        auto *preset=ui.combo("outputSizePreset");
        preset->setCurrentIndex(preset->findData(QSize(80,45)));
        CHECK(ui.spin("outputWidth")->value()==80 && ui.spin("outputHeight")->value()==45);
        ui.button("outputType1")->click();
        CHECK(first->value()==3 && last->value()==9 && ui.box("outputLock")->isChecked());
        ui.button("outputType2")->click();
        ui.button("imageEvery3")->click();
        CHECK(ui.spin("imageStep")->value()==3 && ui.scrub()->maximum()==2);
        ui.scrub()->setValue(1);
        ui.button("outputOut")->click();
        CHECK(last->value()==6);
        ui.combo("outputScope")->setCurrentIndex(1);
        ui.combo("imageContent")->setCurrentIndex(1);
        CHECK(!ui.button("imageEvery3")->isEnabled());
        ui.scrub()->setValue(1);
        ui.button("outputIn")->click();
        CHECK(first->value()==13 && last->value()==18);
        ui.button("outputLoopRange")->click();
        CHECK(ui.combo("outputScope")->currentIndex()==0 && first->value()==3 && last->value()==9);
        ui.combo("imageContent")->setCurrentIndex(0);
        auto *step=ui.spin("imageStep");
        const QPointF p(step->rect().center());
        for (auto type:{QEvent::MouseButtonPress,QEvent::MouseButtonRelease}) {
            QMouseEvent e(type,p,p,p,Qt::LeftButton,type==QEvent::MouseButtonPress?Qt::LeftButton:Qt::NoButton,Qt::NoModifier);
            QApplication::sendEvent(step,&e);
        }
        auto *pad=QApplication::activePopupWidget();
        CHECK(pad && pad->objectName()=="penPad");
        auto *two=pad->findChild<QPushButton *>("pen2"),*apply=pad->findChild<QPushButton *>("penApply");
        CHECK(two && apply);
        two->click();
        apply->click();
        CHECK(step->value()==2);
        ui.accept();
    },2,8);
    CHECK(result && std::holds_alternative<ImageOptions>(*result));
    const auto &o=std::get<ImageOptions>(*result);
    CHECK(o.first==3 && o.last==9 && o.step==2 && o.size==QSize(80,45));
    const auto plan=imagePlan(doc,o);
    CHECK(plan.count==4 && plan.firstName=="Clouds-0003.png" && plan.lastName=="Clouds-0009.png");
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
        CHECK(ui.get<QLabel>("outputNames")->text().contains("skip 11 held"));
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
        const auto names=ui.get<QLabel>("outputNames")->text();
        CHECK(names.contains("F1  →  Shots-000000.jpg") && names.contains("F4  →  Shots-000001.jpg") &&
            names.contains("F7  →  Shots-000002.jpg") && names.contains("F10  →  Shots-000003.jpg"));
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

void delivery(const Document &doc,QDir root) {
    const bool available=reviewMovieError(false).isEmpty();
    auto result=visit(doc,root,ExportKind::ReviewMovie,[&](Controls ui){
        ui.spin("outputFirst")->setValue(3);
        ui.spin("outputLast")->setValue(11);
        ui.spin("outputWidth")->setValue(320);
        ui.box("outputLock")->setChecked(false);
        ui.spin("outputHeight")->setValue(101);
        CHECK(!ui.save()->isEnabled() && ui.button("movieEven")->isVisible());
        ui.button("outputType1")->click();
        CHECK(!ui.button("movieEven")->isVisible() && ui.spin("outputHeight")->value()==101);
        CHECK(ui.get<QLabel>("outputCoverage")->text().contains("Full alpha"));
        ui.button("outputType3")->click();
        CHECK(ui.spin("outputFirst")->value()==3 && ui.spin("outputLast")->value()==11);
        CHECK(ui.spin("outputWidth")->value()==320 && ui.spin("outputHeight")->value()==101);
        CHECK(!ui.box("omitBackground")->isVisible());
        ui.button("movieEven")->click();
        CHECK(ui.spin("outputHeight")->value()==102 && ui.save()->isEnabled()==available);
        if (available) ui.accept();
        else ui.button("outputCancel")->click();
    });
    if (available) {
        CHECK(result);
        const auto &movie=std::get<MovieOptions>(*result);
        CHECK(!movie.proResAlpha && !movie.webmAlpha && !movie.omitBackground && movie.path.endsWith(".mp4"));
    }
    auto art=doc;
    auto &row=art.layers[0];
    row.name="Painted backdrop";
    QImage color(art.size,QImage::Format_ARGB32_Premultiplied);
    color.fill(Qt::blue);
    row.drawings[0].artwork[0].pixels.importImage(color);
    visit(art,root,ExportKind::AlphaMovie,[&](Controls ui){
        ui.checkPreview(Qt::blue);
        CHECK(ui.get<QLabel>("outputAlpha")->text().contains("Fully opaque preview"));
        const auto sources=ui.button("alphaSources")->menu()->actions();
        CHECK(std::any_of(sources.begin(),sources.end(),[](auto *a){return a->text()=="Painted backdrop";}));
        ui.button("outputCancel")->click();
    });
    CHECK(art.layers[0].visible && art.background==Qt::red);
    visit(doc,root,ExportKind::AlphaMovie,[](Controls ui){
        ui.combo("previewMatte")->setCurrentIndex(1);
        ui.checkPreview(Qt::white);
        CHECK(ui.get<QLabel>("outputAlpha")->text().contains("Transparency visible"));
        CHECK(!ui.button("alphaSources")->isVisible());
        ui.button("outputCancel")->click();
    });
    color.fill(QColor(255,0,0,100));
    row.drawings[0].artwork[0].pixels.importImage(color);
    visit(art,root,ExportKind::Gif,[](Controls ui){
        ui.box("omitBackground")->setChecked(true);
        ui.combo("previewMatte")->setCurrentIndex(1);
        ui.button("gifCompare")->click();
        ui.checkPreview(Qt::white,.75);
        const int frame=ui.scrub()->value();
        CHECK(ui.button("gifDrift")->text().contains("8.33 ms"));
        ui.spin("gifCutoff")->setValue(90);
        ui.checkPreview(Qt::red,.75);
        CHECK(frame==ui.scrub()->value());
        ui.button("gifDrift")->click();
        CHECK(ui.scrub()->value()==2);
        ui.button("outputCancel")->click();
    });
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
            ui.scrub()->setValue(1);
            ui.button("outputIn")->click();
            ui.scrub()->setValue(2);
            ui.button("outputOut")->click();
            CHECK(ui.spin("outputFirst")->value()==2 && ui.spin("outputLast")->value()==4);
            if (kind==ExportKind::Images) ui.box("omitBackground")->setChecked(true);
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
    const bool vp9=webmAlphaError(false).isEmpty();
    const auto webm=visit(doc,root,ExportKind::AlphaMovie,[&](Controls ui) {
        ui.box("outputSound")->setChecked(false);
        ui.combo("movieCodec")->setCurrentIndex(2);
        CHECK(ui.save()->isEnabled()==vp9);
        if (vp9) ui.accept();
        else ui.button("outputCancel")->click();
    });
    if (vp9) {
        CHECK(webm && std::holds_alternative<MovieOptions>(*webm));
        const auto &choice=std::get<MovieOptions>(*webm);
        CHECK(choice.webmAlpha && !choice.proResAlpha && !choice.hevcAlpha &&
              choice.omitBackground && choice.path==root.absoluteFilePath("Clouds.webm"));
    }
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
        penRanges(doc,root);
        previewAndCancel(doc,root);
        gif(doc,root);
        images(doc,root);
        movie(doc,root);
        delivery(doc,root);
        CHECK(root.entryList(QDir::AllEntries|QDir::Hidden)==before);
        dispatch(doc,root,ExportKind::Gif,"Demo.gif");
        dispatch(doc,root,ExportKind::Images,"Demo/Demo-0003.png");
        CHECK(QDir(root.filePath("Demo")).entryList({"*.png"})==
              QStringList({"Demo-0002.png","Demo-0003.png","Demo-0004.png"}));
        const QImage last(root.filePath("Demo/Demo-0004.png"));
        CHECK(!last.isNull() && last.pixelColor(0,0).alpha()==0);
        auto sequence=visit(doc,root,ExportKind::Images,[](Controls ui){
            ui.spin("imageStep")->setValue(3);
            ui.spin("imageStart")->setValue(24);
            ui.spin("imagePadding")->setValue(5);
            const auto names=ui.get<QLabel>("outputNames")->text().split('\n');
            CHECK(names==QStringList({"F1  →  Clouds-00024.png","F4  →  Clouds-00025.png",
                                      "F7  →  Clouds-00026.png","F10  →  Clouds-00027.png"}));
            ui.accept();
        });
        CHECK(sequence && writeImageSequence(doc,std::get<ImageOptions>(*sequence)).status==SequenceStatus::Completed);
        CHECK(QDir(root.filePath("Clouds")).entryList({"*.png"}).size()==4 &&
              QFileInfo(root.filePath("Clouds/Clouds-00027.png")).size()>0);
        if (reviewMovieError(false).isEmpty()) dispatch(doc,root,ExportKind::ReviewMovie,"Demo.mp4");
        if (alphaMovieError().isEmpty()) dispatch(doc,root,ExportKind::AlphaMovie,"Demo.mov");
        std::cout<<"Export preview, background jobs, tabs, options, validation, reset, playback and cancellation passed\n";
    } catch (const std::exception &e) {std::cerr<<e.what()<<'\n';return 1;}
}
