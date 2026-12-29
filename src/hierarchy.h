#pragma once
#include "canvas_inspector.h"

class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QTreeWidget;
namespace cel {
struct ParentEdit {
    QVector<int> rows;
    int parentId = 0;
    bool keepPose = true;
    // When creating, the new layer becomes the requested parent.
    bool create = false;
    QString name{};
};
struct ParentResult {
    std::optional<Document> doc;
    int row = -1;
    QString error;
};
ParentResult planParent(const Document &doc, int frame, const ParentEdit &edit);

class HierarchyPanel final : public CanvasInspector {
public:
    explicit HierarchyPanel(Session &session, QWidget *parent=nullptr);
    std::function<void()> applied;
    void open(QVector<int> selected, bool create);
    void closeTool();
    bool apply();
    void sync() override;
    bool keyPress(int,Qt::KeyboardModifiers) override;
    void overlay(QPainter &,const QTransform &) const override {}
    bool press(QPointF,const QTransform &,Qt::KeyboardModifiers) override {return false;}
    void move(QPointF,const QTransform &,Qt::KeyboardModifiers,bool) override {}
    bool cancel() override {return false;}

private:
    Session &s;
    QLabel *heading, *field, *note, *comparison;
    QComboBox *compareAt;
    QLineEdit *name;
    QComboBox *parents;
    QTreeWidget *table;
    QCheckBox *keep;
    QPushButton *ok;
    bool creating=false, editing=false;
    Selection target;
    int scene=-1, layer=-1;
    quint64 version=0;

    bool eventFilter(QObject *, QEvent *) override;
    bool current() const;
    void comparePoses(const Document &after);
    void dismiss();
    ParentResult validate();
};
}
