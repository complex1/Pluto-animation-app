#pragma once

#include "codex_socket.h"
#include "session.h"

namespace cel {

// The live editor owns the session and its UI. All callbacks run synchronously
// on its GUI thread, with no secondary copy of project state in the server.
class CodexBridge {
public:
    explicit CodexBridge(Session &session) : s(session) {}
    bool start(QString &error);
    void stop() { socket.stop(); }
    bool running() const { return socket.running(); }
    void invalidate();

    std::function<QString()> blocked;
    std::function<void(Project,QString,bool)> install;
    std::function<void(Project,QString)> saved;
    std::function<void(bool)> history;
    std::function<void(int)> showFrame;
    std::function<void()> changed;

private:
    Session &s;
    CodexSocket socket;
    QString epoch;
    QString token() const;
    QJsonObject handle(const QJsonObject &request);
    QJsonObject result(bool details=false, int preview=-1,const Document *draft=nullptr) const;
};
}
