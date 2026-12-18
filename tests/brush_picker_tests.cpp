#include "brush_picker.h"
#include "brush_list.h"
#include <QtWidgets>
#include <iostream>
#include <stdexcept>

using namespace cel;
#define CHECK(expr) do {if (!(expr)) throw std::runtime_error("Line "+std::to_string(__LINE__)+" " #expr);} while(false)

namespace {
void key(QWidget *widget,int code,QString text={}) {
    QKeyEvent press(QEvent::KeyPress,code,Qt::NoModifier,text);
    QApplication::sendEvent(widget,&press);
    QApplication::processEvents();
}

void clickRow(QListWidget *list,int row) {
    const auto point=list->visualItemRect(list->item(row)).center();
    CHECK(list->viewport()->rect().contains(point));
    for (auto type:{QEvent::MouseButtonPress,QEvent::MouseButtonRelease}) {
        QMouseEvent e(type,point,list->viewport()->mapToGlobal(point),Qt::LeftButton,
                      type==QEvent::MouseButtonPress ? Qt::LeftButton : Qt::NoButton,Qt::NoModifier);
        QApplication::sendEvent(list->viewport(),&e);
    }
    QApplication::processEvents();
}

void testPicker(QSettings &prefs) {
    auto saved=BrushLibrary::defaults();
    auto custom=Preset{defaultBrush(9),43,74};
    custom.brush.name="Dappled branches";
    QString error;
    CHECK(saved.appendPack({"Woodland",{custom}},error)>0);
    CHECK(saveBrushLibrary(saved,error));

    QWidget host;
    BrushPicker picker;
    picker.setParent(&host);
    picker.setGeometry(10,10,220,34);
    host.resize(280,500);
    host.show();
    const auto solid=picker.grab().toImage();
    CHECK(!solid.isNull() && !brushWrenchIcon().isNull());
    QVector<Preset> selected;
    picker.selected=[&](const Preset &p){selected.append(p);};
    auto *popup=picker.findChild<QFrame *>("brushPickerPopup");
    auto *list=picker.findChild<QListWidget *>("brushPickerList");
    auto *search=picker.findChild<QLineEdit *>("brushPickerSearch");
    CHECK(popup && list && search);
    auto open=[&]{
        picker.click();
        QApplication::processEvents();
        CHECK(popup->isVisible() && list->isVisible() && !QApplication::activeModalWidget());
        CHECK(picker.screen()->availableGeometry().contains(popup->geometry()));
    };
    open();
    CHECK(list->count()==saved.entries.size() && list->currentRow()==0);
    CHECK(list->item(list->count()-1)->text()==custom.brush.name);
    CHECK(list->verticalScrollBar()->maximum()>0);
    auto *rows=static_cast<BrushList *>(list);
    CHECK(rows->previews.contains(0) && !rows->previews.value(0).isNull());
    CHECK(rows->previews.value(0).toImage()!=rows->previews.value(1).toImage());
    key(list,Qt::Key_Down);
    CHECK(list->currentRow()==1 && selected.isEmpty());
    key(list,Qt::Key_Escape);
    CHECK(!popup->isVisible() && selected.isEmpty() && picker.text()=="Solid" && loadBrushLibrary()==saved);

    open();
    key(list,Qt::Key_W,"w");
    CHECK(search->text()=="w");
    search->setText("no matches");
    key(search,Qt::Key_Return);
    CHECK(list->count()==0 && popup->isVisible() && selected.isEmpty());
    search->setText("WOODLAND");
    CHECK(list->count()==1 && list->item(0)->text()==custom.brush.name);
    key(search,Qt::Key_Return);
    CHECK(!popup->isVisible() && selected.size()==1 && selected.first()==custom);
    CHECK(picker.text()==custom.brush.name && picker.grab().toImage()!=solid);
    saved.used(saved.entries.size()-1);
    CHECK(loadBrushLibrary()==saved);

    open();
    CHECK(list->count()==saved.entries.size() && list->currentRow()==list->count()-1);
    CHECK(rows->previews.contains(list->currentRow()));
    search->setText("Gouache");
    clickRow(list,0);
    CHECK(!popup->isVisible() && selected.size()==2 && selected.last()==saved.entries.at(4).preset);
    saved.used(4);
    CHECK(loadBrushLibrary()==saved);

    // The library might be replaced by Studio while the dropdown is closed.
    auto changed=saved.entries.takeLast();
    changed.preset.brush.name="New brush";
    saved.entries.prepend(changed);
    CHECK(saveBrushLibrary(saved,error));
    picker.sync(changed.preset.brush);
    open();
    CHECK(list->currentRow()==0 && list->item(0)->text()=="New brush");
    key(list,Qt::Key_Escape);
    const QByteArray bad("invalid brush library");
    prefs.setValue("library/v4",bad);
    prefs.sync();
    open();
    CHECK(list->count()==brushNames().size());
    clickRow(list,1);
    CHECK(picker.text()=="Chalk" && prefs.value("library/v4").toByteArray()==bad);
}
}

int main(int argc,char **argv) {
    QApplication app(argc,argv);
    QStandardPaths::setTestModeEnabled(true);
    QTemporaryDir local;
    if (!local.isValid()) return 1;
    QSettings::setPath(QSettings::IniFormat,QSettings::UserScope,local.path());
    QSettings::setPath(QSettings::IniFormat,QSettings::SystemScope,local.path());
    try {
        QSettings prefs(QSettings::IniFormat,QSettings::UserScope,"Cel Studio","brushes");
        CHECK(prefs.fileName().startsWith(local.path()+"/"));
        testPicker(prefs);
        std::cout<<"Brush dropdown, thumbnails, search, keyboard, click, recents, cancellation and library reload passed.\n";
    } catch (const std::exception &e) {
        std::cerr<<e.what()<<'\n';
        return 1;
    }
}
