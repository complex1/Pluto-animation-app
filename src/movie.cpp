#include "movie.h"
#include "sound.h"
#include <QCheckBox>
#include <QComboBox>
#include <QCryptographicHash>
#include <QDialogButtonBox>
#include <QElapsedTimer>
#include <QFile>
#include <QFileDialog>
#include <QFormLayout>
#include <QLabel>
#include <QMessageBox>
#include <QProcess>
#include <QPushButton>
#include <QRegularExpression>
#include <QSet>
#include <QSlider>
#include <QSpinBox>
#include <QStandardPaths>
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

QImage render(Document &doc, SourceFrame source, QSize size, bool alpha = false) {
    if (source.scene != doc.activeScene && !doc.switchScene(source.scene)) return {};
    auto original = doc.imageAtSize(source.frame,size);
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
            const auto header = waveHeader(length * 2);
            if (!file.open(QIODevice::WriteOnly | QIODevice::NewOnly) || file.write(header) != header.size())
                return false;
            if (pcm.isEmpty()) {
                if (!file.resize(header.size() + length * 2)) return false;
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
                const auto pcm = mixSceneRange(scene,doc.symbols,doc.fps,cursor,length);
                if (pcm.size() != 2 * length || !append(length, pcm)) return SequenceStatus::Failed;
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
    if (settings.sound)
        args << "-f" << "concat" << "-safe" << "1" << "-i" << sound
             << "-af" << "asetpts=N/SR/TB" << "-c:a" << "aac" << "-b:a" << "128k";
    const auto filter = QString("fps=%1:eof_action=pass,trim=end_frame=%2")
                            .arg(settings.fps).arg(outputFrames(settings, projectRate));
    if (settings.proResAlpha) {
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
    args << "-movflags" << "+faststart" << target;
    return args;
}
} // namespace

QString alphaMovieError() {
    const auto encoder = ffmpegPath();
    if (encoder.isEmpty())
        return "Transparent MOV requires FFmpeg with ProRes 4444. Export a transparent PNG sequence instead.";
    QProcess probe;
    probe.setProcessChannelMode(QProcess::MergedChannels);
    probe.start(encoder, {"-hide_banner", "-nostdin", "-h", "encoder=prores_ks"});
    if (!probe.waitForFinished(3000)) {
        if (probe.state() != QProcess::NotRunning) {
            probe.kill();
            probe.waitForFinished(1000);
        }
        return "Cannot check the ProRes encoder. Check FFmpeg or export a transparent PNG sequence.";
    }
    const auto info = probe.readAll();
    if (probe.exitStatus() != QProcess::NormalExit || probe.exitCode() ||
        !info.contains("yuva444p10le") || !info.contains("alpha_bits"))
        return "This FFmpeg lacks ProRes 4444 alpha support (prores_ks). Export a transparent PNG sequence instead.";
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
    if (!options.proResAlpha && !validSize(options.size))
        return fail("H.264 requires even width and height.");
    const auto extension = options.proResAlpha ? QStringLiteral("mov") : QStringLiteral("mp4");
    const QFileInfo target(options.path);
    if (target.suffix().compare(extension, Qt::CaseInsensitive) || !target.absoluteDir().exists())
        return fail(options.proResAlpha ? "Select a MOV file in an existing folder."
                                       : "Select an MP4 file in an existing folder.");
    if (target.exists() || target.isSymLink()) return fail("The file already exists. Choose another name.");
    if (options.proResAlpha) {
        const auto error = alphaMovieError();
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
        if (options.proResAlpha)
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
        const QImage frame = render(snapshot, source.at(first + done), options.size, options.proResAlpha);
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

static std::optional<MovieOptions> chooseMovie(QWidget *parent, const Document &doc) {
    QDialog dialog(parent);
    dialog.setWindowTitle("Export MP4");
    auto *layout = new QVBoxLayout(&dialog);
    auto *preview = new QLabel;
    preview->setFixedSize(400, 200);
    preview->setAlignment(Qt::AlignCenter);
    preview->setStyleSheet("background: #121418;");
    auto *scrub = new QSlider(Qt::Horizontal);
    auto *caption = new QLabel;
    caption->setTextFormat(Qt::PlainText);
    layout->addWidget(preview, 0, Qt::AlignHCenter);
    layout->addWidget(scrub);
    layout->addWidget(caption);
    auto *form = new QFormLayout;
    layout->addLayout(form);
    auto *scope = new QComboBox;
    scope->addItem("Current scene");
    if (doc.sceneCount() > 1) scope->addItem(QString("All scenes (%1)").arg(doc.sceneCount()));
    form->addRow("Export", scope);
    auto spin = [](int min, int max, int step = 1) {
        auto *box = new QSpinBox;
        box->setRange(min, max);
        box->setSingleStep(step);
        box->setKeyboardTracking(false);
        return box;
    };
    auto *first = spin(1, doc.length);
    auto *last = spin(1, doc.length);
    auto *range = new QHBoxLayout;
    range->addWidget(first);
    range->addWidget(new QLabel("to"));
    range->addWidget(last);
    range->addStretch();
    form->addRow("Frames", range);
    auto *width = spin(2, MaxDimension, 2);
    auto *height = spin(2, MaxDimension, 2);
    auto *lock = new QCheckBox("Keep aspect ratio");
    auto *size = new QHBoxLayout;
    size->addWidget(width);
    size->addWidget(new QLabel("×"));
    size->addWidget(height);
    size->addWidget(lock);
    form->addRow("Size in px", size);
    auto *fps = spin(1, MaxFps);
    fps->setSuffix(" fps");
    auto *audio = new QCheckBox("Include sound");
    auto *format = new QHBoxLayout;
    format->addWidget(fps);
    format->addWidget(audio);
    format->addStretch();
    form->addRow("Frame rate", format);
    auto *summary = new QLabel;
    layout->addWidget(summary);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel |
                                         QDialogButtonBox::Reset);
    auto *save = buttons->button(QDialogButtonBox::Save);
    save->setText("Export…");
    layout->addWidget(buttons);

    Document view = doc;
    FrameMap source;
    auto settings = [&] {
        return MovieOptions{{}, scope->currentIndex() == 1, first->value(), last->value(),
                            {width->value(), height->value()}, fps->value(), audio->isChecked()};
    };
    auto refresh = [&] {
        if (!source.size()) return;
        const auto options = settings();
        const int output = outputFrames(options, doc.fps);
        const bool valid = validSize(options.size);
        save->setEnabled(valid);
        summary->setText(valid ? QString("H.264%1   ·   %2 frames   ·   %3 s")
                             .arg(options.sound ? " + AAC" : "").arg(output)
                             .arg(double(output) / options.fps, 0, 'f', 2)
                             : "H.264 requires even width and height.");
        const auto item = source.at(scrub->value() - 1);
        const auto scaled = options.size.scaled(preview->size(), Qt::KeepAspectRatio).expandedTo({1, 1});
        preview->setPixmap(QPixmap::fromImage(render(view, item, scaled)));
        const auto label = QString("%1   ·   Frame %2 of %3").arg(view.sceneName)
                               .arg(item.frame + 1).arg(view.length);
        caption->setText(caption->fontMetrics().elidedText(label, Qt::ElideMiddle, preview->width()));
    };
    auto setRange = [&] {
        QSignalBlocker block(scrub);
        last->setMinimum(first->value());
        scrub->setRange(first->value(), last->value());
        refresh();
    };
    auto setScope = [&] {
        source = frameMap(doc, scope->currentIndex() == 1);
        QSignalBlocker blockStart(first), blockEnd(last), blockPreview(scrub);
        first->setRange(1, source.size());
        last->setRange(1, source.size());
        first->setValue(1);
        last->setValue(source.size());
        scrub->setRange(1, source.size());
        scrub->setValue(1);
        refresh();
    };
    auto reset = [&] {
        QSignalBlocker block(scope), blockWidth(width), blockHeight(height), blockLock(lock);
        scope->setCurrentIndex(0);
        width->setValue(doc.outputSize().width() + doc.outputSize().width() % 2);
        height->setValue(doc.outputSize().height() + doc.outputSize().height() % 2);
        lock->setChecked(true);
        fps->setValue(doc.fps);
        audio->setChecked(true);
        setScope();
    };
    auto resize = [&](QSpinBox *changed, QSpinBox *other, int axis, int otherAxis) {
        if (lock->isChecked()) {
            QSignalBlocker block(other), blockChanged(changed);
            const int maximum = std::min(MaxDimension, (MaxDimension * axis / otherAxis) / 2 * 2);
            changed->setValue(std::min(maximum, changed->value()));
            other->setValue(2 * qRound(0.5 * changed->value() * otherAxis / axis));
        }
        refresh();
    };
    auto matchWidth = [&] { resize(width, height, doc.outputSize().width(), doc.outputSize().height()); };
    QObject::connect(width, &QSpinBox::valueChanged, &dialog, matchWidth);
    QObject::connect(height, &QSpinBox::valueChanged, &dialog, [&] {
        resize(height, width, doc.outputSize().height(), doc.outputSize().width());
    });
    QObject::connect(lock, &QCheckBox::toggled, &dialog, matchWidth);
    QObject::connect(scope, &QComboBox::currentIndexChanged, &dialog, setScope);
    QObject::connect(first, &QSpinBox::valueChanged, &dialog, setRange);
    QObject::connect(last, &QSpinBox::valueChanged, &dialog, setRange);
    QObject::connect(scrub, &QSlider::valueChanged, &dialog, refresh);
    QObject::connect(fps, &QSpinBox::valueChanged, &dialog, refresh);
    QObject::connect(audio, &QCheckBox::toggled, &dialog, refresh);
    QObject::connect(buttons->button(QDialogButtonBox::Reset), &QPushButton::clicked, &dialog, reset);
    QObject::connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    QObject::connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    reset();
    if (dialog.exec() != QDialog::Accepted) return std::nullopt;
    return settings();
}

void exportMovie(QWidget *parent, const Document &doc, const QString &projectName) {
    if (ffmpegPath().isEmpty()) {
        QMessageBox::warning(parent, "Pluto",
            "MP4 export requires FFmpeg with H.264 and AAC support. PNG export is available.");
        return;
    }
    auto options = chooseMovie(parent, doc);
    if (!options) return;
    auto name = projectName.trimmed();
    name.replace(QRegularExpression(R"([\\/:*?"<>|\x00-\x1f])"), "_");
    if (name.isEmpty()) name = "Movie";
    auto path = QDir(QStandardPaths::writableLocation(QStandardPaths::MoviesLocation)).filePath(name + ".mp4");
    while (true) {
        path = QFileDialog::getSaveFileName(parent, "Export MP4", path, "MP4 movie (*.mp4)", nullptr,
                                            QFileDialog::DontConfirmOverwrite);
        if (path.isEmpty()) return;
        if (!path.endsWith(".mp4", Qt::CaseInsensitive)) path += ".mp4";
        if (!QFileInfo::exists(path) && !QFileInfo(path).isSymLink()) break;
        QMessageBox::warning(parent, "Pluto", "The file already exists. Choose a new name.");
    }
    options->path = path;
    runExport(parent, "MP4 movie", options->last - options->first + 1,
              [snapshot = doc, settings = *options](const auto &progress) {
                  return writeMovie(snapshot, settings, progress);
              });
}
} // namespace cel
