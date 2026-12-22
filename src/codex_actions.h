#pragma once
#include <QJsonArray>
#include <QJsonObject>

namespace cel {
struct Document;

// Frame numbers crossing the bridge are one-based, including inside a symbol.
// No partial changes to the draft survive an invalid action.
bool applyCodexActions(Document &draft, const QJsonArray &actions, QString &error);
QJsonObject codexSceneInfo(const Document &doc);
}
