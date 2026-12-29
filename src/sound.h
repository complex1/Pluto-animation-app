#pragma once

#include "model.h"
#include <memory>

class QWidget;

namespace cel {
QString ffmpegPath();
QByteArray waveHeader(qsizetype pcmBytes,int channels=1);
void reversePcm(QByteArray &pcm,int channels);
std::optional<AudioClip> decodeSound(const QString &path, qint64 start, QString &error,
                                     QWidget *parent = nullptr);
bool importSound(QWidget *parent, Document &doc, int frame);
bool editSound(QWidget *parent, Document &doc, int frame,int preferred=-1);

inline constexpr int MaxSoundClips=32;
enum class SoundCut { TrimStart, TrimEnd, Split };

// Both the waveform and the precision dialog cut on the same sample boundary.
// Keep gain keys in source coordinates and share the original interleaved PCM.
inline bool cutSound(QVector<AudioClip> &clips,int index,qint64 at,SoundCut how) {
    if (index<0 || index>=clips.size() || (how==SoundCut::Split && clips.size()>=MaxSoundClips))
        return false;
    auto tail=clips.at(index);
    if (at<=tail.start || at>=tail.start+tail.count) return false;
    const int left=int(at-tail.start);
    tail.start=at;
    tail.offset+=left;
    tail.count-=left;
    if (how!=SoundCut::TrimStart) clips[index].count=left;
    if (how==SoundCut::TrimStart) clips[index]=std::move(tail);
    if (how==SoundCut::Split) clips.insert(index+1,std::move(tail));
    return true;
}

class SoundPlayer {
public:
    SoundPlayer();
    ~SoundPlayer();
    void play(const QByteArray &pcm,int channels=1);
    void playRange(const Scene &scene, int fps, qint64 firstSample, qint64 sampleCount,const QVector<Symbol> &library={},bool reverse=false);
    void stop();
    // Relative to the current range or buffer, or -1 without an active audio clock.
    qint64 positionSamples() const;

private:
    // Implicitly shared snapshot for consistent playback across queued windows.
    struct Stream {
        Scene source;
        QVector<Symbol> library;
        int fps = Rate;
        bool reversed=false;
        qint64 cursor = 0, end = 0;
        void reset(const Scene &scene, int rate, qint64 first, qint64 count,const QVector<Symbol> &symbols);
        QByteArray take();
    };
    struct Backend;
    std::unique_ptr<Backend> backend;
};
} // namespace cel
