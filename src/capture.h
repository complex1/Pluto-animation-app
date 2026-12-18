#pragma once
#include "record.h"
#ifdef __APPLE__
#include <CoreMedia/CMSampleBuffer.h>
#endif
#include <QByteArray>
#include <QList>
#include <QString>
#include <memory>
#include <mutex>

namespace cel::recording {
// One buffer per attempt. Old permission replies and device callbacks can
// outlive the dialog, but can never feed samples to a subsequent recording.
class Take {
public:
    struct Status {
        int samples = 0, peak = 0;
        bool started = false;
        QString error;
    };
    bool active() const;
    void started();
    void append(const char *pcm, int bytes);
    void fail(const QString &message);
    Status poll();
    QByteArray finish();

private:
    mutable std::mutex mutex;
    bool closed = false;
    QByteArray data;
    Status status;
};

struct Input { QString id, name; };

class Microphone {
public:
    virtual ~Microphone() = default;
    virtual QList<Input> inputs() = 0;
    virtual void start(const QString &id, std::shared_ptr<Take> take) = 0;
    virtual void stop() = 0;
};

#ifdef Q_OS_MACOS
void appendAudio(Take &take, CMSampleBufferRef sample);
std::unique_ptr<Microphone> systemMicrophone();
#endif
bool dialog(QWidget *parent, Session &session, Microphone &mic);
} // namespace cel::recording
