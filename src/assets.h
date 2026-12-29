#pragma once
#include "session.h"
#include <QStringList>

class QWidget;
namespace cel {
// Returns a source ID only when the user requests the source editor.
// Other edits commit directly to the project and are individually undoable.
struct AssetLocation {
    int scene=-1;
    QString source;
    Selection target;
    int sound=-1;
};
QString assetDialog(QWidget *parent,Session &s,AssetLocation *locate=nullptr);

namespace assetops {
enum Kind { Animation, Image, Sound, Video };
struct Entry {
    QString id, name, folder;
    Kind kind;
    QByteArray pcm{};
    int uses=0;
    bool fromTimeline=false;
    int channels=1;
};
struct Result {
    QString id, error;
    explicit operator bool() const { return error.isEmpty(); }
};

QVector<Entry> catalog(const Document &doc);
Result saveAssets(const Document &,const QStringList &ids,const QString &path);
Result mergeAssets(Session &,const QString &path,const QString &folder);
Result importFiles(Session &s,const QStringList &paths,const QString &folder,QWidget *parent=nullptr);
// An empty old name creates a folder. An empty new name dissolves it
// and moves the contents to Unfiled.
Result changeFolder(Session &s,QString oldName,QString newName);
Result move(Session &s,const QStringList &ids,const QString &folder);
Result rename(Session &s,const QString &id,QString name);
Result duplicate(Session &s,const QString &id);
Result remove(Session &s,const QString &id);
Result place(Session &s,const QString &id);
}
}
