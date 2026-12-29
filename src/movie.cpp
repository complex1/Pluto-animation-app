#include "movie.h"
#include "sound.h"
#include <QCryptographicHash>
#include <QElapsedTimer>
#include <QFile>
#include <QDir>
#include <QFileInfo>
#include <QProcess>
#include <QSet>
#include <QTemporaryDir>
#include <algorithm>

namespace cel {
namespace {
struct SourceFrame {
    int scene;
    int frame;
};

// One cumulative boundary per scene, even for a very long project.
struct FrameMap {
    int firstScene = 0;
    QVector<int> ends;

    int size() const { return ends.isEmpty() ? 0 : ends.last(); }
    SourceFrame at(int index) const {
        const int i = int(std::upper_bound(ends.cbegin(), ends.cend(), index) - ends.cbegin());
        return {firstScene + i, index - (i ? ends[i - 1] : 0)};
    }
};

FrameMap frameMap(const Document &doc, bool allScenes) {
    FrameMap map;
    map.firstScene = allScenes ? 0 : doc.activeScene;
    const int end = allScenes ? doc.sceneCount() : map.firstScene + 1;
    for (int i = map.firstScene; i < end; ++i)
        map.ends.append(map.size() + doc.sceneAt(i).length);
    return map;
}

int outputFrames(const MovieOptions &settings, int projectRate) {
    const int length = settings.last - settings.first + 1;
    return std::max(1, qRound(double(length) * settings.fps / projectRate));
}

bool validSize(QSize size) {
    return !size.isEmpty() && size.width() <= MaxDimension && size.height() <= MaxDimension &&
           size.width() % 2 == 0 && size.height() % 2 == 0;
}

QImage render(Document &doc, SourceFrame source, QSize size, bool alpha = false,int sampling=0) {
    if (source.scene != doc.activeScene && !doc.switchScene(source.scene)) return {};
    auto original = exportFrame(doc,source.frame,size,sampling);
    if (original.isNull()) return {};
    // FFmpeg accepts straight RGBA. Passing Qt's premultiplied buffer would
    // darken the partially transparent edges when a compositor uses the MOV.
    if (alpha) return std::move(original).convertToFormat(QImage::Format_RGBA8888);
    // Use the same white matte for the dialog and the opaque H.264 stream.
    QImage frame(size, QImage::Format_RGBA8888);
    if (frame.isNull()) return {};
    frame.fill(Qt::white);
    QPainter painter(&frame);
    painter.setRenderHint(QPainter::SmoothPixmapTransform);
    painter.drawImage(frame.rect(), original);
    painter.end();
    return frame;
}

// Round against the complete export clock. Independent per-scene rounding
// can otherwise accumulate sample errors at non-integral rates.
SequenceStatus writeSound(const Document &doc, const FrameMap &frames, int first, int count,
                          const QString &path, const std::function<bool(int)> &progress) {
    const auto samples = [&](int n) { return frameSample(n, doc.fps); };
    // The concat demuxer expects the same sample format for every chunk,
    // including silent gaps, scene boundaries and nested symbol playback.
    const auto stereo=[](const Scene &s){
        return std::any_of(s.audio.cbegin(),s.audio.cend(),[](const AudioClip &clip){return clip.channels==2;});
    };
    int channels=1;
    for (int i=0;i<frames.ends.size();++i)
        if (stereo(doc.sceneAt(frames.firstScene+i))) channels=2;
    for (const auto &symbol:doc.symbols) if (stereo(symbol.scene)) channels=2;
    const int stride=channels*2;
    // Stage a playlist of bounded WAVs. A long gap references the same
    // silence repeatedly, even on filesystems that cannot store sparse PCM.
    QFile list(path);
    if (!list.open(QIODevice::WriteOnly | QIODevice::NewOnly)) return SequenceStatus::Failed;
    const auto dir = QFileInfo(path).dir();
    QSet<QByteArray> saved;
    auto append = [&](qint64 length, const QByteArray &pcm) {
        const auto id = pcm.isEmpty() ? "silence-" + QByteArray::number(length)
                                       : QCryptographicHash::hash(pcm, QCryptographicHash::Sha256).toHex();
        const auto name = id + ".wav";
        if (!saved.contains(name)) {
            QFile file(dir.filePath(QString::fromLatin1(name)));
            const auto header = waveHeader(length*stride,channels);
            if (!file.open(QIODevice::WriteOnly | QIODevice::NewOnly) || file.write(header) != header.size())
                return false;
            if (pcm.isEmpty()) {
                if (!file.resize(header.size() + length*stride)) return false;
            } else if (file.write(pcm) != pcm.size()) return false;
            if (!file.flush()) return false;
            saved.insert(name);
        }
        const auto line = "file " + name + "\n";
        return list.write(line) == line.size();
    };
    for (int i = 0; i < count;) {
        const auto source = frames.at(first + i);
        const auto &scene = doc.sceneAt(source.scene);
        const int end = std::min(count, i + scene.length - source.frame);
        const auto origin = samples(source.frame);
        const auto limit = origin + samples(end) - samples(i);
        Scene nested=scene;
        nested.audio.clear();
        const bool hasNested=sceneHasSound(nested,doc.symbols);
        auto cursor = origin;
        while (cursor < limit) {
            if (progress && !progress(0)) return SequenceStatus::Cancelled;
            auto next = hasNested ? cursor : limit;
            for (const auto &clip : scene.audio)
                if (!clip.muted && clip.start + clip.count > cursor)
                    next = std::min(next, std::max(clip.start, cursor));
            if (next > cursor) {
                const auto gap = next - cursor;
                const auto length = gap >= MaxClipSamples ? MaxClipSamples :
                                    gap >= 10 * SampleRate ? 10 * SampleRate :
                                    std::min<qint64>(gap, SampleRate);
                if (!append(length, {})) return SequenceStatus::Failed;
                cursor += length;
            } else {
                const auto length = std::min<qint64>(limit - cursor, 3 * SampleRate);
                const auto pcm = mixSceneRange(scene,doc.symbols,doc.fps,cursor,length,false,channels);
                if (pcm.size() != stride * length || !append(length, pcm)) return SequenceStatus::Failed;
                cursor += length;
            }
        }
        i = end;
    }
    return list.flush() ? SequenceStatus::Completed : SequenceStatus::Failed;
}

QStringList encoderArgs(const MovieOptions &settings, int projectRate,
                        const QString &sound, const QString &target) {
    const QString size = QString("%1x%2").arg(settings.size.width()).arg(settings.size.height());
    // Rate conversion happens once on the concatenated timeline. Each
    // source frame crosses the pipe once, including duplicated holds.
    QStringList args{"-v", "error", "-nostdin", "-n", "-f", "rawvideo", "-pix_fmt", "rgba",
                     "-video_size", size, "-framerate", QString::number(projectRate), "-i", "pipe:0"};
    if (settings.sound) {
        args << "-f" << "concat" << "-safe" << "1" << "-i" << sound << "-af" << "asetpts=N/SR/TB";
        if (settings.webmAlpha) args << "-c:a" << "libopus" << "-ar" << "48000";
        else args << "-c:a" << "aac";
        args << "-b:a" << "128k";
    }
    const auto filter = QString("fps=%1:eof_action=pass,trim=end_frame=%2")
                            .arg(settings.fps).arg(outputFrames(settings, projectRate));
    if (settings.webmAlpha) {
        // Explicit format negotiation is essential. A yuv420p fallback
        // would silently publish a black matte instead of transparency.
        args << "-vf" << filter+",scale=iw:ih,format=yuva420p" << "-c:v" << "libvpx-vp9"
             << "-auto-alt-ref" << "0" << "-deadline" << "good" << "-cpu-used" << "4"
             << "-crf" << "22" << "-b:v" << "0" << "-pix_fmt" << "+yuva420p";
    } else if (settings.proResAlpha && settings.hevcAlpha) {
        args << "-vf" << filter+",scale=iw:ih,format=bgra" << "-c:v" << "hevc_videotoolbox"
             << "-alpha_quality" << "1" << "-pix_fmt" << "+bgra" << "-tag:v" << "hvc1";
    } else if (settings.proResAlpha) {
        // Request a strict alpha pixel format. The explicit RGB conversion
        // lets us disable FFmpeg's fallback to a format without transparency.
        args << "-vf" << filter + ",scale=out_color_matrix=bt709:out_range=tv"
             << "-c:v" << "prores_ks" << "-profile:v" << "4" << "-alpha_bits" << "16"
             << "-pix_fmt" << "+yuva444p10le" << "-colorspace" << "bt709"
             << "-color_primaries" << "bt709" << "-color_trc" << "iec61966-2-1";
    } else {
        args << "-vf" << filter << "-c:v" << "libx264" << "-preset" << "veryfast" << "-crf" << "18"
             << "-pix_fmt" << "yuv420p";
    }
    if (!settings.webmAlpha) args << "-movflags" << "+faststart";
    args << target;
    return args;
}
} // namespace

QString alphaMovieError(bool hevc) {
    const auto encoder = ffmpegPath();
    if (encoder.isEmpty())
        return "Transparent MOV requires FFmpeg with ProRes 4444. Export a transparent PNG sequence instead.";
    QProcess probe;
    probe.setProcessChannelMode(QProcess::MergedChannels);
    probe.start(encoder, {"-hide_banner", "-nostdin", "-h", hevc?"encoder=hevc_videotoolbox":"encoder=prores_ks"});
    if (!probe.waitForFinished(3000)) {
        if (probe.state() != QProcess::NotRunning) {
            probe.kill();
            probe.waitForFinished(1000);
        }
        return "Cannot check the ProRes encoder. Check FFmpeg or export a transparent PNG sequence.";
    }
    const auto info = probe.readAll();
    if (hevc) {
        if (probe.exitCode() || !info.contains("alpha_quality") || !info.contains("bgra"))
            return "HEVC alpha requires Apple VideoToolbox with FFmpeg alpha support.";
        return {};
    }
    if (probe.exitStatus() != QProcess::NormalExit || probe.exitCode() ||
        !info.contains("yuva444p10le") || !info.contains("alpha_bits"))
        return "This FFmpeg lacks ProRes 4444 alpha support (prores_ks). Export a transparent PNG sequence instead.";
    return {};
}

static bool supportsCodec(QString codec,QByteArray format) {
    const auto encoder=ffmpegPath();
    if (encoder.isEmpty()) return false;
    QProcess probe;
    probe.setProcessChannelMode(QProcess::MergedChannels);
    probe.start(encoder,{"-hide_banner","-nostdin","-h","encoder="+codec});
    if (!probe.waitForFinished(3000)) {
        if (probe.state()!=QProcess::NotRunning) {probe.kill();probe.waitForFinished(1000);}
        return false;
    }
    return probe.exitStatus()==QProcess::NormalExit && !probe.exitCode() && probe.readAll().contains(format);
}
QString reviewMovieError(bool sound) {
    if (!supportsCodec("libx264","yuv420p")) return "Review MP4 needs FFmpeg with H.264 support (libx264).";
    if (sound && !supportsCodec("aac","Encoder aac ")) return "MP4 audio needs AAC support. Turn off sound or choose another format.";
    return {};
}
QString webmAlphaError(bool sound) {
    if (!supportsCodec("libvpx-vp9","yuva420p"))
        return "Transparent WebM needs FFmpeg with libvpx-vp9 alpha support. Try ProRes 4444 or a PNG sequence.";
    if (sound && !supportsCodec("libopus","Encoder libopus "))
        return "WebM audio needs FFmpeg with libopus. Turn off sound or choose MOV.";
    return {};
}

SequenceResult writeMovie(Document snapshot, MovieOptions options, const std::function<bool(int)> &progress) {
    const auto fail = [](QString reason) { return SequenceResult{SequenceStatus::Failed, reason}; };
    if (!snapshot.valid()) return fail("The project cannot be rendered.");
    const auto source = frameMap(snapshot, options.allScenes);
    if (options.first < 1 || options.first > options.last || options.last > source.size())
        return fail("Choose a valid frame range.");
    if (!Document::supports(options.size, options.fps))
        return fail(QString("Choose dimensions from 1 to %1 px and a frame rate from 1 to %2 fps.")
                    .arg(MaxDimension).arg(MaxFps));
    if (options.webmAlpha && (options.proResAlpha || options.hevcAlpha))
        return fail("Choose one transparent video codec.");
    const bool alpha=options.proResAlpha || options.webmAlpha;
    if (!alpha && !validSize(options.size)) return fail("H.264 requires even width and height.");
    const auto extension=options.webmAlpha ? QStringLiteral("webm") :
                         options.proResAlpha ? QStringLiteral("mov") : QStringLiteral("mp4");
    const QFileInfo target(options.path);
    if (target.suffix().compare(extension, Qt::CaseInsensitive) || !target.absoluteDir().exists())
        return fail(options.webmAlpha ? "Select a WebM file in an existing folder." :
                    options.proResAlpha ? "Select a MOV file in an existing folder."
                                       : "Select an MP4 file in an existing folder.");
    if (target.exists() || target.isSymLink()) return fail("The file already exists. Choose another name.");
    if (alpha) {
        const auto error=options.webmAlpha ? webmAlphaError(options.sound) : alphaMovieError(options.hevcAlpha);
        if (!error.isEmpty()) return fail(error);
        if (options.omitBackground) {
            snapshot.background = QColor();
            for (auto &scene : snapshot.otherScenes) scene.background = QColor();
        }
    }
    const QString encoder = ffmpegPath();
    if (encoder.isEmpty()) return fail("MP4 export requires FFmpeg with H.264 and AAC support.");

    const int first = options.first - 1;
    const int count = options.last - first;
    const SequenceResult cancelled{SequenceStatus::Cancelled, {}};
    if (progress && !progress(0)) return cancelled;
    QTemporaryDir staging(target.absoluteDir().filePath(".cel-movie-XXXXXX"));
    if (!staging.isValid()) return fail(staging.errorString());
    const auto movie = staging.filePath("output." + extension);
    const auto sound = staging.filePath("mix.ffconcat");
    if (options.sound) {
        const auto status = writeSound(snapshot, source, first, count, sound, progress);
        if (status == SequenceStatus::Cancelled) return cancelled;
        if (status == SequenceStatus::Failed) return fail("Cannot prepare the audio track.");
    }

    QProcess process;
    process.setStandardOutputFile(QProcess::nullDevice());
    process.start(encoder, encoderArgs(options, snapshot.fps, sound, movie));
    if (!process.waitForStarted(5000)) return fail(process.errorString());
    auto stop = [&](SequenceResult result) {
        if (process.state() != QProcess::NotRunning) {
            process.kill();
            process.waitForFinished(5000);
        }
        return result;
    };
    auto encoderError = [&] {
        auto message = QString::fromUtf8(process.readAllStandardError()).trimmed().right(800);
        if (options.webmAlpha) message="Cannot encode VP9 alpha. Try ProRes 4444 or PNG. "+message;
        else if (options.hevcAlpha) message="Cannot encode HEVC alpha on this device. Try ProRes 4444. "+message;
        else if (options.proResAlpha)
            message = "Cannot encode ProRes 4444. Check FFmpeg and free space or export a transparent PNG sequence.\n" + message;
        else if (message.isEmpty())
            message = "Check FFmpeg’s H.264 and AAC encoders and the available disk space.";
        return stop(fail(message));
    };

    int done = 0;
    auto keepGoing = [&] { return !progress || progress(done); };
    QElapsedTimer stall;
    while (done < count) {
        if (!keepGoing()) return stop(cancelled);
        const QImage frame = render(snapshot, source.at(first + done), options.size, alpha,options.sampling);
        if (frame.isNull()) return stop(fail("Cannot render the movie frame."));
        const auto bytes = frame.sizeInBytes();
        if (process.write(reinterpret_cast<const char *>(frame.constBits()), bytes) != bytes)
            return encoderError();
        // Bound the queue to one frame and allow cancellation during pipe backpressure.
        stall.start();
        while (process.bytesToWrite() > 0) {
            if (!keepGoing()) return stop(cancelled);
            if (process.waitForBytesWritten(100)) stall.restart();
            else if (process.state() == QProcess::NotRunning || process.error() == QProcess::WriteError ||
                     stall.elapsed() > 60000)
                return encoderError();
        }
        ++done;
    }
    process.closeWriteChannel();
    stall.start();
    while (process.state() != QProcess::NotRunning) {
        if (!keepGoing()) return stop(cancelled);
        process.waitForFinished(100);
        if (stall.elapsed() > 60000) return stop(fail("FFmpeg timed out while finishing the movie."));
    }
    if (process.exitStatus() != QProcess::NormalExit || process.exitCode() != 0 || QFileInfo(movie).size() <= 0)
        return encoderError();
    if (!keepGoing()) return cancelled;
    if (!publishExport(movie, target.absoluteFilePath()))
        return fail("Cannot publish the movie. Check the file name and folder permissions.");
    return {SequenceStatus::Completed, QDir::toNativeSeparators(target.absoluteFilePath())};
}
} // namespace cel
