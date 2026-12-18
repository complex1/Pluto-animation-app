#pragma once

#include "model.h"
#include <memory>

class QWidget;

namespace cel {
QString ffmpegPath();
QByteArray waveHeader(qsizetype pcmBytes);
std::optional<AudioClip> decodeSound(const QString &path, qint64 start, QString &error,
                                     QWidget *parent = nullptr);
bool importSound(QWidget *parent, Document &doc, int frame);
bool editSound(QWidget *parent, Document &doc, int frame);

class SoundPlayer {
public:
    SoundPlayer();
    ~SoundPlayer();
    void play(const QByteArray &pcm);
    void playRange(const Scene &scene, int fps, qint64 firstSample, qint64 sampleCount,const QVector<Symbol> &library={});
    void stop();
    // Relative to the current range or buffer, or -1 without an active audio clock.
    qint64 positionSamples() const;

private:
    // Implicitly shared snapshot for consistent playback across queued windows.
    struct Stream {
        Scene source;
        QVector<Symbol> library;
        int fps = Rate;
        qint64 cursor = 0, end = 0;
        void reset(const Scene &scene, int rate, qint64 first, qint64 count,const QVector<Symbol> &symbols);
        QByteArray take();
    };
    struct Backend;
    std::unique_ptr<Backend> backend;
};
} // namespace cel
