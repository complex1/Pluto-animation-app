#pragma once

#include <QJsonObject>
#include <QLocalServer>
#include <QSet>
#include <functional>

namespace cel {

// One private listener per user. Dispatch happens on the editor's thread.
class CodexSocket final : public QObject {
public:
    using Handler = std::function<QJsonObject(const QJsonObject &)>;
    CodexSocket();
    ~CodexSocket() override;
    bool start(Handler handler, QString &error);
    void stop();
    bool running() const;

private:
    QLocalServer server;
    QSet<QLocalSocket *> clients;
    Handler dispatch;
    int directory = -1;
    void acceptClients();
};

} // namespace cel
