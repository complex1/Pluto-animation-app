#include "model.h"
#include "rig.h"
#include "composite.h"
#include <QColorSpace>
#include <QCache>
#include <QBuffer>
#include <QImageReader>
#include <QJsonArray>
#include <QSet>
#include <algorithm>
#include <array>
#include <cmath>

namespace cel {
namespace {
// Keep the sRGB transfer functions out of the per-pixel loop. The 16-bit
// linear intermediate retains precision for dark colors.
struct SrgbTables {
    std::array<double,256> linear;
    std::array<quint8,65536> encoded;

    SrgbTables() {
        for (size_t i=0; i<linear.size(); ++i) {
            const double c = i / 255.;
            linear[i] = c <= .04045 ? c / 12.92 : std::pow((c + .055) / 1.055,2.4);
        }
        for (size_t i=0; i<encoded.size(); ++i) {
            const double c = i / 65535.;
            const double value = c <= .0031308 ? 12.92*c : 1.055*std::pow(c,1./2.4) - .055;
            encoded[i] = quint8(qRound(255*value));
        }
    }
};

void blendLinear(QImage &tile, QPoint offset, const QImage &mask, QRgb color) {
    static const SrgbTables srgb;
    for (int y=0; y<mask.height(); ++y) {
        const auto *alpha = mask.constScanLine(y);
        auto *pixels = reinterpret_cast<QRgb *>(tile.scanLine(offset.y()+y)) + offset.x();
        for (int x=0; x<mask.width(); ++x) {
            const int coverage = alpha[x];
            if (!coverage) continue;
            if (coverage == 255 || !qAlpha(pixels[x])) {
                pixels[x] = qPremultiply(qRgba(qRed(color),qGreen(color),qBlue(color),coverage));
                continue;
            }
            // Decode straight channels. Alpha and coverage are already linear.
            const QRgb previous = qUnpremultiply(pixels[x]);
            const int source = coverage*255;
            const int behind = qAlpha(previous)*(255-coverage);
            const int total = source + behind;
            const double scale = 65535. / total;
            const auto channel = [&](int foreground, int background) {
                const auto sum = srgb.linear[foreground]*source + srgb.linear[background]*behind;
                return srgb.encoded[qRound(sum*scale)];
            };
            pixels[x] = qPremultiply(qRgba(channel(qRed(color),qRed(previous)),
                                          channel(qGreen(color),qGreen(previous)),
                                          channel(qBlue(color),qBlue(previous)),(total+127)/255));
        }
    }
}
} // namespace

QJsonObject Stroke::toJson() const {
    QJsonArray samples;
    for (const auto &pt : points) {
        QJsonArray a{qint64(pt.timeMs), pt.position.x(), pt.position.y(),
                     pt.pressure, pt.tiltX, pt.tiltY};
        a.append(pt.rotation ? QJsonValue(*pt.rotation) : QJsonValue(QJsonValue::Null));
        samples.append(a);
    }
    QJsonObject data{{"version",1}, {"device",device}, {"color",color.name(QColor::HexArgb)},
                     {"width",width}, {"erase",erase}, {"samples",samples}};
    if (brush.active()) {
        data["version"]=2;
        data["brush"]=encodeBrush(brush);
        data["secondary"]=secondary.name(QColor::HexArgb);
        data["variant"]=qint64(variant);
    }
    if (linearBlend) data["linearBlend"] = true;
    if (pressureExponent != 1.) data["pressureExponent"] = pressureExponent;
    return data;
}

std::optional<Stroke> Stroke::parse(const QJsonObject &o) {
    Stroke s;
    s.color = QColor(o["color"].toString());
    s.width = o["width"].toDouble();
    s.device = o["device"].toString();
    s.erase = o["erase"].toBool();
    if (o.contains("linearBlend") && !o["linearBlend"].isBool()) return {};
    s.linearBlend = o["linearBlend"].toBool();
    if (o.contains("pressureExponent")) {
        s.pressureExponent = o["pressureExponent"].toDouble(-1);
        if (s.pressureExponent < .25 || s.pressureExponent > 4.) return {};
    }
    const auto a = o["samples"].toArray();
    const int version=o["version"].toInt();
    if (version==2) {
        const auto brush=decodeBrush(o["brush"].toObject());
        const auto variant=o["variant"].toInteger(-1);
        s.secondary=QColor(o["secondary"].toString());
        if (!brush || !s.secondary.isValid() || variant<0 || variant>UINT32_MAX) return {};
        s.brush=*brush;
        s.variant=quint32(variant);
    } else if (version!=1 || o.contains("brush")) return {};
    // Trace width records the actual stroke, independent of the current
    // preset's slider bounds (including the eraser and legacy solid traces).
    if (!s.color.isValid() || !(s.width>=1 && s.width<=MaxBrushSize) ||
        a.isEmpty() || a.size()>100000 || !o["erase"].isBool() ||
        (s.device!="pen" && s.device!="mouse" && s.device!="eraser")) return {};
    for (const auto &v : a) {
        const auto p = v.toArray();
        if (p.size()!=7) return {};
        for (int i=0; i<6; ++i) if (!p[i].isDouble()) return {};
        const auto time = p[0].toInteger(-1);
        if (time<0 || (!s.points.isEmpty() && quint64(time)<s.points.last().timeMs) ||
            std::abs(p[1].toDouble())>MaxCanvasDimension*3 || std::abs(p[2].toDouble())>MaxCanvasDimension*3 ||
            p[3].toDouble()<0 || p[3].toDouble()>1 ||
            (!p[6].isDouble() && !p[6].isNull())) return {};
        Sample pt{quint64(time),{p[1].toDouble(),p[2].toDouble()},p[3].toDouble(),
                  p[4].toDouble(),p[5].toDouble(),{}};
        if (!p[6].isNull()) pt.rotation = p[6].toDouble();
        s.points.push_back(pt);
    }
    return s;
}

int Surface::tileCount() const {
    if (edge <= 0 || size.isEmpty()) return 0;
    return ((size.width()+edge-1)/edge) * ((size.height()+edge-1)/edge);
}
QRect Surface::tileRect(int key) const {
    if (key < 0 || key >= tileCount()) return {};
    const int columns = (size.width()+edge-1)/edge;
    return QRect(key%columns*edge,key/columns*edge,edge,edge).intersected(QRect({},size));
}
void Surface::composite(QPainter &p) const {
    if (tiles.isEmpty() || edge<=0 || size.isEmpty()) return;
    if (tiles.size()<=4) {
        for (auto it=tiles.cbegin(); it!=tiles.cend(); ++it)
            p.drawImage(tileRect(it.key()).topLeft(), it.value());
        return;
    }
    // A resampled drawing can request hundreds of small source patches.
    // Seek straight to the occupied keys in each intersecting tile row.
    const auto clip=compositorBounds(p,size);
    if (clip.isEmpty()) return;
    const int columns=(size.width()+edge-1)/edge;
    for (int row=clip.top()/edge;row<=clip.bottom()/edge;++row) {
        const int base=row*columns, last=base+clip.right()/edge;
        for (auto it=tiles.lowerBound(base+clip.left()/edge);it!=tiles.cend() && it.key()<=last;++it)
            p.drawImage(QPoint((it.key()-base)*edge,row*edge),it.value());
    }
}
void Surface::importImage(const QImage &image) {
    tiles.clear();
    // Convert first so a tile crossing the source edge is padded with transparent pixels.
    const auto crop = image.rect().intersected(QRect({},size));
    auto source = crop == image.rect() ? image : image.copy(crop);
    if (source.colorSpace().isValid()) source.convertToColorSpace(QColorSpace::SRgb);
    else source.setColorSpace(QColorSpace::SRgb);
    source = std::move(source).convertToFormat(QImage::Format_ARGB32_Premultiplied);
    source.setDevicePixelRatio(1);
    const int count = tileCount();
    for (int i=0; i<count; ++i) {
        const auto rect=tileRect(i);
        if (source.rect().intersects(rect)) tiles.insert(i,source.copy(rect));
    }
}
QRect Surface::paintSegment(const Stroke &s, qsizetype i,DabState *state) {
    if (s.brush.active()) return paintDabs(*this,s,i,{},false,-1,{},state);
    if (!(s.width>0 && s.width<=MaxBrushSize)) return {};
    const auto &a=s.points[i>0 ? i-1 : i], &b=s.points[i];
    auto radius=[&](double pressure) {
        if (s.pressureExponent != 1. && s.device != "mouse")
            pressure = std::pow(pressure,s.pressureExponent);
        return std::max(0.5,s.width*(0.08+0.92*pressure)/2);
    };
    const double r0=radius(a.pressure),r1=radius(b.pressure);
    const auto pad=std::max(r0,r1)+2;
    const QRect dirty=QRectF(a.position,b.position).normalized()
        .adjusted(-pad,-pad,pad,pad).toAlignedRect().intersected(QRect({},size));
    if (dirty.isEmpty()) return {};
    const QLineF segment(a.position,b.position);
    const double length=segment.length();
    auto paint = [&](QImage &target, QPoint origin) {
        QPainter p(&target);
        p.setRenderHint(QPainter::Antialiasing);
        p.translate(-origin);
        p.setPen(Qt::NoPen);
        p.setBrush(s.color);
        if (s.erase) p.setCompositionMode(QPainter::CompositionMode_Clear);
        if (length>0) {
            const QPointF normal(-segment.dy()/length,segment.dx()/length);
            p.drawConvexPolygon(QPolygonF{a.position+normal*r0,a.position-normal*r0,
                                           b.position-normal*r1,b.position+normal*r1});
        }
        p.drawEllipse(b.position,r1,r1);
    };
    const int cols=(size.width()+edge-1)/edge;
    for (int y=dirty.top()/edge; y<=dirty.bottom()/edge; ++y) {
        for (int x=dirty.left()/edge; x<=dirty.right()/edge; ++x) {
            const int k=y*cols+x;
            const QRect tile=tileRect(k);
            if (s.erase && !tiles.contains(k)) continue;
            auto &dest=tiles[k];
            if (dest.isNull()) {
                dest=QImage(tile.size(),QImage::Format_ARGB32_Premultiplied);
                dest.setColorSpace(QColorSpace::SRgb);
                dest.fill(Qt::transparent);
            }
            if (s.linearBlend && !s.erase) {
                const QRect clip = dirty.intersected(tile);
                QImage mask(clip.size(),QImage::Format_Alpha8);
                mask.fill(0);
                paint(mask,clip.topLeft());
                blendLinear(dest,clip.topLeft()-tile.topLeft(),mask,s.color.rgb());
            } else {
                paint(dest,tile.topLeft());
            }
        }
    }
    return dirty;
}
void Surface::replay(const Stroke &stroke) {
    if (!stroke.brush.active()) {
        for (qsizetype i=0; i<stroke.points.size(); ++i) paintSegment(stroke,i);
        return;
    }
    double distance=0;
    DabState state;
    for (qsizetype i=0;i<stroke.points.size();++i) {
        paintDabs(*this,stroke,i,{},false,distance,{},&state);
        if (i) distance+=QLineF(stroke.points[i-1].position,stroke.points[i].position).length();
    }
}

void Drawing::composite(QPainter &p, double opacity) const {
    if (artwork.isEmpty() || opacity <= 0) return;
    if (needsStackCompositor(artwork)) {
        p.save();
        p.setOpacity(opacity * p.opacity());
        compositeArtwork(p, artwork);
        p.restore();
        return;
    }
    const double groupOpacity = opacity * p.opacity();
    if (groupOpacity == 1 || artwork.size() == 1) {
        for (auto it=artwork.crbegin(); it!=artwork.crend(); ++it) {
            if (!it->visible || it->opacity <= 0) continue;
            p.save();
            p.setOpacity(groupOpacity * it->opacity);
            it->pixels.composite(p);
            p.restore();
        }
        return;
    }
    // Blend overlapping children first so the row opacity is applied just once.
    // A single scratch tile keeps memory bounded even for large canvases.
    const auto &grid = artwork.first().pixels;
    p.save();
    p.setOpacity(groupOpacity);
    const auto clip=compositorBounds(p,grid.size);
    for (int key = 0; key < grid.tileCount(); ++key) {
        if (!clip.intersects(grid.tileRect(key))) continue;
        QImage tile;
        for (auto it=artwork.crbegin(); it!=artwork.crend(); ++it) {
            if (!it->visible || it->opacity <= 0) continue;
            const auto pixel = it->pixels.tiles.constFind(key);
            if (pixel == it->pixels.tiles.cend()) continue;
            if (tile.isNull()) {
                tile = QImage(pixel->size(), QImage::Format_ARGB32_Premultiplied);
                tile.fill(Qt::transparent);
            }
            QPainter painter(&tile);
            painter.setOpacity(it->opacity);
            painter.drawImage(0,0,*pixel);
        }
        if (!tile.isNull()) p.drawImage(grid.tileRect(key).topLeft(),tile);
    }
    p.restore();
}

int Layer::indexAt(int frame) const {
    auto it=std::upper_bound(drawings.cbegin(),drawings.cend(),frame,
        [](int f,const Drawing &d){return f<d.begin;});
    if (it==drawings.cbegin() || frame>=(it-1)->end) return -1;
    return int(it-drawings.cbegin()-1);
}
const Drawing *Layer::at(int frame) const {
    int i=indexAt(frame);
    return i<0 ? nullptr : &drawings[i];
}
bool Layer::insert(Drawing d) {
    if (special() || stack.group || locked || d.id<=0 || d.begin<0 || d.begin>=d.end || d.end>MaxFrames ||
        d.artwork.isEmpty() || d.artwork.size()>MaxLayers) return false;
    for (const auto &v:std::as_const(drawings))
        if (v.id==d.id || (d.begin<v.end && v.begin<d.end)) return false;
    auto it=std::lower_bound(drawings.begin(),drawings.end(),d.begin,
        [](const Drawing &v,int f){return v.begin<f;});
    drawings.insert(it,std::move(d));
    return true;
}
bool Layer::resize(int i,int first,int end) {
    if (locked || i<0 || i>=drawings.size() || first<0 || end>MaxFrames || first>=end ||
        (i>0 && drawings[i-1].end>first) ||
        (i+1<drawings.size() && drawings[i+1].begin<end)) return false;
    drawings[i].begin=first;
    drawings[i].end=end;
    return true;
}
bool Layer::split(int frame,int newId) {
    const int i=indexAt(frame);
    if (locked || i<0 || drawings[i].begin==frame || newId<=0) return false;
    for (const auto &v:std::as_const(drawings)) if (v.id==newId) return false;
    auto tail=drawings[i]; // Implicit Qt sharing detaches only touched images on edit.
    tail.id=newId;
    tail.begin=frame;
    drawings[i].end=frame;
    drawings.insert(i+1,std::move(tail));
    return true;
}
bool Document::supports(QSize size, int fps) {
    return !size.isEmpty() && size.width()<=MaxDimension && size.height()<=MaxDimension &&
           fps>=1 && fps<=MaxFps;
}
Drawing Document::blankDrawing(int begin, int end) {
    Drawing drawing{nextId++,begin,end};
    drawing.artwork.first().pixels.size=size;
    return drawing;
}
const Scene &Document::sceneAt(int index) const {
    if (index == activeScene) return *this;
    return otherScenes.at(index < activeScene ? index : index - 1);
}
bool Document::storesSpacing() const {
    const SpacingGuide defaults;
    for (int i=0;i<sceneCount();++i)
        if (sceneAt(i).spacing!=defaults) return true;
    for (const auto &symbol:symbols)
        if (symbol.scene.spacing!=defaults) return true;
    return false;
}
bool Document::switchScene(int index) {
    if (index < 0 || index >= sceneCount()) return false;
    if (index == activeScene) return true;
    auto &active = static_cast<Scene &>(*this);
    otherScenes.insert(activeScene, active);
    active = otherScenes.takeAt(index);
    activeScene = index;
    return true;
}
bool Document::addScene(QString label, bool duplicate) {
    if (sceneCount() >= MaxScenes || label.trimmed().isEmpty()) return false;
    auto &active = static_cast<Scene &>(*this);
    otherScenes.insert(activeScene, active);
    if (!duplicate) {
        active=Scene{};
        layers.append(Layer{nextId++,"Ink",true,false,{blankDrawing(0,length)}});
    }
    active.sceneName = label.trimmed();
    ++activeScene;
    return true;
}
bool Document::moveScene(int index) {
    if (index < 0 || index >= sceneCount() || index == activeScene) return false;
    // Moving only the active slot preserves the order of the inactive scenes.
    activeScene = index;
    return true;
}
bool Document::removeScene() {
    if (otherScenes.isEmpty()) return false;
    activeScene = std::min(activeScene, int(otherScenes.size()) - 1);
    static_cast<Scene &>(*this) = otherScenes.takeAt(activeScene);
    return true;
}
// Trimming the playback range never strands later drawing or motion data.
QImage VideoTrack::image(int frame) const {
    if (frame<0 || frame>=frames.size() || size.isEmpty() ||
        size.width()>MaxDimension || size.height()>MaxDimension) return {};
    // Retain the compressed bytes with each entry so its address cannot be reused.
    struct Picture { QByteArray jpeg; QImage image; };
    static thread_local QCache<quintptr,Picture> cache(96*1024);
    auto data=frames[frame];
    const auto key=quintptr(data.constData());
    if (auto *hit=cache.object(key); hit && hit->jpeg.size()==data.size() && hit->image.size()==size)
        return hit->image;
    QBuffer buffer(&data);
    buffer.open(QIODevice::ReadOnly);
    QImageReader decoder(&buffer,data.startsWith("\x89PNG")?"PNG":"JPEG");
    if (decoder.size()!=size) return {};
    auto image=decoder.read().convertToFormat(QImage::Format_ARGB32_Premultiplied);
    if (image.size()!=size) return {};
    image.setColorSpace(QColorSpace::SRgb);
    cache.insert(key,new Picture{data,image},int((image.sizeInBytes()+data.size())/1024)+1);
    return image;
}

int Scene::extent() const {
    int last = std::max(Frames,length);
    for (const auto &marker : markers) last=std::max(last,marker.end);
    // Keep planning points accessible beyond a shortened playback range.
    for (const auto &path:spacing.paths)
        if (path.last<MaxFrames) last=std::max(last,path.last+1);
    const auto include=[&](const auto &keys) {if (!keys.isEmpty()) last=std::max(last,keys.lastKey()+1);};
    const auto content=[&](const auto &part) {
        if (part.graphic()) last=std::max(last,part.reveal.start+std::max(1,part.reveal.duration));
        if (part.title) {
            include(part.title->trimStart.keys);
            include(part.title->trimEnd.keys);
        }
        if (part.vectorArt) for (const auto &shape:part.vectorArt->shapes) {
            include(shape.trimStart.keys);
            include(shape.trimEnd.keys);
            include(shape.corners.keys);
        }
        for (const auto &track:part.morph) include(track);
        for (const auto &track:part.motion.tracks) include(track.keys);
        for (const auto &effect:part.effects) {
            for (const auto &param:effect.params) include(param.keys);
            include(effect.colorKeys);
        }
        if (!part.instance.source.isEmpty()) {
            include(part.instance.time);
            last=std::max(last,part.instance.first()+1);
            if (part.instance.outFrame<MaxFrames) last=std::max(last,part.instance.outFrame);
        }
    };
    for (const auto &layer : layers) {
        content(layer);
        if (layer.clip) last=std::max(last,layer.clip->end);
        if (layer.skeleton) {
            for (const auto &bone : layer.skeleton->bones) {
                include(bone.rotation.keys);
                include(bone.translation);
            }
            for (const auto &chain : layer.skeleton->chains) include(chain.keys);
        }
        if (layer.mesh) for (const auto &track : layer.mesh->offsets) include(track);
        if (layer.video) last=std::max(last,int(layer.video->frames.size()));
        if (layer.playback) last=std::max({last,layer.playback->end,layer.playback->until});
        if (!layer.drawings.isEmpty()) last = std::max(last,layer.drawings.last().end);
        for (const auto &pose:layer.drawings) for (const auto &art:pose.artwork) {
            content(art);
            if (art.puppet) for (const auto &pin:art.puppet->pins) {
                include(pin.x.keys);
                include(pin.y.keys);
                include(pin.rotation.keys);
            }
        }
    }
    return last;
}
int Scene::cameraRow() const {
    for (int i=0; i<layers.size(); ++i) if (layers[i].camera) return i;
    return -1;
}

QTransform Document::cameraFrame(int frame) const {
    const int row = cameraRow();
    const auto origin=aperture().topLeft();
    const auto placement=QTransform::fromTranslate(origin.x(),origin.y());
    if (row<0) return placement;
    const auto &motion = layers[row].motion;
    // Overshooting easing can pass zero between valid zoom keys.
    if (motion.value(ScaleX,frame)>=1 && motion.value(ScaleY,frame)>=1) return motion.matrix(outputSize(),frame)*placement;
    auto limited = motion;
    for (int c : {ScaleX,ScaleY}) if (motion.value(c,frame)<1) limited.tracks[c] = {1,{}};
    return limited.matrix(outputSize(),frame)*placement;
}

const Symbol *Document::symbol(const QString &id) const {
    if (id.isEmpty()) return nullptr;
    for (const auto &source : symbols) if (source.id==id) return &source;
    return nullptr;
}
Document symbolDocument(const Symbol &source,const QVector<Symbol> &library) {
    Document doc;
    doc.symbols=library;
    static_cast<Scene &>(doc) = source.scene;
    static_cast<DrawingTools &>(doc)=source.tools;
    doc.size = source.size;
    doc.fps = source.fps;
    doc.name = source.scene.sceneName;
    return doc;
}
int symbolFrame(const Symbol &source, const Instance &instance, int frame, int hostFps) {
    const int length = source.scene.length;
    if (frame<instance.first() || frame>=instance.outFrame || length<1 || hostFps<1) return -1;
    const int pose=actionFrame(instance,frame);
    if (pose>=0) return std::min(pose,length-1);
    const int elapsed = frame-instance.origin();
    const int cursor = instance.offset + (instance.matchFrames ? elapsed : elapsed*source.fps/hostFps);
    switch (instance.mode) {
    case Playback::Once: return cursor<length ? cursor : -1;
    case Playback::Hold: return std::min(cursor,length-1);
    case Playback::Loop: return cursor%length;
    case Playback::PingPong:
        if (length==1) return 0;
        return length-1-std::abs(cursor%(2*length-2)-(length-1));
    case Playback::Freeze: return instance.offset;
    }
    return -1;
}
bool validReferences(const ReferenceBoards &refs) {
    if (refs.boards.isEmpty()) return refs.active==0 && refs.visible;
    if (refs.boards.size()>MaxReferenceBoards || refs.active<0 || refs.active>=refs.boards.size()) return false;
    auto validName=[](const QString &name) {
        return !name.isEmpty() && name.size()<=80 && name==name.trimmed();
    };
    auto normalized=[](QPointF p) {
        return p.x()>=0 && p.x()<=1 && p.y()>=0 && p.y()<=1;
    };
    int count=0;
    qint64 pixels=0;
    for (const auto &board:refs.boards) {
        if (!validName(board.name) || board.images.size()>MaxBoardImages) return false;
        for (const auto &image:board.images) {
            const auto &data=image.pixels;
            if (++count>MaxReferenceImages || !validName(image.name) || data.isNull() ||
                data.width()>MaxReferenceSide || data.height()>MaxReferenceSide ||
                !normalized(image.center) || !normalized(image.focus) ||
                !(image.size>=.08 && image.size<=1.5) || !(image.angle>=-180 && image.angle<=180) ||
                !(image.zoom>=1 && image.zoom<=12) || image.opacity<0 || image.opacity>100) return false;
            pixels+=qint64(data.width())*data.height();
            if (pixels>MaxReferencePixels) return false;
        }
    }
    return true;
}

bool Document::valid() const {
    if (!validReferences(references)) return false;
    if (!validFraming() || !validTools() || name.trimmed().isEmpty() || activeScene < 0 ||
        activeScene >= sceneCount() || sceneCount() > MaxScenes || symbols.size()+excludedSources.size()>MaxSymbols) return false;
    if (assetFolders.size()>MaxAssetFolders || audioAssets.size()>MaxAudioAssets) return false;
    QSet<QString> folders;
    for (const auto &folder : assetFolders) {
        if (folder.isEmpty() || folder!=folder.trimmed() || folder.size()>96 ||
            folders.contains(folder.toCaseFolded())) return false;
        folders.insert(folder.toCaseFolded());
    }
    const auto located=[&](const QString &folder) {return folder.isEmpty() || assetFolders.contains(folder);};
    QSet<QString> ids;
    for (const auto &asset : audioAssets) {
        if (asset.id.trimmed().isEmpty() || asset.id.size()>64 || ids.contains(asset.id) ||
            asset.name.trimmed().isEmpty() || !located(asset.folder) || !validPcm(asset.pcm,asset.channels)) return false;
        ids.insert(asset.id);
    }
    for (const auto &source : symbols) {
        if (source.id.trimmed().isEmpty() || source.id.size()>64 || ids.contains(source.id) ||
            !located(source.folder) || !source.tools.validTools() || !supports(source.size,source.fps) ||
            !source.scene.validScene(source.size) || (source.video && source.image)) return false;
        ids.insert(source.id);
    }
    // Every definition, even an unused asset, must be a DAG. A completed
    // node can be shared by arbitrarily many placements and scene roots.
    QSet<QString> active,done;
    auto checkLinks=[&](auto &&self,const Scene &scene)->bool {
        auto linked=[&](const Instance &instance) {
            if (instance.source.isEmpty()) return true;
            const auto *source=symbol(instance.source);
            if (!source || instance.offset>=source->scene.length || active.contains(source->id)) return false;
            if (done.contains(source->id)) return true;
            active.insert(source->id);
            if (!self(self,source->scene)) return false;
            active.remove(source->id);
            done.insert(source->id);
            return true;
        };
        for (const auto &layer : scene.layers) {
            if (!linked(layer.instance)) return false;
            for (const auto &d:layer.drawings)
                for (const auto &art:d.artwork)
                    if (!linked(art.instance)) return false;
        }
        return true;
    };
    for (const auto &source : symbols)
        if (!done.contains(source.id) && !checkLinks(checkLinks,source.scene)) return false;
    for (int i=0;i<sceneCount();++i) {
        const auto &scene=sceneAt(i);
        if (!scene.validScene(size) || !checkLinks(checkLinks,scene)) return false;
        for (const auto &row:scene.layers)
            if (row.video && !expanded() && row.video->size!=size) return false;
    }
    return true;
}

int groupEnd(const GroupPlayback &playback,int length) {
    const int stop=playback.until ? playback.until : length;
    return playback.mode==Playback::Once ? (playback.until ? std::min(stop,playback.end) : playback.end) : stop;
}

int layerFrame(const Scene &scene,int row,int frame,bool forwardOnly) {
    if (row<0 || row>=scene.layers.size() || frame<0) return -1;
    if (!scene.layers[row].stack.depth) return frame;
    std::array<int,MaxLayers> groups;
    int count=0;
    for (int i=stackParent(scene.layers,row);i>=0 && count<MaxLayers;i=stackParent(scene.layers,i))
        if (scene.layers[i].playback) groups[count++]=i;
    while (count) {
        const auto &p=*scene.layers[groups[--count]].playback;
        const int span=p.end-p.begin;
        if (span<1 || frame<p.begin || frame>=groupEnd(p,scene.length)) return -1;
        if (p.mode==Playback::Loop || span==1) frame=p.begin+(frame-p.begin)%span;
        else if (p.mode==Playback::PingPong) {
            const int phase=(frame-p.begin)%(2*span-2);
            if (forwardOnly && phase>=span) return -1;
            frame=p.end-1-std::abs(phase-(span-1));
        }
    }
    return frame;
}

QString frameEditWarning(const Scene &scene,int row,int frame) {
    const int local=layerFrame(scene,row,frame);
    if (local==frame) return {};
    if (local<0) return "Outside group playback. Select a source frame.";
    if (layerFrame(scene,row,local)!=local)
        return "The source is outside the enclosing cycle. Adjust group playback to edit it.";
    return QString("Group repeat. Edit frame %1 to change every cycle.").arg(local+1);
}

namespace {
template<class Items> bool validStack(const Items &items) {
    int maxDepth = 0;
    bool hasLayer = false;
    for (const auto &item : items) {
        const auto &s = item.stack;
        bool container=s.group;
        if constexpr (std::is_same_v<typename Items::value_type,Layer>) container|=!item.instance.source.isEmpty();
        if (s.depth < 0 || s.depth > maxDepth || s.blend < Blend::Normal ||
            s.blend >= Blend::Count || s.mask < Mask::Show || s.mask > Mask::Invert ||
            (!s.group && s.collapsed) || (!container && s.blend == Blend::PassThrough)) return false;
        hasLayer |= !s.group;
        maxDepth = s.depth + int(s.group);
    }
    return hasLayer;
}
}
int transformParent(const Scene &scene, int row) {
    if (row<0 || row>=scene.layers.size()) return -1;
    const int id=scene.layers[row].parentId;
    if (!id) return stackParent(scene.layers,row);
    if (id>0)
        for (int i=0;i<scene.layers.size();++i)
            if (scene.layers[i].id==id) return i;
    return -1;
}

QTransform parentSpace(const Document &scene, QSize size, int row, int frame) {
    const int parent=transformParent(scene,row);
    const auto &bind=scene.layers[row].parentOffset;
    return parent<0 ? bind : bind*worldTransform(scene,size,parent,frame);
}

bool validHierarchy(const Scene &scene) {
    if (scene.layers.size()>MaxLayers) return false;
    std::array<int,MaxLayers> links{};
    for (int i=0; i<scene.layers.size(); ++i) {
        const auto &layer=scene.layers[i];
        const auto &m=layer.parentOffset;
        if (layer.parentId < -1 || !m.isAffine() || m.m33()!=1 ||
            (layer.camera && (layer.parentId || !m.isIdentity()))) return false;
        for (const double x : {m.m11(),m.m12(),m.m21(),m.m22(),m.dx(),m.dy()})
            if (!(std::abs(x)<=1.e9)) return false;
        const int parent=links[i]=transformParent(scene,i);
        if ((layer.parentId>0 && parent<0) || (parent>=0 && scene.layers[parent].camera)) return false;
    }
    // Include implicit group edges. Grouping a parent with a descendant
    // must never make its world matrix depend on itself.
    for (int i=0; i<scene.layers.size(); ++i) {
        int hops=0;
        for (int j=i; j>=0; j=links[j])
            if (++hops>scene.layers.size()) return false;
    }
    return true;
}

bool validSpacing(const SpacingGuide &guide) {
    if (!guide.color.isValid() || guide.opacity<0 || guide.opacity>100 ||
        guide.paths.size()>MaxSpacingPaths) return false;
    auto bounded=[](QPointF p){return std::abs(p.x())<=1.e6 && std::abs(p.y())<=1.e6;};
    for (const auto &path:guide.paths) {
        if (path.first<0 || path.last<path.first || path.last>=MaxFrames ||
            path.line.size()<2 || path.line.size()>MaxSpacingVertices ||
            path.points.size()>MaxSpacingPoints || path.step<1 || path.step>MaxFrames ||
            path.ease<SpacingEase::Linear || path.ease>SpacingEase::Custom ||
            !path.curve.valid() || path.curve.overshoot || path.curve.tuned()) return false;
        double length=0;
        for (int i=0;i<path.line.size();++i) {
            if (!bounded(path.line[i])) return false;
            if (i) length+=QLineF(path.line[i-1],path.line[i]).length();
        }
        if (length<=.0001) return false;
        // Only frame order is fixed. A pose may travel backwards along the arc.
        int previous=path.first;
        for (const auto &point:path.points) {
            if (point.frame<previous || point.frame>path.last ||
                !(point.distance>=0 && point.distance<=1) || !bounded(point.offset) ||
                point.kind<SpacingKind::Key || point.kind>SpacingKind::Inbetween) return false;
            previous=point.frame;
        }
    }
    return true;
}

bool Scene::validScene(QSize size) const {
    if (!validSpacing(spacing) || !validMarkers(markers) || length < 1 || length > MaxFrames ||
        sceneName.trimmed().isEmpty() || audio.size() > 32 ||
        layers.isEmpty() ||
        layers.size()>MaxLayers || nextId<2 || nextId>1000000000 || !validStack(layers) || !validHierarchy(*this) || !validRigs(*this)) return false;
    for (const auto &clip : audio) {
        if (clip.name.trimmed().isEmpty() || !validPcm(clip.pcm,clip.channels) ||
            clip.start < 0 || clip.start > frameSample(MaxFrames,1) || clip.offset < 0 || clip.count < 1 ||
            qint64(clip.offset) + clip.count > clip.samples() ||
            !(clip.gainDb >= -60 && clip.gainDb <= 12) || clip.gainKeys.size()>MaxFrames) return false;
        for (auto it=clip.gainKeys.cbegin();it!=clip.gainKeys.cend();++it)
            if (it.key()<0 || it.key()>=clip.samples() || !(it.value()>=-96 && it.value()<=12)) return false;
    }
    auto validOpacity=[](double value) {return value>=0 && value<=1;};
    QSet<int> used;
    auto unique=[&](int id) {
        if (id<=0 || id>=nextId || used.contains(id)) return false;
        used.insert(id); return true;
    };
    bool camera = false, content = false;
    auto validSource=[](const Layer &l) {
        if (l.clip) {
            const auto &cut=*l.clip;
            if ((!l.title && !l.video) || cut.begin<0 || cut.end<=cut.begin || cut.end>MaxFrames ||
                cut.offset<0 || (l.title && cut.offset) ||
                (l.video && cut.offset>l.video->frames.size()-(cut.end-cut.begin))) return false;
        }
        if (!l.morph.isEmpty() && (!l.vectorArt || !validMorph(*l.vectorArt,l.morph))) return false;
        if (l.graphic()) {
            if (l.video || l.camera || l.transformOnly || !l.instance.source.isEmpty() || (l.title && l.vectorArt) ||
                l.reveal.start<0 || l.reveal.start>=MaxFrames || l.reveal.duration<0 ||
                l.reveal.duration>MaxFrames-l.reveal.start || (l.reveal.reverse && l.reveal.duration<2) ||
                (l.vectorArt && !l.vectorArt->shapes.isEmpty() && !validVector(*l.vectorArt)) || (l.title && !validTitle(*l.title))) return false;
        } else if (l.reveal!=Reveal{}) return false;
        if (l.instance.source.isEmpty()) {
            if (l.instance!=Instance{}) return false;
        } else if (l.instance.inFrame<0 || l.instance.outFrame>MaxFrames ||
                   l.instance.first()>=l.instance.outFrame || l.instance.start<0 || l.instance.offset<0 ||
                   l.instance.offset>=MaxFrames || l.instance.preroll<0 || l.instance.preroll>=MaxFrames ||
                   l.instance.mode<Playback::Once ||
                   l.instance.mode>Playback::Freeze || !validTime(l.instance)) return false;
        return true;
    };
    for (const auto &l:layers) {
        if (!l.effects.isEmpty() && (stackGuide(l) || !validEffects(l.effects))) return false;
        if (l.playback) {
            const auto &g=*l.playback;
            if (!l.stack.group || g.begin<0 || g.end<=g.begin || g.end>MaxFrames ||
                (g.until!=0 && (g.until<=g.begin || g.until>MaxFrames)) ||
                (g.mode!=Playback::Once && g.mode!=Playback::Loop && g.mode!=Playback::PingPong)) return false;
        }
        if (!validSource(l)) return false;
        if (l.video) {
            if (l.transformOnly || l.camera || !l.instance.source.isEmpty() || !Document::supports(l.video->size,1) ||
                l.video->offset.x()<0 || l.video->offset.y()<0 ||
                l.video->offset.x()>size.width()-l.video->size.width() ||
                l.video->offset.y()>size.height()-l.video->size.height() ||
                l.video->frames.isEmpty() || l.video->frames.size()>MaxVideoFrames) return false;
            for (const auto &frame : l.video->frames)
                if (frame.isEmpty() || frame.size()>MaxVideoBytes) return false;
        }
        if (l.referenceOnly && !l.video && l.instance.source.isEmpty()) return false;
        if (l.special() && (l.stack.group || !l.drawings.isEmpty() || l.alphaLocked)) return false;
        if (l.transformOnly) {
            const auto &opacity=l.motion.tracks[Opacity];
            if (l.camera || !l.instance.source.isEmpty() || l.opacity!=1 || l.stack.clipped ||
                l.stack.blend!=Blend::Normal || l.stack.mask!=Mask::Show ||
                !opacity.keys.isEmpty() || opacity.base!=100) return false;
        } else if (l.camera) {
            if (camera || !l.instance.source.isEmpty() || l.stack!=Stack{} || l.opacity!=1) return false;
            camera = true;
            const auto &opacity = l.motion.tracks[Opacity];
            if (!opacity.keys.isEmpty() || opacity.base!=100) return false;
            for (int c : {ScaleX,ScaleY}) {
                const auto &scale = l.motion.tracks[c];
                if (scale.base<1) return false;
                for (const auto &key : scale.keys) if (key.value<1) return false;
            }
        } else content |= !l.stack.group;
        if (!unique(l.id) || l.name.isEmpty() || !validOpacity(l.opacity) || !l.motion.valid() ||
            (l.stack.group && !l.drawings.isEmpty())) return false;
        int prev=0;
        for (const auto &d:l.drawings) {
            if (!unique(d.id) || d.begin<prev || d.begin>=d.end || d.end>MaxFrames ||
                d.artwork.isEmpty() || d.artwork.size()>MaxLayers || !validStack(d.artwork)) return false;
            for (const auto &child:d.artwork) {
                if (child.name.isEmpty() || !validOpacity(child.opacity) ||
                    child.pixels.size!=size || child.pixels.edge!=TileEdge ||
                    !child.motion.valid() || !validEffects(child.effects) ||
                    (child.special() && (child.stack.group || child.alphaLocked || child.puppet ||
                        !child.pixels.tiles.isEmpty() || !validSource(artworkLayer(child)))) ||
                    (!child.special() && (child.instance!=Instance{} || !child.morph.isEmpty() || child.reveal!=Reveal{})) ||
                    (child.puppet && (child.stack.group || !validPuppet(*child.puppet,size))) ||
                    (child.stack.group && !child.pixels.tiles.isEmpty())) return false;
            }
            prev=d.end;
        }
    }
    return content;
}
QVector<TimelineHit> evaluate(const Document &doc,int frame) {
    QVector<TimelineHit> hits;
    for (int i = 0; i < doc.layers.size(); ++i) {
        const auto &l = doc.layers[i];
        if (stackVisible(doc.layers, i))
            if (const int local=layerFrame(doc,i,frame);local>=0)
                if (const auto *d=l.at(local)) hits.append({l.id,d->id,local-d->begin});
    }
    return hits;
}
void Document::render(QPainter &p,int frame,bool includeReferences) const {
    if (cameraRow()>=0 || expanded())
        compositeTimeline(p,*this,frame,cameraFrame(frame).inverted(),includeReferences,{},true);
    else renderStage(p,frame,includeReferences);
}
void Document::renderStage(QPainter &p,int frame,bool includeReferences) const {
    if (needsTimeline(layers,frame)) {
        compositeTimeline(p, *this, frame,{},includeReferences);
        return;
    }
    // The layer list is topmost first. The document has no dependency on the viewport.
    if (background.isValid()) p.fillRect(QRect({},size),background);
    for (auto it=layers.crbegin(); it!=layers.crend(); ++it) {
        if (!it->visible) continue;
        if (const auto *d=it->at(frame)) d->composite(p,it->opacity);
    }
}
QImage Document::stageImage(int frame,bool includeReferences) const {
    if (cameraRow()<0 && !expanded()) return image(frame,includeReferences);
    QImage img(size,QImage::Format_ARGB32_Premultiplied);
    img.setColorSpace(QColorSpace::SRgb);
    img.fill(Qt::transparent);
    QPainter p(&img); renderStage(p,frame,includeReferences); p.end();
    return img;
}
QImage Document::imageAtSize(int frame,QSize output,bool includeReferences) const {
    if (output==outputSize()) return image(frame,includeReferences);
    if (!supports(output,fps) || !validFraming()) return {};
    if (std::none_of(layers.cbegin(),layers.cend(),[](const Layer &row){return row.graphic() || row.mesh || !row.effects.isEmpty();}) &&
        std::none_of(symbols.cbegin(),symbols.cend(),[](const Symbol &symbol){
            return std::any_of(symbol.scene.layers.cbegin(),symbol.scene.layers.cend(),[](const Layer &row){return row.graphic() || row.mesh || !row.effects.isEmpty();});
        })) return image(frame,includeReferences).scaled(output,Qt::IgnoreAspectRatio,nearestRasterExport?Qt::FastTransformation:Qt::SmoothTransformation);
    QImage img(output,QImage::Format_ARGB32_Premultiplied);
    if (img.isNull()) return {};
    img.fill(Qt::transparent);
    img.setColorSpace(QColorSpace::SRgb);
    QPainter p(&img);
    const auto view=cameraFrame(frame).inverted()*QTransform::fromScale(
        double(output.width())/outputSize().width(),double(output.height())/outputSize().height());
    compositeTimeline(p,*this,frame,view,includeReferences,output,true);
    p.end();
    return img;
}
QImage Document::image(int frame,bool includeReferences) const {
    if (!validFraming()) return {};
    QImage img(outputSize(),QImage::Format_ARGB32_Premultiplied);
    img.setColorSpace(QColorSpace::SRgb);
    img.fill(Qt::transparent);
    QPainter p(&img); render(p,frame,includeReferences); p.end();
    return img;
}
Document Document::create(bool demo, QSize size, int fps, QString name, int length) {
    Document doc;
    doc.size=size;
    doc.fps=fps;
    doc.length=demo ? Frames : length;
    if (!supports(size,fps) || doc.length<1 || doc.length>MaxFrames) return doc;
    doc.name=name.trimmed();
    if (doc.name.isEmpty()) doc.name=demo?"Campus flight":"Untitled";
    doc.layers.append(Layer{doc.nextId++,"Ink",true,false,{doc.blankDrawing(0,doc.length)}});
    if (!demo) return doc;
    Layer flight{doc.nextId++,"Paper plane",true,true,{}};
    // Individual cel exposures in the timing fixture. Frames 1–6 intentionally have no plane.
    const int starts[]={6,10,12,14,16,18,22,24,26,36};
    for (int i=0;i<9;++i) {
        const double t=i/8.0;
        QImage frame(size,QImage::Format_ARGB32_Premultiplied);
        frame.fill(Qt::transparent);
        QPainter p(&frame);
        p.scale(double(size.width())/Width,double(size.height())/Height);
        p.setRenderHint(QPainter::Antialiasing);
        auto position=[](double u){return QPointF(180+1510*u,685-400*u-180*std::sin(5*u));};
        p.setPen(QPen(QColor(44,33,59,90),9,Qt::SolidLine,Qt::RoundCap));
        for (int k=1;k<=12;++k) {
            double a=t-k*0.024;
            if (a<0) break;
            p.drawLine(position(a),position(a-0.011));
        }
        p.setPen(QPen(QColor(255,253,236,215),5,Qt::SolidLine,Qt::RoundCap));
        for (int k=1;k<=12;++k) {
            double a=t-k*0.024;
            if (a<0) break;
            p.drawLine(position(a),position(a-0.011));
        }
        p.translate(position(t));
        p.rotate(-10-22*std::cos(5*t));
        p.setPen(QPen(QColor("#383148"),4,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));
        p.setBrush(QColor("#FFF7DE"));
        p.drawPolygon(QPolygonF{{-108,-94},{157,-16},{-51,-9}});
        p.setBrush(QColor("#CB9C9C"));
        p.drawPolygon(QPolygonF{{-51,-9},{157,-16},{-28,77}});
        p.setBrush(QColor("#FFE5A4"));
        p.drawPolygon(QPolygonF{{-28,77},{157,-16},{8,10}});
        p.setBrush(QColor("#FFFDF4"));
        p.drawPolygon(QPolygonF{{-135,34},{157,-16},{52,62}});
        p.end();
        Drawing cel=doc.blankDrawing(starts[i],starts[i+1]);
        cel.artwork.first().name=flight.name;
        cel.artwork.first().pixels.importImage(frame);
        auto &tiles=cel.artwork.first().pixels.tiles;
        for(auto it=tiles.begin();it!=tiles.end();) {
            const QImage &im=it.value();
            const auto *bits=reinterpret_cast<const QRgb *>(im.constBits());
            if(std::none_of(bits,bits+im.width()*im.height(),[](QRgb c){return qAlpha(c)!=0;}))
                it=tiles.erase(it);
            else ++it;
        }
        flight.drawings.append(cel);
    }
    doc.layers.append(flight);
    QImage sheet(":/assets/campus-sheet.png");
    if (!sheet.isNull()) {
        Drawing bg=doc.blankDrawing(0,Frames);
        bg.artwork.first().name="Campus";
        bg.artwork.first().pixels.importImage(sheet.copy(2,472,832,466).scaled(size,Qt::IgnoreAspectRatio,Qt::SmoothTransformation));
        doc.layers.append(Layer{doc.nextId++,"Campus",true,true,{bg}});
    }
    return doc;
}
} // namespace cel
