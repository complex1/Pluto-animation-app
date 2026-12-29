#include "pen_text.h"
#include <QtWidgets>
#include <iostream>

using namespace cel;
#define CHECK(e) do { if (!(e)) {std::cerr << "Line " << __LINE__ << " failed " << #e << std::endl;return 1;} } while (false)
static bool tap(const QString &name) {
    auto *pop=QApplication::activePopupWidget();
    auto *b=pop?pop->findChild<QPushButton *>("penText"+name):nullptr;
    if (!b || !b->isVisible() || !b->isEnabled()) return false;
    b->click();
    QApplication::processEvents();
    return true;
}
int main(int argc,char **argv) {
    QApplication app(argc,argv);
    QWidget window;
    QVBoxLayout v(&window);
    QLineEdit name("Original");
    penText(&name);penText(&name);
    CHECK(name.actions().size()==1);
    QLineEdit secret;
    secret.setEchoMode(QLineEdit::Password);
    penText(&secret);
    CHECK(secret.actions().isEmpty());
    QPlainTextEdit title("Title");
    auto *button=penKeyboard(&title);
    v.addWidget(&name);
    v.addWidget(&title);
    v.addWidget(button);
    window.show();
    QApplication::processEvents();
    int changes=0,commits=0;
    QObject::connect(&title,&QPlainTextEdit::textChanged,[&]{++changes;});
    QObject::connect(&name,&QLineEdit::editingFinished,[&]{++commits;});
    button->click();
    CHECK(tap("Select") && tap("Shift") && tap("15") && tap("Shift") && tap("7"));
    CHECK(tap("Newline") && tap("Language") && tap("0") && tap("Shift") && tap("20"));
    CHECK(changes==0 && title.toPlainText()=="Title");
    CHECK(tap("Apply") && title.toPlainText()=="Hi\nका" && changes==1);
    button->click();
    CHECK(tap("Select") && tap("0") && tap("Cancel") && changes==1);
    name.actions().first()->trigger();
    CHECK(tap("Select") && tap("Numbers") && tap("0") && tap("1") && tap("Backspace"));
    CHECK(tap("Apply") && name.text()=="1" && commits==1);
    name.actions().first()->trigger();
    CHECK(tap("Select") && tap("0"));
    name.setText("Other");
    CHECK(tap("Apply") && name.text()=="Other" && commits==1);
    name.actions().first()->trigger();
    name.hide();
    CHECK(!QApplication::activePopupWidget());
    return 0;
}
