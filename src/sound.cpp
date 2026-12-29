#include "sound.h"
#include "pen_value.h"
#include "ui_theme.h"
#include <QtWidgets>
#include <algorithm>

namespace cel {
namespace {
// Keep mono sources bit-exact and fold surround down to a stereo pair.
// Audio-only installs may provide FFmpeg without its stream probe.
int soundChannels(const QString &path) {
    QString probe=QStandardPaths::findExecutable("ffprobe",{QFileInfo(ffmpegPath()).absolutePath()});
    if (probe.isEmpty()) probe=QStandardPaths::findExecutable("ffprobe");
    if (probe.isEmpty()) return 1;
    QProcess p;
    p.start(probe,{"-v","error","-protocol_whitelist","file","-select_streams","a:0",
                   "-show_entries","stream=channels","-of","csv=p=0",path},QIODevice::ReadOnly);
    if (!p.waitForFinished(3000)) {
        if (p.state()!=QProcess::NotRunning) {p.kill();p.waitForFinished(1000);}
        return 1;
    }
    return p.readAllStandardOutput().trimmed().toInt()>1 ? 2 : 1;
}
}

std::optional<AudioClip> decodeSound(const QString &path, qint64 start, QString &error, QWidget *parent) {
    error.clear();
    const auto decoder = ffmpegPath();
    const QFileInfo file(path);
    if (decoder.isEmpty()) error = "Install FFmpeg to import sound.";
    else if (!file.isFile() || !file.isReadable()) error = "Cannot read the selected audio file.";
    else if (start < 0 || start > frameSample(MaxFrames, 1)) error = "Choose a valid timeline start.";
    if (!error.isEmpty()) return {};

    QProcess process;
    const int channels=soundChannels(file.absoluteFilePath());
    // Decode one extra frame to distinguish an exact ten-minute clip from a truncated one.
    const QString filter = QString("aresample=%1,atrim=end_sample=%2").arg(SampleRate).arg(MaxClipSamples + 1);
    const QStringList args{"-v", "error", "-nostdin", "-xerror", "-protocol_whitelist", "file,pipe",
                           "-i", file.absoluteFilePath(), "-map", "0:a:0", "-af", filter,
                           "-ac", QString::number(channels), "-ar", QString::number(SampleRate), "-f", "s16le", "pipe:1"};
    QEventLoop loop;
    QTimer deadline;
    QByteArray diagnostics;
    QObject::connect(&process, &QProcess::readyReadStandardError, &loop, [&] {
        const auto errors = process.readAllStandardError();
        diagnostics += errors.left(512 - diagnostics.size());
    });
    deadline.setSingleShot(true);
    QObject::connect(&deadline, &QTimer::timeout, &loop, [&] {
        error = "Decoding timed out. Try a shorter recording.";
        process.kill();
    });
    QObject::connect(&process, &QProcess::finished, &loop, &QEventLoop::quit);
    QObject::connect(&process, &QProcess::errorOccurred, &loop, [&](QProcess::ProcessError reason) {
        if (reason == QProcess::FailedToStart) {
            error = process.errorString();
            loop.quit();
        }
    });
    std::unique_ptr<QProgressDialog> progress;
    if (parent) {
        progress = std::make_unique<QProgressDialog>("Decoding audio…", "Cancel", 0, 0, parent);
        progress->setWindowModality(Qt::ApplicationModal);
        progress->setMinimumDuration(0);
        QObject::connect(progress.get(), &QProgressDialog::canceled, &process, &QProcess::kill);
        progress->show();
    }
    deadline.start(120000);
    process.start(decoder, args, QIODevice::ReadOnly);
    if (process.state() != QProcess::NotRunning) loop.exec();
    if (progress && progress->wasCanceled()) return {};
    if (!error.isEmpty()) return {};

    auto pcm = process.readAllStandardOutput();
    if (process.exitStatus() != QProcess::NormalExit || process.exitCode() || pcm.isEmpty() || pcm.size() % (2*channels)) {
        error = "Could not decode the selected audio track. " + QString::fromUtf8(diagnostics).trimmed();
        return {};
    }
    if (pcm.size() > MaxClipSamples * 2 * channels) {
        error = "Choose an audio clip up to ten minutes long.";
        return {};
    }
    const int count = int(pcm.size() / (2*channels));
    return AudioClip{file.fileName(), std::move(pcm), start, 0, count,0,false,{},channels};
}

bool importSound(QWidget *parent, Document &doc, int frame) {
    if (doc.audio.size() >= MaxSoundClips) {
        QMessageBox::warning(parent, "Import sound", "A scene supports up to 32 audio clips.");
        return false;
    }
    const auto path = QFileDialog::getOpenFileName(parent, "Import sound", {},
        "Audio (*.wav *.mp3 *.aif *.aiff *.m4a *.aac *.flac *.ogg *.opus)");
    if (path.isEmpty()) return false;
    QString error;
    auto clip = decodeSound(path, frameSample(frame, doc.fps), error, parent);
    if (!clip) {
        if (!error.isEmpty()) QMessageBox::warning(parent, "Import sound", error);
        return false;
    }
    doc.audio.append(std::move(*clip));
    return true;
}

namespace {
class GainGraph final : public QWidget {
    QRectF plot() const { return QRectF(rect()).adjusted(43,10,-13,-10); }
    double x(int sample) const {
        return plot().left()+plot().width()*(sample-clip.offset)/std::max(1,clip.count-1);
    }
    double y(double db) const { return plot().top()+plot().height()*(12.-db)/108.; }
    bool dragging=false;
    int hit(QPointF pt) const {
        for (auto it=clip.gainKeys.lowerBound(clip.offset);it!=clip.gainKeys.cend() && it.key()<clip.offset+clip.count;++it)
            if (QLineF(pt,{x(it.key()),y(it.value())}).length()<9) return it.key();
        return -1;
    }
    void mousePressEvent(QMouseEvent *e) override {
        if (e->button()!=Qt::LeftButton || !clip.count) return;
        const int key=hit(e->position());
        dragging=key>=0;
        pick(dragging ? key : clip.offset+qRound(std::clamp((e->position().x()-plot().left())/plot().width(),0.,1.)*(clip.count-1)));
    }
    void mouseMoveEvent(QMouseEvent *e) override {
        if (dragging && (e->buttons()&Qt::LeftButton))
            adjust(std::clamp(std::round(12.-108.*(e->position().y()-plot().top())/plot().height()),-96.,12.));
    }
    void mouseReleaseEvent(QMouseEvent *) override { dragging=false; }
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(ui::well));
        p.drawRoundedRect(rect(),6,6);
        if (!clip.count) return;
        auto font=p.font(); font.setPixelSize(10); p.setFont(font);
        for (const int db : {12,0,-24,-48,-72,-96}) {
            p.setPen(QColor(ui::muted));
            p.drawText(QRectF(1,y(db)-7,33,14),Qt::AlignRight|Qt::AlignVCenter,QString::number(db));
            p.setPen(QColor(db ? ui::bar : ui::line));
            p.drawLine(QPointF(plot().left(),y(db)),QPointF(plot().right(),y(db)));
        }
        p.setPen(QColor(ui::playhead));
        p.drawLine(QPointF(x(cursor),plot().top()),QPointF(x(cursor),plot().bottom()));
        QPainterPath curve;
        const int last=clip.offset+clip.count-1;
        curve.moveTo(x(clip.offset),y(clip.gainAt(clip.offset)));
        QVector<QPointF> dots;
        for (auto it=clip.gainKeys.lowerBound(clip.offset);it!=clip.gainKeys.cend() && it.key()<=last;++it) {
            dots.append({x(it.key()),y(it.value())});
            curve.lineTo(dots.last());
        }
        curve.lineTo(x(last),y(clip.gainAt(last)));
        p.setPen(QPen(QColor(ui::waveform),2));
        p.setBrush(Qt::NoBrush);
        p.drawPath(curve);
        p.setBrush(QColor(ui::waveform));
        for (const auto &point : dots) p.drawEllipse(point,3,3);
        p.setBrush(QColor(ui::playhead));
        p.setPen(QPen(QColor(ui::well),1));
        p.drawEllipse(QPointF(x(cursor),y(clip.gainAt(cursor))),5.,5.);
    }
public:
    AudioClip clip;
    int cursor=0;
    std::function<void(int)> pick;
    std::function<void(double)> adjust;
};
} // namespace

bool editSound(QWidget *parent, Document &doc, int frame,int preferred) {
    if (doc.audio.isEmpty()) {
        QMessageBox::information(parent, "Edit sound", doc.hasSound(true) ?
            "This audio is inside a symbol. Select its layer and choose Symbols → Edit source to edit the clips." :
            "Import an audio clip to edit it.");
        return false;
    }
    auto clips = doc.audio;
    const qint64 cut = frameSample(frame, doc.fps);
    QDialog dialog(parent);
    dialog.setWindowTitle("Edit sound");
    dialog.setMinimumWidth(558);
    auto *form = new QFormLayout(&dialog);
    form->setFieldGrowthPolicy(QFormLayout::ExpandingFieldsGrow);
    auto *clipList = new QComboBox;
    clipList->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    clipList->setMinimumContentsLength(22);
    form->addRow("Clip", clipList);
    auto *placement = new QLabel;
    form->addRow(placement);

    // Five decimal places distinguish consecutive 44.1 kHz samples on a round trip.
    auto seconds = [&](const QString &label) {
        auto *box = new QDoubleSpinBox;
        box->setDecimals(5);
        box->setMaximum(double(MaxClipSamples) / SampleRate);
        box->setSingleStep(1. / doc.fps);
        box->setSuffix(" s");
        box->setKeyboardTracking(false);
        box->setAccessibleName(label);
        box->setProperty("penRate",1./(8*doc.fps));
        penValue(box);
        form->addRow(label, box);
        return box;
    };
    auto *start = seconds("Timeline start");
    start->setObjectName("soundStart");
    start->setMaximum(MaxFrames); // Absolute seconds, even after a frame-rate change.
    auto *offset = seconds("Source offset");
    offset->setObjectName("sourceOffset");
    auto *duration = seconds("Duration");
    duration->setObjectName("soundDuration");
    duration->setMinimum(1. / SampleRate);
    auto *gain = new QDoubleSpinBox;
    gain->setObjectName("gainDb");
    gain->setRange(-60, 12);
    gain->setDecimals(2);
    gain->setSuffix(" dB");
    gain->setAccessibleName("Base gain");
    penValue(gain);
    form->addRow("Base gain", gain);
    gain->setToolTip("Used when the clip has no volume keys.");
    auto *mute = new QCheckBox("Mute clip");
    auto *audition=new QHBoxLayout;
    auto *listen=new QPushButton("Preview clip");
    listen->setAutoDefault(false);
    listen->setToolTip("Listen to the selected clip with its trims, volume keys and fades.");
    audition->addWidget(mute);
    audition->addStretch();
    audition->addWidget(listen);
    form->addRow(audition);
    SoundPlayer player;
    QTimer monitor;
    monitor.setInterval(80);
    auto stop=[&] {
        monitor.stop();
        player.stop();
        listen->setText("Preview clip");
    };
    QObject::connect(&monitor,&QTimer::timeout,&dialog,[&]{
        if (player.positionSamples()<0) stop();
    });
    auto *graph=new GainGraph;
    graph->setMinimumHeight(144);
    graph->setToolTip("Click to position the cursor. Drag a key vertically to change its gain.");
    form->addRow(graph);
    auto *keys=new QHBoxLayout;
    auto *position=new QDoubleSpinBox;
    position->setObjectName("keyTime");
    position->setDecimals(5);
    position->setSuffix(" s");
    position->setToolTip("Time from the start of this clip. Each step is one project frame.");
    position->setSingleStep(1./doc.fps);
    position->setKeyboardTracking(false);
    position->setAccessibleName("Volume key time");
    position->setProperty("penRate",1./(8*doc.fps));
    penValue(position);
    auto *level=new QDoubleSpinBox;
    level->setObjectName("keyGain");
    level->setRange(-96,12);
    level->setSuffix(" dB");
    level->setAccessibleName("Volume key gain");
    penValue(level);
    auto *insert=new QPushButton("Set key");
    insert->setObjectName("setGainKey");
    auto *erase=new QPushButton("Delete key");
    auto *clear=new QPushButton("Clear");
    clear->setToolTip("Remove all volume keys and return to the base gain");
    for (auto *w : QList<QWidget *>{position,level,insert,erase,clear}) keys->addWidget(w);
    form->addRow("Volume",keys);
    auto *fades=new QHBoxLayout;
    auto *span=new QDoubleSpinBox;
    span->setObjectName("fadeSeconds");
    span->setRange(.001,MaxMediaSeconds);
    span->setDecimals(3);
    span->setSingleStep(.05);
    span->setValue(.35);
    span->setSuffix(" s");
    span->setAccessibleName("Fade duration");
    span->setProperty("penRate",.01);
    penValue(span);
    auto *fadeIn=new QPushButton("Fade in");
    auto *fadeOut=new QPushButton("Fade out");
    for (auto *button : {insert,erase,clear,fadeIn,fadeOut}) button->setAutoDefault(false);
    auto *keyCount=new QLabel;
    for (auto *w : QList<QWidget *>{span,fadeIn,fadeOut,keyCount}) fades->addWidget(w);
    form->addRow("Fade length",fades);

    auto *edits = new QHBoxLayout;
    auto *move = new QPushButton("Move start");
    auto *trimLeft = new QPushButton("Trim start");
    auto *trimRight = new QPushButton("Trim end");
    auto *split = new QPushButton("Split");
    for (auto *button : {move, trimLeft, trimRight, split}) {
        button->setAutoDefault(false);
        edits->addWidget(button);
    }
    form->addRow(QString("At frame %1").arg(frame + 1), edits);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    auto *remove = buttons->addButton("Remove clip", QDialogButtonBox::DestructiveRole);
    buttons->button(QDialogButtonBox::Ok)->setText("Apply");
    buttons->button(QDialogButtonBox::Ok)->setObjectName("accent");
    form->addRow(buttons);
    QObject::connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    QObject::connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);

    auto current = [&]() -> AudioClip & { return clips[clipList->currentIndex()]; };
    QObject::connect(listen,&QPushButton::clicked,&dialog,[&]{
        if (monitor.isActive()) return stop();
        auto clip=current();
        clip.start=0;
        Scene preview;
        preview.length=(clip.count+SampleRate-1)/SampleRate;
        preview.audio.append(clip);
        player.playRange(preview,1,0,clip.count);
        listen->setText("Stop preview");
        monitor.start();
    });
    graph->pick=[&](int sample) {
        if (monitor.isActive()) stop();
        const auto &clip=current();
        graph->clip=clip;
        graph->cursor=std::clamp(sample,clip.offset,clip.offset+clip.count-1);
        const QSignalBlocker hold(position);
        position->setMaximum(double(clip.count-1)/SampleRate);
        position->setValue(double(graph->cursor-clip.offset)/SampleRate);
        level->setValue(clip.gainAt(graph->cursor));
        erase->setEnabled(clip.gainKeys.contains(graph->cursor));
        clear->setEnabled(!clip.gainKeys.isEmpty());
        gain->setEnabled(clip.gainKeys.isEmpty());
        keyCount->setText(QString("%1 keys").arg(clip.gainKeys.size()));
        fadeIn->setEnabled(clip.count>1);
        fadeOut->setEnabled(clip.count>1);
        graph->update();
    };
    graph->adjust=[&](double db) {
        current().gainKeys.insert(graph->cursor,db);
        graph->pick(graph->cursor);
    };
    auto fade=[&](bool incoming) {
        auto &clip=current();
        const int n=std::clamp(qRound(span->value()*SampleRate),1,clip.count-1);
        const int edge=incoming ? clip.offset : clip.offset+clip.count-1;
        const int join=incoming ? edge+n : edge-n;
        const double db=clip.gainAt(join);
        auto &points=clip.gainKeys;
        points.erase(points.lowerBound(std::min(edge,join)),points.upperBound(std::max(edge,join)));
        points.insert(join,db);
        points.insert(edge,-96);
        graph->pick(join);
    };
    QObject::connect(position,&QDoubleSpinBox::valueChanged,&dialog,[&](double seconds){
        graph->pick(current().offset+qRound(seconds*SampleRate));
    });
    QObject::connect(insert,&QPushButton::clicked,&dialog,[&]{graph->adjust(level->value());});
    QObject::connect(erase,&QPushButton::clicked,&dialog,[&]{current().gainKeys.remove(graph->cursor);graph->pick(graph->cursor);});
    QObject::connect(clear,&QPushButton::clicked,&dialog,[&]{current().gainKeys.clear();graph->pick(graph->cursor);});
    QObject::connect(fadeIn,&QPushButton::clicked,&dialog,[&]{fade(true);});
    QObject::connect(fadeOut,&QPushButton::clicked,&dialog,[&]{fade(false);});
    auto summarize = [&] {
        const bool present = !clips.isEmpty();
        stop();
        listen->setEnabled(present && !current().muted);
        for (auto *field : QList<QWidget *>{start, offset, duration, gain, mute, remove})
            field->setEnabled(present);
        move->setEnabled(present);
        for (auto *field : QList<QWidget *>{graph,position,level,insert,erase,clear,fadeIn,fadeOut,span})
            field->setEnabled(present);
        if (!present) {
            for (auto *button : {trimLeft, trimRight, split}) button->setEnabled(false);
            graph->clip={}; graph->update(); keyCount->clear();
            placement->setText("Apply to remove the last clip.");
            return;
        }
        const auto &clip = clips.at(clipList->currentIndex());
        graph->pick(clip.offset+int(std::clamp<qint64>(cut-clip.start,0,clip.count-1)));
        const bool inside = cut > clip.start && cut < clip.start + clip.count;
        trimLeft->setEnabled(inside);
        trimRight->setEnabled(inside);
        split->setEnabled(inside && clips.size() < MaxSoundClips);
        const int first = int(((qint64(clip.start) + 1) * doc.fps - 1) / SampleRate) + 1;
        const int last = int((qint64(clip.start + clip.count) * doc.fps - 1) / SampleRate) + 1;
        QString text = QString("Frames %1–%2").arg(first).arg(last);
        if (last > doc.length) text += "   ·   Audio past the scene end is silent.";
        placement->setText(text);
    };
    auto showClip = [&](int index) {
        if (index >= 0) {
            const auto &clip = clips.at(index);
            const QSignalBlocker a(start), b(offset), c(duration), d(gain), e(mute);
            start->setValue(double(clip.start) / SampleRate);
            offset->setMaximum(double(clip.samples() - 1) / SampleRate);
            offset->setValue(double(clip.offset) / SampleRate);
            duration->setMaximum(double(clip.samples() - clip.offset) / SampleRate);
            duration->setValue(double(clip.count) / SampleRate);
            gain->setValue(clip.gainDb);
            mute->setChecked(clip.muted);
        }
        summarize();
    };
    auto refreshList = [&](int index) {
        const QSignalBlocker block(clipList);
        clipList->clear();
        for (int i = 0; i < clips.size(); ++i)
            clipList->addItem(QString("%1    %2").arg(i + 1).arg(clips.at(i).name));
        clipList->setCurrentIndex(index);
        showClip(index);
    };
    QObject::connect(clipList, &QComboBox::currentIndexChanged, &dialog, showClip);
    QObject::connect(start, &QDoubleSpinBox::valueChanged, &dialog, [&](double time) {
        current().start = qRound64(time * SampleRate);
        summarize();
    });
    QObject::connect(offset, &QDoubleSpinBox::valueChanged, &dialog, [&](double time) {
        auto &clip = current();
        clip.offset = qRound(time * SampleRate);
        duration->setMaximum(double(clip.samples() - clip.offset) / SampleRate);
        summarize();
    });
    QObject::connect(duration, &QDoubleSpinBox::valueChanged, &dialog, [&](double time) {
        current().count = qRound(time * SampleRate);
        summarize();
    });
    QObject::connect(gain, &QDoubleSpinBox::valueChanged, &dialog, [&](double value) { current().gainDb = value; graph->pick(graph->cursor); });
    QObject::connect(mute, &QCheckBox::toggled, &dialog, [&](bool value) { current().muted = value; stop(); listen->setEnabled(!value); });
    QObject::connect(move, &QPushButton::clicked, &dialog, [&] { start->setValue(double(cut) / SampleRate); });
    auto applyCut=[&](SoundCut how) {
        const int index = clipList->currentIndex();
        if (!cutSound(clips,index,cut,how)) return;
        if (how==SoundCut::Split) refreshList(index+1);
        else showClip(index);
    };
    QObject::connect(trimRight,&QPushButton::clicked,&dialog,[&]{ applyCut(SoundCut::TrimEnd); });
    QObject::connect(trimLeft,&QPushButton::clicked,&dialog,[&]{ applyCut(SoundCut::TrimStart); });
    QObject::connect(split,&QPushButton::clicked,&dialog,[&]{ applyCut(SoundCut::Split); });
    QObject::connect(remove, &QPushButton::clicked, &dialog, [&] {
        const int index = clipList->currentIndex();
        clips.removeAt(index);
        refreshList(std::min(index, int(clips.size()) - 1));
    });
    int selected = int(clips.size()) - 1;
    while (selected && (clips.at(selected).start > cut || clips.at(selected).start + clips.at(selected).count <= cut))
        --selected;
    refreshList(preferred>=0 && preferred<clips.size() ? preferred : selected);
    if (dialog.exec() != QDialog::Accepted || clips == doc.audio) return false;
    doc.audio = std::move(clips);
    return true;
}

void SoundPlayer::Stream::reset(const Scene &scene, int rate, qint64 first, qint64 count,const QVector<Symbol> &symbols) {
    reversed=false;
    cursor = end = 0;
    source={};
    library.clear();
    if (rate <= 0 || first < 0 || count <= 0 || first >= frameSample(scene.length, rate)) return;
    source=scene;
    library=symbols;
    fps = rate;
    cursor = first;
    end = first + std::min(count, frameSample(scene.length, rate) - first);
}

QByteArray SoundPlayer::Stream::take() {
    const auto count = std::min<qint64>(end - cursor, 3 * SampleRate);
    auto pcm = mixSceneRange(source,library,fps,reversed ? end-count : cursor,count,true,2);
    if (reversed) {
        reversePcm(pcm,2);
        end-=count;
    } else cursor+=count;
    return pcm;
}

#ifndef Q_OS_MACOS
struct SoundPlayer::Backend {
    QProcess player;
    Stream stream;

    Backend() {
        QObject::connect(&player, &QProcess::bytesWritten, &player, [this] {
            if (stream.cursor >= stream.end || player.bytesToWrite() > 4 * SampleRate) return;
            player.write(stream.take());
            if (stream.cursor >= stream.end) player.closeWriteChannel();
        });
    }

    void begin(const QByteArray &pcm,int channels=2) {
        if (!validPcm(pcm,channels)) return;
        const auto ffplay = QStandardPaths::findExecutable("ffplay");
        if (ffplay.isEmpty()) {
            qWarning() << "Install ffplay for audio preview.";
            return;
        }
        player.start(ffplay, {"-v", "error", "-autoexit", "-nodisp", "-f", "s16le",
                              "-ar", QString::number(SampleRate), "-ch_layout", channels==1?"mono":"stereo", "-i", "pipe:0"});
        player.write(pcm);
        if (stream.cursor >= stream.end) player.closeWriteChannel();
    }
};

SoundPlayer::SoundPlayer() : backend(std::make_unique<Backend>()) {}
SoundPlayer::~SoundPlayer() { stop(); }

qint64 SoundPlayer::positionSamples() const {
    // ffplay does not expose a sample clock. The editor uses elapsed time here.
    return -1;
}

void SoundPlayer::stop() {
    backend->stream = {};
    auto &player = backend->player;
    if (player.state() == QProcess::NotRunning) return;
    player.kill();
    player.waitForFinished(500);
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
#endif
} // namespace cel
