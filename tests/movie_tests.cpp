#include "movie.h"
#include "sound.h"
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QProcess>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QtEndian>
#include <cmath>
#include <iostream>
#include <stdexcept>

using namespace cel;
namespace {
void check(bool ok, const char *reason) {
    if (!ok) throw std::runtime_error(reason);
}

QByteArray run(const QString &tool, const QStringList &args) {
    QProcess process;
    process.start(tool, args);
    if (!process.waitForFinished(30000) || process.exitStatus() != QProcess::NormalExit || process.exitCode())
        throw std::runtime_error(process.readAllStandardError().constData());
    return process.readAllStandardOutput();
}

void cue(Document &doc, int frame) {
    AudioClip sound;
    sound.name = "Click";
    sound.start = frameSample(frame, doc.fps);
    sound.count = 441;
    sound.pcm.resize(sound.count * 2);
    for (int i = 0; i < sound.count; ++i)
        qToLittleEndian<qint16>(qRound(24000 * std::sin(i * 2 * 3.14159265 * 1000 / 44100)),
                                sound.pcm.data() + i * 2);
    doc.audio.append(sound);
}

Document fixture() {
    auto doc = Document::create(false, {160, 90}, 12, "Cut");
    auto mark = [&](int frame, QColor color) {
        auto &row = doc.layers.first();
        check(row.split(frame, doc.nextId++), "Cannot split the fixture");
        QImage image(doc.size, QImage::Format_ARGB32_Premultiplied);
        image.fill(color);
        row.drawings.last().artwork.first().pixels.importImage(image);
    };
    doc.length = 12;
    doc.background = Qt::red;
    mark(11, Qt::green);
    cue(doc, 6);
    check(doc.addScene("Second"), "Cannot add the second scene");
    doc.length = 24;
    doc.background = Qt::blue;
    mark(1, Qt::yellow);
    cue(doc, 0);
    return doc;
}

QJsonArray streams(const QString &probe, const QString &path) {
    auto data = run(probe, {"-v", "error", "-show_entries", "stream=codec_name,channels,width,height,duration,r_frame_rate",
                            "-of", "json", path});
    return QJsonDocument::fromJson(data).object()["streams"].toArray();
}

void frames(const MovieOptions &settings, const QByteArray &expected) {
    const auto pixels = run(ffmpegPath(), {"-v", "error", "-i", settings.path, "-an",
                                          "-pix_fmt", "rgb24", "-f", "rawvideo", "-"});
    const int bytes = settings.size.width() * settings.size.height() * 3;
    check(pixels.size() == expected.size() * bytes, "Wrong decoded frame count");
    QByteArray actual;
    for (int i = 0; i < expected.size(); ++i) {
        const auto *sample = reinterpret_cast<const uchar *>(pixels.constData()) + bytes * i;
        if (sample[0] > 220 && sample[1] > 220 && sample[2] < 30) actual.append('Y');
        else if (sample[0] > 220 && sample[1] < 30 && sample[2] < 30) actual.append('R');
        else if (sample[0] < 30 && sample[1] > 220 && sample[2] < 30) actual.append('G');
        else if (sample[0] < 30 && sample[1] < 30 && sample[2] > 220) actual.append('B');
        else actual.append('?');
    }
    check(actual == expected, "Unexpected scene order or missing boundary frame");
}

void clicks(const MovieOptions &settings, const QVector<int> &expectedFrames) {
    const auto pcm = run(ffmpegPath(), {"-v", "error", "-i", settings.path, "-vn", "-ac", "1",
                                        "-ar", "44100", "-f", "s16le", "-"});
    const int tolerance = 44100 / settings.fps;
    int events = 0;
    int last = -44100;
    for (int i = 0; i < pcm.size() / 2; ++i) {
        if (std::abs(int(qFromLittleEndian<qint16>(pcm.constData() + 2 * i))) < 5000) continue;
        if (i - last > 4410) {
            check(events < expectedFrames.size(), "Unexpected audio cue");
            const auto expected = frameSample(expectedFrames[events], settings.fps);
            check(std::abs(i - expected) < tolerance, "Sound drift exceeded one output frame");
            ++events;
        }
        last = i;
    }
    check(events == expectedFrames.size(), "Missing audio cue");
}

void stereoExport(const QString &probe,QDir root) {
    auto doc=Document::create(false,{64,32},12,"Stereo",12);
    // The first half plays on the left. The second plays on the right.
    AudioClip clip{"Stereo",QByteArray(4*SampleRate,char(0)),0,0,SampleRate,0,false,{},2};
    for (int i=0;i<SampleRate;++i)
        qToLittleEndian<qint16>(qRound(15000*std::sin(.15*i)),clip.pcm.data()+4*i+(i<SampleRate/2?0:2));
    doc.audio={clip};
    MovieOptions o{root.filePath("Stereo.mp4"),false,1,12,doc.size,12,true};
    check(writeMovie(doc,o).status==SequenceStatus::Completed,"Stereo export failed");
    check(streams(probe,o.path).at(1).toObject()["channels"]==2,"AAC was downmixed");
    const auto pcm=run(ffmpegPath(),{"-v","error","-i",o.path,"-vn","-ar","44100","-f","s16le","-"});
    check(pcm.size()>=4*SampleRate,"AAC shortened the stereo mix");
    for (int ch=0;ch<2;++ch) {
        int present=0,other=0;
        for (int i=0;i<SampleRate/4;++i) {
            const auto *p=pcm.constData()+4*(i+ch*SampleRate/2+SampleRate/8);
            present+=std::abs(int(qFromLittleEndian<qint16>(p+2*ch)));
            other+=std::abs(int(qFromLittleEndian<qint16>(p+2*(1-ch))));
        }
        check(present>1000000 && other<present/20,"AAC crossed stereo channels");
    }
}

void verifyExport(const QString &probe, QDir root) {
    Document doc = fixture();
    MovieOptions settings{root.filePath("Été 24.mp4"), true, 1, 36, {128, 72}, 24, true};
    auto result = writeMovie(doc, settings, [&](int done) {
        if (done == 1) doc.background = Qt::black;
        return true;
    });
    if (result.status != SequenceStatus::Completed) throw std::runtime_error(result.message.toStdString());
    const auto tracks = streams(probe, settings.path);
    check(tracks.size() == 2 && tracks.at(1).toObject()["codec_name"] == "aac", "Missing AAC track");
    const auto video = tracks.at(0).toObject();
    check(video["codec_name"] == "h264" && video["width"] == 128 && video["height"] == 72,
          "Incorrect video codec or dimensions");
    check(video["r_frame_rate"] == "24/1" && std::abs(video["duration"].toString().toDouble() - 3) < .001,
          "Frame-rate conversion changed duration");
    frames(settings, QByteArray(22, 'R') + "GGBB" + QByteArray(46, 'Y'));
    clicks(settings, {12, 24});
    check(writeMovie(doc, settings).status == SequenceStatus::Failed, "Overwrote an existing file");

    doc = fixture();
    settings = {root.filePath("max-rate.mp4"), true, 1, 12, doc.size, 36, false};
    check(writeMovie(doc, settings).status == SequenceStatus::Completed, "36 fps export failed");
    check(streams(probe, settings.path).at(0).toObject()["r_frame_rate"] == "36/1",
          "Export did not preserve the 36 fps limit");
    frames(settings, QByteArray(33, 'R') + "GGG");
    settings.path = root.filePath("above-limit.mp4");
    settings.fps = 37;
    check(writeMovie(doc, settings).status == SequenceStatus::Failed && !QFile::exists(settings.path),
          "Accepted 37 fps or left an output file");

    settings = {root.filePath("range.mp4"), true, 11, 15, doc.size, 12, true};
    check(writeMovie(doc, settings).status == SequenceStatus::Completed, "Range export failed");
    frames(settings, "RGBYY");
    clicks(settings, {2});
    settings = {root.filePath("silent.mp4"), false, 1, 5, doc.size, 12, false};
    check(writeMovie(doc, settings).status == SequenceStatus::Completed, "Active scene export failed");
    frames(settings, "BYYYY");
    check(streams(probe, settings.path).size() == 1, "Muted export contains an audio stream");
    settings = {root.filePath("short.mp4"), false, 1, 1, doc.size, 1, false};
    check(writeMovie(doc, settings).status == SequenceStatus::Completed, "Single-frame export failed");
    frames(settings, "B");
    settings = {root.filePath("downsample.mp4"), true, 1, 36, doc.size, 5, true};
    check(writeMovie(doc, settings).status == SequenceStatus::Completed, "Downsample failed");
    frames(settings, QByteArray(5, 'R') + QByteArray(10, 'Y'));
    clicks(settings, {2, 5});

    // A nested-only soundtrack must survive the silent-gap optimization.
    // Neither a muted sibling nor a visible tracing guide is part of the mix.
    auto stage=Document::create(false,{160,90},12,"Nested sound",24);
    auto voice=Document::create(false,stage.size,12,"Source",6);
    stage.background=Qt::red;
    cue(voice,1);
    cue(voice,4);
    voice.audio.last().gainKeys={{0,-96},{440,-96}};
    stage.symbols.append({"cue",voice,stage.size,12});
    for (int i=0;i<3;++i) {
        Layer layer{stage.nextId++,"Actor",true,false,{}};
        layer.instance.source="cue";
        layer.instance.start=i*2;
        layer.referenceOnly=i==1;
        layer.audioMuted=i==2;
        stage.layers.prepend(layer);
    }
    settings={root.filePath("nested.mp4"),false,1,24,stage.size,24,true};
    check(writeMovie(stage,settings).status==SequenceStatus::Completed,"Symbol soundtrack export failed");
    clicks(settings,{2,14,26,38});
}

void longRange(QDir root) {
    auto doc = Document::create(false, {160, 90}, 1, "Long take", MaxFrames);
    doc.background = Qt::red;
    cue(doc, MaxFrames - 1);
    check(doc.audio.first().start > INT_MAX, "Late cue was truncated");
    check(doc.addScene("Cut"), "Cannot add long scene");
    doc.length = MaxFrames;
    doc.background = Qt::blue;
    cue(doc, 1);
    MovieOptions settings{root.filePath("late.mp4"), true, MaxFrames - 1, MaxFrames + 2, doc.size, 12, true};
    check(writeMovie(doc, settings).status == SequenceStatus::Completed, "Late scene cut failed");
    frames(settings, QByteArray(24, 'R') + QByteArray(24, 'B'));
    clicks(settings, {12, 36});

    auto sparse = Document::create(false, {32, 24}, 1, {}, 246);
    sparse.background = Qt::blue;
    cue(sparse, 241);
    MovieOptions gap{root.filePath("gap.mp4"), false, 1, sparse.length, sparse.size, 1, true};
    check(writeMovie(sparse, gap).status == SequenceStatus::Completed, "Long silent gap export failed");
    frames(gap, QByteArray(246, 'B'));
    clicks(gap, {241});

    settings.path = root.filePath("interrupted.mp4");
    int polls = 0;
    const auto cancelled = writeMovie(doc, settings, [&](int done) {
        check(!done, "Movie advanced before audio preparation completed");
        return ++polls < 3;
    });
    check(cancelled.status == SequenceStatus::Cancelled && !QFile::exists(settings.path),
          "Cancelled soundtrack preparation published an incomplete movie");
}

void safeguards(QDir root) {
    auto doc = fixture();
    MovieOptions settings{root.filePath("cancel.mp4"), true, 1, 36, doc.size, 12, true};
    const auto entries = [&] { return root.entryList(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden); };
    const auto initial = entries();
    for (int step : {0, 18, 36}) {
        auto result = writeMovie(doc, settings, [=](int done) { return done < step; });
        check(result.status == SequenceStatus::Cancelled && entries() == initial, "Cancelled export leaked output");
    }
    settings.last = 37;
    check(writeMovie(doc, settings).status == SequenceStatus::Failed, "Accepted an out-of-range frame");
    settings.last = 2;
    settings.size.setWidth(125);
    check(writeMovie(doc, settings).status == SequenceStatus::Failed, "Accepted odd H.264 width");
    settings.size = doc.size;
    bool created = false;
    auto result = writeMovie(doc, settings, [&](int done) {
        if (!created && done == 1) {
            QFile file(settings.path);
            check(file.open(QIODevice::NewOnly | QIODevice::WriteOnly) && file.write("other") == 5,
                  "Cannot simulate a concurrent export");
            created = true;
        }
        return true;
    });
    QFile other(settings.path);
    check(result.status == SequenceStatus::Failed && other.open(QIODevice::ReadOnly) && other.readAll() == "other",
          "Overwrote a concurrent export");
    check(entries().size() == initial.size() + 1, "Failed movie export leaked staged output");
}
} // namespace

int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    try {
        auto encoder = ffmpegPath();
        auto probe = QStandardPaths::findExecutable("ffprobe", {QFileInfo(encoder).absolutePath()});
        if (probe.isEmpty()) probe = QStandardPaths::findExecutable("ffprobe");
        if (encoder.isEmpty() || probe.isEmpty()) return 77;
        const auto codecs = run(encoder, {"-hide_banner", "-encoders"});
        if (!codecs.contains(" libx264 ") || !codecs.contains(" aac ")) return 77;
        QTemporaryDir root;
        check(root.isValid(), "Cannot create test directory");
        verifyExport(probe, QDir(root.path()));
        stereoExport(probe,QDir(root.path()));
        longRange(QDir(root.path()));
        safeguards(QDir(root.path()));
        std::cout << "H.264/AAC export passed with 72 decoded frames and synchronized cues\n";
        return 0;
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
