#include "sound.h"
#include <QtWidgets>
#include <QtEndian>
#include <iostream>
#include <stdexcept>

using namespace cel;

namespace {
void check(bool ok, const char *why) {
    if (!ok) throw std::runtime_error(why);
}

QByteArray ramp(int count) {
    QByteArray pcm(count * 2, '\0');
    for (int i = 0; i < count; ++i)
        qToLittleEndian<qint16>(i % 30000 - 15000, pcm.data() + 2 * i);
    return pcm;
}

void stereo() {
    Scene scene;
    const QByteArray stereo=QByteArray::fromHex("3412cced010002001000e0ff");
    scene.audio.append({"Pair",stereo,1,0,3,0,false,{},2});
    const auto output=mixSceneRange(scene,{},24,0,5,false,2);
    check(output==QByteArray(4,0)+stereo+QByteArray(4,0),"Stereo placement or stride lost");
    check(mixSceneRange(scene,{},24,0,5,false,3).isEmpty(),"Invalid channel count accepted");
    check(scene.mixRange(24,1,1)==QByteArray(2,0),"Anti-phase pair did not fold to silence");
    auto reversed=stereo;
    reversePcm(reversed,2);
    check(reversed==QByteArray::fromHex("1000e0ff010002003412cced"),"Reverse crossed channels");
    reversePcm(reversed,2);
    check(reversed==stereo,"Double reversal changed samples");
    scene.audio.first().count=2;
    scene.audio.first().offset=1;
    scene.audio.append({"Mono",QByteArray::fromHex("1000"),1,0,1});
    check(mixSceneRange(scene,{},24,1,2,false,2)==QByteArray::fromHex("110012001000e0ff"),
          "Mono and trimmed stereo clips lost alignment");
    const auto header=waveHeader(12,2);
    check(header.size()==44 && qFromLittleEndian<quint16>(header.constData()+22)==2 &&
          qFromLittleEndian<quint32>(header.constData()+28)==SampleRate*4 &&
          qFromLittleEndian<quint16>(header.constData()+32)==4,"Invalid stereo WAV header");
    check(waveHeader(2,2).isEmpty(),"Truncated stereo frame accepted");
}

void timing() {
    Scene scene;
    scene.length = 3;
    auto expected = QByteArray(2 * 5512, '\0');
    check(scene.mix(24) == expected, "Silence must cover the exact frame range");
    const auto source = ramp(6000);
    scene.audio.append(AudioClip{"Line", source, 1837, 200, 1838});
    expected.replace(2 * 1837, 2 * 1838, source.mid(2 * 200, 2 * 1838));
    check(scene.mix(24) == expected, "Second frame must contain 1,838 samples");
    scene.audio.append(AudioClip{"Tail", source, 3675, 0, 5000});
    expected.replace(2 * 3675, 2 * 1837, source.left(2 * 1837));
    check(scene.mix(24) == expected, "Final frame was rounded or mixed past the cut");
    scene.audio.last().muted = true;
    expected.replace(2 * 3675, 2 * 1837, QByteArray(2 * 1837, '\0'));
    check(scene.mix(24) == expected, "Muted clip leaked into the mix");

    QByteArray peaks(4, '\0');
    qToLittleEndian<qint16>(25000, peaks.data());
    qToLittleEndian<qint16>(-25000, peaks.data() + 2);
    AudioClip clip{"Peaks", peaks, 0, 0, 2};
    scene.audio = {clip, clip};
    auto result = scene.mix(24);
    check(qFromLittleEndian<qint16>(result.constData()) == 32767 &&
          qFromLittleEndian<qint16>(result.constData() + 2) == -32768, "Mixed peaks wrapped");
    clip.pcm = peaks.mid(2) + peaks.left(2);
    scene.audio.append(clip);
    check(scene.mix(24).left(4) == peaks, "Clipped before summing all clips");
    clip.gainDb = -6.02059991328;
    scene.audio = {clip};
    check(qFromLittleEndian<qint16>(scene.mix(24).constData()) == -12500, "Invalid dB gain");
}

bool editAt(Document &doc, int frame, const QString &action, bool accept = true) {
    bool clicked = false;
    QTimer::singleShot(0, [&] {
        auto *dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget());
        if (!dialog) return;
        for (auto *button : dialog->findChildren<QPushButton *>()) {
            if (button->text() == action && button->isEnabled()) {
                button->click();
                clicked = true;
                break;
            }
        }
        if (accept) dialog->accept();
        else dialog->reject();
    });
    const bool changed = editSound(nullptr, doc, frame);
    check(clicked, "Clip command missing or disabled");
    return changed;
}

void edits() {
    Document doc;
    doc.length = 5;
    doc.fps = 24;
    doc.audio.append(AudioClip{"Take", ramp(8000), 100, 77, 7000, -3, false});
    const auto original = doc.mix(doc.fps);
    check(!editAt(doc, 2, "Split", false) && doc.audio.size() == 1, "Cancel split the recording");
    check(editAt(doc, 2, "Split") && doc.audio.size() == 2, "Split failed");
    const auto &a = doc.audio.first();
    const auto &b = doc.audio.last();
    check(a.start + a.count == 3675 && b.start == 3675 && b.offset == a.offset + a.count &&
          a.count + b.count == 7000 && b.gainDb == a.gainDb, "Split broke source continuity");
    check(doc.mix(doc.fps) == original, "Split changed audio");
    check(editAt(doc, 1, "Trim start") && doc.audio.first().start == 1837 &&
          doc.audio.first().offset == 1814, "Trimming left failed to advance source offset");
    check(editAt(doc, 3, "Trim end") && doc.audio.last().count == 1837, "Incorrect right edge");
    check(editAt(doc, 0, "Move start") && doc.audio.first().start == 0 &&
          doc.audio.first().offset == 1814, "Shifting changed source offset");
    check(!editAt(doc, 0, "Move start"), "Unchanged settings reported a change");
    QTimer::singleShot(0, [&] {
        auto *dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget());
        if (!dialog) return;
        dialog->findChild<QDoubleSpinBox *>("sourceOffset")->setValue(7999. / SampleRate);
        dialog->findChild<QDoubleSpinBox *>("gainDb")->setValue(2.5);
        dialog->findChild<QCheckBox *>()->click();
        dialog->accept();
    });
    check(editSound(nullptr, doc, 0), "Manual fields were ignored");
    const auto &edited = doc.audio.first();
    check(edited.start == 0 && edited.offset == 7999 && edited.count == 1 &&
          edited.muted && edited.gainDb == 2.5, "Manual offset, duration, gain or mute was lost");
    check(editAt(doc, 0, "Remove clip") && doc.audio.size() == 1, "Remove failed");
    check(editAt(doc, 2, "Remove clip") && doc.audio.isEmpty(), "Last clip could not be removed");
}

void longRange() {
    auto doc = Document::create(false, {32, 32}, 1, {}, MaxFrames);
    const auto cut = frameSample(MaxFrames - 1, doc.fps);
    const auto source = ramp(2 * SampleRate);
    doc.audio.append(AudioClip{"Long take", source, cut - 4000, 0, int(source.size() / 2)});
    check(cut > INT_MAX && doc.valid(), "Late clip is outside the audio clock");
    check(doc.mix(doc.fps).isEmpty() && doc.mixRange(doc.fps, 0, MaxClipSamples + 1).isEmpty() &&
          doc.mixRange(doc.fps, -1, 1).isEmpty(), "Unbounded or negative PCM request accepted");
    check(doc.mixRange(doc.fps, cut - 4010, 4020) == QByteArray(20, '\0') + source.left(8020),
          "Late waveform failed to align at the clip start");
    check(doc.mixRange(doc.fps, cut, SampleRate + 1) ==
          source.mid(8000, 2 * SampleRate) + QByteArray(2, '\0'), "Padded scene end lost its final sample");
    const auto before = doc.mixRange(doc.fps, cut - 4000, SampleRate);
    check(editAt(doc, MaxFrames - 1, "Split") && doc.audio.last().start == cut &&
          doc.audio.last().offset == 4000 && doc.mixRange(doc.fps, cut - 4000, SampleRate) == before,
          "Late split shifted samples");
    doc.fps = MaxFps;
    check(doc.valid() && doc.mixRange(doc.fps, 0, 8) == QByteArray(16, '\0'),
          "Frame-rate change invalidated a retained clip");
    check(editAt(doc, MaxFrames - 1, "Move start") &&
          doc.audio.first().start == frameSample(MaxFrames - 1, MaxFps), "Late clip could not be moved");
    doc.fps = 1;
    check(editAt(doc, MaxFrames - 3, "Move start") &&
          doc.audio.first().start == frameSample(MaxFrames - 3, 1), "Move truncated a 64-bit position");
}

void writeWave(const QString &path, const QByteArray &pcm) {
    QFile file(path);
    check(file.open(QIODevice::WriteOnly), "Cannot create wave fixture");
    check(file.write(waveHeader(pcm.size())) == 44, "Cannot write WAV header");
    check(file.write(pcm) == pcm.size(), "Cannot write test PCM");
}

void decoding() {
    if (ffmpegPath().isEmpty()) {
        std::cout << "FFmpeg unavailable. Skipping codec checks.\n";
        return;
    }
    QTemporaryDir folder;
    check(folder.isValid(), "Cannot create audio fixture folder");
    const auto file = folder.filePath("Voice 01.wav");
    const auto pcm = ramp(SampleRate);
    writeWave(file, pcm);
    QString error;
    const auto clip = decodeSound(file, 1837, error);
    check(clip && clip->start == 1837 && clip->pcm == pcm && clip->offset == 0 &&
          clip->count == SampleRate && error.isEmpty(), "WAV import changed samples or timing");
    const auto late = frameSample(MaxFrames - 1, 1);
    const auto take = decodeSound(file, late, error);
    check(take && take->start == late && take->pcm == pcm, "Late audio import lost its placement");
    const auto mp3 = folder.filePath("Voice 01.mp3");
    if (QProcess::execute(ffmpegPath(), {"-v", "error", "-nostdin", "-i", file, mp3}) == 0) {
        const auto compressed = decodeSound(mp3, 0, error);
        check(compressed && compressed->count == SampleRate, "MP3 import changed duration");
    } else {
        std::cout << "No MP3 encoder available. Skipping MP3 import.\n";
    }
    const auto stereo = folder.filePath("Voice 02.wav");
    check(QProcess::execute(ffmpegPath(), {"-v", "error", "-nostdin", "-i", file,
                                            "-ar", "48000", "-ac", "2", stereo}) == 0,
          "Cannot generate 48 kHz stereo fixture");
    const auto resampled = decodeSound(stereo, 0, error);
    const bool probe=!QStandardPaths::findExecutable("ffprobe").isEmpty() ||
                     !QStandardPaths::findExecutable("ffprobe",{QFileInfo(ffmpegPath()).absolutePath()}).isEmpty();
    check(resampled && resampled->channels==(probe ? 2 : 1) && resampled->samples()==SampleRate,
          "Invalid resampling or channel count");
    writeWave(file, QByteArray(2 * (MaxClipSamples + 1), '\0'));
    check(!decodeSound(file, 0, error) && error.contains("ten minutes"), "Oversized clip accepted");
    writeWave(file, {});
    check(!decodeSound(file, 0, error) && !error.isEmpty(), "Empty recording accepted");
    check(QFile::remove(file), "Cannot remove temporary source");
    check(!decodeSound(file, 0, error) && !error.isEmpty(), "Missing source accepted");
}

#ifdef Q_OS_MACOS
// Opt in explicitly on a Mac with an audio endpoint. Only digital silence is submitted.
void silentPlayback() {
    SoundPlayer player;
    check(player.positionSamples() == -1, "Player reported a clock before play()");
    const QByteArray silence(2 * SampleRate, '\0');
    auto waitFor = [&](auto predicate, int timeout = 2000) {
        QElapsedTimer deadline;
        deadline.start();
        do {
            QCoreApplication::processEvents();
            if (predicate(player.positionSamples())) return true;
            QThread::msleep(5);
        } while (deadline.elapsed() < timeout);
        return false;
    };
    player.play(silence);
    check(waitFor([](int sample) { return sample >= SampleRate / 4; }), "Playback clock did not advance");
    player.play(silence.left(2 * frameSample(1, 12)));
    check(waitFor([](int sample) { return sample >= 0 && sample < frameSample(1, 12); }),
          "Scrub failed to replace the preceding audio");
    check(waitFor([](int sample) { return sample == -1; }), "Playback clock remained live after end");
    player.play(silence);
    check(waitFor([](int sample) { return sample > 0; }), "Silent preview failed to restart");
    player.stop();
    check(player.positionSamples() == -1, "stop() left audio active");

    Scene scene;
    scene.length = MaxFrames;
    const auto first = frameSample(MaxFrames - 7, 1);
    // Seven seconds cross both three-second refill boundaries. Submit only
    // digital silence. This compares clocks, not acoustic output latency.
    scene.audio.append({"Stereo",QByteArray(7*SampleRate*4,char(0)),first,0,7*SampleRate,0,false,{},2});
    for (bool reverse:{false,true}) {
        player.playRange(scene,1,first,7*SampleRate,{},reverse);
        QElapsedTimer wall;
        qint64 start=-1,previous=-1;
        QVector<double> skew;
        const auto finished=waitFor([&](qint64 sample) {
            if (sample<0) return false;
            if (start<0) {start=sample;wall.start();}
            check(sample>=previous,"Audio clock went backwards across queued buffers");
            previous=sample;
            skew.append(std::abs(1000.*(sample-start)/SampleRate-wall.nsecsElapsed()/1.e6));
            return sample>=6*SampleRate+SampleRate/4;
        },8500);
        check(finished && skew.size()>50,"Audio clock did not advance across queued buffers");
        std::sort(skew.begin(),skew.end());
        std::cout<<(reverse?"Reverse":"Forward")<<" stereo clock, sampled "<<skew.size()
                 <<" times until "<<previous<<" sample frames, p95 absolute wall-clock skew "
                 <<skew[int(skew.size()*.95)]<<" ms, max "<<skew.last()<<" ms.\n";
        check(skew[int(skew.size()*.95)]<100.,"Audio clock drift exceeded 100 ms");
        check(waitFor([](qint64 sample) { return sample == -1; }), "Queued playback did not finish");
    }
    player.playRange(scene, 1, first, 7 * SampleRate);
    check(waitFor([](qint64 sample) { return sample > 0; }), "Long preview failed to restart");
    player.stop();
    check(player.positionSamples() == -1, "stop() left queued playback active");
}
#endif
}

int main(int argc, char **argv) {
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QApplication app(argc, argv);
    try {
#ifdef Q_OS_MACOS
        if (app.arguments().contains("--silent-playback")) {
            silentPlayback();
            std::cout << "Mac silent preview, clock, scrub, completion and stop passed.\n";
            return 0;
        }
#endif
        timing();
        stereo();
        edits();
        longRange();
        decoding();
        std::cout << "Audio timing, mixing, clip edits and import passed.\n";
        return 0;
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
