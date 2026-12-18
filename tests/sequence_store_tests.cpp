#include "store.h"
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QTemporaryDir>
#include <iostream>
#include <stdexcept>

using namespace cel;
namespace {
#define CHECK(expr) do { if (!(expr)) throw std::runtime_error("Line " + std::to_string(__LINE__) + " " #expr); } while (false)

QJsonObject read(const QString &path) {
    QFile file(path);
    CHECK(file.open(QIODevice::ReadOnly));
    return QJsonDocument::fromJson(file.readAll()).object();
}

void write(const QString &path, const QJsonObject &root) {
    QFile file(path);
    CHECK(file.open(QIODevice::WriteOnly));
    const auto data = QJsonDocument(root).toJson(QJsonDocument::Compact);
    CHECK(file.write(data) == data.size());
}

void camera(Scene &scene) {
    Layer row{scene.nextId++,"Camera",false,false,{}};
    row.camera = true;
    row.motion.tracks[PositionX].keys = {{0,{-4,Ease::Sine,2,{},0.0}}, {7,{3,Ease::Linear,1,-6.75,{}}}};
    row.motion.tracks[PositionY].keys = {{0,{2,Ease::Sine,2,{},-12.5}}, {7,{1,Ease::Linear,1,3.25,{}}}};
    row.motion.tracks[ScaleX].base = 85;
    row.motion.tracks[ScaleY].base = 85;
    scene.layers.prepend(row);
}

Document shot() {
    auto source = Document::create(false,{33,25},36);
    source.length = 8;
    source.sceneName = "Star";
    QImage ink(source.size,QImage::Format_ARGB32_Premultiplied);
    ink.fill(Qt::blue);
    source.layers[0].drawings[0].artwork[0].pixels.importImage(ink);
    camera(source);

    auto doc = Document::create(false,{145,90},12);
    const QString id = "2f34b99b-b5a2-4910-821b-7c5b87d641a3";
    doc.symbols.append(Symbol{id,source,source.size,source.fps});
    for (int i=0; i<=int(Playback::Freeze); ++i) {
        Layer layer{doc.nextId++,QString("Instance %1").arg(i),true,false,{}};
        layer.instance = {id,i,i+1,Playback(i),bool(i%2)};
        layer.motion.tracks[PositionX].base = 20*(i-2);
        doc.layers.append(layer);
    }
    camera(doc);
    CHECK(doc.addScene("Second",true));
    doc.layers[0].visible = true;
    doc.layers[2].motion.tracks[Rotation].base = 31.75;
    CHECK(doc.valid());
    return doc;
}

void malformed(const QDir &folder) {
    const auto path = folder.filePath("manifest.json");
    const auto root = read(path);
    const auto symbol = root["symbols"].toArray().first().toObject();
    const auto scene = root["scenes"].toArray().first().toObject();
    const auto rows = scene["layers"].toArray();
    QString error;
    auto reject = [&](const char *field, QJsonValue bad) {
        auto invalid = root;
        invalid[field] = bad;
        write(path,invalid);
        CHECK(!load(folder.path(),error));
    };
    reject("symbols",QJsonArray{});
    reject("symbols",QJsonArray{symbol,symbol});
    reject("symbols",QJsonValue::Undefined);
    auto invalid = symbol;
    invalid["width"] = symbol["width"].toInt()+1; // Mismatched source edge tile.
    reject("symbols",QJsonArray{invalid});
    invalid = symbol;
    invalid["scene"] = scene; // Library clips cannot recursively instance symbols.
    reject("symbols",QJsonArray{invalid});

    auto rejectRow = [&](int index, QJsonObject row) {
        auto changed = rows;
        changed[index] = row;
        auto badScene = scene;
        badScene["layers"] = changed;
        reject("scenes",QJsonArray{badScene,scene});
    };
    auto lens = rows[0].toObject();
    lens["camera"] = "yes";
    rejectRow(0,lens);
    lens["camera"] = true;
    auto second = lens;
    second["id"] = rows[2]["id"];
    rejectRow(2,second);
    auto instance = rows[2].toObject();
    for (const auto &bad : {QJsonObject{{"source","missing"}},QJsonObject{{"source",""}},
                           QJsonObject{{"start",-1}}, QJsonObject{{"offset",8}}, QJsonObject{{"mode",8}},
                           QJsonObject{{"mode",0.5}}, QJsonObject{{"matchFrames",1}}}) {
        auto ref = rows[2]["instance"].toObject();
        ref[bad.begin().key()] = bad.begin().value();
        instance["instance"] = ref;
        rejectRow(2,instance);
    }
    auto track = lens["motion"].toArray().first().toObject();
    for (const QJsonArray &bad : {QJsonArray{0,0,0,1,"0",1},QJsonArray{0,0,0,1,1},
                                  QJsonArray{0,0,0,1,0,1e7},QJsonArray{0,0,0,1,false,0}}) {
        track["keys"] = QJsonArray{bad};
        lens["motion"] = QJsonArray{track};
        rejectRow(0,lens);
    }
    write(path,root);
}

void verify(const QDir &folder) {
    QString error;
    Project project{shot(),{},0};
    const auto path = folder.filePath("manifest.json");
    CHECK(save(folder.path(),project,error));
    const auto first = read(path);
    const auto &original = project.doc;
    auto reopened = load(folder.path(),error);
    CHECK(reopened && !reopened->legacy && !reopened->recovered);
    auto &doc = reopened->doc;
    CHECK(doc.activeScene==1 && doc.symbols.size()==1 && doc.sceneCount()==2);
    const auto &clip = doc.symbols.first();
    CHECK(clip.size==QSize(33,25) && clip.fps==36 && clip.scene.length==8 && clip.scene.sceneName=="Star");
    CHECK(clip.scene.layers[0].camera && clip.scene.layers[0].motion==original.symbols[0].scene.layers[0].motion);
    QDir objects(folder.filePath("objects"));
    const auto files = objects.entryList({"*.png"},QDir::Files);
    CHECK(files.size()==1);
    auto expected = original;
    for (int i=0; i<2; ++i) {
        CHECK(doc.switchScene(i) && expected.switchScene(i));
        CHECK(doc.layers[0].camera && doc.layers[0].visible==bool(i));
        CHECK(doc.layers.size()==expected.layers.size());
        for (int r=0; r<doc.layers.size(); ++r) {
            CHECK(doc.layers[r].instance == expected.layers[r].instance);
            CHECK(doc.layers[r].motion == expected.layers[r].motion);
        }
        for (int frame=0; frame<Frames; ++frame) CHECK(doc.image(frame)==expected.image(frame));
    }
    malformed(folder);
    auto oversized = doc;
    oversized.symbols[0].scene.sceneName = QString(800000,QChar(1));
    CHECK(oversized.valid() && !fitsStorage(oversized,error) && error.contains("4 MiB"));

    // Only one source changes. The host layers keep their instance records.
    auto &pixels = doc.symbols[0].scene.layers[1].drawings[0].artwork[0].pixels;
    pixels.tiles[0].fill(Qt::magenta);
    CHECK(!save(folder.path(),*reopened,error,Fault::DuringObject));
    CHECK(read(path)==first);
    CHECK(save(folder.path(),*reopened,error));
    const auto updated = load(folder.path(),error);
    CHECK(updated && updated->revision==2 && updated->doc.image(5)!=original.image(5));
    const auto latest = read(path);
    auto high = latest;
    auto source = high["symbols"].toArray().first().toObject();
    source["fps"]=37;
    high["symbols"]=QJsonArray{source};
    write(path,high);
    CHECK(!load(folder.path(),error) && error.contains("36 fps") && read(path)==high);
    write(path,latest);
    auto added = objects.entryList({"*.png"},QDir::Files);
    added.removeAll(files.first());
    CHECK(added.size()==1 && QFile::remove(objects.filePath(added.first())));
    const auto fallback = load(folder.path(),error);
    CHECK(fallback && fallback->recovered && fallback->revision==1 && fallback->doc.image(5)==original.image(5));
}
}

int main(int argc,char **argv) {
    QCoreApplication app(argc,argv);
    try {
        QTemporaryDir temp;
        CHECK(temp.isValid());
        verify(QDir(temp.path()));
        std::cout << "Camera, Bézier path and shared symbol persistence passed.\n";
        return 0;
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
