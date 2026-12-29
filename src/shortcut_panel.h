#pragma once

#include <QKeySequence>
#include <QWidget>

class QComboBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QPushButton;

namespace cel {
class ShortcutMap;

class ShortcutPanel final : public QWidget {
public:
    explicit ShortcutPanel(ShortcutMap &,QWidget *parent=nullptr);
    void refresh();
    bool cancel();
    void focusSearch();
    bool focusCommand(const QString &id);

protected:
    bool eventFilter(QObject *,QEvent *) override;
    void hideEvent(QHideEvent *) override;

private:
    enum class Mode { Idle, Recording, Transfer, Restore, RestoreAll };
    ShortcutMap &map;
    QLineEdit *search;
    QComboBox *category;
    QListWidget *list;
    QLabel *hint,*count,*empty;
    QPushButton *modified,*record,*clear,*reset,*resetAll,*confirm,*dismiss;
    Mode mode=Mode::Idle;
    QKeySequence pending;
    int heldKey=0;
    int selected() const;
    void filter(bool keepSelection);
    void updateControls(const QString &message={});
    void startRecording();
    void propose(const QKeySequence &,bool restore);
    void apply(bool replace);
};
} // namespace cel
