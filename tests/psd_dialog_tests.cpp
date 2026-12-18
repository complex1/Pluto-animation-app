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
    auto imported=run(file,&scene,[](Review ui){
        CHECK(ui.button("psdLayers")->isChecked() && ui.notes().contains("pixel for pixel"));
        CHECK(ui.control<QTreeWidget>("psdTree")->topLevelItemCount()==2);
        CHECK(ui.destination()->count()==3);
        ui.destination()->setCurrentIndex(1);
        CHECK(ui.notes().contains("discards"));
        ui.destination()->setCurrentIndex(2);
        CHECK(!ui.notes().contains("discards"));
        ui.button("accent")->click();
    });
    CHECK(imported && imported->place && imported->fit && !imported->merged);
    file.composite.fill(Qt::white);
    file.warnings={"A pixel mask was baked."};
    auto flat=run(file,nullptr,[](Review ui) {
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
        CHECK(ui.button("accent")->isEnabled());
        ui.destination()->setCurrentIndex(1);
        CHECK(!ui.button("accent")->isEnabled() && ui.notes().contains("free rows"));
        ui.button("psdMerged")->click();
        CHECK(ui.button("accent")->isEnabled());
        ui.dialog->reject();
    }));
    file.layers.clear();
    file.layersError="Layer data unavailable";
    auto only=run(file,&scene,[](Review ui){
        CHECK(ui.button("psdMerged")->isChecked() && !ui.button("psdLayers")->isEnabled());
        CHECK(ui.notes().contains("Layer data unavailable"));
        ui.button("accent")->click();
    });
    CHECK(only && only->merged && !only->place);
    file.composite={};
    CHECK(!run(file,&scene,[](Review ui){
        CHECK(!ui.button("accent")->isEnabled());
        ui.dialog->reject();
    }));
}
}
int main(int argc,char **argv) {
    QApplication app(argc,argv);
    try {
        review();
        std::cout<<"PSD review, selection, sizing, warnings, fallback and cancellation passed\n";
    } catch (const std::exception &e) {std::cerr<<e.what()<<'\n';return 1;}
}
