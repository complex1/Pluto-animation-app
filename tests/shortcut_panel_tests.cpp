#include "shortcut_map.h"
#include "shortcut_panel.h"
#include <QApplication>
#include <QComboBox>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QVBoxLayout>
#include <iostream>

using namespace cel;
#define CHECK(expr) do {if (!(expr)) {std::cerr << "Line " << __LINE__ << " failed: " << #expr << '\n';return 1;}} while (false)

int main(int argc,char **argv) {
    QApplication app(argc,argv);
    app.setStyle("Fusion");
    QWidget window;
    auto *layout=new QVBoxLayout(&window);
    ShortcutMap map;
    int unwanted=0,changes=0;
    const auto add=[&](QString id,QString group,QList<QKeySequence> keys) {
        auto *action=new QAction(id,&window);
        action->setShortcuts(keys);
        window.addAction(action);
        QObject::connect(action,&QAction::triggered,&window,[&]{++unwanted;});
        map.add(id,group,action);
        return action;
    };
    auto *brush=add("Brush","Draw",{Qt::Key_B});
    auto *eraser=add("Eraser","Draw",{Qt::Key_E});
    auto *fill=add("Fill","Draw",{});
    auto *play=add("Play or pause","Timing",{Qt::Key_Space,Qt::Key_Return,Qt::Key_Enter});
    auto *save=add("Save project","File",{QKeySequence("Ctrl+S")});
    map.changed=[&]{++changes;};
    ShortcutPanel panel(map);
    layout->addWidget(&panel);
    QLineEdit outside;
    layout->addWidget(&outside);
    window.resize(374,512);
    window.show();
    window.activateWindow();
    app.processEvents();
    auto *search=panel.findChild<QLineEdit *>("shortcutSearch");
    auto *list=panel.findChild<QListWidget *>("shortcutList");
    auto *category=panel.findChild<QComboBox *>("shortcutCategory");
    auto *hint=panel.findChild<QLabel *>("shortcutHint");
    auto button=[&](QString id){return panel.findChild<QPushButton *>("shortcut"+id);};
    auto *record=button("Record");
    auto *confirm=button("Confirm");
    CHECK(search && list && category && record && confirm && hint);
    CHECK(list->count()==5 && list->currentItem()->text()=="Brush");
    const auto press=[&](QWidget *target,Qt::Key code,Qt::KeyboardModifiers mods=Qt::NoModifier,QString text={}) {
        QKeyEvent down(QEvent::KeyPress,code,mods,text);
        QApplication::sendEvent(target,&down);
        QKeyEvent up(QEvent::KeyRelease,code,mods,text);
        QApplication::sendEvent(target,&up);
        app.processEvents();
    };
    panel.focusSearch();
    press(search,Qt::Key_E,Qt::NoModifier,"e");
    CHECK(search->text()=="e" && unwanted==0);
    search->setText("Ctrl+S");
    CHECK(list->count()==1 && list->currentItem()->text()=="Save project");
#ifdef Q_OS_MACOS
    search->setText("Cmd+S");
    CHECK(list->count()==1 && list->currentItem()->text()=="Save project");
#endif
    search->clear();
    category->setCurrentText("Draw");
    CHECK(list->count()==3);
    press(search,Qt::Key_Down);
    CHECK(list->currentItem()->text()=="Eraser");
    press(search,Qt::Key_Return);
    CHECK(record->isChecked());
    press(record,Qt::Key_Shift,Qt::ShiftModifier);
    press(record,Qt::Key_1);
    CHECK(record->isChecked() && changes==0 && !hint->text().isEmpty());
    press(record,Qt::Key_Escape);
    CHECK(!record->isChecked() && !panel.cancel() && changes==0);
    record->click();
    CHECK(window.focusWidget()==record);
    // An unbundled Cocoa test can run behind another app. Qt only sends
    // FocusOut on a real focus transfer in the active top-level window.
    if (!window.isActiveWindow()) {
        QFocusEvent lost(QEvent::FocusOut);
        QApplication::sendEvent(record,&lost);
    }
    outside.setFocus();
    app.processEvents();
    CHECK(!record->isChecked() && changes==0);
    // A command already assigned in a different category requires explicit transfer.
    record->click();
    press(record,Qt::Key_S,Qt::ControlModifier);
    CHECK(confirm->isVisible() && hint->text().contains("Save project") && unwanted==0 && changes==0);
    CHECK(panel.cancel() && !confirm->isVisible() && save->shortcut()==QKeySequence("Ctrl+S"));
    record->click();
    press(record,Qt::Key_S,Qt::ControlModifier);
    confirm->click();
    CHECK(save->shortcuts().isEmpty() && eraser->shortcut()==QKeySequence("Ctrl+S") && changes==1);
    button("Modified")->click();
    CHECK(list->count()==1 && list->currentItem()->text()=="Eraser");
    category->setCurrentIndex(0);
    CHECK(list->count()==2);
    button("ResetAll")->click();
    CHECK(confirm->isVisible() && changes==1);
    button("Cancel")->click();
    CHECK(!confirm->isVisible() && changes==1);
    button("ResetAll")->click();
    confirm->click();
    CHECK(list->count()==0 && !record->isEnabled() && changes==2);
    button("Modified")->click();
    search->setText("Fill");
    CHECK(list->count()==1 && !button("Clear")->isEnabled());
    auto at=list->visualItemRect(list->currentItem()).bottomRight()-QPoint(18,16);
    for (auto type:{QEvent::MouseButtonPress,QEvent::MouseButtonRelease}) {
        QMouseEvent mouse(type,at,list->viewport()->mapToGlobal(at),Qt::LeftButton,
                          type==QEvent::MouseButtonPress?Qt::LeftButton:Qt::NoButton,Qt::NoModifier);
        QApplication::sendEvent(list->viewport(),&mouse);
    }
    CHECK(record->isChecked() && window.focusWidget()==record);
    press(record,Qt::Key_F,Qt::ControlModifier|Qt::ShiftModifier);
    CHECK(fill->shortcut()==QKeySequence("Ctrl+Shift+F") && !record->isChecked() && changes==3);
    button("Clear")->click();
    CHECK(fill->shortcuts().isEmpty() && changes==4);
    search->setText("Brush");
    record->click();
    press(record,Qt::Key_Return);
    CHECK(confirm->isVisible() && changes==4 && unwanted==0);
    confirm->click();
    CHECK(brush->shortcut()==Qt::Key_Return && play->shortcuts().size()==2);
    search->setText("Play");
    button("Reset")->click();
    CHECK(confirm->isVisible() && hint->text().contains("Brush"));
    confirm->click();
    CHECK(brush->shortcuts().isEmpty() && play->shortcuts().size()==3 && changes==6);
    record->click();
    panel.hide();
    panel.show();
    CHECK(!record->isChecked() && !panel.cancel() && unwanted==0);
    CHECK(!QApplication::activeModalWidget() && !panel.isWindow());
    add("Select all","Edit",{QKeySequence("Ctrl+A")});
    auto *select=add("Select","Draw",{Qt::Key_V});
    panel.refresh();
    search->setText("Brush");
    CHECK(panel.focusCommand("Select") && list->currentItem()->text()=="Select");
    record->click();
    press(record,Qt::Key_Q);
    CHECK(select->shortcut()==Qt::Key_Q && list->currentItem()->toolTip().contains("Q"));
    outside.setFocus();
    outside.clear();
    press(&outside,Qt::Key_Q,Qt::NoModifier,"q");
    CHECK(outside.text()=="q" && unwanted==0 && !panel.focusCommand("Unknown"));
    std::cout<<"Shortcut recording, conflict transfer, aliases, search and reset passed.\n";
}
