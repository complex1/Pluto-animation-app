#include "session.h"
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QTemporaryDir>
#include <iostream>
#include <limits>
#include <stdexcept>

using namespace cel;
namespace {
#define CHECK(condition) do { if (!(condition)) throw std::runtime_error(#condition); } while (false)

QByteArray read(const QString &path) {
    QFile file(path);
    CHECK(file.open(QIODevice::ReadOnly));
    return file.readAll();
}

void write(const QString &path, const QByteArray &bytes) {
    QFile file(path);
    CHECK(file.open(QIODevice::WriteOnly));
    CHECK(file.write(bytes) == bytes.size());
}

QStringList order(const Document &doc) {
    QStringList result;
    for (int i = 0; i < doc.sceneCount(); ++i) result << doc.sceneAt(i).sceneName;
    return result;
}

Document opening() {
    auto doc = Document::create(false, {48, 32}, 24, "Conversation");
    doc.sceneName = "Opening";
    doc.length = 7;
    doc.layers[0].alphaLocked = true;
    QImage red(doc.size, QImage::Format_ARGB32_Premultiplied);
    red.fill(Qt::red);
    doc.layers[0].drawings[0].artwork[0].pixels.importImage(red);
    const QByteArray pcm(2 * 5000, 'A');
    const int cut = frameSample(1, doc.fps);
    doc.audio = {{"Line", pcm, 0, 0, cut, -2.5, false},
                 {"Line", pcm, cut, cut, 5000 - cut, -2.5, false}};
    CHECK(doc.valid());
    return doc;
}

void editing() {
    Session session;
    auto &doc = session.project.doc;
    doc = opening();
    session.select({0, 4});
    CHECK(!doc.removeScene() && !doc.addScene("  "));
    auto next = doc;
    CHECK(next.addScene("  Cutaway "));
    CHECK(next.sceneName == "Cutaway" && next.audio.isEmpty() && next.image(0).pixelColor(0, 0).alpha() == 0);
    CHECK(next.size == doc.size && next.fps == 24 && next.name == doc.name);
    CHECK(session.commit(next, {0, 0}));
    CHECK(session.history(true) && !session.dirty() && doc.sceneCount() == 1 && session.target.frame == 4);
    CHECK(session.history(false) && doc.activeScene == 1 && doc.sceneName == "Cutaway");

    next = doc;
    CHECK(next.switchScene(0) && next.addScene("Reaction", true));
    CHECK(next.activeScene == 1 && next.length == 7 && next.audio == doc.sceneAt(0).audio);
    CHECK(next.image(0).pixelColor(0, 0) == Qt::red);
    CHECK(session.commit(next, {0, 1}));
    next = doc;
    next.layers[0].drawings[0].artwork[0].pixels.tiles[0].fill(Qt::blue);
    next.audio[0].pcm[0] = 'B';
    next.audio[1].muted = true;
    next.length = 3;
    CHECK(session.commit(next, {0, 1}));
    CHECK(doc.image(0).pixelColor(0, 0) == Qt::blue);
    CHECK(doc.sceneAt(0).audio == opening().audio && doc.sceneAt(0).length == 7);
    CHECK(session.history(true) && doc.image(0).pixelColor(0, 0) == Qt::red && doc.length == 7);
    CHECK(session.history(false) && doc.image(0).pixelColor(0, 0) == Qt::blue && doc.length == 3);

    const QStringList initial{"Opening", "Reaction", "Cutaway"};
    CHECK(order(doc) == initial);
    CHECK(!doc.switchScene(-1) && !doc.switchScene(3) && !doc.moveScene(-1) && !doc.moveScene(3));
    CHECK(order(doc) == initial && doc.activeScene == 1 && doc.audio == next.audio);
    CHECK(next.moveScene(0) && session.commit(next, {0, 1}));
    CHECK(order(doc) == QStringList({"Reaction", "Opening", "Cutaway"}));
    CHECK(session.history(true) && doc.activeScene == 1 && order(doc) == initial);
    CHECK(session.history(false) && doc.activeScene == 0);
    next = doc;
    CHECK(next.moveScene(2) && session.commit(next, {0, 1}));
    CHECK(order(doc) == QStringList({"Opening", "Cutaway", "Reaction"}));
    CHECK(next.removeScene() && session.commit(next, {0, 0}));
    CHECK(doc.activeScene == 1 && doc.sceneName == "Cutaway");
    CHECK(session.history(true) && doc.sceneName == "Reaction" && session.target.frame == 1);
    CHECK(session.history(false) && doc.sceneCount() == 2);
    CHECK(doc.switchScene(0) && doc.image(0).pixelColor(0, 0) == Qt::red);
}

void ranges() {
    auto doc = opening();
    auto invalid = [&](auto change) {
        auto copy = doc;
        change(copy.audio[0]);
        CHECK(!copy.valid());
    };
    invalid([](auto &clip) { clip.name = " "; });
    invalid([](auto &clip) { clip.start = -1; });
    invalid([](auto &clip) { clip.start = frameSample(MaxFrames,1) + 1; });
    invalid([](auto &clip) { clip.offset = -1; });
    invalid([](auto &clip) { clip.offset = std::numeric_limits<int>::max(); });
    invalid([](auto &clip) { clip.count = 0; });
    invalid([](auto &clip) { clip.count = 5001; });
    invalid([](auto &clip) { clip.pcm.chop(1); });
    invalid([](auto &clip) { clip.pcm.resize(2 * MaxClipSamples + 2); });
    invalid([](auto &clip) { clip.gainDb = -60.1; });
    invalid([](auto &clip) { clip.gainDb = 12.1; });
    invalid([](auto &clip) { clip.gainDb = std::numeric_limits<double>::quiet_NaN(); });
    doc.audio[0].gainDb = -60;
    doc.audio[1].gainDb = 12;
    doc.audio[1].start = MaxClipSamples;
    CHECK(doc.valid());
    const auto clip = doc.audio.first();
    doc.audio.fill(clip, 32);
    CHECK(doc.valid());
    doc.audio.append(clip);
    CHECK(!doc.valid());
    doc.audio.clear();
    doc.length = 0;
    CHECK(!doc.valid());
    doc.length = Frames + 1;
    CHECK(doc.valid());
    doc.length = MaxFrames + 1;
    CHECK(!doc.valid());
    doc.length = 1;
    CHECK(doc.valid());
    for (int i = 1; i < MaxScenes; ++i) CHECK(doc.addScene(QString::number(i)));
    CHECK(!doc.addScene("Overflow") && doc.sceneCount() == MaxScenes && doc.valid());
    doc.otherScenes.first().length = -1;
    CHECK(!doc.valid());
}

void storage(const QDir &folder) {
    Project project;
    auto &doc = project.doc;
    doc = opening();
    doc.layers[0].motion.tracks[PositionX] = {2.5, {{0, {-3.125, Ease::Sine, 2}}, {6, {12.5}}}};
    CHECK(doc.addScene("Reaction", true));
    doc.length = 11;
    doc.layers[0].alphaLocked = false;
    doc.layers[0].motion.tracks[Rotation].base = -37.75;
    doc.layers[0].motion.tracks[PositionX].keys[6].value = 17;
    // A short playback range must retain edits made later on the 36-frame grid.
    doc.layers[0].motion.tracks[Opacity].keys[Frames-1] = {67, Ease::Hold, Frames};
    doc.layers[0].drawings[0].artwork[0].alphaLocked = true;
    doc.audio[0].pcm.detach(); // Identical content in separate memory must share one object.
    doc.audio[0].muted = true;
    CHECK(doc.addScene("Close") && doc.switchScene(1));
    QString message;
    CHECK(save(folder.path(), project, message));
    const auto path = folder.filePath("manifest.json");
    const auto manifest = read(path);
    const auto root = QJsonDocument::fromJson(manifest).object();
    CHECK(root["schema"].toInt()==16 && root["activeScene"].toInt() == 1);
    CHECK(root["scenes"].toArray().size() == 3);
    QDir objects(folder.filePath("objects"));
    CHECK(objects.entryList({"*.pcm"}, QDir::Files).size() == 1);
    const auto reopened = load(folder.path(), message);
    CHECK(reopened && !reopened->legacy && !reopened->recovered && reopened->revision == 1);
    const auto &saved = reopened->doc;
    CHECK(saved.activeScene == 1 && order(saved) == order(doc));
    for (int i = 0; i < 3; ++i) {
        const auto &expected = doc.sceneAt(i);
        const auto &actual = saved.sceneAt(i);
        CHECK(actual.length == expected.length && actual.audio == expected.audio);
        CHECK(actual.mix(saved.fps) == expected.mix(doc.fps));
        CHECK(actual.layers[0].motion == expected.layers[0].motion);
        CHECK(actual.layers[0].alphaLocked == expected.layers[0].alphaLocked);
        CHECK(actual.layers[0].drawings[0].artwork[0].alphaLocked ==
              expected.layers[0].drawings[0].artwork[0].alphaLocked);
    }

    const QByteArray second(2 * 1200, 'B');
    doc.audio.append({"Reply", second, 300, 200, 1000, 2., false});
    CHECK(!save(folder.path(), project, message, Fault::DuringObject));
    CHECK(read(path) == manifest && project.revision == 1);
    CHECK(save(folder.path(), project, message) && project.revision == 2);
    CHECK(objects.entryList({"*.pcm"}, QDir::Files).size() == 2);
    const auto hash = QCryptographicHash::hash(second, QCryptographicHash::Sha256).toHex();
    const auto object = objects.filePath(QString::fromLatin1(hash) + ".pcm");
    CHECK(read(object) == second);
    write(object, QByteArray(second.size(), 'C'));
    auto recovered = load(folder.path(), message);
    CHECK(recovered && recovered->recovered && recovered->revision == 1 && !message.isEmpty());
    CHECK(recovered->doc.audio == saved.audio && recovered->doc.activeScene == 1);
    CHECK(recovered->doc.layers[0].motion == saved.layers[0].motion);
    CHECK(!save(folder.path(), *recovered, message));
    CHECK(QFile::remove(folder.filePath("previous.json")));
    CHECK(!load(folder.path(), message));
}

void motionStorage(const QDir &folder) {
    Project project{opening(),{},0};
    auto &doc = project.doc;
    Layer group{doc.nextId++, "Turn", true, false, {}};
    group.stack.group = true;
    group.stack.blend = Blend::PassThrough;
    group.motion.tracks[Rotation] = {45, {{0, {-30, Ease::Bounce, 2}}, {5, {90}}}};
    doc.layers[0].stack.depth = 1;
    doc.layers[0].motion.tracks[ScaleX].base = -75;
    doc.layers.prepend(group);
    QString error;
    CHECK(save(folder.path(),project,error));
    const auto path = folder.filePath("manifest.json");
    auto root = QJsonDocument::fromJson(read(path)).object();
    auto scene = root["scenes"].toArray().first().toObject();
    auto layers = scene["layers"].toArray();
    auto header = layers.first().toObject();
    auto child = layers.last().toObject();
    CHECK(header["motion"].toArray().size() == 1 && child["motion"].toArray().size() == 1);
    CHECK(!child["drawings"].toArray().first()["artwork"].toArray().first().toObject().contains("motion"));
    auto loaded = load(folder.path(),error);
    CHECK(loaded && loaded->doc.layers[0].motion == group.motion &&
          loaded->doc.layers[1].motion == doc.layers[1].motion);
    for (int i=0; i<Frames; ++i) CHECK(loaded->doc.image(i) == doc.image(i));

    auto replace = [&](QJsonValue tracks) {
        header["motion"] = tracks;
        scene["layers"] = QJsonArray{header,child};
        root["scenes"] = QJsonArray{scene};
        write(path,QJsonDocument(root).toJson());
        return load(folder.path(),error);
    };
    const QJsonValue originalMotion = header["motion"];
    auto track = originalMotion.toArray().first().toObject();
    CHECK(!replace(QJsonValue::Undefined));
    CHECK(!replace(QJsonArray{track,track}));
    auto malformed = track;
    malformed["channel"] = ChannelCount;
    CHECK(!replace(QJsonArray{malformed}));
    malformed = track;
    malformed["base"] = "45";
    CHECK(!replace(QJsonArray{malformed}));
    const QJsonArray key{0,30,0,1};
    track["keys"] = QJsonArray{key};
    CHECK(replace(QJsonArray{track}));
    for (auto bad : {QJsonArray{key,key}, QJsonArray{QJsonArray{MaxFrames,30,0,1}},
                     QJsonArray{QJsonArray{1,30,0,1},key}, QJsonArray{QJsonArray{0,30,0,MaxFrames+1}},
                     QJsonArray{QJsonArray{1.5,30,0,1}}, QJsonArray{QJsonArray{0,"30",0,1}},
                     QJsonArray{QJsonArray{0,1e9,0,1}}, QJsonArray{QJsonArray{0,30,int(Ease::Count),1}},
                     QJsonArray{QJsonArray{0,30,0,0}}, QJsonArray{QJsonArray{0,30,0}}}) {
        track["keys"] = bad;
        CHECK(!replace(QJsonArray{track}));
    }
    // P3 did not have a symbol library or Bézier controls.
    root.remove("symbols");
    root["schema"] = 5;
    loaded = replace(originalMotion);
    CHECK(loaded && loaded->legacy && loaded->doc.symbols.isEmpty());
    CHECK(loaded->doc.layers[0].motion == group.motion && !loaded->doc.layers[0].special());
    CHECK(loaded->doc.layers[1].motion == doc.layers[1].motion && loaded->doc.audio == doc.audio);
    for (int i=0; i<Frames; ++i) CHECK(loaded->doc.image(i) == doc.image(i));
    // P2.1 persisted stacks and scene audio but had no animation properties.
    root["schema"] = 4;
    child.remove("motion");
    loaded = replace(QJsonValue::Undefined);
    CHECK(loaded && loaded->legacy && loaded->doc.audio == doc.audio);
    CHECK(loaded->doc.layers[0].stack == group.stack && loaded->doc.layers[1].stack.depth == 1);
    CHECK(loaded->doc.layers[0].motion.empty() && loaded->doc.layers[1].motion.empty());
    CHECK(loaded->doc.image(0) == opening().image(0));
}

void motionBudget() {
    auto doc = Document::create(false,{1,1});
    Motion dense;
    for (auto &track : dense.tracks)
        for (int frame = 0; frame < Frames; ++frame) track.keys[frame] = {1.23456789012345};
    for (int i = 1; i < MaxLayers; ++i) {
        Layer layer{doc.nextId++, "Dense", true, false, {}};
        layer.motion = dense;
        doc.layers.append(layer);
    }
    QString message;
    CHECK(fitsStorage(doc,message));
    while (doc.sceneCount() < MaxScenes) CHECK(doc.addScene("Copy",true));
    CHECK(doc.valid() && !fitsStorage(doc,message) && message.contains("4 MiB"));
}

void importBudget() {
    auto doc = Document::create(false, {1,1});
    doc.layers.clear();
    int unique = 0;
    while (unique <= MaxObjects) {
        Layer layer{doc.nextId++, "Tiles", true, false, {}};
        for (int i = 0; i < Frames && unique <= MaxObjects; ++i) {
            auto pose = doc.blankDrawing(i, i+1);
            pose.artwork.clear();
            while (pose.artwork.size() < MaxLayers && unique <= MaxObjects) {
                Artwork art;
                art.pixels.size = doc.size;
                QImage image(doc.size, QImage::Format_ARGB32_Premultiplied);
                image.fill(0xff000000u + quint32(unique++));
                art.pixels.tiles.insert(0, image);
                pose.artwork.append(art);
            }
            layer.drawings.append(pose);
        }
        doc.layers.append(layer);
    }
    QString message;
    CHECK(doc.valid() && !fitsStorage(doc, message) && message.contains(QString::number(MaxObjects)));
    doc.layers.last().drawings.last().artwork.last() = doc.layers.first().drawings.first().artwork.first();
    CHECK(fitsStorage(doc, message) && message.isEmpty());
}

void largeRevision(const QDir &folder) {
    // Exercise the old reader boundary without allocating a 4K scene.
    constexpr int limit=2048;
    Project project{Document::create(false,{1,1},24,"Dense",limit+1),{},0};
    auto &doc=project.doc;
    auto &drawings=doc.layers.first().drawings;
    drawings.clear();
    for (int f=0;f<=limit;++f) {
        auto pose=doc.blankDrawing(f,f+1);
        QImage tile(doc.size,QImage::Format_ARGB32_Premultiplied);
        tile.fill(0xff000000u+quint32(f%limit));
        pose.artwork.first().pixels.tiles.insert(0,tile);
        drawings.append(pose);
    }
    QString message;
    const auto path=folder.filePath("manifest.json");
    CHECK(save(folder.path(),project,message));
    auto header=QJsonDocument::fromJson(read(path)).object();
    // Two independently allocated tiles have identical pixels.
    CHECK(header["schema"].toInt()==16 && !header.contains("baseSchema"));

    drawings.last().artwork.first().pixels.tiles[0].fill(0xff000000u+limit);
    CHECK(save(folder.path(),project,message));
    const auto current=read(path);
    header=QJsonDocument::fromJson(current).object();
    CHECK(header["schema"].toInt()==21 && header["baseSchema"].toInt()==16);
    const auto loaded=load(folder.path(),message);
    CHECK(loaded && !loaded->recovered && loaded->revision==2);
    CHECK(loaded->doc.image(limit)==doc.image(limit) && loaded->doc.image(limit)!=doc.image(0));

    // An unsupported format must never reopen the stale first revision.
    header["baseSchema"]=22;
    write(path,QJsonDocument(header).toJson(QJsonDocument::Compact));
    CHECK(!load(folder.path(),message) && message.contains("Unsupported"));
    write(path,current);

    drawings.removeLast();
    CHECK(save(folder.path(),project,message));
    header=QJsonDocument::fromJson(read(path)).object();
    CHECK(header["schema"].toInt()==16 && !header.contains("baseSchema"));
    write(path,"{");
    const auto recovered=load(folder.path(),message);
    CHECK(recovered && recovered->recovered && recovered->revision==2);
    CHECK(recovered->doc.image(limit)==loaded->doc.image(limit));
}

void schemaTwo(const QDir &folder) {
    CHECK(folder.mkpath("."));
    const QByteArray old = R"({
        "schema":2,"project":"755e238a-76c1-4b81-976d-e48ce28debf1","revision":7,"name":"P1 shot",
        "width":48,"height":32,"fps":24,"frames":36,"tile":256,"nextId":3,"background":"#ff89abcd",
        "layers":[{"id":1,"name":"Row","visible":true,"locked":false,"opacity":0.8,
          "drawings":[{"id":2,"begin":1,"end":4,"artwork":[{"name":"Ink","visible":true,
            "locked":true,"opacity":0.5,"tiles":[]}]}]}]
    })";
    const auto manifest = folder.filePath("manifest.json");
    write(manifest, old);
    QString message;
    auto project = load(folder.path(), message);
    CHECK(project && project->legacy && project->revision == 7 && read(manifest) == old);
    const auto &doc = project->doc;
    CHECK(doc.length == Frames && doc.sceneCount() == 1 && doc.activeScene == 0 && doc.audio.isEmpty());
    CHECK(doc.image(0).pixelColor(0, 0) == QColor("#89abcd") && doc.name == "P1 shot");
    const auto &row = doc.layers.first();
    CHECK(!row.alphaLocked && row.opacity == .8 && !row.at(0) && row.at(1));
    const auto &art = row.at(1)->artwork.first();
    CHECK(!art.alphaLocked && art.opacity == .5 && art.locked);
    CHECK(save(folder.path(), *project, message));
    CHECK(read(folder.filePath("previous.json")) == old);
    const auto upgraded = load(folder.path(), message);
    CHECK(upgraded && !upgraded->legacy && upgraded->revision == 8 && upgraded->doc.image(0) == doc.image(0));
}

void schemaThree(const QDir &folder) {
    Project project{opening(),{},0};
    CHECK(project.doc.addScene("Answer",true));
    project.doc.length = 5;
    project.doc.layers[0].drawings[0].artwork[0].alphaLocked = true;
    QString error;
    CHECK(save(folder.path(),project,error));
    const auto path = folder.filePath("manifest.json");
    auto data = read(path);
    // Strip every new field to reproduce a two-scene P2 project with audio.
    auto root = QJsonDocument::fromJson(data).object();
    root.remove("symbols");
    auto scenes = root["scenes"].toArray();
    for (int i=0;i<scenes.size();++i) {
        auto scene = scenes.at(i).toObject();
        auto row = scene["layers"].toArray().first().toObject();
        auto pose = row["drawings"].toArray().first().toObject();
        auto art = pose["artwork"].toArray().first().toObject();
        row.remove("motion");
        row.remove("stack");
        art.remove("stack");
        pose["artwork"] = QJsonArray{art};
        row["drawings"] = QJsonArray{pose};
        scene["layers"] = QJsonArray{row};
        scenes[i] = scene;
    }
    root["scenes"] = scenes;
    root["schema"] = 4;
    write(path,QJsonDocument(root).toJson());
    CHECK(!load(folder.path(),error)); // P2.1 requires a stack on both scopes.
    root["schema"] = 3;
    const auto old = QJsonDocument(root).toJson();
    write(path,old);
    auto loaded = load(folder.path(),error);
    CHECK(loaded && loaded->legacy && loaded->doc.activeScene==1 && loaded->doc.sceneCount()==2);
    CHECK(loaded->doc.layers[0].drawings[0].artwork[0].alphaLocked && loaded->doc.length==5);
    for (int i=0;i<2;++i) {
        CHECK(loaded->doc.switchScene(i) && project.doc.switchScene(i));
        CHECK(loaded->doc.audio==project.doc.audio && loaded->doc.image(0)==project.doc.image(0));
    }
    CHECK(read(path)==old);
}
} // namespace

int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    try {
        QTemporaryDir folder;
        CHECK(folder.isValid());
        editing();
        importBudget();
        largeRevision(QDir(folder.filePath("Dense.celproj")));
        motionBudget();
        ranges();
        storage(QDir(folder.filePath("Three scenes.celproj")));
        motionStorage(QDir(folder.filePath("Motion.celproj")));
        schemaTwo(QDir(folder.filePath("Single scene.celproj")));
        schemaThree(QDir(folder.filePath("P2.celproj")));
        std::cout << "Scene editing, history, audio storage, recovery and migration passed.\n";
        return 0;
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
