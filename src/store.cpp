#include "store.h"
#include <QBuffer>
#include <QCryptographicHash>
#include <QDir>
#include <QFileInfo>
#include <QImageReader>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLockFile>
#include <QSaveFile>
#include <QSemaphore>
#include <QThread>
#include <QThreadPool>
#include <QUuid>
#include <memory>

namespace cel {
namespace {
// Standard projects stay readable by P6.9. A stage with a smaller camera
// needs its own version so an older app cannot silently discard the crop.
// Earlier readers treat an unknown schema as unsupported, whereas running
// out of image objects looks like damage and can expose a stale previous.json.
constexpr int LargeSchema=21, PreviousMaxObjects=2048;
constexpr int StandardSchema=16, CanvasSchema=17, ToolsSchema=18, SpacingSchema=19, ReferenceSchema=20;
QJsonArray rectData(QRect rect) {return {rect.x(),rect.y(),rect.width(),rect.height()};}
QRect readRect(const QJsonValue &data,QSize bounds) {
    const auto fields=data.toArray();
    if (fields.size()!=4) return {};
    const int x=fields[0].toInt(-1),y=fields[1].toInt(-1);
    const int w=fields[2].toInt(-1),h=fields[3].toInt(-1);
    if (x<0 || y<0 || w<1 || h<1 || w>MaxDimension || h>MaxDimension ||
        x>bounds.width()-w || y>bounds.height()-h) return {};
    return QRect(x,y,w,h);
}
constexpr int MaxSoundBytes = 128*1024*1024;
constexpr int MaxManifestBytes = 4*1024*1024;

QString digest(const QByteArray &bytes) {
    return QString::fromLatin1(QCryptographicHash::hash(bytes,QCryptographicHash::Sha256).toHex());
}
// The writer uses compact JSON. An external pretty-printer can change
// whitespace without changing the project. Check the content in that case.
bool sameManifest(const QByteArray &bytes,const QString &hash) {
    if (bytes.isEmpty() || hash.isEmpty()) return false;
    if (digest(bytes)==hash) return true;
    const auto parsed=QJsonDocument::fromJson(bytes);
    return parsed.isObject() && digest(parsed.toJson(QJsonDocument::Compact))==hash;
}
QByteArray read(const QString &path,int limit=MaxManifestBytes) {
    QFile file(path);
    if(!file.open(QIODevice::ReadOnly) || file.size()>limit) return {};
    return file.read(limit);
}
bool atomic(const QString &path,const QByteArray &bytes,QString &why,bool fail=false) {
    QSaveFile out(path);
    out.setDirectWriteFallback(false);
    if(!out.open(QIODevice::WriteOnly)) {why=out.errorString();return false;}
    if(fail) {
        out.write(bytes.constData(),bytes.size()/2);
        out.cancelWriting();
        why="Simulated disk full during write";
        return false;
    }
    if(out.write(bytes)!=bytes.size() || !out.commit()) {why=out.errorString();return false;}
    return true;
}
QString objectPath(const QDir &d,const QString &key) {return d.filePath("objects/"+key+".png");}

constexpr int MaxTileBytes=512*1024;
int referenceBytes(QSize size) {return MaxTileBytes+5*size.width()*size.height();}

struct ImageCache {
    int maxObjects;
    QMap<QString,QImage> images;
};

bool readPng(const QDir &dir,const QString &key,QSize size,int limit,ImageCache &cache) {
    if (key.size()!=64 || QByteArray::fromHex(key.toLatin1()).toHex()!=key.toLatin1()) return false;
    if (!cache.images.contains(key)) {
        if (cache.images.size()>=cache.maxObjects) return false;
        auto data=read(objectPath(dir,key),limit);
        if (data.isEmpty() || digest(data)!=key) return false;
        QBuffer input(&data);
        input.open(QIODevice::ReadOnly);
        QImageReader reader(&input,"png");
        reader.setAutoDetectImageFormat(false);
        if (reader.size()!=size) return false;
        cache.images.insert(key,reader.read().convertToFormat(QImage::Format_ARGB32_Premultiplied));
    }
    return cache.images.value(key).size()==size;
}

bool decodeTiles(const QDir &dir, const QJsonValue &refs, Surface &pixels, ImageCache &cache) {
    if (!refs.isArray() || refs.toArray().size() > pixels.tileCount()) return false;
    for (const auto ref : refs.toArray()) {
        const auto pair = ref.toArray();
        if (pair.size() != 2) return false;
        const int index = pair.at(0).toInt(-1);
        const auto key = pair.at(1).toString();
        const auto size = pixels.tileRect(index).size();
        if (size.isEmpty() || pixels.tiles.contains(index) ||
            !readPng(dir,key,size,MaxTileBytes,cache)) return false;
        pixels.tiles.insert(index,cache.images.value(key));
    }
    return true;
}

bool readReferences(const QDir &dir,const QJsonValue &value,ReferenceBoards &refs,ImageCache &cache) {
    const auto data=value.toObject();
    const auto boards=data["boards"].toArray();
    refs.active=data["active"].toInt(-1);
    if (!data["visible"].isBool() || boards.isEmpty() || boards.size()>MaxReferenceBoards ||
        refs.active<0 || refs.active>=boards.size()) return false;
    refs.visible=data["visible"].toBool();
    int count=0;
    qint64 pixels=0;
    for (const auto item:boards) {
        const auto b=item.toObject();
        const auto images=b["images"].toArray();
        if (!b["images"].isArray() || images.size()>MaxBoardImages) return false;
        ReferenceBoard board{b["name"].toString(),{}};
        for (const auto entry:images) {
            const auto image=entry.toObject();
            const QSize size(image["width"].toInt(),image["height"].toInt());
            if (++count>MaxReferenceImages || size.isEmpty() || size.width()>MaxReferenceSide ||
                size.height()>MaxReferenceSide) return false;
            // Charge every placement, even when several share one PNG.
            pixels+=qint64(size.width())*size.height();
            const auto center=image["center"].toArray(),focus=image["focus"].toArray();
            if (pixels>MaxReferencePixels || center.size()!=2 || focus.size()!=2 ||
                !image["mirror"].isBool() || !image["gray"].isBool() ||
                !image["visible"].isBool() || !image["locked"].isBool()) return false;
            const auto key=image["source"].toString();
            if (!readPng(dir,key,size,referenceBytes(size),cache)) return false;
            board.images.append({image["name"].toString(),cache.images.value(key),
                {center[0].toDouble(-1),center[1].toDouble(-1)},image["size"].toDouble(),
                image["angle"].toDouble(-181),image["opacity"].toInt(-1),image["mirror"].toBool(),
                image["gray"].toBool(),image["visible"].toBool(),image["locked"].toBool(),
                image["zoom"].toDouble(),{focus[0].toDouble(-1),focus[1].toDouble(-1)}});
        }
        refs.boards.append(std::move(board));
    }
    // Document::valid checks the names and placement ranges.
    return true;
}

QJsonObject encodeStack(const Stack &stack) {
    return {{"depth",stack.depth}, {"group",stack.group}, {"collapsed",stack.collapsed},
            {"clipped",stack.clipped}, {"blend",int(stack.blend)}, {"mask",int(stack.mask)}};
}

QJsonObject encodeSpacing(const SpacingGuide &guide) {
    QJsonArray paths;
    for (const auto &path:guide.paths) {
        QJsonArray line,points;
        for (const auto &v:path.line) line.append(QJsonArray{v.x(),v.y()});
        for (const auto &p:path.points)
            points.append(QJsonArray{p.frame,p.distance,int(p.kind),p.offset.x(),p.offset.y()});
        paths.append(QJsonObject{{"first",path.first},{"last",path.last},{"line",line},{"points",points}});
    }
    return {{"visible",guide.visible},{"locked",guide.locked},{"labels",guide.labels},
            {"opacity",guide.opacity},{"color",guide.color.name(QColor::HexArgb)},{"paths",paths}};
}

bool readSpacing(const QJsonValue &value,SpacingGuide &guide) {
    const auto data=value.toObject();
    const auto paths=data["paths"].toArray();
    const auto color=data["color"].toString();
    if (!data["visible"].isBool() || !data["locked"].isBool() || !data["labels"].isBool() ||
        color.size()!=9 || !color.startsWith('#') || !data["paths"].isArray() ||
        paths.size()>MaxSpacingPaths) return false;
    guide.visible=data["visible"].toBool();
    guide.locked=data["locked"].toBool();
    guide.labels=data["labels"].toBool();
    guide.opacity=data["opacity"].toInt(-1);
    guide.color=QColor(color);
    for (const auto item:paths) {
        const auto contents=item.toObject();
        const auto line=contents["line"].toArray(),points=contents["points"].toArray();
        if (line.size()<2 || line.size()>MaxSpacingVertices || !contents["points"].isArray() ||
            points.size()>MaxSpacingPoints) return false;
        SpacingPath path;
        path.first=contents["first"].toInt(-1);
        path.last=contents["last"].toInt(-1);
        path.line.reserve(line.size());
        path.points.reserve(points.size());
        for (const auto vertex:line) {
            const auto xy=vertex.toArray();
            if (xy.size()!=2 || !xy[0].isDouble() || !xy[1].isDouble()) return false;
            path.line.append({xy[0].toDouble(),xy[1].toDouble()});
        }
        for (const auto point:points) {
            const auto p=point.toArray();
            if (p.size()!=5 || !p[3].isDouble() || !p[4].isDouble()) return false;
            path.points.append({p[0].toInt(-1),p[1].toDouble(-1),SpacingKind(p[2].toInt(-1)),
                                {p[3].toDouble(),p[4].toDouble()}});
        }
        guide.paths.append(std::move(path));
    }
    // Scene::validScene checks ranges, geometry and point ordering.
    return true;
}

bool readStack(const QJsonValue &value, Stack &stack,int schema) {
    const auto data = value.toObject();
    if (!data["group"].isBool() || !data["collapsed"].isBool() || !data["clipped"].isBool()) return false;
    stack = Stack{data["depth"].toInt(-1), data["group"].toBool(), data["collapsed"].toBool(),
                  data["clipped"].toBool(), Blend(data["blend"].toInt(-1)), Mask(data["mask"].toInt(-1))};
    if (schema<15 && stack.blend>Blend::PassThrough) return false;
    // Document::valid checks the enum ranges and structure after loading both scopes.
    return true;
}

// Each timeline layer owns its tracks, including those on a group. Omitted
// channels keep their identity values. Key times use zero-based scene frames.
bool storedTrack(const Track &track, int channel) {
    return !track.keys.isEmpty() || track.base != channelDefault(channel);
}

QJsonArray encodeMotion(const Motion &motion) {
    QJsonArray tracks;
    for (int channel = 0; channel < ChannelCount; ++channel) {
        const auto &track = motion.tracks[channel];
        if (!storedTrack(track, channel)) continue;
        QJsonArray keys;
        for (auto it = track.keys.cbegin(); it != track.keys.cend(); ++it) {
            QJsonArray key{it.key(), it->value, int(it->ease), it->step};
            // A missing control follows the default path. Zero is an explicit
            // control at its endpoint, so the distinction must survive a save.
            const bool timing=it->ease==Ease::Custom || it->loop || it->curve!=EaseCurve{};
            if (it->incoming || it->outgoing || timing) {
                key.append(it->incoming ? QJsonValue(*it->incoming) : QJsonValue::Null);
                key.append(it->outgoing ? QJsonValue(*it->outgoing) : QJsonValue::Null);
            }
            if (timing) {
                const auto &c=it->curve;
                key.append(QJsonArray{c.x1,c.y1,c.x2,c.y2,c.overshoot});
                key.append(it->loop);
            }
            keys.append(key);
        }
        tracks.append(QJsonObject{{"channel", channel}, {"base", track.base}, {"keys", keys}});
    }
    return tracks;
}

bool readMotion(const QJsonValue &value, Motion &motion, int schema) {
    const int limit = schema<7 ? Frames : MaxFrames;
    if (!value.isArray() || value.toArray().size() > ChannelCount) return false;
    std::array<bool, ChannelCount> seen{};
    for (const auto entry : value.toArray()) {
        const auto item = entry.toObject();
        const int channel = item["channel"].toInt(-1);
        if (channel < 0 || channel >= ChannelCount || seen[channel] ||
            !item["base"].isDouble() || !item["keys"].isArray()) return false;
        seen[channel] = true;
        auto &track = motion.tracks[channel];
        track.base = item["base"].toDouble();
        const auto keys = item["keys"].toArray();
        if (keys.size() > limit) return false;
        int previous = -1;
        for (const auto tuple : keys) {
            const auto key = tuple.toArray();
            const bool timing=schema>=9 && key.size()==8;
            const bool controls = schema >= 6 && key.size()==6 &&
                                  (channel==PositionX || channel==PositionY);
            if ((!controls && !timing && key.size()!=4) || !key[1].isDouble()) return false;
            const int frame = key[0].toInt(-1);
            const int ease = key[2].toInt(-1);
            const int step = key[3].toInt(-1);
            if (frame <= previous || frame >= limit || ease < 0 || ease >= int(Ease::Count) ||
                step < 1 || step > limit) return false;
            Key point{key[1].toDouble(), Ease(ease), step};
            if (point.ease==Ease::Custom && !timing) return false;
            if (timing) {
                const auto curve=key[6].toArray();
                if (curve.size()!=5 || !curve[4].isBool()) return false;
                for (int i=0;i<4;++i) if (!curve[i].isDouble()) return false;
                point.curve={curve[0].toDouble(),curve[1].toDouble(),curve[2].toDouble(),
                             curve[3].toDouble(),curve[4].toBool()};
                point.loop=key[7].toInt(-1);
                if (point.loop<0 || point.loop>track.keys.size() || !point.curve.valid()) return false;
            }
            if (controls || timing) {
                if (key[4].isDouble()) point.incoming = key[4].toDouble();
                else if (!key[4].isNull()) return false;
                if (key[5].isDouble()) point.outgoing = key[5].toDouble();
                else if (!key[5].isNull()) return false;
            }
            track.keys.insert(frame,point);
            previous = frame;
        }
    }
    return motion.valid();
}

int projectExtent(const Document &doc) {
    int last = doc.extent();
    for (const auto &scene : doc.otherScenes) last=std::max(last,scene.extent());
    for (const auto &symbol : doc.symbols) last=std::max(last,symbol.scene.extent());
    return last;
}

std::optional<Project> decode(const QDir &dir,const QByteArray &bytes,QString *unsupported = nullptr) {
    const auto root=QJsonDocument::fromJson(bytes).object();
    const int version=root["schema"].toInt(-1);
    const bool large=version==LargeSchema;
    const int schema=large ? root["baseSchema"].toInt(-1) : version;
    const bool legacy = schema == 1;
    if (root.contains("schema") && (schema < (large ? StandardSchema : 1) || schema > ReferenceSchema)) {
        if (unsupported) *unsupported = "Unsupported project version. The original was left intact.";
        return {};
    }
    const int extent = root["frames"].toInt(-1);
    if (!large && root.contains("baseSchema")) return {};
    if (!root.contains("schema") || (schema<7 && extent!=Frames) || extent<Frames || extent>MaxFrames ||
        root["tile"].toInt()!=TileEdge) return {};
    Project out;
    out.legacy = schema < StandardSchema;
    out.doc.size = QSize(root["width"].toInt(), root["height"].toInt());
    out.doc.fps = root["fps"].toInt();
    // A high-rate project may have a valid older revision. Never silently
    // fall back to it or change the timing of the current drawings and sound.
    if (out.doc.fps > MaxFps) {
        if (unsupported) *unsupported = QString("This project uses %1 fps. Open it in an earlier build "
            "and save a copy at %2 fps or lower.").arg(out.doc.fps).arg(MaxFps);
        return {};
    }
    if (!Document::supportsCanvas(out.doc.size)) return {};
    if (schema>=ToolsSchema) {
        if (!decodeTools(root["drawingTools"],out.doc)) return {};
    } else if (root.contains("drawingTools")) return {};
    if (schema==CanvasSchema || (schema>=ToolsSchema && root.contains("cameraRect"))) {
        out.doc.frameRect=readRect(root["cameraRect"],out.doc.size);
        if (out.doc.frameRect.isEmpty() || !out.doc.expanded()) return {};
    } else if (root.contains("cameraRect")) return {};
    if (!out.doc.validFraming()) return {};
    if (legacy) {
        if (out.doc.size!=QSize(Width,Height) || out.doc.fps!=Rate) return {};
        const auto name = QFileInfo(dir.absolutePath()).completeBaseName().trimmed();
        if (!name.isEmpty()) out.doc.name = name;
    } else {
        out.doc.name = root["name"].toString();
    }
    out.id=root["project"].toString();
    out.revision=root["revision"].toInt();
    if(QUuid(out.id).isNull() || out.revision<1 || out.revision>1000000000) return {};
    ImageCache cache{large ? MaxObjects : PreviousMaxObjects,{}};
    if (schema>=ReferenceSchema) {
        if (!readReferences(dir,root["references"],out.doc.references,cache)) return {};
    } else if (root.contains("references")) return {};
    QMap<QString,QByteArray> sounds;
    int bytesRead = 0;
    const QJsonArray entries = schema >= 3 ? root["scenes"].toArray() : QJsonArray{root};
    if (entries.isEmpty() || entries.size() > MaxScenes) return {};
    out.doc.activeScene = schema >= 3 ? root["activeScene"].toInt(-1) : 0;
    if (out.doc.activeScene < 0 || out.doc.activeScene >= entries.size()) return {};
    // Scene and symbol timelines share one cache and one storage budget.
    // Edge tile dimensions still depend on the individual timeline's size.
    auto readSound=[&](const QString &key) {
        if (key.size()!=64 || QByteArray::fromHex(key.toLatin1()).toHex()!=key.toLatin1()) return false;
        if (!sounds.contains(key)) {
            auto pcm=read(dir.filePath("objects/"+key+".pcm"),2*MaxClipSamples);
            bytesRead+=int(pcm.size());
            if (bytesRead>MaxSoundBytes || pcm.isEmpty() || digest(pcm)!=key) return false;
            sounds.insert(key,std::move(pcm));
        }
        return true;
    };
    if (schema>=10) {
        if (!root["assetFolders"].isArray() || !root["audioAssets"].isArray() ||
            root["assetFolders"].toArray().size()>MaxAssetFolders ||
            root["audioAssets"].toArray().size()>MaxAudioAssets) return {};
        for (const auto folder : root["assetFolders"].toArray()) {
            if (!folder.isString()) return {};
            out.doc.assetFolders.append(folder.toString());
        }
        for (const auto entry : root["audioAssets"].toArray()) {
            const auto item=entry.toObject();
            const auto key=item["source"].toString();
            if (!item["folder"].isString() || !readSound(key)) return {};
            out.doc.audioAssets.append({item["id"].toString(),item["name"].toString(),
                                        item["folder"].toString(),sounds.value(key)});
        }
    }
    QHash<QString,QPair<QSize,QByteArray>> pictures;
    qint64 videoBytes=0;
    auto readScene = [&](const QJsonObject &entry, QSize size, Scene &scene) {
        if (schema>=SpacingSchema) {
            if (!readSpacing(entry["spacing"],scene.spacing)) return false;
        } else if (entry.contains("spacing")) return false;
        if (!legacy && !entry["background"].isNull()) {
            scene.background = QColor(entry["background"].toString());
            if (!scene.background.isValid()) return false;
        }
        if (schema >= 3) {
            scene.sceneName = entry["sceneName"].toString();
            scene.length = entry["length"].toInt(-1);
            if (scene.length<1 || scene.length>extent) return false;
            if (!entry["audio"].isArray() || entry["audio"].toArray().size() > 32) return false;
            for (const auto value : entry["audio"].toArray()) {
                const auto item = value.toObject();
                const auto key = item["source"].toString();
                if (!item["muted"].isBool() || !readSound(key)) return false;
                scene.audio.append(AudioClip{item["name"].toString(),sounds.value(key),
                    item["start"].toInteger(-1),item["offset"].toInt(-1),item["count"].toInt(-1),
                    item["gainDb"].toDouble(-100),item["muted"].toBool()});
                if (schema>=11 && item.contains("gainKeys")) {
                    if (!item["gainKeys"].isArray() || item["gainKeys"].toArray().size()>MaxFrames) return false;
                    auto &keys=scene.audio.last().gainKeys;
                    for (const auto pair : item["gainKeys"].toArray()) {
                        const auto point=pair.toArray();
                        if (point.size()!=2 || !point[1].isDouble()) return false;
                        const int at=point[0].toInt(-1);
                        if (at<0 || (!keys.isEmpty() && at<=keys.lastKey())) return false;
                        keys.insert(at,point[1].toDouble());
                    }
                }
            }
        }
        if (schema>=8) {
            if (!entry["markers"].isArray() || entry["markers"].toArray().size()>MaxMarkers) return false;
            for (const auto value : entry["markers"].toArray()) {
                const auto data=value.toObject();
                if (!data["loop"].isBool()) return false;
                scene.markers.append({data["name"].toString(),data["begin"].toInt(-1),
                                      data["end"].toInt(-1),data["loop"].toBool()});
            }
        }
        scene.nextId=entry["nextId"].toInt();
        const auto layers=entry["layers"].toArray();
        if(layers.size()>MaxLayers) return false;
        for(auto lv:layers) {
            auto v=lv.toObject();
            if(!v["visible"].isBool()||!v["locked"].isBool()||!v["drawings"].isArray()) return false;
            Layer l{v["id"].toInt(),v["name"].toString(),v["visible"].toBool(),v["locked"].toBool(),{}};
            if (v.contains("effects")) {
                if (schema<15 || !v["effects"].isArray()) return false;
                auto effects=decodeEffects(v["effects"].toArray(),schema);
                if (!effects) return false;
                l.effects=std::move(*effects);
            }
            if (v.contains("skeleton") || v.contains("mesh") || v.contains("binding")) {
                if (schema<14) return false;
                if (v.contains("skeleton")) {
                    l.skeleton=decodeSkeleton(v["skeleton"].toObject());
                    if (!l.skeleton) return false;
                }
                if (v.contains("mesh")) {
                    l.mesh=decodeMesh(v["mesh"].toObject());
                    if (!l.mesh) return false;
                }
                if (v.contains("binding")) {
                    const auto b=v["binding"].toObject();
                    if (!b["bones"].isArray() || b["bones"].toArray().size()>MaxBones) return false;
                    l.binding.mode=BindMode(b["mode"].toInt(-1));
                    for (const auto id : b["bones"].toArray()) l.binding.bones.append(id.toInt(-1));
                }
            }
            if (schema>=12) {
                if (v.contains("vector")) {
                    l.vectorArt=decodeVector(v["vector"].toObject());
                    if (!l.vectorArt) return false;
                }
                if (v.contains("morph")) {
                    if (schema<13 || !l.vectorArt) return false;
                    auto tracks=decodeMorph(*l.vectorArt,v["morph"].toArray());
                    if (!tracks) return false;
                    l.morph=std::move(*tracks);
                }
                if (v.contains("title")) {
                    l.title=decodeTitle(v["title"].toObject());
                    if (!l.title) return false;
                }
                if (v.contains("reveal")) {
                    const auto timing=v["reveal"].toArray();
                    if (!l.graphic() || timing.size()!=4 || !timing[2].isBool() || !timing[3].isBool()) return false;
                    l.reveal={timing[0].toInt(-1),timing[1].toInt(-1),timing[2].toBool(),timing[3].toBool()};
                }
            }
            if (schema>=11) {
                for (const auto field : {"audioMuted","referenceOnly"})
                    if (v.contains(field) && !v[field].isBool()) return false;
                l.audioMuted=v["audioMuted"].toBool();
                l.referenceOnly=v["referenceOnly"].toBool();
                if (v.contains("videoFrames")) {
                    const auto list=v["videoFrames"].toArray();
                    if (list.isEmpty() || list.size()>MaxVideoFrames) return false;
                    VideoTrack track{size,{}};
                    if (v.contains("videoRect")) {
                        if (schema<CanvasSchema) return false;
                        const auto rect=readRect(v["videoRect"],size);
                        if (rect.isEmpty()) return false;
                        track.size=rect.size();
                        track.offset=rect.topLeft();
                    }
                    for (auto ref : list) {
                        const auto key=ref.toString();
                        if (key.size()!=64 || QByteArray::fromHex(key.toLatin1()).toHex()!=key.toLatin1()) return false;
                        if (!pictures.contains(key)) {
                            auto jpeg=read(dir.filePath("objects/"+key+".jpg"),int(MaxVideoBytes-videoBytes));
                            videoBytes+=jpeg.size();
                            if (jpeg.isEmpty() || digest(jpeg)!=key || !jpeg.endsWith("\xff\xd9")) return false;
                            QBuffer buffer(&jpeg);
                            buffer.open(QIODevice::ReadOnly);
                            QImageReader reader(&buffer,"JPEG");
                            if (!reader.canRead() || reader.size()!=track.size) return false;
                            pictures.insert(key,qMakePair(track.size,jpeg));
                        }
                        const auto &picture=pictures.constFind(key).value();
                        if (picture.first!=track.size) return false;
                        track.frames.append(picture.second);
                    }
                    l.video=std::move(track);
                }
            }
            if (schema>=10 && v.contains("playback")) {
                const auto group=v["playback"].toObject();
                l.playback=GroupPlayback{group["begin"].toInt(-1),group["end"].toInt(-1),
                   group["until"].toInt(-1),Playback(group["mode"].toInt(-1))};
            }
            if (schema>=9) {
                if (!v["transformOnly"].isBool()) return false;
                l.transformOnly=v["transformOnly"].toBool();
                l.parentId=v["parent"].toInt(-2);
                if (v.contains("parentOffset")) {
                    const auto m=v["parentOffset"].toArray();
                    if (m.size()!=6) return false;
                    for (auto x : m) if (!x.isDouble()) return false;
                    l.parentOffset=QTransform(m[0].toDouble(),m[1].toDouble(),m[2].toDouble(),
                                              m[3].toDouble(),m[4].toDouble(),m[5].toDouble());
                }
            }
            if (schema >= 6 && v.contains("camera")) {
                if (!v["camera"].isBool()) return false;
                l.camera = v["camera"].toBool();
            }
            if (schema >= 6 && v.contains("instance")) {
                const auto ref = v["instance"].toObject();
                if (!ref["matchFrames"].isBool()) return false;
                const auto source = ref["source"].toString();
                const int start = ref["start"].toInt(-1), offset = ref["offset"].toInt(-1);
                const int mode = ref["mode"].toInt(-1);
                if (l.camera || source.isEmpty() || source.size()>64 || start<0 || start>=extent ||
                    offset<0 || offset>=extent || mode<0 || mode>int(Playback::Freeze)) return false;
                l.instance = {source,start,offset,Playback(mode),ref["matchFrames"].toBool()};
                if (schema>=8) {
                    l.instance.inFrame=ref["in"].toInt(-1);
                    l.instance.outFrame=ref["out"].toInt(-1);
                    if (!ref["time"].isArray() || ref["time"].toArray().size()>extent) return false;
                    for (const auto value : ref["time"].toArray()) {
                        const auto data=value.toObject();
                        const int at=data["at"].toInt(-1);
                        if (at<start || at>=extent || !data["loop"].isBool() || !data["endpoint"].isBool() ||
                            (!l.instance.time.isEmpty() && at<=l.instance.time.lastKey())) return false;
                        l.instance.time.insert(at,TimeKey{data["begin"].toInt(-1),data["end"].toInt(-1),
                            data["duration"].toInt(-1),data["loop"].toBool(),data["endpoint"].toBool(),
                            data["name"].toString()});
                    }
                }
            }
            if (schema >= 5 && !readMotion(v["motion"],l.motion,schema)) return false;
            if (schema >= 4 && !readStack(v["stack"],l.stack,schema)) return false;
            if (schema >= 3 && !v["alphaLocked"].isBool()) return false;
            l.alphaLocked = schema >= 3 && v["alphaLocked"].toBool();
            if (!legacy) l.opacity = v["opacity"].toDouble(-1);
            const auto drawings=v["drawings"].toArray();
            if(drawings.size()>extent) return false;
            for(auto item:drawings) {
                auto t=item.toObject();
                Drawing d{t["id"].toInt(),t["begin"].toInt(-1),t["end"].toInt(),{}};
                // Each P0 drawing contained a single raster with no independent controls.
                const auto children = legacy ? QJsonArray{t} : t["artwork"].toArray();
                if (children.isEmpty() || children.size()>MaxLayers) return false;
                for (const auto entry : children) {
                    const auto data = entry.toObject();
                    Artwork child;
                    child.pixels.size = size;
                    if (legacy) {
                        child.name = l.name;
                    } else {
                        if (!data["visible"].isBool() || !data["locked"].isBool()) return false;
                        child.name = data["name"].toString();
                        child.visible = data["visible"].toBool();
                        child.locked = data["locked"].toBool();
                        if (schema >= 4 && !readStack(data["stack"],child.stack,schema)) return false;
                        if (schema >= 3 && !data["alphaLocked"].isBool()) return false;
                        child.alphaLocked = schema >= 3 && data["alphaLocked"].toBool();
                        child.opacity = data["opacity"].toDouble(-1);
                    }
                    if (!decodeTiles(dir,data["tiles"],child.pixels,cache)) return false;
                    d.artwork.append(std::move(child));
                }
                l.drawings.append(d);
            }
            scene.layers.append(l);
        }
        return true;
    };
    if (schema >= 6) {
        if (!root["symbols"].isArray() || root["symbols"].toArray().size()>MaxSymbols) return {};
        for (const auto value : root["symbols"].toArray()) {
            const auto item = value.toObject();
            Symbol symbol;
            if (item.contains("drawingTools") &&
                (schema<ToolsSchema || !decodeTools(item["drawingTools"],symbol.tools))) return {};
            symbol.id = item["id"].toString();
            if (schema>=10) {
                if (!item["folder"].isString() || !item["image"].isBool()) return {};
                symbol.folder=item["folder"].toString();
                symbol.image=item["image"].toBool();
                if (schema>=11 && item.contains("video")) {
                    if (!item["video"].isBool()) return {};
                    symbol.video=item["video"].toBool();
                }
            }
            symbol.size = QSize(item["width"].toInt(),item["height"].toInt());
            symbol.fps = item["fps"].toInt();
            if (symbol.fps>MaxFps) {
                if (unsupported) *unsupported = QString("A symbol uses %1 fps. The maximum is %2 fps.")
                    .arg(symbol.fps).arg(MaxFps);
                return {};
            }
            if (!Document::supports(symbol.size,symbol.fps) ||
                !readScene(item["scene"].toObject(),symbol.size,symbol.scene)) return {};
            out.doc.symbols.append(std::move(symbol));
        }
    }
    for (int i=0; i<entries.size(); ++i) {
        Scene scene;
        if (!readScene(entries.at(i).toObject(),out.doc.size,scene)) return {};
        if (i == out.doc.activeScene) static_cast<Scene &>(out.doc) = std::move(scene);
        else out.doc.otherScenes.append(std::move(scene));
    }
    if(!out.doc.valid() || projectExtent(out.doc)!=extent) return {};
    return out;
}

QByteArray pngBytes(const QImage &image) {
    QByteArray bytes;
    QBuffer buffer(&bytes);
    if (!buffer.open(QIODevice::WriteOnly) || !image.save(&buffer,"PNG")) return {};
    return bytes;
}

struct PendingTile {
    QSemaphore ready;
    QByteArray bytes;
};

struct ImageWriter {
    QDir dir;
    Fault fault;
    QString &message;
    QMap<qint64,QString> encoded;
    QSet<QString> keys;
    bool preview;
    std::unique_ptr<QThreadPool> pool{};

    bool writePng(const QImage &image,QString &key,bool reference,
                  const std::shared_ptr<PendingTile> &pending={}) {
        // Split holds and repeated placements share immutable images.
        const auto imageId=image.cacheKey();
        if (encoded.contains(imageId)) {
            key=encoded.value(imageId);
            return true;
        }
        QByteArray bytes;
        if (reference) {
            // Serialize just the pixels. Imported image metadata may contain
            // private source paths or location information.
            const auto pixels=image.convertToFormat(QImage::Format_ARGB32_Premultiplied);
            QImage clean(pixels.constBits(),pixels.width(),pixels.height(),pixels.bytesPerLine(),pixels.format());
            bytes=pngBytes(clean);
        } else if (pending) {
            pending->ready.acquire();
            bytes=std::move(pending->bytes);
        } else bytes=pngBytes(image);
        const int limit=reference?referenceBytes(image.size()):MaxTileBytes;
        if (bytes.isEmpty() || bytes.size()>limit) {
            message="PNG encoding failed.";
            return false;
        }
        key=digest(bytes);
        if (!keys.contains(key)) {
            if (keys.size()>=MaxObjects) {
                message=QString("This revision exceeds %1 distinct image tiles and references. Reduce the artwork or references before saving.").arg(MaxObjects);
                return false;
            }
            const auto target=objectPath(dir,key);
            if (!preview && read(target,limit)!=bytes &&
                !atomic(target,bytes,message,fault==Fault::DuringObject)) return false;
            keys.insert(key);
        }
        encoded.insert(imageId,key);
        return true;
    }

    bool write(const Surface &pixels, QJsonArray &refs) {
        // Only compression runs ahead. A single writer still verifies hashes,
        // deduplicates and atomically publishes objects in the original order.
        // Workers own their images and results, including on an early failure.
        constexpr int window=8;
        const bool parallel=pixels.tiles.size()>=window && QThread::idealThreadCount()>=4;
        if (parallel && !pool) {
            pool=std::make_unique<QThreadPool>();
            pool->setMaxThreadCount(3);
            pool->setThreadPriority(QThread::LowPriority);
        }
        QMap<qint64,std::shared_ptr<PendingTile>> pending;
        auto next=pixels.tiles.cbegin();
        auto valid=[&](auto tile) {
            if (tile.value().isNull() || pixels.tileRect(tile.key()).size()!=tile.value().size()) {
                message="Invalid tile.";
                return false;
            }
            return true;
        };
        for (auto it=pixels.tiles.cbegin(); it!=pixels.tiles.cend(); ++it) {
            while (parallel && next!=pixels.tiles.cend() && pending.size()<window) {
                if (!valid(next)) return false;
                const auto &image=next.value();
                const auto id=image.cacheKey();
                if (!encoded.contains(id) && !pending.contains(id)) {
                    auto tile=std::make_shared<PendingTile>();
                    pending.insert(id,tile);
                    pool->start([image,tile] {
                        // Never leave a writer waiting if a codec throws.
                        // An empty result takes the normal PNG failure path.
                        try {tile->bytes=pngBytes(image);}
                        catch (...) {tile->bytes.clear();}
                        tile->ready.release();
                    });
                }
                ++next;
            }
            if (!parallel && !valid(it)) return false;
            const auto &image=it.value();
            QString key;
            if (!writePng(image,key,false,pending.take(image.cacheKey()))) return false;
            refs.append(QJsonArray{it.key(),key});
        }
        return true;
    }

    bool writeReferences(const ReferenceBoards &refs,QJsonObject &data) {
        QJsonArray boards;
        for (const auto &board:refs.boards) {
            QJsonArray images;
            for (const auto &image:board.images) {
                QString key;
                if (!writePng(image.pixels,key,true)) return false;
                images.append(QJsonObject{{"name",image.name},{"source",key},
                    {"width",image.pixels.width()},{"height",image.pixels.height()},
                    {"center",QJsonArray{image.center.x(),image.center.y()}},
                    {"size",image.size},{"angle",image.angle},{"opacity",image.opacity},
                    {"mirror",image.mirror},{"gray",image.gray},{"visible",image.visible},
                    {"locked",image.locked},{"zoom",image.zoom},
                    {"focus",QJsonArray{image.focus.x(),image.focus.y()}}});
            }
            boards.append(QJsonObject{{"name",board.name},{"images",images}});
        }
        data={{"active",refs.active},{"visible",refs.visible},{"boards",boards}};
        return true;
    }
};

bool encodeRevision(const Document &doc, const QString &id, int revision, const QDir &dir,
                    Fault fault, bool preview, QByteArray &bytes, QString &message) {
    auto fail = [&](QString reason){message=std::move(reason);return false;};
    ImageWriter writer{dir,fault,message,{},{},preview};
    QJsonArray scenes;
    QSet<QString> sounds;
    QMap<QPair<quintptr,qsizetype>,QString> audioKeys;
    int soundBytes = 0;
    auto writeSound=[&](const QByteArray &pcm,QString &key) {
        const auto ptr = qMakePair(quintptr(pcm.constData()),pcm.size());
        if (!audioKeys.contains(ptr)) audioKeys.insert(ptr,digest(pcm));
        key = audioKeys.value(ptr);
        if (!sounds.contains(key)) {
            soundBytes += int(pcm.size());
            if (soundBytes > MaxSoundBytes) return fail("Project audio exceeds 128 MiB. Remove unused clips.");
            const auto target = dir.filePath("objects/"+key+".pcm");
            if (!preview && read(target,2*MaxClipSamples) != pcm &&
                !atomic(target,pcm,message,fault==Fault::DuringObject)) return false;
            sounds.insert(key);
        }
        return true;
    };
    QJsonArray assets;
    for (const auto &asset : doc.audioAssets) {
        QString key;
        if (!writeSound(asset.pcm,key)) return false;
        assets.append(QJsonObject{{"id",asset.id},{"name",asset.name},{"folder",asset.folder},{"source",key}});
    }
    QSet<QString> pictures;
    qint64 videoBytes=0;
    const bool hasReferences=!doc.references.boards.isEmpty();
    const bool hasSpacing=hasReferences || doc.storesSpacing();
    QJsonObject references;
    if (hasReferences && !writer.writeReferences(doc.references,references)) return false;
    qint64 spacingBytes=0;
    auto writeScene = [&](const Scene &scene, QJsonObject &entry) {
        QJsonArray layers, clips;
        for (const auto &clip : scene.audio) {
            QString key;
            if (!writeSound(clip.pcm,key)) return false;
            QJsonObject item{{"name",clip.name},{"source",key},{"start",clip.start},
                {"offset",clip.offset},{"count",clip.count},{"gainDb",clip.gainDb},{"muted",clip.muted}};
            if (!clip.gainKeys.isEmpty()) {
                QJsonArray keys;
                for (auto it=clip.gainKeys.cbegin();it!=clip.gainKeys.cend();++it)
                    keys.append(QJsonArray{it.key(),it.value()});
                item.insert("gainKeys",keys);
            }
            clips.append(item);
        }
        for(const auto &l:scene.layers) {
            QJsonArray drawings;
            for(const auto &d:l.drawings) {
                QJsonArray children;
                for (const auto &child : d.artwork) {
                    QJsonArray tiles;
                    if (!writer.write(child.pixels,tiles)) return false;
                    children.append(QJsonObject{{"name",child.name},{"visible",child.visible},{"stack",encodeStack(child.stack)},
                        {"alphaLocked",child.alphaLocked},{"locked",child.locked},{"opacity",child.opacity},{"tiles",tiles}});
                }
                drawings.append(QJsonObject{{"id",d.id},{"begin",d.begin},{"end",d.end},{"artwork",children}});
            }
            QJsonObject row{{"id",l.id},{"name",l.name},{"visible",l.visible},{"stack",encodeStack(l.stack)},
                {"motion",encodeMotion(l.motion)},{"alphaLocked",l.alphaLocked},{"locked",l.locked},
                {"opacity",l.opacity},{"drawings",drawings}};
            if (!l.effects.isEmpty()) row.insert("effects",encodeEffects(l.effects));
            if (l.skeleton) row.insert("skeleton",encodeSkeleton(*l.skeleton));
            if (l.mesh) row.insert("mesh",encodeMesh(*l.mesh));
            if (l.binding!=Binding{}) {
                QJsonArray ids;
                for (int id : l.binding.bones) ids.append(id);
                row.insert("binding",QJsonObject{{"mode",int(l.binding.mode)},{"bones",ids}});
            }
            if (!l.morph.isEmpty()) row.insert("morph",encodeMorph(l.morph));
            if (l.vectorArt) row.insert("vector",encodeVector(*l.vectorArt));
            if (l.title) row.insert("title",encodeTitle(*l.title));
            if (l.graphic()) row.insert("reveal",QJsonArray{l.reveal.start,l.reveal.duration,l.reveal.reverse,l.reveal.smooth});
            if (l.referenceOnly) row.insert("referenceOnly",true);
            if (l.audioMuted) row.insert("audioMuted",true);
            if (l.video) {
                QJsonArray list;
                for (const auto &jpeg : l.video->frames) {
                    const auto key=digest(jpeg);
                    list.append(key);
                    if (pictures.contains(key)) continue;
                    pictures.insert(key);
                    videoBytes+=jpeg.size();
                    if (videoBytes>MaxVideoBytes) return fail("Project video exceeds 256 MiB. Use a shorter range or smaller size.");
                    const auto target=dir.filePath("objects/"+key+".jpg");
                    if (!preview && read(target,int(jpeg.size()))!=jpeg &&
                        !atomic(target,jpeg,message,fault==Fault::DuringObject)) return false;
                }
                row.insert("videoFrames",list);
                if (doc.expanded()) row.insert("videoRect",rectData({l.video->offset,l.video->size}));
            }
            if (l.playback) {
                const auto &g=*l.playback;
                row.insert("playback",QJsonObject{{"begin",g.begin},{"end",g.end},{"until",g.until},{"mode",int(g.mode)}});
            }
            row.insert("transformOnly",l.transformOnly);
            row.insert("parent",l.parentId);
            const auto &m=l.parentOffset;
            if (!m.isIdentity()) row.insert("parentOffset",QJsonArray{m.m11(),m.m12(),m.m21(),m.m22(),m.dx(),m.dy()});
            if (l.camera) row.insert("camera",true);
            const auto &ref = l.instance;
            if (!ref.source.isEmpty()) {
                QJsonArray time;
                for (auto it=ref.time.cbegin(); it!=ref.time.cend(); ++it)
                    time.append(QJsonObject{{"at",it.key()},{"begin",it->begin},{"end",it->end},
                        {"duration",it->duration},{"loop",it->loop},{"endpoint",it->endpoint},{"name",it->name}});
                row.insert("instance",QJsonObject{{"source",ref.source},{"start",ref.start},{"offset",ref.offset},
                    {"mode",int(ref.mode)},{"matchFrames",ref.matchFrames},{"time",time},
                    {"in",ref.inFrame},{"out",ref.outFrame}});
            }
            layers.append(row);
        }
        const QJsonValue background = scene.background.isValid() ?
            QJsonValue(scene.background.name(QColor::HexArgb)) : QJsonValue(QJsonValue::Null);
        QJsonArray markers;
        for (const auto &m : scene.markers)
            markers.append(QJsonObject{{"name",m.name},{"begin",m.begin},{"end",m.end},{"loop",m.loop}});
        entry = QJsonObject{{"sceneName",scene.sceneName},{"length",scene.length},{"markers",markers},
            {"background",background},{"nextId",scene.nextId},{"layers",layers},{"audio",clips}};
        if (hasSpacing) {
            const auto data=encodeSpacing(scene.spacing);
            // Duplicating a scene shares its guide in memory, but each copy
            // occupies its own space on disk. Stop before building a giant manifest.
            spacingBytes+=QJsonDocument(data).toJson(QJsonDocument::Compact).size();
            if (spacingBytes>MaxManifestBytes) return fail("Timing guides exceed 4 MiB. Reduce paths or frame points.");
            entry.insert("spacing",data);
        }
        return true;
    };
    for (int i=0; i<doc.sceneCount(); ++i) {
        QJsonObject entry;
        if (!writeScene(doc.sceneAt(i),entry)) return false;
        scenes.append(entry);
    }
    QJsonArray symbols;
    for (const auto &symbol : doc.symbols) {
        QJsonObject entry;
        if (!writeScene(symbol.scene,entry)) return false;
        QJsonObject definition{{"id",symbol.id},{"width",symbol.size.width()},
            {"height",symbol.size.height()},{"fps",symbol.fps},{"folder",symbol.folder},{"image",symbol.image},{"video",symbol.video},{"scene",entry}};
        if (symbol.tools.configured()) definition.insert("drawingTools",encodeTools(symbol.tools));
        symbols.append(definition);
    }
    if(fault==Fault::AfterObjects) return fail("Interrupted after writing tiles.");
    const int schema=hasReferences?ReferenceSchema:hasSpacing?SpacingSchema:
                     doc.storesTools()?ToolsSchema:doc.expanded()?CanvasSchema:StandardSchema;
    QJsonObject data{{"schema",schema},{"revision",revision},{"project",id},
        {"name",doc.name},{"width",doc.size.width()},{"height",doc.size.height()},
        {"fps",doc.fps},{"frames",projectExtent(doc)},{"tile",TileEdge},
        {"assetFolders",QJsonArray::fromStringList(doc.assetFolders)},{"audioAssets",assets},
        {"activeScene",doc.activeScene},{"scenes",scenes},{"symbols",symbols}};
    if (hasReferences) data.insert("references",references);
    if (schema>=ToolsSchema) data.insert("drawingTools",encodeTools(doc));
    if (doc.expanded()) data.insert("cameraRect",rectData(doc.aperture()));
    // Choose the format after content deduplication, preserving ordinary
    // projects and held drawings even with thousands of tile references.
    if (writer.keys.size()>PreviousMaxObjects) {
        data.insert("schema",LargeSchema);
        data.insert("baseSchema",schema);
    }
    bytes = QJsonDocument(data).toJson(QJsonDocument::Compact);
    if(bytes.size()>MaxManifestBytes)
        return fail("Project metadata exceeds 4 MiB. Reduce the number of layers, drawings or keys before saving.");
    return true;
}
} // namespace

bool fitsStorage(const Document &doc, QString &message) {
    // Check cheap upper bounds first. Only large imports need full object
    // deduplication and a dry run of the manifest encoder.
    message.clear();
    qint64 tileRefs = 0, soundBytes = 0, videoBytes=0, metadata = 512 + 6 * doc.name.size();
    const bool hasReferences=!doc.references.boards.isEmpty();
    const bool hasSpacing=hasReferences || doc.storesSpacing();
    if (!validReferences(doc.references)) {
        message="Invalid reference board or reference image limit exceeded.";
        return false;
    }
    if (hasReferences) {
        metadata+=96;
        for (const auto &board:doc.references.boards) {
            metadata+=48+6*board.name.size();
            tileRefs+=board.images.size();
            for (const auto &image:board.images) metadata+=448+6*image.name.size();
        }
    }
    if (doc.storesTools() || hasSpacing) metadata+=1536+256*doc.rulers.size();
    for (const auto &folder : doc.assetFolders) metadata+=8+6*folder.size();
    for (const auto &asset : doc.audioAssets) {
        metadata+=192+6*(asset.id.size()+asset.name.size()+asset.folder.size());
        soundBytes+=asset.pcm.size();
    }
    auto countScene = [&](const Scene &scene) {
        metadata += 256 + 6 * scene.sceneName.size();
        if (hasSpacing) {
            metadata+=160;
            for (const auto &path:scene.spacing.paths)
                metadata+=80+64*path.line.size()+96*path.points.size();
        }
        for (const auto &marker : scene.markers) metadata += 96 + 6 * marker.name.size();
        for (const auto &clip : scene.audio) {
            soundBytes += clip.pcm.size();
            metadata += 320 + 6 * clip.name.size() + 48 * clip.gainKeys.size();
        }
        for (const auto &row : scene.layers) {
            metadata += 832 + 6 * row.name.size();
            for (const auto &effect : row.effects) {
                metadata+=160+6*effect.name.size();
                metadata+=effect.colorKeys.size()*72;
                for (const auto &param : effect.params) metadata+=48+192*param.keys.size();
            }
            if (row.skeleton) {
                metadata+=128;
                for (const auto &bone : row.skeleton->bones)
                    metadata+=768+6*bone.name.size()+256*bone.rotation.keys.size()+96*bone.translation.size();
                for (const auto &chain : row.skeleton->chains) metadata+=384+96*chain.keys.size();
            }
            if (row.mesh) {
                metadata+=128+64*row.mesh->vertices.size()+24*row.mesh->triangles.size();
                for (const auto &track : row.mesh->offsets) metadata+=32+96*track.size();
            }
            metadata+=16*row.binding.bones.size();
            if (row.title) metadata+=640+6*(row.title->family.size()+row.title->text.size());
            if (row.vectorArt) for (const auto &shape : row.vectorArt->shapes)
                metadata+=512+64*qint64(shape.path.elementCount())+
                          (shape.gradient ? 128*shape.gradient->stops.size() : 0);
            for (const auto &track : row.morph) metadata+=48+80*track.size();
            if (row.video) {
                for (const auto &frame : row.video->frames) videoBytes+=frame.size();
                metadata+=80*row.video->frames.size();
            }
            if (!row.instance.source.isEmpty()) metadata += 160 + 6 * row.instance.source.size();
            for (const auto &cue : row.instance.time) metadata += 160 + 6 * cue.name.size();
            for (int channel = 0; channel < ChannelCount; ++channel) {
                const auto &track = row.motion.tracks[channel];
                if (storedTrack(track, channel)) {
                    constexpr int keyBytes = 256;
                    metadata += 96 + keyBytes * track.keys.size();
                }
            }
            for (const auto &drawing : row.drawings) {
                metadata += 128;
                for (const auto &art : drawing.artwork) {
                    metadata += 384 + 6 * art.name.size();
                    tileRefs += art.pixels.tiles.size();
                }
            }
        }
    };
    for (int i=0; i<doc.sceneCount(); ++i) countScene(doc.sceneAt(i));
    for (const auto &symbol : doc.symbols) {
        metadata += 192 + 6 * (symbol.id.size()+symbol.folder.size());
        if (symbol.tools.configured()) metadata+=1536+256*symbol.tools.rulers.size();
        countScene(symbol.scene);
    }
    if (tileRefs <= MaxObjects && soundBytes <= MaxSoundBytes && videoBytes<=MaxVideoBytes &&
        metadata + 80*tileRefs <= MaxManifestBytes) return true;
    QByteArray bytes;
    return encodeRevision(doc, QString(36,'0'), 1000000000, {}, Fault::None, true, bytes, message);
}

bool matchesSavedManifest(const QString &path,const QString &hash) {
    if (hash.isEmpty()) return false;
    const auto current=read(QDir(path).filePath("manifest.json"));
    return sameManifest(current,hash);
}

std::optional<Project> load(const QString &path,QString &message) {
    message.clear();
    QDir dir(path);
    auto revision=[&](const QString &file) {
        const auto bytes=read(dir.filePath(file));
        auto project=decode(dir,bytes,&message);
        if (project) project->manifestHash=digest(QJsonDocument::fromJson(bytes).toJson(QJsonDocument::Compact));
        return project;
    };
    auto p=revision("manifest.json");
    if(p || !message.isEmpty()) return p;
    p=revision("previous.json");
    if(p) {
        p->recovered=true;
        message="The latest revision is incomplete. Recovered revision "+QString::number(p->revision)+
                ". Save to a new project folder.";
    } else if (message.isEmpty()) message="No complete project found. Check the manifest and tile files.";
    return p;
}
bool save(const QString &path,Project &project,QString &message,Fault fault) {
    message.clear();
    auto fail=[&](QString reason){message=std::move(reason);return false;};
    const auto &doc=project.doc;
    if(!doc.valid()||path.isEmpty()) return fail("Invalid project or location.");
    QDir dir(path);
    if (project.revision && !dir.exists()) return fail("The project folder is missing. Save a new copy.");
    if(!dir.mkpath(".")) return fail("Could not create project folder.");
    QLockFile lock(dir.filePath("writer.lock"));
    // A large revision may legitimately take longer than the stale timeout.
    lock.setStaleLockTime(0);
    if(!lock.tryLock(0)) return fail("Another writer is saving this project.");
    const auto current=dir.filePath("manifest.json"), prev=dir.filePath("previous.json");
    const auto id=project.id.isEmpty()?QUuid::createUuid().toString(QUuid::WithoutBraces):project.id;
    const bool exists=QFile::exists(current);
    QByteArray confirmed;
    if(exists) {
        confirmed=read(current);
        if (!project.manifestHash.isEmpty() && !sameManifest(confirmed,project.manifestHash))
            return fail("This project changed on disk. Save a new copy to keep both versions.");
        auto old=decode(dir,confirmed);
        if(!old || old->id!=id || old->revision!=project.revision || project.recovered)
            return fail("This folder contains a different, damaged or newer revision. Save a new copy.");
    } else if(QFile::exists(prev) || project.revision!=0) return fail("Choose a new project folder.");
    if(!dir.mkpath("objects")) return fail("Cannot create the objects folder.");
    QByteArray bytes;
    if (!encodeRevision(doc, id, project.revision+1, dir, fault, false, bytes, message)) return false;
    if(!decode(dir,bytes)) return fail("Revision verification failed.");
    if(exists && !atomic(prev,confirmed,message)) return false;
    if(fault==Fault::AfterCheckpoint) return fail("Interrupted before manifest replacement.");
    if(!atomic(current,bytes,message,fault==Fault::DuringManifest)) return false;
    project.id=id;
    project.manifestHash=digest(bytes);
    ++project.revision;
    project.recovered=false;
    project.legacy=false;
    return true;
}
} // namespace cel
