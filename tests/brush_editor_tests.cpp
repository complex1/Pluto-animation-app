#include "brush_editor.h"
#include "editor_palette.h"
#include "brush_library.h"
#include "model.h"
#include <QtWidgets>
#include <iostream>
#include <type_traits>

using namespace cel;
#define CHECK(expr) do { if (!(expr)) throw std::runtime_error("Line "+std::to_string(__LINE__)+" " #expr); } while (false)
namespace {
struct Controls {
    QDialog *dialog;
    template<class T> T *get(QString name) const {
        auto *w=dialog->findChild<T *>(name);
        CHECK(w);
        return w;
    }
    void click(QString name) const {
        auto *w=get<QPushButton>(name);
        CHECK(w->isEnabled());w->click();
    }
    void tab(int index) const {
        get<QTabWidget>("brushTabs")->setCurrentIndex(index);
    }
    void choose(QString button,QString path,std::function<void(Controls)> review={}) const {
        bool reviewed=false;
        std::exception_ptr failure;
        bool picked=false;
        QObject context;
        QTimer::singleShot(0,&context,[&]{
            auto *dialog=qobject_cast<QFileDialog *>(QApplication::activeModalWidget());
            if (!dialog) return;
            dialog->setDirectory(QFileInfo(path).absolutePath());
            dialog->setFocus();
            dialog->selectFile(path);
            picked=dialog->selectedFiles().value(0)==path;
            if (review) QTimer::singleShot(0,&context,[&]{
                auto *picker=qobject_cast<QDialog *>(QApplication::activeModalWidget());
                try {
                    CHECK(picker && picker->objectName()=="brushPackReview");
                    review({picker});
                    reviewed=true;
                } catch (...) {
                    failure=std::current_exception();
                    if (picker) picker->reject();
                }
            });
            static_cast<QDialog *>(dialog)->done(picked ? QDialog::Accepted : QDialog::Rejected);
        });
        click(button);
        if (failure) std::rethrow_exception(failure);
        CHECK(picked && (!review || reviewed));
    }
    void stroke(quint64 interval=0) const {
        auto *board=get<QWidget>("brushSketch");
        quint64 time=1;
        auto send=[&](QEvent::Type type,QPointF p) {
            const auto buttons=type==QEvent::MouseButtonRelease ? Qt::NoButton : Qt::LeftButton;
            QMouseEvent ev(type,p,p,p,Qt::LeftButton,buttons,Qt::NoModifier,Qt::MouseEventNotSynthesized);
            ev.setTimestamp(time);
            time+=interval;
            QApplication::sendEvent(board,&ev);
        };
        send(QEvent::MouseButtonPress,{20,45});
        send(QEvent::MouseMove,{152,102});
        send(QEvent::MouseButtonRelease,{213,30});
    }
    void draw() const {
        auto *board=get<QWidget>("brushSketch");
        const auto initial=board->grab().toImage();
        stroke();
        const auto marked=board->grab().toImage();
        CHECK(marked!=initial);
        click("brushClear");
        CHECK(board->grab().toImage()==initial);
        click("brushUndo");
        CHECK(board->grab().toImage()==marked);
        click("brushUndo");
        CHECK(board->grab().toImage()==initial);
    }
    void capture(QString name) const {
        auto folder=qEnvironmentVariable("CELSTUDIO_BRUSH_CAPTURE");
        if (!folder.isEmpty()) {
            QApplication::processEvents();
            CHECK(dialog->grab().save(folder+"/"+name+".png"));
        }
    }
};

struct Trial {
    Brush brush;
    double size=16,strength=100;
    bool visit(std::function<void(Controls)> steps,bool accept=true,int tab=0,bool smudging=false) {
        QString error;
        std::exception_ptr failure;
        bool called=false;
        QTimer::singleShot(0,[&]{
            auto *dlg=qobject_cast<QDialog *>(QApplication::activeModalWidget());
            called=true;
            try {
                CHECK(dlg && dlg->objectName()=="brushStudio");
                Controls ui{dlg};
                steps(ui);
                ui.click(accept ? "accent" : "brushCancel");
            } catch (...) {
                failure=std::current_exception();
                if (dlg) dlg->reject();
            }
        });
        const bool result=editBrush(nullptr,brush,size,strength,QColor("#314589"),QColor("#f25741"),error,false,1,tab,false,{},smudging);
        if (failure) std::rethrow_exception(failure);
        CHECK(called && error.isEmpty());
        return result;
    }
};

void pressureGraph() {
    Trial trial{defaultBrush(0),64,100};
    CHECK(trial.visit([](Controls ui){
        ui.tab(2);
        ui.click("pressureEdit");
        auto *graph=ui.get<QWidget>("pressureGraph");
        QApplication::processEvents();
        CHECK(graph->isVisible() && ui.get<QTabWidget>("brushTabs")->currentIndex()==5);
        auto *compare=ui.get<QCheckBox>("pressureCompare");
        const auto single=graph->grab().toImage();
        compare->click();
        CHECK(compare->isChecked() && graph->grab().toImage()!=single);
        compare->click();
        CHECK(graph->grab().toImage()==single);
        const auto r=QRectF(graph->rect()).adjusted(12,12,-12,-12);
        auto pointer=[&](QEvent::Type type,double x,double y){
            const QPointF p{r.left()+x*r.width(),r.bottom()-y*r.height()};
            QMouseEvent event(type,p,p,p,type==QEvent::MouseMove?Qt::NoButton:Qt::LeftButton,
                              type==QEvent::MouseButtonRelease?Qt::NoButton:Qt::LeftButton,Qt::NoModifier);
            QApplication::sendEvent(graph,&event);
        };
        auto *in=ui.get<QDoubleSpinBox>("pressureInput");
        auto *out=ui.get<QDoubleSpinBox>("pressureOutput");
        pointer(QEvent::MouseButtonPress,.25,.25);
        pointer(QEvent::MouseMove,.19,.51);
        pointer(QEvent::MouseButtonRelease,.19,.51);
        CHECK(in->value()==19 && out->value()==51);
        pointer(QEvent::MouseButtonPress,.68,.8);
        pointer(QEvent::MouseButtonRelease,.68,.8);
        CHECK(in->value()==68 && out->value()==80);
        in->setValue(65);
        out->setValue(85);
        ui.capture("pressure-curve");
    }));
    CHECK(trial.brush.pressureCurve.size()==6 && std::abs(trial.brush.pressureAt(.65)-.85)<.0001);
    CHECK(decodeBrush(encodeBrush(trial.brush))==trial.brush);
    CHECK(trial.visit([](Controls ui){
        ui.tab(5);
        ui.get<QComboBox>("dynamicsSection")->setCurrentIndex(5);
        ui.click("pressureDelete");
        ui.click("dynamicsReset");
    }));
    CHECK(trial.brush.pressureCurve.isEmpty() && trial.brush.pressureAt(.65)==.65);
}

void newBrush() {
    const int first=brushNames().size();
    Trial trial{defaultBrush(9),78,62};
    CHECK(!trial.visit([&](Controls ui){
        ui.click("secondaryTip");
        ui.click("brushNew");
        auto *library=ui.get<QListWidget>("brushPresets");
        CHECK(library->count()==first+1 && library->currentRow()==first);
        auto *name=ui.get<QLineEdit>("brushName");
        CHECK(name->text()=="My brush" && name->selectedText()==name->text());
        CHECK(ui.get<QTabWidget>("brushTabs")->currentIndex()==0);
        CHECK(ui.get<QComboBox>("dualTarget")->currentIndex()==0);
        CHECK(!ui.get<QCheckBox>("dualEnabled")->isChecked());
        CHECK(ui.get<QDoubleSpinBox>("wetness")->value()==0);
        CHECK(ui.get<QComboBox>("tipTexture")->currentText()=="Round");
        CHECK(ui.get<QComboBox>("grainTexture")->currentText()=="None");
        CHECK(ui.get<QDoubleSpinBox>("brushWidth")->value()==16);
        CHECK(ui.get<QDoubleSpinBox>("brushStrength")->value()==100);
        name->setText("Discard me");
    },false,4));
    CHECK(trial.brush==defaultBrush(9) && trial.size==78 && trial.strength==62);
    CHECK(trial.visit([&](Controls ui){
        auto *library=ui.get<QListWidget>("brushPresets");
        CHECK(library->count()==first);
        ui.click("brushNew");
        auto *width=ui.get<QDoubleSpinBox>("brushWidth");
        auto *strength=ui.get<QDoubleSpinBox>("brushStrength");
        auto *name=ui.get<QLineEdit>("brushName");
        width->setValue(88);
        ui.get<QComboBox>("tipTexture")->setCurrentIndex(1);
        ui.click("brushReset");
        CHECK(width->value()==16 && ui.get<QComboBox>("tipTexture")->currentText()=="Round");
        name->setText("   ");
        ui.get<QPushButton>("accent")->click();
        CHECK(ui.dialog->isVisible());
        name->setText("Glacier");
        auto *tip=ui.get<QPushButton>("tipSketch");
        auto *grain=ui.get<QPushButton>("grainSketch");
        CHECK(!tip->isEnabled() && !grain->isEnabled());
        ui.stroke();
        ui.click("tipSketch");
        ui.tab(1);
        ui.click("grainSketch");
        ui.click("brushClear");
        CHECK(!tip->isEnabled() && !grain->isEnabled());
        ui.click("brushUndo");
        CHECK(tip->isEnabled() && grain->isEnabled());
        width->setValue(48);
        library->setCurrentRow(0);
        library->setCurrentRow(first);
        CHECK(name->text()=="Glacier" && width->value()==48);
        CHECK(ui.get<QComboBox>("tipTexture")->currentText()=="Custom");
        CHECK(ui.get<QComboBox>("grainTexture")->currentText()=="Custom");
        strength->setValue(73);
    }));
    const auto created=trial.brush;
    CHECK(created.name=="Glacier" && trial.size==48 && trial.strength==73);
    CHECK(!created.tip.isNull() && created.tip==created.grain);
    CHECK(created.tip.width()>created.tip.height());
    CHECK(qGray(created.tip.pixel(0,0))==0);
    int brightest=0;
    for (int y=0;y<created.tip.height();++y)
        for (int x=0;x<created.tip.width();++x)
            brightest=qMax(brightest,qGray(created.tip.pixel(x,y)));
    CHECK(brightest>240);
    Trial reopened;
    CHECK(reopened.visit([&](Controls ui){
        auto *library=ui.get<QListWidget>("brushPresets");
        CHECK(library->count()==first+1 && library->item(first)->text()=="Glacier");
        library->setCurrentRow(first);
    }));
    CHECK(reopened.brush==created && reopened.size==48 && reopened.strength==73);
    CHECK(reopened.visit([&](Controls ui){
        CHECK(ui.get<QListWidget>("brushPresets")->currentRow()==first);
        ui.click("brushNew");
        ui.get<QLineEdit>("brushName")->setText("Glacier");
    }));
    CHECK(reopened.brush.name=="Glacier 2" && reopened.brush.tip.isNull());
    CHECK(reopened.visit([&](Controls ui){
        auto *library=ui.get<QListWidget>("brushPresets");
        CHECK(library->count()==first+2 && library->currentRow()==first+1);
        ui.click("brushDelete");
        library->setCurrentRow(first);
        CHECK(library->currentItem()->text()=="Glacier");
        CHECK(ui.get<QDoubleSpinBox>("brushWidth")->value()==48);
        ui.click("brushDelete");
        library->setCurrentRow(0);
    }));
}

void sizeLimits(const QDir &dir) {
    Trial trial;
    CHECK(trial.visit([&](Controls ui){
        auto *low=ui.get<QSpinBox>("brushMinSize");
        auto *high=ui.get<QSpinBox>("brushMaxSize");
        auto *width=ui.get<QDoubleSpinBox>("brushWidth");
        auto *slider=ui.get<QSlider>("brushWidthSlider");
        auto *list=ui.get<QListWidget>("brushPresets");
        ui.click("brushNew");
        ui.get<QLineEdit>("brushName")->setText("Marker");
        CHECK(low->value()==1 && high->value()==128);
        CHECK(low->maximum()==MaxBrushSize && high->maximum()==MaxBrushSize);
        CHECK(!slider->isVisible() && !high->isVisible());
        ui.click("brushSizeLimits");
        CHECK(high->isVisible() && low->isVisible() && ui.get<QWidget>("brushSketch")->isVisible());
        auto enter=[&](QAbstractSpinBox *spin,QString value,bool commit) {
            auto *row=spin->parentWidget();
            CHECK(row->height()==26);
            const auto point=spin->geometry().center();
            for (auto type:{QEvent::MouseButtonPress,QEvent::MouseButtonRelease}) {
                QMouseEvent event(type,point,row->mapToGlobal(point),Qt::LeftButton,
                    type==QEvent::MouseButtonPress ? Qt::LeftButton : Qt::NoButton,Qt::NoModifier);
                QApplication::sendEvent(row,&event);
            }
            auto *pad=QApplication::activePopupWidget();
            CHECK(pad && pad->objectName()=="penPad");
            auto tap=[pad](QString id) {
                auto *key=pad->findChild<QPushButton *>("pen"+id);
                CHECK(key && key->isEnabled());
                key->click();
            };
            for (QChar digit:value) tap(QString(digit));
            tap(commit ? "Apply" : "Cancel");
        };
        enter(high,"4096",true);
        enter(width,"13",true);
        CHECK(width->value()==13 && slider->maximum()==4096);
        enter(low,"5000",false);
        CHECK(width->value()==13 && high->value()==4096 && low->value()==1);
        high->setValue(MaxBrushSize);
        low->setValue(512);
        CHECK(width->value()==512 && slider->minimum()==512 && slider->maximum()==MaxBrushSize);
        width->setValue(MaxBrushSize);
        CHECK(slider->value()==MaxBrushSize);
        CHECK(!ui.get<QWidget>("brushPreview")->grab().isNull());
        ui.draw();
        ui.click("brushReset");
        CHECK(width->value()==16 && low->value()==1 && high->value()==128);
        low->setValue(40);
        CHECK(width->value()==40 && width->minimum()==40 && slider->minimum()==40);
        high->setValue(24);
        CHECK(low->value()==24 && width->value()==24 && slider->maximum()==24);
        low->setValue(28);
        CHECK(high->value()==28 && width->value()==28);
        high->setValue(72);
        slider->setValue(90);
        CHECK(width->value()==72);
        width->setValue(1);
        CHECK(width->value()==28);
        high->setFocus();
        high->selectAll();
        for (const QChar digit:QString("2048")) {
            QKeyEvent e(QEvent::KeyPress,digit.unicode(),Qt::NoModifier,QString(digit));
            QApplication::sendEvent(high,&e);
        }
        high->interpretText();
        CHECK(high->value()==2048 && slider->maximum()==2048);
        width->setValue(575);
        const int draft=list->currentRow();
        list->setCurrentRow(0);
        CHECK(slider->minimum()==1 && slider->maximum()==128);
        list->setCurrentRow(draft);
        CHECK(slider->minimum()==28 && slider->maximum()==2048 && width->value()==575);
    }));
    CHECK(trial.brush.minSize==28 && trial.brush.maxSize==2048 && trial.size==575);
    Trial restored;
    CHECK(restored.visit([&](Controls ui){
        auto *list=ui.get<QListWidget>("brushPresets");
        list->setCurrentRow(list->count()-1);
        CHECK(ui.get<QLineEdit>("brushName")->text()=="Marker");
        ui.get<QSpinBox>("brushMaxSize")->setValue(35);
        ui.click("brushReset");
        CHECK(ui.get<QSpinBox>("brushMinSize")->value()==28);
        CHECK(ui.get<QSpinBox>("brushMaxSize")->value()==2048);
        CHECK(ui.get<QDoubleSpinBox>("brushWidth")->value()==575);
        ui.click("brushDelete");
        list->setCurrentRow(0);
        // A standalone brush contains no nominal width. Importing it with
        // the previous brush's size must respect the incoming limits.
        QFile raw(dir.filePath("marker.json"));
        CHECK(raw.open(QIODevice::WriteOnly));
        raw.write(QJsonDocument(encodeBrush(trial.brush)).toJson());
        raw.close();
        ui.get<QDoubleSpinBox>("brushWidth")->setValue(10);
        ui.choose("brushImport",raw.fileName());
    }));
    CHECK(restored.size==28 && restored.brush==trial.brush);
    CHECK(!restored.visit([](Controls ui){
        ui.get<QSpinBox>("brushMaxSize")->setValue(30);
    },false));
    CHECK(restored.size==28 && restored.brush==trial.brush);
}

void rectangularTips(const QDir &dir) {
    Trial trial;
    const auto file=dir.filePath("rectangle.celbrush");
    CHECK(trial.visit([&](Controls ui){
        ui.get<QLineEdit>("brushName")->setText("Flat nib");
        auto *tip=ui.get<QComboBox>("tipTexture");
        auto *shape=ui.get<QComboBox>("tipShape");
        ui.get<QSpinBox>("brushMinSize")->setValue(8);
        ui.get<QSpinBox>("brushMaxSize")->setValue(96);
        ui.get<QDoubleSpinBox>("brushWidth")->setValue(32);
        CHECK(ui.get<QComboBox>("grainTexture")->findText("Rectangle")==-1);
        tip->setCurrentText("Chalk");
        ui.get<QCheckBox>("tipInvert")->click();
        ui.tab(5);
        ui.get<QComboBox>("dynamicsSection")->setCurrentText("Shape");
        CHECK(shape->isVisible() && shape->currentText()=="Chalk");
        const auto preview=ui.get<QWidget>("brushPreview")->grab().toImage();
        shape->setCurrentText("Rectangle");
        CHECK(tip->currentText()=="Rectangle" && !ui.get<QCheckBox>("tipInvert")->isEnabled());
        CHECK(ui.get<QWidget>("brushPreview")->grab().toImage()!=preview);
        ui.tab(0);
        ui.capture("rectangle");
        ui.tab(4);
        ui.get<QCheckBox>("dualEnabled")->click();
        ui.click("secondaryTip");
        auto *second=ui.get<QComboBox>("dualTipTexture");
        CHECK(second->currentText()=="Round");
        second->setCurrentText("Rectangle");
        CHECK(ui.get<QComboBox>("dualTipShape")->currentText()=="Rectangle");
        ui.get<QDoubleSpinBox>("dualBrushAngle")->setValue(90);
        ui.choose("brushExport",file);
    }));
    Trial loaded;
    CHECK(loaded.visit([&](Controls ui){
        ui.choose("brushImport",file);
        CHECK(ui.get<QComboBox>("tipTexture")->currentText()=="Rectangle");
        CHECK(ui.get<QComboBox>("dualTipShape")->currentText()=="Rectangle");
    }));
    CHECK(loaded.brush==trial.brush && loaded.brush.dual.enabled);

    // Check actual ink, including the corners, rather than only the preview.
    Stroke stroke;
    stroke.points={{0,{32,32},1,0,0,{}}};
    stroke.width=32;
    stroke.brush=loaded.brush;
    stroke.brush.dual.enabled=false;
    auto checkDab=[&](QRect expected) {
        Surface paper;
        paper.size={64,64};
        paper.replay(stroke);
        const auto tile=paper.tiles.value(0);
        CHECK(tile.size()==paper.size);
        for (int y=0;y<64;++y)
            for (int x=0;x<64;++x)
                CHECK(qAlpha(tile.pixel(x,y))==(expected.contains(x,y) ? 255 : 0));
    };
    checkDab({16,24,32,16});
    static_cast<BrushStamp &>(stroke.brush)=loaded.brush.dual.secondary;
    checkDab({24,16,16,32});
}

void draftSelectionAndSecondarySketch() {
    const int first=brushNames().size();
    Trial trial{defaultBrush(2),41,87};
    CHECK(trial.visit([&](Controls ui){
        auto *library=ui.get<QListWidget>("brushPresets");
        auto *name=ui.get<QLineEdit>("brushName");
        ui.click("brushNew");
        name->setText("Ribbon");
        ui.get<QDoubleSpinBox>("brushStrength")->setValue(50);
        // A single horizontal segment keeps the center free of overlapping caps.
        auto *board=ui.get<QWidget>("brushSketch");
        board->setMinimumWidth(750);
        const QPointF start(20,45),end(720,45);
        QMouseEvent press(QEvent::MouseButtonPress,start,start,start,Qt::LeftButton,Qt::LeftButton,Qt::NoModifier);
        QMouseEvent release(QEvent::MouseButtonRelease,end,end,end,Qt::LeftButton,Qt::NoButton,Qt::NoModifier);
        QApplication::sendEvent(board,&press);
        QApplication::sendEvent(board,&release);
        ui.tab(4);
        ui.get<QCheckBox>("dualEnabled")->click();
        ui.click("secondaryTip");
        ui.click("dualTipSketch");
        ui.tab(1);
        ui.click("dualGrainSketch");
        ui.click("brushNew");
        name->setText("Discard me");
        CHECK(library->count()==first+2 && library->currentRow()==first+1);
        ui.click("brushDelete");
        CHECK(library->count()==first+1 && library->item(first)->text()=="Ribbon");
        CHECK(name->text()==trial.brush.name);
        CHECK(ui.get<QDoubleSpinBox>("brushWidth")->value()==41);
        CHECK(ui.get<QDoubleSpinBox>("brushStrength")->value()==87);
    }));
    CHECK(trial.brush==defaultBrush(2) && trial.size==41 && trial.strength==87);
    Trial reopened;
    CHECK(reopened.visit([&](Controls ui){
        auto *library=ui.get<QListWidget>("brushPresets");
        CHECK(library->count()==first+1);
        library->setCurrentRow(first);
        CHECK(ui.get<QComboBox>("dualTipTexture")->currentText()=="Custom");
        CHECK(ui.get<QComboBox>("dualGrainTexture")->currentText()=="Custom");
    }));
    CHECK(reopened.brush.name=="Ribbon" && reopened.strength==50 && reopened.brush.dual.enabled);
    CHECK(reopened.brush.tip.isNull() && reopened.brush.grain.isNull());
    const auto &secondary=reopened.brush.dual.secondary;
    CHECK(secondary.tip==secondary.grain && secondary.tip.width()==MaxTexture);
    CHECK(secondary.tip.height()>0 && secondary.tip.height()<16);
    const int coverage=qGray(secondary.tip.pixel(MaxTexture/2,secondary.tip.height()/2));
    CHECK(coverage>=125 && coverage<=130);
    CHECK(reopened.visit([](Controls ui){
        ui.click("brushDelete");
        ui.get<QListWidget>("brushPresets")->setCurrentRow(0);
    }));
}

void unavailableLibrary() {
    QSettings prefs(QSettings::IniFormat,QSettings::UserScope,"Cel Studio","brushes");
    prefs.remove("library/v4");
    auto checkDisabled=[&](QByteArray bytes,int count){
        prefs.setValue("library/v3",bytes);
        prefs.sync();
        Trial trial;
        CHECK(trial.visit([&](Controls ui){
            CHECK(ui.get<QListWidget>("brushPresets")->count()==brushNames().size()+count);
            CHECK(!ui.get<QPushButton>("brushNew")->isEnabled());
        }));
        CHECK(prefs.value("library/v3").toByteArray()==bytes);
    };
    checkDisabled("invalid",0);
    QJsonArray items;
    for (int i=0;i<33;++i) {
        auto brush=defaultBrush(0);
        brush.name=QString("Brush %1").arg(i);
        items.append(QJsonObject{{"version",1},{"format","celstudio-brush"},{"brush",encodeBrush(brush)},
                                 {"width",16},{"strength",100}});
    }
    checkDisabled(QJsonDocument(items).toJson(QJsonDocument::Compact),0);
    prefs.remove("library/v3");
    prefs.sync();
}

void library() {
    Trial trial;
    const auto defaults=brushNames().size();
    CHECK(!trial.visit([&](Controls ui) {
        auto *library=ui.get<QListWidget>("brushPresets");
        CHECK(library->count()==defaults && library->currentRow()==0);
        ui.capture("solid");
        library->setCurrentRow(1);
        ui.click("brushDuplicate");
        CHECK(library->count()==defaults+1);
        CHECK(ui.get<QLabel>("brushSaveScope")->text().contains("Library staged"));
        ui.draw();
        ui.get<QDoubleSpinBox>("brushWidth")->setValue(99);
        CHECK(ui.get<QLabel>("brushSaveScope")->text().contains("Preset edited"));
    },false));
    CHECK(trial.brush==defaultBrush(0) && trial.size==16);
    CHECK(trial.visit([&](Controls ui) {
        auto *library=ui.get<QListWidget>("brushPresets");
        CHECK(library->count()==defaults);
        library->setCurrentRow(2);
        ui.capture("tip");
        CHECK(ui.get<QComboBox>("tipTexture")->currentText()==brushNames().at(2));
        ui.get<QCheckBox>("tipFlipX")->click();
        ui.get<QDoubleSpinBox>("brushWidth")->setValue(36);
        ui.get<QDoubleSpinBox>("brushAngle")->setValue(45);
        ui.get<QDoubleSpinBox>("brushStrength")->setValue(88);
        ui.tab(1);
        ui.capture("grain");
        auto before=ui.get<QWidget>("brushPreview")->grab().toImage();
        ui.get<QComboBox>("grainMode")->setCurrentIndex(1);
        ui.get<QDoubleSpinBox>("grainDepth")->setValue(62);
        ui.get<QDoubleSpinBox>("grainMovement")->setValue(39);
        ui.get<QCheckBox>("grainInvert")->click();
        CHECK(ui.get<QWidget>("brushPreview")->grab().toImage()!=before);
        ui.capture("movement");
        ui.tab(2);
        QApplication::processEvents();
        auto *mix=ui.get<QDoubleSpinBox>("brushMix");
        CHECK(mix->visibleRegion().boundingRect().width()>=mix->width()-3);
        mix->setValue(42);
        ui.get<QDoubleSpinBox>("brushHue")->setValue(22);
        ui.get<QComboBox>("brushFrequency")->setCurrentIndex(1);
        ui.get<QSpinBox>("brushSeed")->setValue(281);
        ui.capture("color");
        ui.get<QLineEdit>("brushName")->setText("Coastal pastel");
        ui.click("brushDuplicate");
        CHECK(library->count()==defaults+1 && library->currentItem()->text()=="Coastal pastel");
    }));
    const auto custom=trial.brush;
    CHECK(custom.name=="Coastal pastel" && custom.tip==defaultBrush(2).tip && custom.flipTipX && custom.angle==45);
    CHECK(custom.invertGrain && custom.mode==GrainMode::Stroke && custom.movement==39 && custom.depth==62);
    CHECK(trial.size==36 && trial.strength==88 && custom.seed==281 && custom.mix==42 && custom.hue==22 && custom.perDab);
    Trial second;
    CHECK(second.visit([&](Controls ui){
        auto *library=ui.get<QListWidget>("brushPresets");
        CHECK(library->count()==defaults+1);
        library->setCurrentRow(defaults);
        ui.get<QDoubleSpinBox>("brushWidth")->setValue(99);
        ui.click("brushReset");
        ui.get<QLineEdit>("brushName")->setText("Ocean pastel");
        ui.click("brushSave");
    }));
    auto renamed=custom;renamed.name="Ocean pastel";
    CHECK(second.brush==renamed && second.size==36 && second.strength==88);
    CHECK(second.visit([&](Controls ui){
        auto *library=ui.get<QListWidget>("brushPresets");
        CHECK(library->currentRow()==defaults && library->currentItem()->text()=="Ocean pastel");
        ui.click("brushDelete");
        CHECK(library->count()==defaults);
        library->setCurrentRow(0);
    }));
    CHECK(second.brush==defaultBrush(0));
}

void wetAndDual(const QDir &dir) {
    Trial trial;
    CHECK(!trial.visit([](Controls ui){
        CHECK(ui.get<QTabWidget>("brushTabs")->currentIndex()==3);
        ui.get<QListWidget>("brushPresets")->setCurrentRow(7);
        CHECK(ui.get<QDoubleSpinBox>("wetness")->value()>0);
        ui.click("brushAddPaint");
        ui.capture("wet");
        ui.get<QDoubleSpinBox>("wetness")->setValue(97);
    },false,3));
    CHECK(trial.brush==defaultBrush(0));
    CHECK(trial.visit([](Controls ui){
        auto *library=ui.get<QListWidget>("brushPresets");
        library->setCurrentRow(8);
        auto *sheet=ui.get<QWidget>("brushSketch");
        auto *add=ui.get<QPushButton>("brushAddPaint");
        QApplication::processEvents();
        CHECK(add->isVisible() && !ui.get<QDoubleSpinBox>("wetAttack")->value());
        const auto blank=sheet->grab().toImage();
        ui.click("brushAddPaint");
        CHECK(sheet->grab().toImage()!=blank);
        ui.click("brushUndo");
        CHECK(sheet->grab().toImage()==blank);
        ui.get<QDoubleSpinBox>("wetness")->setValue(0);
        CHECK(add->isVisible());
        auto *swatches=ui.get<QCheckBox>("brushShowPaint");
        auto *preview=ui.get<QWidget>("brushPreview");
        auto dry=preview->grab().toImage();
        swatches->click();
        CHECK(preview->grab().toImage()!=dry);
        swatches->click();
        library->setCurrentRow(7);
        auto *board=ui.get<QWidget>("brushPreview");
        auto original=board->grab().toImage();
        ui.get<QDoubleSpinBox>("wetAttack")->setValue(86);
        ui.get<QDoubleSpinBox>("wetLoad")->setValue(53);
        ui.get<QDoubleSpinBox>("wetness")->setValue(67);
        CHECK(board->grab().toImage()!=original);
        ui.get<QDoubleSpinBox>("wetnessPressure")->setValue(-45);
        ui.get<QDoubleSpinBox>("wetnessJitter")->setValue(27);
        ui.get<QDoubleSpinBox>("attackPressure")->setValue(44);
        ui.get<QDoubleSpinBox>("attackRotation")->setValue(65);
        ui.get<QDoubleSpinBox>("attackTilt")->setValue(21);
        ui.get<QDoubleSpinBox>("attackJitter")->setValue(23);
        ui.tab(4);
        ui.get<QCheckBox>("dualEnabled")->click();
        CHECK(add->isVisible());
        auto *linked=ui.get<QCheckBox>("wetWithDual");
        auto *wetness=ui.get<QSpinBox>("linkedWetness");
        CHECK(linked->isVisible() && linked->isEnabled() && wetness->value()==67);
        wetness->setValue(0);
        CHECK(!linked->isEnabled() && linked->isChecked());
        wetness->setValue(67);
        CHECK(linked->isEnabled());
        ui.tab(3);
        auto *combined=ui.get<QCheckBox>("wetWithDual");
        CHECK(combined->isVisible() && combined->isChecked() && ui.get<QDoubleSpinBox>("wetness")->isEnabled());
        const auto wetPair=board->grab().toImage();
        combined->click();
        CHECK(board->grab().toImage()!=wetPair);
        CHECK(!linked->isChecked() && wetness->value()==67);
        combined->click();
        CHECK(board->grab().toImage()==wetPair);
        auto *tool=ui.get<QComboBox>("mixingTool");
        tool->setCurrentIndex(1);
        auto *blend=ui.get<QComboBox>("smudgeBlend");
        CHECK(blend->isVisible() && board->grab().toImage()!=wetPair);
        blend->setCurrentIndex(blend->findData(int(Blend::Overlay)));
        ui.get<QDoubleSpinBox>("smudgeWetness")->setValue(79);
        ui.get<QDoubleSpinBox>("smudgePressure")->setValue(14);
        ui.get<QDoubleSpinBox>("smudgeJitter")->setValue(9);
        QApplication::processEvents();
        ui.click("brushAddPaint");
        const auto paint=sheet->grab().toImage();
        ui.stroke();
        CHECK(sheet->grab().toImage()!=paint);
        ui.capture("smudge-dual");
        ui.click("brushUndo");
        CHECK(sheet->grab().toImage()==paint);
        ui.click("brushUndo");
        tool->setCurrentIndex(0);
        ui.tab(4);
        ui.get<QCheckBox>("dualEnabled")->click();
        ui.draw();
    },true,3));
    auto wash=defaultBrush(7);
    wash.wet=WetMix{67,86,53,-45,27,44,21,65,23};
    wash.smudge={79,14,9,Blend::Overlay};
    CHECK(trial.brush==wash);
    CHECK(!trial.visit([](Controls ui){
        CHECK(ui.get<QComboBox>("mixingTool")->currentIndex()==1);
        CHECK(ui.get<QComboBox>("smudgeBlend")->currentData().toInt()==int(Blend::Overlay));
        CHECK(ui.get<QDoubleSpinBox>("smudgeWetness")->value()==79);
        ui.get<QDoubleSpinBox>("smudgeWetness")->setValue(25);
    },false,3,true));
    CHECK(trial.brush==wash);
    const auto file=dir.filePath("dual.celbrush");
    const auto texture=dir.filePath("dual-tip.png");
    QImage custom({27,55},QImage::Format_Grayscale8);custom.fill(170);
    CHECK(custom.save(texture));
    CHECK(trial.visit([&](Controls ui){
        auto *library=ui.get<QListWidget>("brushPresets");
        library->setCurrentRow(9);
        auto *board=ui.get<QWidget>("brushPreview");
        ui.capture("dual");
        auto original=board->grab().toImage();
        CHECK(ui.get<QCheckBox>("dualEnabled")->isChecked());
        ui.get<QComboBox>("dualMode")->setCurrentIndex(int(DualMode::Screen));
        ui.get<QDoubleSpinBox>("dualSize")->setValue(154);
        CHECK(board->grab().toImage()!=original);
        ui.get<QComboBox>("dualPreset")->setCurrentIndex(3);
        ui.get<QSpinBox>("dualSeed")->setValue(1291);
        ui.click("secondaryTip");
        auto *target=ui.get<QComboBox>("dualTarget");
        CHECK(target->currentIndex()==1 && target->isVisible());
        CHECK(ui.get<QComboBox>("dualTipTexture")->currentText()==brushNames().at(3));
        ui.get<QDoubleSpinBox>("dualBrushSpacing")->setValue(63);
        ui.get<QDoubleSpinBox>("dualBrushAngle")->setValue(47);
        ui.choose("dualTipImport",texture);
        ui.capture("second-tip");
        ui.tab(1);
        ui.get<QComboBox>("dualGrainMode")->setCurrentIndex(1);
        ui.get<QDoubleSpinBox>("dualGrainMovement")->setValue(54);
        ui.get<QDoubleSpinBox>("dualGrainDepth")->setValue(35);
        ui.capture("second-grain");
        target->setCurrentIndex(0);
        ui.tab(0);
        ui.get<QDoubleSpinBox>("brushSpacing")->setValue(28);
        ui.tab(4);
        ui.draw();
        ui.choose("brushExport",file);
        ui.get<QLineEdit>("brushName")->setText("Wet and dual");
        ui.click("brushDuplicate");
    },true,4));
    auto layered=defaultBrush(9);
    layered.name="Wet and dual";
    layered.spacing=28;
    layered.dual.secondary=defaultBrush(3);
    layered.dual.secondary.seed=1291;
    layered.dual.secondary.spacing=63;
    layered.dual.secondary.angle=47;
    layered.dual.secondary.tip=custom;
    layered.dual.secondary.mode=GrainMode::Stroke;
    layered.dual.secondary.movement=54;
    layered.dual.secondary.depth=35;
    layered.dual.size=154;
    layered.dual.mode=DualMode::Screen;
    CHECK(trial.brush==layered);
    CHECK(QFile::remove(texture));
    Trial loaded;
    CHECK(loaded.visit([&](Controls ui){
        ui.choose("brushImport",file);
        ui.get<QLineEdit>("brushName")->setText(layered.name);
    }));
    CHECK(loaded.brush==layered);
    CHECK(trial.visit([](Controls ui){
        CHECK(ui.get<QListWidget>("brushPresets")->currentRow()==brushNames().size());
        ui.click("brushDelete");
    }));
}
void dynamics(const QDir &dir) {
    Trial trial;
    CHECK(!trial.visit([](Controls ui){
        auto *tabs=ui.get<QTabWidget>("brushTabs");
        auto *section=ui.get<QComboBox>("dynamicsSection");
        auto *library=ui.get<QListWidget>("brushPresets");
        auto *width=ui.get<QDoubleSpinBox>("brushWidth");
        CHECK(tabs->currentIndex()==5);
        library->setCurrentRow(11);
        CHECK(tabs->currentIndex()==5 && section->currentIndex()==0 && width->value()==48);
        ui.capture("spray");
        ui.tab(0);
        library->setCurrentRow(12);
        CHECK(tabs->currentIndex()==5 && section->currentIndex()==4 && width->value()==46);
        ui.capture("chisel");
        library->setCurrentRow(13);
        CHECK(tabs->currentIndex()==5 && section->currentIndex()==3 && width->value()==82);
        ui.capture("mist");
        ui.get<QDoubleSpinBox>("flowSpeed")->setValue(65);
    },false,5));
    CHECK(trial.brush==defaultBrush(0));
    const auto file=dir.filePath("dynamics.celbrush");
    CHECK(trial.visit([&](Controls ui){
        ui.click("brushNew");
        ui.get<QLineEdit>("brushName")->setText("Speckle");
        ui.tab(5);
        auto *section=ui.get<QComboBox>("dynamicsSection");
        auto spin=[&](QString name){return ui.get<QDoubleSpinBox>(name);};
        section->setCurrentIndex(1);
        spin("sizeSpeed")->setValue(-100);
        auto *pad=ui.get<QWidget>("brushSketch");
        ui.stroke(10);
        const auto quick=pad->grab().toImage();
        ui.click("brushUndo");
        ui.stroke(650);
        CHECK(pad->grab().toImage()!=quick);
        ui.click("brushUndo");
        ui.click("dynamicsReset");
        CHECK(spin("sizeSpeed")->value()==0 && spin("sizePressure")->value()==100);
        spin("sizeMaximum")->setValue(28);
        CHECK(spin("sizeBase")->value()==28);
        spin("sizeMinimum")->setValue(43);
        CHECK(spin("sizeBase")->value()==43 && spin("sizeMaximum")->value()==43);
        spin("sizeBase")->setValue(35);
        CHECK(spin("sizeMinimum")->value()==35);
        ui.click("dynamicsReset");
        section->setCurrentIndex(0);
        CHECK(!spin("scatterAngle")->isVisible());
        ui.get<QComboBox>("scatterDirection")->setCurrentIndex(3);
        CHECK(spin("scatterAngle")->isVisible());
        spin("scatterAngle")->setValue(-42);
        ui.get<QSlider>("stampCountSlider")->setValue(4);
        CHECK(ui.get<QSpinBox>("stampCount")->value()==4);
        spin("countJitter")->setValue(45);
        spin("scatter")->setValue(133);
        spin("scatterTilt")->setValue(-29);
        spin("scatterPressure")->setValue(19);
        section->setCurrentIndex(2);
        spin("opacityBase")->setValue(58);
        spin("opacityPressure")->setValue(-35);
        spin("opacityRoll")->setValue(22);
        section->setCurrentIndex(3);
        spin("flowBase")->setValue(48);
        spin("flowJitter")->setValue(37);
        ui.tab(4);
        ui.get<QCheckBox>("dualEnabled")->click();
        ui.tab(5);
        auto *target=ui.get<QComboBox>("dualTarget");
        CHECK(target->isVisible());
        target->setCurrentIndex(1);
        CHECK(spin("dualFlowBase")->isVisible() && spin("dualFlowBase")->value()==100);
        spin("dualFlowTilt")->setValue(-45);
        section->setCurrentIndex(4);
        spin("dualCompression")->setValue(62);
        spin("dualStretch")->setValue(30);
        spin("dualRotationRoll")->setValue(43);
        spin("dualShift")->setValue(-19);
        spin("dualGradation")->setValue(30);
        spin("dualBleed")->setValue(15);
        target->setCurrentIndex(0);
        CHECK(spin("compression")->value()==0);
        ui.choose("brushExport",file);
    }));
    const auto &d=trial.brush.dynamics;
    CHECK(d.count==4 && d.countJitter==45 && d.scatter==133 && d.direction==ScatterMode::Fixed);
    CHECK(d.scatterTilt==-29 && d.scatterPressure==19 && d.scatterAngle==-42);
    CHECK(d.size==StampDynamics{}.size && d.opacity.base==58 && d.opacity.pressure==-35 && d.opacity.roll==22);
    CHECK(d.flow.base==48 && d.flow.jitter==37 && d.compression==0);
    const auto &secondary=trial.brush.dual.secondary.dynamics;
    CHECK(secondary.flow.tilt==-45 && secondary.compression==62 && secondary.stretch==30);
    CHECK(secondary.rotationRoll==43 && secondary.shift==-19 && secondary.gradation==30 && secondary.bleed==15);
    Trial loaded;
    CHECK(loaded.visit([](Controls ui){
        ui.get<QListWidget>("brushPresets")->setCurrentRow(brushNames().size());
    }));
    CHECK(loaded.brush==trial.brush);
    CHECK(loaded.visit([&](Controls ui){
        ui.click("brushDelete");
        ui.choose("brushImport",file);
    }));
    CHECK(loaded.brush==trial.brush);
}
void collections(const QDir &root) {
    using DragPosition=std::conditional_t<(QT_VERSION>=QT_VERSION_CHECK(6,12,0)),QPointF,QPoint>;
    QSettings prefs(QSettings::IniFormat,QSettings::UserScope,"Cel Studio","brushes");
    prefs.clear();prefs.sync();
    Trial trial;
    const auto native=root.filePath("Forest.celbrushes");
    const auto out=root.filePath("Shared.celbrushes");
    const BrushPack source{"Forest",{{defaultBrush(2),32,100},{defaultBrush(7),51,83},{defaultBrush(13),46,90}}};
    QString error;
    QFile original(native);
    CHECK(original.open(QIODevice::WriteOnly));
    const auto bytes=encodePack(source,error);
    CHECK(bytes.size()>0 && original.write(bytes)==bytes.size());
    original.close();
    auto press=[](QWidget *w,int key,Qt::KeyboardModifiers mods=Qt::NoModifier){
        QKeyEvent event(QEvent::KeyPress,key,mods);
        QApplication::sendEvent(w,&event);
    };
    auto import=[&](Controls ui) {
        ui.choose("brushImport",native,[](Controls picker){
            auto *list=picker.get<QListWidget>("brushChoices");
            CHECK(list->count()==3);
            picker.click("brushPackNone");
            CHECK(!picker.get<QPushButton>("brushPackAdd")->isEnabled());
            picker.click("brushPackAll");
            list->item(2)->setCheckState(Qt::Unchecked);
            picker.click("brushPackAdd");
        });
        auto *list=ui.get<QListWidget>("brushPresets");
        CHECK(list->count()==2 && list->item(0)->text()=="Dry pastel 2" && list->item(1)->text()=="Wet wash 2");
        CHECK(ui.get<QComboBox>("brushCategory")->currentData()=="Forest");
        press(list,Qt::Key_Space);
        press(list,Qt::Key_Down,Qt::AltModifier);
        CHECK(list->currentRow()==1 && list->currentItem()->text()=="Dry pastel 2");
        CHECK(list->item(0)->text()=="Wet wash 2");
        auto *search=ui.get<QLineEdit>("brushSearch");
        search->setText("WET");
        CHECK(list->count()==1 && list->item(0)->text()=="Wet wash 2");
        search->setText("zzzz");
        CHECK(!list->count() && !ui.get<QPushButton>("brushExportPack")->isEnabled());
        search->clear();
        CHECK(list->currentRow()==1);
    };
    CHECK(!trial.visit(import,false));
    CHECK(!prefs.contains("library/v4"));
    CHECK(trial.visit([&](Controls ui) {
        auto *list=ui.get<QListWidget>("brushPresets");
        ui.choose("brushImport",native,[](Controls review){review.click("brushPackCancel");});
        CHECK(list->count()==brushNames().size());
        // A file from Finder is a copy. Canceling the review must leave the
        // collection and current brush alone.
        QMimeData mime;
        mime.setUrls({QUrl::fromLocalFile(native)});
        QDragEnterEvent enter(DragPosition(5,5),Qt::CopyAction,&mime,Qt::LeftButton,Qt::NoModifier);
        QApplication::sendEvent(list->viewport(),&enter);
        CHECK(enter.isAccepted());
        QDropEvent drop({5,5},Qt::CopyAction,&mime,Qt::LeftButton,Qt::NoModifier);
        QApplication::sendEvent(list->viewport(),&drop);
        CHECK(drop.isAccepted() && drop.dropAction()==Qt::CopyAction);
        bool reviewed=false;
        QObject context;
        QTimer::singleShot(0,&context,[&]{
            auto *review=qobject_cast<QDialog *>(QApplication::activeModalWidget());
            if (review && review->objectName()=="brushPackReview") {
                reviewed=true;
                review->reject();
            }
        });
        QApplication::processEvents();
        CHECK(reviewed && list->count()==brushNames().size());
        import(ui);
        ui.choose("brushExportPack",out);
        auto *category=ui.get<QComboBox>("brushCategory");
        category->setCurrentIndex(1);
        CHECK(list->count()==1 && list->currentItem()->text()=="Dry pastel 2");
    }));
    QFile exported(out);
    CHECK(exported.open(QIODevice::ReadOnly));
    const auto pack=decodePack(exported.readAll(),error);
    CHECK(pack && pack->name=="Forest" && pack->presets.size()==2);
    CHECK(pack->presets.first().brush.name=="Wet wash 2" && pack->presets.first().strength==83);
    CHECK(pack->presets.last().brush==trial.brush && trial.size==32);
    CHECK(trial.visit([&](Controls ui){
        auto *list=ui.get<QListWidget>("brushPresets");
        auto *category=ui.get<QComboBox>("brushCategory");
        category->setCurrentIndex(2);
        CHECK(list->count()==1 && list->item(0)->text()=="Dry pastel 2");
        category->setCurrentIndex(category->findData("Forest"));
        CHECK(list->count()==2 && list->currentRow()==1);
        list->setCurrentRow(0);
        CHECK(ui.get<QDoubleSpinBox>("brushWidth")->value()==51);
        QObject context;
        QTimer::singleShot(0,&context,[]{
            if (auto *input=qobject_cast<QInputDialog *>(QApplication::activeModalWidget())) {
                input->setTextValue("Painting");
                input->accept();
            }
        });
        ui.click("brushNewFolder");
        CHECK(category->currentData()=="Painting" && list->count()==0);
        ui.click("brushNew");
        ui.get<QLineEdit>("brushName")->setText("Watercolor");
        CHECK(list->count()==1);
        category->setCurrentIndex(0);
        list->setCurrentRow(0);
    }));
    const auto library=loadBrushLibrary();
    CHECK(library && library->folders==QStringList({"Forest","Painting"}));
    CHECK(library->entries.last().folder=="Painting" && library->entries.last().preset.brush.name=="Watercolor");
    CHECK(library->entries.first().recent==1);
    CHECK(library->entries.at(brushNames().size()+1).favorite);
    CHECK(library->entries.at(brushNames().size()+1).recent==2);

    // A legacy computed 40 px round brush. The compatibility report must
    // appear before the import can change the collection.
    QFile abr(root.filePath("Ink.abr"));
    CHECK(abr.open(QIODevice::WriteOnly));
    QDataStream stream(&abr);
    stream<<quint16(1)<<quint16(1)<<quint16(1)<<quint32(14)<<quint32(0)
          <<quint16(15)<<quint16(40)<<quint16(100)<<qint16(0)<<quint16(80);
    abr.close();
    CHECK(trial.visit([&](Controls ui){
        ui.choose("brushImport",abr.fileName(),[](Controls review){
            CHECK(review.get<QLabel>("brushCompatibility")->text().contains("Photoshop"));
            review.get<QCheckBox>("brushPackWarnings")->click();
            auto *choices=review.get<QListWidget>("brushChoices");
            CHECK(choices->count()==1 && !choices->item(0)->isHidden() && choices->item(0)->text().contains("⚠"));
            review.click("brushPackAdd");
        });
        CHECK(ui.get<QComboBox>("brushCategory")->currentData()=="Ink");
        ui.get<QComboBox>("brushCategory")->setCurrentText("Conversion warnings");
        CHECK(ui.get<QListWidget>("brushPresets")->count()==1 && ui.get<QLabel>("brushConversion")->isVisible());
    }));
    CHECK(!trial.brush.tip.isNull() && trial.size==40);
    prefs.clear();
    prefs.sync();
}
void oldLibrary(int version) {
    const auto brush=defaultBrush(version==1 ? 2 : version==2 ? 7 : 13);
    const auto key=QString("library/v%1").arg(version);
    QJsonArray items{QJsonObject{{"version",1},{"format","celstudio-brush"},{"brush",encodeBrush(brush)},
                                  {"width",77},{"strength",90}}};
    const auto legacy=QJsonDocument(items).toJson(QJsonDocument::Compact);
    {
        QSettings prefs(QSettings::IniFormat,QSettings::UserScope,"Cel Studio","brushes");
        prefs.remove("library/v4");
        prefs.remove("library/v3");
        prefs.setValue(key,legacy);
        prefs.sync();
    }
    Trial trial;
    CHECK(trial.visit([](Controls ui){
        ui.get<QListWidget>("brushPresets")->setCurrentRow(brushNames().size());
        CHECK(ui.get<QDoubleSpinBox>("brushWidth")->value()==77);
        ui.get<QLineEdit>("brushName")->setText("Migrated");
        ui.click("brushSave");
    }));
    QSettings prefs(QSettings::IniFormat,QSettings::UserScope,"Cel Studio","brushes");
    auto expected=brush;
    expected.name="Migrated";
    CHECK(trial.brush==expected);
    CHECK(prefs.value(key).toByteArray()==legacy);
    CHECK(prefs.value("library/v4").toByteArray().contains("Migrated"));
}
void exchange(const QDir &root) {
    const auto source=root.filePath("tip.png"),path=root.filePath("new.celbrush");
    QImage tip(125,75,QImage::Format_Grayscale8);
    for (int y=0;y<tip.height();++y)
        for (int x=0;x<tip.width();++x) tip.scanLine(y)[x]=x+y;
    CHECK(tip.save(source));
    Trial original;
    CHECK(original.visit([&](Controls ui){
        ui.get<QListWidget>("brushPresets")->setCurrentRow(1);
        ui.get<QLineEdit>("brushName")->setText("Scraper");
        ui.get<QDoubleSpinBox>("brushStrength")->setValue(76);
        ui.choose("tipImport",source);
        CHECK(ui.get<QComboBox>("tipTexture")->currentText()=="Custom");
        ui.choose("brushExport",path);
    }));
    CHECK(original.brush.tip==tip && QFileInfo::exists(path));
    CHECK(QFile::remove(source));
    Trial loaded;
    CHECK(loaded.visit([&](Controls ui){
        ui.choose("brushImport",path);
        CHECK(ui.get<QLineEdit>("brushName")->text()=="Scraper");
        CHECK(ui.get<QComboBox>("tipTexture")->currentText()=="Custom");
        QFile bad(root.filePath("bad.json"));
        CHECK(bad.open(QIODevice::WriteOnly));
        bad.write("{\"version\":1}");bad.close();
        ui.choose("brushImport",bad.fileName());
    }));
    CHECK(loaded.brush==original.brush && loaded.size==original.size && loaded.strength==76);
}
}

int main(int argc,char **argv) {
    QApplication::setAttribute(Qt::AA_DontUseNativeDialogs);
    QApplication app(argc,argv);
    app.setStyle("Fusion");
    setEditorPalette(app);
    QStandardPaths::setTestModeEnabled(true);
    QTemporaryDir local;
    if (!local.isValid()) return 1;
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(QSettings::IniFormat,QSettings::UserScope,local.path());
    QSettings::setPath(QSettings::IniFormat,QSettings::SystemScope,local.path());
    try {
        pressureGraph();
        newBrush();
        sizeLimits(QDir(local.path()));
        rectangularTips(QDir(local.path()));
        draftSelectionAndSecondarySketch();
        unavailableLibrary();
        library();
        exchange(QDir(local.path()));
        wetAndDual(QDir(local.path()));
        dynamics(QDir(local.path()));
        collections(QDir(local.path()));
        oldLibrary(1);
        oldLibrary(2);
        oldLibrary(3);
        std::cout<<"Brush creation, sketch textures, previews, sketch history, wet mix, dual stamps, dynamics, speed, library migration, folders, ABR review, ordering, favorites, search and pack exchange passed\n";
    } catch (const std::exception &e) {std::cerr<<e.what()<<"\n";return 1;}
}
