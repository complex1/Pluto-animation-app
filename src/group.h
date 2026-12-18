#pragma once
#include "session.h"
#include <QSet>

class QWidget;
namespace cel {
struct GroupPlan {
    std::optional<Document> doc;
    int row=-1;
    QString error;
};
GroupPlan loopDrawings(const Document &doc,const QSet<int> &selected);
GroupPlayback groupRange(const Document &doc,int row);
bool groupDialog(QWidget *parent,Session &s,const QSet<int> &drawings={});
}
