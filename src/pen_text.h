#pragma once
#include <QLineEdit>
class QPushButton;

namespace cel {
// Opt-in entry on public names and captions. Never attach to secret fields.
void penText(QLineEdit *target);
QPushButton *penKeyboard(QWidget *target);
QString penPrompt(QWidget *parent,const QString &title,const QString &label,
                  QLineEdit::EchoMode mode,const QString &initial,bool *ok=nullptr);
}
