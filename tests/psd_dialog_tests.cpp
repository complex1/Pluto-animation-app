#include "psd_dialog.h"
#include "psd_document.h"
#include <QtWidgets>
#include <iostream>
using namespace cel;
#define CHECK(test) do { if (!(test)) throw std::runtime_error("Line "+std::to_string(__LINE__)+" " #test); } while (false)
namespace {
struct Review {
    QDialog *dialog;
    template<class T> T *control(const char *name) {
        auto *c=dialog->findChild<T *>(name);
        CHECK(c);
        return c;
    }
    QPushButton *button(const char *name) { return control<QPushButton>(name); }
    QString notes() {return control<QPlainTextEdit>("psdReport")->toPlainText();}
    QComboBox *destination() {return control<QComboBox>("psdDestination");}
};
std::optional<PsdChoice> run(const PsdFile &file,const Document *scene,std::function<void(Review)> test) {
    std::exception_ptr issue;
    QTimer::singleShot(0,[&]{
        auto *dialog=qobject_cast<QDialog *>(QApplication::activeModalWidget());
        try {
            CHECK(dialog);
            test({dialog});
        } catch (...) {
            issue=std::current_exception();
            if (dialog) dialog->reject();
        }
    });
    auto result=reviewPsd(nullptr,file,"Sample",2,scene);
    if (issue) std::rethrow_exception(issue);
    return result;
}
void review() {
    auto scene=Document::create(false,{40,50},24,"Host",12);
    QImage image({64,32},QImage::Format_ARGB32_Premultiplied);
    image.fill(QColor(10,90,185,127));
    auto file=mergedPsd(image,"Water");
    file.layers.prepend(PsdLayer{"Sky",{},{}});
    scene.sceneName="Street";
    auto imported=run(file,&scene,[](Review ui){
        CHECK(ui.destination()->currentText().contains("Street") && ui.destination()->currentText().contains("frame 3"));
        CHECK(ui.button("psdLayers")->isChecked() && ui.notes().contains("pixel for pixel"));
        CHECK(ui.control<QTreeWidget>("psdTree")->topLevelItemCount()==2);
        CHECK(ui.destination()->count()==3 && ui.destination()->currentIndex()==1);
        CHECK(ui.button("accent")->text()=="Add to scene");
        CHECK(ui.notes().contains("discards"));
        ui.destination()->setCurrentIndex(2);
        CHECK(!ui.notes().contains("discards"));
        ui.button("accent")->click();
    });
    CHECK(imported && imported->place && imported->fit && !imported->merged);
    auto withSource=file;
    withSource.source=PsdSourceMagic;
    const auto restored=run(withSource,&scene,[](Review ui) {
        CHECK(ui.button("psdSource")->isVisible() && !ui.button("psdSource")->isChecked());
        ui.button("psdSource")->click();
        CHECK(ui.notes().contains("hidden layers") && ui.notes().contains("Later Photoshop edits"));
        CHECK(!ui.destination()->isVisible() && !ui.control<QTreeWidget>("psdTree")->isEnabled());
        ui.button("psdLayers")->click();
        CHECK(ui.destination()->isVisible() && ui.button("accent")->text()=="Add to scene");
        ui.button("psdSource")->click();
        ui.button("accent")->click();
    });
    CHECK(restored && restored->restore && !restored->place && !restored->selectedRows);
    auto typed=file;
    Title title;
    title.box=QRectF(0,0,64,32);
    title.size=14;
    title.text="Water";
    typed.layers.last().title=title;
    auto convert=run(typed,&scene,[](Review ui) {
        auto *convert=ui.control<QCheckBox>("psdEditableGraphics");
        CHECK(convert->isVisible() && !convert->isChecked());
        convert->click();
        CHECK(ui.notes().contains("1 selected for conversion") && ui.notes().contains("Water · Check text fonts"));
        ui.button("psdNone")->click();
        ui.control<QTreeWidget>("psdTree")->topLevelItem(1)->setCheckState(0,Qt::Checked);
        ui.destination()->setCurrentIndex(2);
        ui.button("accent")->click();
    });
    CHECK(convert && convert->editable && convert->selectedRows==QVector<int>{1});
    QString error;
    const auto graphic=psdDocument(typed,false,"Water",error,&scene,2,true,convert->selectedRows,true);
    CHECK(graphic && graphic->layers.first().title && graphic->layers.first().reveal.start==2);
    CHECK(graphic->layers.first().title->size==8.75 && graphic->layers.first().drawings.isEmpty());
    const auto raster=psdDocument(typed,false,"Water",error,&scene,2,true,convert->selectedRows);
    CHECK(raster && !raster->layers.first().graphic() && raster->layers.first().at(2));
    auto still=run(typed,&scene,[](Review ui) {
        ui.control<QCheckBox>("psdEditableGraphics")->click();
        ui.button("psdMerged")->click();
        CHECK(!ui.control<QCheckBox>("psdEditableGraphics")->isVisible());
        ui.button("accent")->click();
    });
    CHECK(still && !still->editable && still->merged);
    typed.duration=.5;
    typed.layers.last().start=.125;
    typed.layers.last().end=.25;
    const auto animated=psdDocument(typed,false,"Water",error,&scene,2,true,convert->selectedRows,true);
    CHECK(animated && animated->layers.first().reveal.start==5);
    CHECK(animated->layers.first().motion.value(Opacity,7)==100 && animated->layers.first().motion.value(Opacity,8)==0);
    file.composite.fill(Qt::white);
    file.warnings={"A pixel mask was baked."};
    auto flat=run(file,nullptr,[](Review ui) {
        CHECK(!ui.button("psdAll")->isVisible());
        CHECK(!ui.control<QTreeWidget>("psdTree")->topLevelItem(0)->data(0,Qt::CheckStateRole).isValid());
        CHECK(ui.notes().contains("2,048") || ui.notes().contains("2048") || ui.notes().contains("pixels differ"));
        CHECK(ui.notes().contains("mask"));
        ui.button("psdMerged")->click();
        CHECK(ui.control<QTreeWidget>("psdTree")->topLevelItemCount()==1);
        CHECK(ui.notes().contains("One pixel layer"));
        ui.button("accent")->click();
    });
    CHECK(flat && flat->merged && !flat->place);
    auto oversized=file;
    for (int i=2;i<MaxLayers;++i) oversized.layers.append(PsdLayer{"Empty",{},{}});
    CHECK(!run(oversized,&scene,[](Review ui) {
        CHECK(!ui.button("accent")->isEnabled() && ui.notes().contains("free rows"));
        ui.destination()->setCurrentIndex(0);
        CHECK(ui.button("accent")->isEnabled());
        ui.destination()->setCurrentIndex(1);
        CHECK(!ui.button("accent")->isEnabled() && ui.notes().contains("free rows"));
        ui.button("psdMerged")->click();
        CHECK(ui.button("accent")->isEnabled());
        ui.dialog->reject();
    }));
    oversized.layers.append(PsdLayer{"Excess",{},{}});
    auto subset=run(oversized,&scene,[](Review ui) {
        CHECK(ui.button("psdLayers")->isChecked() && !ui.button("accent")->isEnabled());
        ui.button("psdNone")->click();
        ui.control<QTreeWidget>("psdTree")->topLevelItem(1)->setCheckState(0,Qt::Checked);
        CHECK(ui.button("accent")->isEnabled());
        ui.button("accent")->click();
    });
    CHECK(subset && subset->place && !subset->merged && subset->selectedRows==QVector<int>{1});
    file.layers.clear();
    file.layersError="Layer data unavailable";
    auto only=run(file,&scene,[](Review ui){
        CHECK(ui.button("psdMerged")->isChecked() && !ui.button("psdLayers")->isEnabled());
        CHECK(ui.notes().contains("Layer data unavailable"));
        ui.button("accent")->click();
    });
    CHECK(only && only->merged && only->place && !only->selectedRows);
    file.composite={};
    CHECK(!run(file,&scene,[](Review ui){
        CHECK(!ui.button("accent")->isEnabled());
        ui.dialog->reject();
    }));
}
void selection() {
    auto scene=Document::create(false,{32,32},24,"Host",12);
    QImage red(scene.size,QImage::Format_ARGB32_Premultiplied),blue=red;
    red.fill(Qt::red);
    blue.fill(Qt::blue);
    auto file=mergedPsd(red,"Scene");
    file.layers={{"Parent",{},{},{0,true}},{"Nested",{},{},{1,true}},{"Red",red,{},{2}},
                 {"Blue",blue,{},{2}},{"Other",red,{}}};
    auto choice=run(file,&scene,[](Review ui){
        auto *tree=ui.control<QTreeWidget>("psdTree");
        auto *parent=tree->topLevelItem(0);
        auto *nested=parent->child(0);
        auto *apply=ui.button("accent");
        CHECK(parent->checkState(0)==Qt::Checked);
        ui.button("psdNone")->click();
        CHECK(!apply->isEnabled() && ui.notes().contains("at least one"));
        CHECK(nested->child(0)->checkState(0)==Qt::Unchecked);
        ui.button("psdAll")->click();
        CHECK(apply->isEnabled() && parent->checkState(0)==Qt::Checked);
        auto press=[&](QPoint a,QPoint b) {
            auto send=[&](QEvent::Type type,QPoint at,Qt::MouseButton button,Qt::MouseButtons down) {
                QMouseEvent e(type,at,tree->viewport()->mapToGlobal(at),button,down,Qt::NoModifier);
                QApplication::sendEvent(tree->viewport(),&e);
            };
            send(QEvent::MouseButtonPress,a,Qt::LeftButton,Qt::LeftButton);
            send(QEvent::MouseMove,b,Qt::NoButton,Qt::LeftButton);
            send(QEvent::MouseButtonRelease,b,Qt::LeftButton,Qt::NoButton);
        };
        auto tap=[&](QPoint at){press(at,at+QPoint(1,1));};
        const auto row=tree->visualRect(tree->indexFromItem(parent));
        CHECK(row.height()>=36 && parent->isExpanded());
        const QPoint arrow(row.left()-tree->indentation()/2,row.center().y());
        tap(arrow);
        CHECK(!parent->isExpanded() && parent->checkState(0)==Qt::Checked);
        tap(arrow);
        CHECK(parent->isExpanded() && parent->checkState(0)==Qt::Checked);
        press(row.center(),row.center()+QPoint(10,0));
        CHECK(parent->checkState(0)==Qt::Checked);
        tap(row.center());
        CHECK(parent->isExpanded() && parent->checkState(0)==Qt::Unchecked);
        CHECK(nested->checkState(0)==Qt::Unchecked);
        tap(tree->visualRect(tree->indexFromItem(tree->topLevelItem(1),1)).center());
        tap(tree->visualRect(tree->indexFromItem(nested->child(1),2)).center());
        CHECK(tree->topLevelItem(1)->checkState(0)==Qt::Unchecked && nested->child(1)->checkState(0)==Qt::Checked);
        CHECK(apply->isEnabled() && parent->checkState(0)==Qt::PartiallyChecked);
        ui.destination()->setCurrentIndex(0);
        CHECK(apply->text()=="Create project" && nested->checkState(0)==Qt::PartiallyChecked);
        ui.destination()->setCurrentIndex(1);
        ui.button("psdMerged")->click();
        CHECK(tree->topLevelItemCount()==1 && !ui.button("psdNone")->isVisible());
        ui.button("psdLayers")->click();
        CHECK(tree->topLevelItem(0)->child(0)->child(0)->checkState(0)==Qt::Unchecked);
        CHECK(tree->topLevelItem(0)->child(0)->child(1)->checkState(0)==Qt::Checked);
        QEventLoop preview;
        QTimer::singleShot(120,&preview,&QEventLoop::quit);
        preview.exec();
        auto image=ui.control<QWidget>("psdPreview")->grab().toImage();
        CHECK(image.pixelColor(image.rect().center())==Qt::blue);
        CHECK(!ui.notes().contains("pixels differ"));
        apply->click();
    });
    CHECK(choice && choice->place && !choice->merged && choice->selectedRows==QVector<int>({0,1,3}));
    QString error;
    auto next=psdDocument(file,false,"Sample",error,&scene,2,choice->fit,choice->selectedRows);
    CHECK(next && next->image(2).pixelColor(5,5)==Qt::blue && next->layers.last().id==scene.layers.first().id);
}
}
int main(int argc,char **argv) {
    QApplication app(argc,argv);
    try {
        review();
        selection();
        std::cout<<"PSD review, selection, sizing, warnings, fallback and cancellation passed\n";
    } catch (const std::exception &e) {std::cerr<<e.what()<<'\n';return 1;}
}
