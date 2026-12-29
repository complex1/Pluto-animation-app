#include "sound.h"
#include <QDebug>
#include <QTimer>
#import <AVFoundation/AVFoundation.h>

namespace cel {
struct SoundPlayer::Backend {
    Stream stream;
    AVAudioPlayer *player = nil, *queued = nil;
    QTimer refill;
    qint64 played = 0, currentCount = 0, queuedCount = 0;
    NSTimeInterval nextStart = 0;

    static AVAudioPlayer *audio(const QByteArray &pcm,int channels) {
        if (pcm.isEmpty()) return nil;
        const auto header=waveHeader(pcm.size(),channels);
        if (header.isEmpty()) return nil;
        @autoreleasepool {
            auto *wave = [NSMutableData dataWithCapacity:header.size() + pcm.size()];
            [wave appendBytes:header.constData() length:header.size()];
            [wave appendBytes:pcm.constData() length:pcm.size()];
            NSError *error = nil;
            auto *player = [[AVAudioPlayer alloc] initWithData:wave error:&error];
            if (!player) qWarning() << "Audio playback failed" << QString::fromNSString(error.localizedDescription);
            return player;
        }
    }

    // Schedule on the device clock. The timer only refills the next buffer.
    void enqueue() {
        if (stream.cursor < stream.end) {
            const auto pcm = stream.take();
            queued = audio(pcm,2);
            queuedCount = pcm.size() / 4;
            if (![queued playAtTime:nextStart]) {
                qWarning() << "Unable to schedule the next audio buffer.";
                queued = nil;
            }
            nextStart += double(queuedCount) / SampleRate;
        }
        if (queued) refill.start(100);
        else refill.stop();
    }

    void advance() {
        if (!queued || player.playing) return;
        played += currentCount;
        player = queued;
        currentCount = queuedCount;
        queued = nil;
        enqueue();
    }

    void begin(const QByteArray &pcm,int channels=2) {
        player = audio(pcm,channels);
        if (!player) return;
        if (![player play]) {
            qWarning() << "Unable to start audio playback.";
            player = nil;
            return;
        }
        currentCount = pcm.size() / (2*channels);
        nextStart = player.deviceCurrentTime - player.currentTime + double(currentCount) / SampleRate;
        enqueue();
    }
};

SoundPlayer::SoundPlayer() : backend(std::make_unique<Backend>()) {
    QObject::connect(&backend->refill, &QTimer::timeout, &backend->refill, [this] { backend->advance(); });
}
SoundPlayer::~SoundPlayer() { stop(); }

void SoundPlayer::stop() {
    backend->refill.stop();
    [backend->player stop];
    [backend->queued stop];
    backend->player = nil;
    backend->queued = nil;
    backend->stream = {};
    backend->played = 0;
}

qint64 SoundPlayer::positionSamples() const {
    backend->advance();
    auto *player = backend->player;
    return player.playing ? backend->played + qint64(player.currentTime * SampleRate) : -1;
}

void SoundPlayer::play(const QByteArray &pcm,int channels) {
    stop();
    backend->begin(pcm,channels);
}

void SoundPlayer::playRange(const Scene &scene, int fps, qint64 firstSample, qint64 sampleCount,const QVector<Symbol> &library,bool reverse) {
    stop();
    backend->stream.reset(scene, fps, firstSample, sampleCount,library);
    backend->stream.reversed=reverse;
    backend->begin(backend->stream.take());
}
} // namespace cel
