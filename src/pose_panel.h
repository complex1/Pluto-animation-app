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
    std::function<void(int,int,bool)> previewRange;
    bool sceneMode=false;
    void sync(bool inSource);
    void addMarker();
    void applyMarker(int index);
    QWidget *favoriteBar();
    void syncFavorites(bool visible);
    void removeTime();
    QSize sizeHint() const override { return {285,580}; }

private:
    Session &s;
    QHash<QString,QVector<FrameMarker>> favorites;
    QWidget *pins=nullptr;
    QVector<QPushButton *> shortcuts;
    void pin(int index);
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
