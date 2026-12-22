#include "effect_library.h"
#include <QtWidgets>
#include <iostream>
#include <stdexcept>

using namespace cel;
#define CHECK(x) do { if (!(x)) throw std::runtime_error("Line "+std::to_string(__LINE__)+" " #x); } while(false)
namespace {
void exercise() {
    EffectLibrary library;
    library.resize(240,560);
    library.show();
    auto *search=library.findChild<QLineEdit *>("fxLibrarySearch");
    auto *count=library.findChild<QLabel *>("fxLibraryCount");
    auto *category=library.findChild<QComboBox *>("fxLibraryGroup");
    auto *scroll=library.findChild<QScrollArea *>("fxLibraryScroll");
    CHECK(search && count && scroll && category);
    auto buttons=library.findChildren<QPushButton *>(QRegularExpression("^fxTile"));
    auto tile=[&](const QString &name) {
        auto *button=library.findChild<QPushButton *>("fxTile"+name);
        CHECK(button);
        return button;
    };
    auto capture=[&](QString name) {
        QApplication::processEvents();
        const auto directory=qEnvironmentVariable("FX_CAPTURE");
        if (!directory.isEmpty()) CHECK(library.grab().save(directory+"/"+name+".png"));
    };
    capture("library");
    CHECK(buttons.size()==int(Fx::Count)+2 && count->text().toInt()==buttons.size());
    CHECK(scroll->verticalScrollBar()->maximum()>0 && scroll->horizontalScrollBar()->maximum()==0);
    QVector<Fx> inserted;
    QVector<bool> tools;
    library.add=[&](Fx fx){inserted.append(fx);};
    library.rig=[&](bool mesh){tools.append(mesh);};
    for (auto *b:buttons) {
        CHECK(b->isVisible() && b->width()>=90 && b->height()>=74 && !b->accessibleName().isEmpty());
        CHECK(!b->accessibleDescription().isEmpty());
        b->click();
    }
    CHECK(tools==QVector<bool>({false,true}));
    CHECK(inserted.size()==int(Fx::Count));
    for (int i=0;i<int(Fx::Count);++i) CHECK(inserted.contains(Fx(i)));
    library.filter("  GrEeN   SCREEN ");
    capture("search");
    CHECK(count->text()=="1" && tile("Chroma")->isVisible() && !tile("Shadow")->isVisible());
    search->setText("NoSuchFilter");
    CHECK(count->text()=="0");
    search->clear();
    category->setCurrentIndex(3);
    capture("distort");
    CHECK(count->text()=="4" && tile("Warp")->isVisible() && tile("LineBoil")->isVisible());
    category->setCurrentIndex(4);
    capture("motion");
    CHECK(count->text()=="4" && tile("Orient")->isVisible());
    category->setCurrentIndex(5);
    capture("rig");
    CHECK(count->text()=="2" && tile("Bones")->isVisible() && tile("Mesh")->isVisible());
    library.filter("shadow");
    CHECK(category->currentIndex()==0 && tile("Shadow")->isVisible() && count->text()=="1");
    library.filter("turbulent displace");
    CHECK(tile("Turbulence")->isVisible() && count->text()=="1");
    for (auto term:{"boil","boiling effect","hand drawn","line boil"}) {
        library.filter(term);
        CHECK(tile("LineBoil")->isVisible() && count->text()=="1");
    }
    search->returnPressed();
    CHECK(inserted.size()==int(Fx::Count)+1 && inserted.last()==Fx::LineBoil);
    const auto before=inserted.size();
    library.filter("");
    library.setAvailable(false,true);
    tile("Stroke")->click();
    tile("Mesh")->click();
    CHECK(inserted.size()==before && tools.size()==3);
    library.setAvailable(true,false);
    tile("Bones")->click();
    tile("Stroke")->click();
    CHECK(tools.size()==3 && inserted.last()==Fx::Stroke);
    library.resize(240,490);
    capture("short");
    CHECK(scroll->horizontalScrollBar()->maximum()==0);
}
}
int main(int argc,char **argv) {
    QApplication app(argc,argv);
    app.setStyle(QStyleFactory::create("Fusion"));
    app.setStyleSheet("QPushButton{min-height:18px;padding:4px 8px;}");
    try {
        exercise();
        std::cout<<"Effects library filters, browsing, actions and availability passed.\n";
    } catch (const std::exception &e) {
        std::cerr<<e.what()<<'\n';
        return 1;
    }
}
