#pragma once
#include "session.h"

class QWidget;

namespace cel {
enum class SymbolAction { Library, Convert, New, Insert, Settings, Edit, Unlink };

// A returned source ID asks the host editor to enter that source's timeline.
QString symbolDialog(QWidget *parent, Session &s, SymbolAction action,const QVector<int> &rows={});

namespace symbolops {
// Each successful edit is a single undo step. An empty error denotes success.
struct Result {
    QString id, error;
    explicit operator bool() const { return error.isEmpty(); }
};
Document workspace(const Document &parent, const Symbol &source);
Document publish(Document parent, const QString &id, const Document &draft);
int uses(const Document &doc, const QString &id);
Result create(Session &s, QString name, QSize size, int fps, int frames);
Result convert(Session &s, QString name);
Result convertSelection(Session &,QString name,QVector<int> rows,bool exposure);
Result place(Session &s, QString id);
Result configure(Session &s, Instance value, std::optional<bool> muted={}, std::optional<bool> reference={});
Result split(Session &s);
Result independent(Session &s);
Result rename(Session &s, QString id, QString name);
Result remove(Session &s, QString id);
}
}
