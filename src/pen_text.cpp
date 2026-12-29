#include "pen_text.h"
#include "workspace_icons.h"
#include <QtWidgets>

namespace cel {
namespace {
// The popup owns the draft. The original title or name only receives one edit.
class TextPad final : public QFrame {
    QPointer<QLineEdit> line;
    QPointer<QPlainTextEdit> title;
    QLineEdit *entry=nullptr;
    QPlainTextEdit *caption=nullptr;
    QString original;
    QList<QPushButton *> letters;
    QPushButton *shift,*script,*symbols;
    void insert(const QString &s) {
        if (entry) entry->insert(s);
        else caption->insertPlainText(s);
    }
    void updateKeys() {
        const bool hindi=script->isChecked(),upper=shift->isChecked(),numeric=symbols->isChecked();
        script->setText(hindi?"ABC":"हिन्दी");
        symbols->setText(numeric?(hindi?"हिन्दी":"ABC"):"123");
        script->setVisible(!numeric);
        shift->setEnabled(!numeric);
        QStringList rows;
        if (numeric) rows={"1234567890","!@#$%^&*()","-_=+[]{}/?",".,:;'\"\\|<>"};
        else if (hindi) {
            if (upper) rows={"अआइईउऊएऐओऔ","ऋऑॐँंः़ॅॉृ","ािीुूेैोौ्","०१२३४५६७८९"};
            else rows={"कखगघङचछजझञ","टठडढणतथदधन","पफबभमयरलवश","षसह।,?्ऩऱळ"};
        } else rows={"qwertyuiop","asdfghjkl","zxcvbnm",".,?!'()-:/"};
        for (int i=0;i<letters.size();++i) {
            const auto &chars=rows.at(i/10);
            auto *b=letters[i];
            b->setVisible(i%10<chars.size());
            if (i%10>=chars.size()) continue;
            QString glyph=chars.mid(i%10,1);
            if (!numeric && !hindi && upper) glyph=glyph.toUpper();
            b->setProperty("insert",glyph);
            b->setText(glyph=="&"?"&&":glyph[0].isMark()?QString("◌")+glyph:glyph);
            b->setAccessibleName(glyph);
        }
    }
    void apply() {
        QPointer<QLineEdit> field=line;
        QPointer<QPlainTextEdit> text=title;
        const auto value=entry?entry->text():caption->toPlainText();
        const auto old=original;
        if (entry && !entry->hasAcceptableInput()) {entry->setFocus();return;}
        close();
        if (field && field->isVisible() && field->isEnabled() && !field->isReadOnly() && field->text()==old && value!=old) {
            field->selectAll();
            field->insert(value);
            if (field && field->isModified()) {
                emit field->editingFinished();
                if (field) field->setModified(false);
            }
        } else if (text && text->isVisible() && text->isEnabled() && !text->isReadOnly() && text->toPlainText()==old && value!=old) {
            auto c=text->textCursor();
            c.select(QTextCursor::Document);
            c.insertText(value);
        }
    }
public:
    explicit TextPad(QWidget *target):QFrame(target,Qt::Popup),
        line(qobject_cast<QLineEdit *>(target)),title(qobject_cast<QPlainTextEdit *>(target)) {
        setObjectName("penTextPad");
        setAttribute(Qt::WA_DeleteOnClose);
        setAttribute(Qt::WA_NoMouseReplay);
        setStyleSheet(ui::style(R"(
            QFrame#penTextPad{background:@panel;border:1px solid @edge;border-radius:8px;}
            QFrame#penTextPad QPushButton{background:@control;color:@text;padding:1px;border:0;border-radius:5px;font-size:15px;}
            QFrame#penTextPad QPushButton:hover{background:@hover;}
            QFrame#penTextPad QPushButton:checked,QFrame#penTextPad QPushButton:pressed{background:@selected;color:@onSelected;}
            QFrame#penTextPad QPushButton#penTextApply{background:@accent;color:@well;font-weight:bold;}
            QFrame#penTextPad QLineEdit,QFrame#penTextPad QPlainTextEdit{background:@well;color:@text;font-size:17px;border:1px solid @line;}
        )"));
        auto *v=new QVBoxLayout(this);
        v->setContentsMargins(9,9,9,9);
        v->setSpacing(4);
        if (line) {
            original=line->text();
            entry=new QLineEdit(original);
            entry->setMaxLength(line->maxLength());
            entry->setValidator(line->validator());
            entry->setFixedHeight(42);
            if (line->hasSelectedText()) entry->setSelection(line->selectionStart(),line->selectedText().size());
            else entry->setCursorPosition(line->cursorPosition());
            connect(entry,&QLineEdit::returnPressed,this,&TextPad::apply);
            v->addWidget(entry);
        } else {
            original=title->toPlainText();
            caption=new QPlainTextEdit(original);
            caption->setFixedHeight(76);
            const auto cursor=title->textCursor();
            auto c=caption->textCursor();
            c.setPosition(cursor.anchor());
            c.setPosition(cursor.position(),QTextCursor::KeepAnchor);
            caption->setTextCursor(c);
            v->addWidget(caption);
        }
        auto row=[&]{
            auto *r=new QHBoxLayout;
            r->setSpacing(4);
            v->addLayout(r);
            return r;
        };
        auto key=[&](QHBoxLayout *r,QString label,QString name,auto fn,int weight=1) {
            auto *b=new QPushButton(label);
            b->setObjectName("penText"+name);
            b->setFocusPolicy(Qt::NoFocus);
            b->setAutoDefault(false);
            b->setFixedHeight(44);
            b->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Fixed);
            connect(b,&QPushButton::clicked,this,fn);
            r->addWidget(b,weight);
            return b;
        };
        for (int i=0;i<4;++i) {
            auto *r=row();
            for (int j=0;j<10;++j) {
                const int index=letters.size();
                letters<<key(r,{},QString::number(index),[this,index]{
                    insert(letters[index]->property("insert").toString());
                });
            }
        }
        auto *r=row();
        shift=key(r,"⇧","Shift",&TextPad::updateKeys);
        script=key(r,"हिन्दी","Language",&TextPad::updateKeys);
        symbols=key(r,"123","Numbers",&TextPad::updateKeys);
        for (auto *b:{shift,script,symbols}) b->setCheckable(true);
        shift->setAccessibleName("Shift · vowels and signs");
        key(r,"Space","Space",[this]{insert(" ");},3);
        if (caption) key(r,"↵","Newline",[this]{insert("\n");})->setAccessibleName("New line");
        key(r,"⌫","Backspace",[this]{
            if (entry) entry->backspace();
            else {auto c=caption->textCursor();c.deletePreviousChar();}
        })->setAutoRepeat(true);
        r=row();
        key(r,"Cancel","Cancel",&QWidget::close);
        key(r,"Select all","Select",[this]{if (entry) entry->selectAll(); else caption->selectAll();});
        key(r,"Paste","Paste",[this]{if (entry) entry->paste();else caption->paste();});
        key(r,"Apply","Apply",&TextPad::apply);
        updateKeys();
        const auto area=target->screen()->availableGeometry();
        resize(qMin(534,area.width()),sizeHint().height());
        const auto pos=target->mapToGlobal(QPoint{});
        int y=pos.y()+target->height()+5;
        if (y+height()>area.bottom()) y=pos.y()-height()-5;
        move(qBound(area.left(),pos.x(),qMax(area.left(),area.right()-width()+1)),
             qBound(area.top(),y,qMax(area.top(),area.bottom()-height()+1)));
        target->installEventFilter(this);
        show();
        if (entry) entry->setFocus(); else caption->setFocus();
    }
    bool eventFilter(QObject *o,QEvent *e) override {
        if (o==parentWidget() && (e->type()==QEvent::Hide || e->type()==QEvent::EnabledChange)) close();
        return QFrame::eventFilter(o,e);
    }
    void keyPressEvent(QKeyEvent *e) override {
        if (e->key()==Qt::Key_Escape) {close();return;}
        QFrame::keyPressEvent(e);
    }
};
void showPad(QWidget *target) {
    if (!target || !target->isEnabled() || !target->isVisible()) return;
    if (auto *field=qobject_cast<QLineEdit *>(target)) {
        if (field->isReadOnly() || field->echoMode()!=QLineEdit::Normal) return;
    } else if (auto *editor=qobject_cast<QPlainTextEdit *>(target)) {
        if (editor->isReadOnly()) return;
    } else return;
    new TextPad(target);
}
}
void penText(QLineEdit *target) {
    if (!target || target->echoMode()!=QLineEdit::Normal || target->findChild<QAction *>("penTextEntry")) return;
    auto *open=target->addAction(workspaceIcon(Glyph::Keyboard),QLineEdit::TrailingPosition);
    open->setObjectName("penTextEntry");
    open->setText("On-screen keyboard");
    QObject::connect(open,&QAction::triggered,target,[target]{showPad(target);});
}
QPushButton *penKeyboard(QWidget *target) {
    auto *button=new QPushButton;
    button->setObjectName("penKeyboard");
    iconButton(button,Glyph::Keyboard,"On-screen keyboard",36);
    button->setFocusPolicy(Qt::NoFocus);
    QObject::connect(button,&QPushButton::clicked,target,[target]{showPad(target);});
    return button;
}
QString penPrompt(QWidget *parent,const QString &title,const QString &label,
                  QLineEdit::EchoMode mode,const QString &initial,bool *ok) {
    QInputDialog dialog(parent);
    dialog.setWindowTitle(title);
    dialog.setLabelText(label);
    dialog.setTextEchoMode(mode);
    dialog.setTextValue(initial);
    penText(dialog.findChild<QLineEdit *>());
    const bool accepted=dialog.exec()==QDialog::Accepted;
    if (ok) *ok=accepted;
    return accepted?dialog.textValue():QString{};
}
}
