#pragma once

#include <QAction>
#include <QKeySequence>
#include <QPointer>
#include <QStringList>
#include <QVector>
#include <functional>

class QSettings;

namespace cel {

struct ShortcutEntry {
    QString id,category;
    QList<QKeySequence> defaults,keys;
};

// Each command has a stable id independent of any contextual menu text.
// Defaults include every alias, even those omitted from native menus.
class ShortcutMap {
public:
    void add(QString id,QString category,QAction *action);
    const QVector<ShortcutEntry> &entries() const { return commands; }
    int indexOf(const QString &id) const;
    QString problem(int index,const QKeySequence &key) const;
    QStringList conflicts(int index,const QKeySequence &key) const;
    bool assign(int index,const QKeySequence &key,bool replace=false);
    bool reset(int index,bool replace=false);
    void resetAll();
    void load(QSettings &);
    void save(QSettings &) const;
    std::function<void()> changed;

private:
    using Bindings=QList<QKeySequence>;
    QVector<ShortcutEntry> commands;
    QVector<QPointer<QAction>> actions;
    bool set(int index,const Bindings &keys,bool replace);
    bool update(int index,const Bindings &keys);
};

} // namespace cel
