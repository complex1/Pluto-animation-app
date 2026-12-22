#include "codex_socket.h"
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QLocalSocket>
#include <QPointer>
#include <QScopeGuard>
#include <QTimer>
#include <utility>

#if defined(Q_OS_MACOS) || defined(Q_OS_LINUX)
#include <cerrno>
#include <cstring>
#include <fcntl.h>
#include <sys/file.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <unistd.h>
#endif

namespace cel {
namespace {

constexpr int MaxClients = 4;
constexpr int MaxMessage = 24 * 1024 * 1024; // Includes the line terminator.

#if defined(Q_OS_MACOS) || defined(Q_OS_LINUX)
// Hold an exclusive directory lock until the listener has closed. This also
// serializes stale-socket cleanup with another copy of Pluto starting up.
int lockFolder(const QString &folder) {
    const auto path = QFile::encodeName(folder);
    if (::mkdir(path.constData(), 0700) && errno != EEXIST) return -1;
    const int fd = ::open(path.constData(), O_RDONLY | O_NOFOLLOW | O_DIRECTORY | O_CLOEXEC);
    if (fd < 0) return -1;
    struct stat info{};
    if (::fstat(fd, &info) || info.st_uid != ::geteuid() || (info.st_mode & 0777) != 0700 ||
        ::flock(fd, LOCK_EX | LOCK_NB)) {
        ::close(fd);
        return -1;
    }
    return fd;
}

bool available(const QString &path) {
    const auto name = QFile::encodeName(path);
    sockaddr_un address{};
    if (size_t(name.size()) >= sizeof(address.sun_path)) return false;
    struct stat old{};
    if (::lstat(name.constData(), &old)) return errno == ENOENT;
    if (!S_ISSOCK(old.st_mode) || old.st_uid != ::geteuid()) return false;

    // A non-Pluto process may own this path. Only a definite refusal on
    // the same socket permits removal. A full accept queue is still live.
    const int fd = ::socket(AF_UNIX, SOCK_STREAM, 0);
    if (fd < 0) return false;
    const auto closeProbe = qScopeGuard([fd] { ::close(fd); });
    if (::fcntl(fd, F_SETFL, O_NONBLOCK)) return false;
    address.sun_family = AF_UNIX;
#ifdef Q_OS_MACOS
    address.sun_len = sizeof(address);
#endif
    std::memcpy(address.sun_path, name.constData(), name.size() + 1);
    if (::connect(fd, reinterpret_cast<sockaddr *>(&address), sizeof(address)) == 0 ||
        errno != ECONNREFUSED) return false;
    struct stat now{};
    return !::lstat(name.constData(), &now) && now.st_dev == old.st_dev &&
           now.st_ino == old.st_ino && S_ISSOCK(now.st_mode) && !::unlink(name.constData());
}
#endif

bool sameUser(QLocalSocket *client) {
#ifdef Q_OS_MACOS
    uid_t uid;
    gid_t gid;
    return !::getpeereid(int(client->socketDescriptor()), &uid, &gid) && uid == ::geteuid();
#elif defined(Q_OS_LINUX)
    ucred peer{};
    socklen_t size = sizeof(peer);
    return !::getsockopt(int(client->socketDescriptor()), SOL_SOCKET, SO_PEERCRED, &peer, &size)
           && size == sizeof(peer) && peer.uid == ::geteuid();
#else
    Q_UNUSED(client);
    return false;
#endif
}

QJsonObject failure(const QString &message) {
    return {{"ok", false}, {"error", message}};
}

void reply(QLocalSocket *client, const QJsonObject &result) {
    if (!client || client->state() != QLocalSocket::ConnectedState) return;
    auto data = QJsonDocument(result).toJson(QJsonDocument::Compact) + '\n';
    if (data.size() > MaxMessage) {
        data = QJsonDocument(failure("Response exceeds 24 MiB. Check project state before retrying."))
                   .toJson(QJsonDocument::Compact) + '\n';
    }
    if (client->write(data) != data.size()) return client->abort();
    QTimer::singleShot(30000, client, &QLocalSocket::abort);
    client->disconnectFromServer(); // Drain the reply asynchronously.
}

} // namespace

CodexSocket::CodexSocket() {
    server.setMaxPendingConnections(MaxClients);
    // Leave room for a burst so the first excess client can receive a busy reply.
    server.setListenBacklogSize(2 * MaxClients);
    server.setSocketOptions(QLocalServer::UserAccessOption);
    connect(&server, &QLocalServer::newConnection, this, &CodexSocket::acceptClients);
}

CodexSocket::~CodexSocket() { stop(); }

bool CodexSocket::running() const { return server.isListening(); }

bool CodexSocket::start(Handler handler, QString &error) {
    error.clear();
#if defined(Q_OS_MACOS) || defined(Q_OS_LINUX)
    if (!handler || running()) {
        error = "Codex needs a handler and an idle listener.";
        return false;
    }
    const auto folder = QDir::home().filePath(".pluto-codex");
    const auto path = QDir(folder).filePath("live.sock");
    directory = lockFolder(folder);
    if (directory < 0) {
        error = "Another Pluto may be connected, or ~/.pluto-codex is not private (0700).";
    } else if (!available(path)) {
        error = "The Codex socket is already in use or unavailable.";
    } else if (!server.listen(path)) {
        error = server.errorString();
    } else {
        dispatch = std::move(handler);
        return true;
    }
    stop();
#else
    Q_UNUSED(handler);
    error = "Live Codex connections are supported on macOS and Linux.";
#endif
    return false;
}

void CodexSocket::stop() {
    server.close();
    for (auto *client : std::exchange(clients, {})) {
        client->abort();
        client->deleteLater();
    }
    dispatch = {};
#if defined(Q_OS_MACOS) || defined(Q_OS_LINUX)
    if (directory >= 0) ::close(std::exchange(directory, -1));
#endif
}

void CodexSocket::acceptClients() {
    while (auto *client = server.nextPendingConnection()) {
        client->setReadBufferSize(64 * 1024);
        if (!sameUser(client) || clients.size() >= MaxClients + 1) {
            client->abort();
            client->deleteLater();
            continue;
        }
        clients.insert(client);
        connect(client, &QLocalSocket::disconnected, this, [this, client] {
            clients.remove(client);
            client->deleteLater();
        });
        if (clients.size() > MaxClients) {
            reply(client, failure("Pluto is busy. Try again shortly."));
            continue;
        }
        auto *timer = new QTimer(client);
        timer->setSingleShot(true);
        connect(timer, &QTimer::timeout, client, [client] {
            reply(client, failure("Timed out waiting for a complete request."));
        });
        timer->start(12000); // Allow the client to receive the error before its 15 s timeout.
        connect(client, &QLocalSocket::readyRead, client,
                [client, timer, handle = dispatch, bytes = QByteArray{}]() mutable {
            if (!timer->isActive() || client->state() != QLocalSocket::ConnectedState) return;
            const auto chunk = client->readAll();
            const auto newline = chunk.indexOf('\n');
            const auto count = newline < 0 ? chunk.size() : newline;
            if (bytes.size() + count >= MaxMessage) {
                timer->stop();
                return reply(client, failure("Request exceeds 24 MiB."));
            }
            bytes.append(chunk.constData(), count);
            if (newline < 0) return;
            timer->stop(); // Exactly one request, even if the editor enters a nested event loop.
            if (newline + 1 != chunk.size() || !bytes.isValidUtf8())
                return reply(client, failure("Expected one UTF-8 JSON line."));
            const auto doc = QJsonDocument::fromJson(bytes);
            bytes.clear();
            if (!doc.isObject()) return reply(client, failure("Expected a JSON object."));
            const QPointer<QLocalSocket> peer(client);
            try {
                const auto result = handle(doc.object());
                reply(peer, result);
            } catch (...) {
                reply(peer, failure("Pluto could not process this request."));
            }
        });
    }
}

} // namespace cel
