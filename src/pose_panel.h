#pragma once
#include "session.h"
#include <QWidget>
#include <functional>

class QComboBox;
class QGridLayout;
class QLabel;
class QPushButton;
class QScrollArea;

namespace cel {
class MarkerTile;
class PosePanel final : public QWidget {
public:
    explicit PosePanel(Session &session);
    std::function<void()> prepare, changed, editSource;
    std::function<void(int)> chooseRow, seek;
    std::function<void(QString)> notice;
    void sync(bool inSource);
    void addMarker();
    void applyMarker(int index);
    void removeTime();
    QSize sizeHint() const override { return {285,580}; }

private:
    Session &s;
    QComboBox *instances;
    QLabel *title, *frame, *sourceName, *count, *hint, *status, *sourceFrame;
    QPushButton *edit, *create, *rename, *erase, *previous, *next, *remove;
    QScrollArea *scroll;
    QGridLayout *grid;
    QVector<MarkerTile *> tiles;
    Document preview;
    QLabel *empty;
    QWidget *timeControls;
    bool sourceMode = false;
    int selected = -1;
    void editMarker(int index);
    void deleteMarker();
    void jump(int direction);
    void message(const QString &text);
    bool commit(Document nextDoc, const QString &text);
};
}
