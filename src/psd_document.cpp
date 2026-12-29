#include "psd_document.h"
#include "store.h"
#include "rig.h"
#include "puppet_render.h"
#include "composite.h"
#include "psd_animation.h"
#include <QFile>
#include <QUuid>
#include <QImageReader>
#include <QBuffer>
#include <QGuiApplication>
#include <QFontMetricsF>
#include <numbers>
#include <cmath>
#include <QCryptographicHash>
#include <QDir>
#include <QTemporaryDir>
#include <QtEndian>
#include <zlib.h>
#include <QPainter>
#include <QSaveFile>

namespace cel {
std::optional<PsdFile> readPsd(const QString &path,QString &error) {
    QFile input(path);
    if (!input.open(QIODevice::ReadOnly)) { error=input.errorString(); return {}; }
    if (input.size()>MaxPsdBytes) { error="PSD files must be 256 MiB or smaller."; return {}; }
    auto bytes=input.read(MaxPsdBytes+1);
    if (input.error()!=QFile::NoError) { error=input.errorString(); return {}; }
    return decodePsd(bytes,error);
}

bool writePsd(const QString &path,const PsdFile &file,QString &error) {
    const auto bytes=encodePsd(file,error);
    if (bytes.isEmpty()) return false;
    QSaveFile output(path);
    if (!output.open(QIODevice::WriteOnly) || output.write(bytes)!=bytes.size() || !output.commit()) {
        error=output.errorString();
        return false;
    }
    return true;
}

namespace {
// Store a fresh manifest and its referenced objects only, never the user's
// project directory or revision history. No filenames come from the input.
// The budget includes all uncompressed bytes (PNG and JPEG stay encoded).
const QStringList sourceKinds={"json","png","jpg","pcm"};
constexpr int MaxSourceEntries=32768;
QByteArray sourceDigest(QByteArrayView bytes) {
    return QCryptographicHash::hash(bytes,QCryptographicHash::Sha256);
}
bool archiveSource(const Document &doc,QByteArray &data,QString &error) {
    QTemporaryDir temp;
    if (!temp.isValid()) {error=temp.errorString();return false;}
    Project project{doc,{},0};
    if (!save(temp.path(),project,error)) return false;
    const QDir entries(temp.filePath("objects"));
    auto files=entries.entryInfoList(QDir::Files,QDir::Name);
    files.prepend(QFileInfo(temp.filePath("manifest.json")));
    if (files.size()>MaxSourceEntries) {error="Too many objects to embed. Use a rendered PSD.";return false;}
    data=PsdSourceMagic;
    for (const auto &info:files) {
        const int type=sourceKinds.indexOf(info.suffix());
        QFile file(info.filePath());
        if (type<0 || !file.open(QIODevice::ReadOnly)) {error="Could not read the source project.";return false;}
        if (!file.size() || file.size()+data.size()+5+32>MaxPsdBytes) {
            error="The source project is too large to embed. Choose a rendered PSD.";
            return false;
        }
        data.append(char(type));
        const auto length=qToBigEndian<quint32>(file.size());
        data.append(reinterpret_cast<const char *>(&length),4);
        const auto offset=data.size();
        data.resize(offset+file.size());
        if (file.read(data.data()+offset,file.size())!=file.size()) {error=file.errorString();return false;}
    }
    data.append(sourceDigest(data));
    return true;
}
}

std::optional<Document> restorePsdSource(const PsdFile &file,QString &error) {
    error="The embedded project is damaged or unsupported. You can still import the PSD layers.";
    QByteArrayView bytes(file.source),magic(PsdSourceMagic);
    if (bytes.size()>MaxPsdBytes || !bytes.startsWith(magic) || bytes.size()<magic.size()+37 ||
        bytes.last(32)!=sourceDigest(bytes.chopped(32))) return {};
    bytes=bytes.chopped(32).sliced(magic.size());
    QTemporaryDir temp;
    if (!temp.isValid() || !QDir(temp.path()).mkdir("objects")) {
        error="Could not create temporary storage for the embedded project.";
        return {};
    }
    int count=0;
    while (!bytes.isEmpty()) {
        if (bytes.size()<5 || ++count>MaxSourceEntries) return {};
        const int type=uchar(bytes.front());
        const auto length=qFromBigEndian<quint32>(bytes.data()+1);
        bytes=bytes.sliced(5);
        if (type>=sourceKinds.size() || (type==0)!=(count==1) || !length || length>bytes.size()) return {};
        const auto payload=bytes.first(length);
        const auto name=type==0?QString("manifest.json"):
            "objects/"+QString::fromLatin1(sourceDigest(payload).toHex())+"."+sourceKinds[type];
        QFile output(temp.filePath(name));
        if (!output.open(QIODevice::WriteOnly|QIODevice::NewOnly) ||
            output.write(payload.data(),payload.size())!=payload.size() || !output.flush()) return {};
        bytes=bytes.sliced(length);
    }
    auto restored=load(temp.path(),error);
    if (!restored) return {};
    if (restored->doc.outputSize()!=file.size || !restored->doc.valid()) {
        error="The embedded project's output size does not match this PSD.";
        return {};
    }
    error.clear();
    return std::move(restored->doc);
}

PsdFile mergedPsd(const QImage &image,const QString &name) {
    PsdFile file;
    file.size=image.size();
    file.composite=image;
    file.layers.append(PsdLayer{name,image,{}});
    return file;
}

PsdFile selectedPsdLayers(const PsdFile &file,const QVector<int> &selectedRows) {
    PsdFile result;
    result.size=file.size;
    result.warnings=file.warnings;
    result.timeline=file.timeline; result.duration=file.duration; result.rate=file.rate;
    QVector<bool> keep(file.layers.size(),false);
    for (int row:selectedRows) {
        if (row<0 || row>=file.layers.size()) {
            result.layersError="Invalid PSD layer selection.";
            return result;
        }
        for (int i=row;i>=0 && !keep[i];i=stackParent(file.layers,i)) keep[i]=true;
    }
    bool detached=false,hasPixels=false;
    for (int i=0;i<file.layers.size();++i) {
        if (!keep[i]) continue;
        auto layer=file.layers[i];
        hasPixels|=!layer.stack.group;
        // A clipped row must never inherit alpha from the next selected
        // sibling, or from an unrelated layer already in the destination.
        if (layer.stack.clipped) {
            int base=nextPaint(file.layers,i);
            while (base>=0 && file.layers[base].stack.clipped) base=nextPaint(file.layers,base);
            if (base<0 || !keep[base]) {
                layer.stack.clipped=false;
                detached=true;
            }
        }
        result.layers.append(std::move(layer));
    }
    if (!hasPixels) {
        result.layers.clear();
        result.layersError="Select at least one pixel layer.";
    } else if (detached) {
        result.warnings.prepend("Clipping is removed where the original base layer is unchecked or missing.");
    }
    return result;
}

namespace {
QRect inkBounds(const QImage &image) {
    int left=image.width(),right=-1,top=image.height(),bottom=-1;
    for (int y=0;y<image.height();++y) {
        const auto *line=reinterpret_cast<const QRgb *>(image.constScanLine(y));
        int x=0;
        while (x<image.width() && !qAlpha(line[x])) ++x;
        if (x==image.width()) continue;
        left=std::min(left,x);
        top=std::min(top,y);
        bottom=y;
        x=image.width()-1;
        while (x>right && !qAlpha(line[x])) --x;
        right=std::max(right,x);
    }
    return {QPoint(left,top),QPoint(right,bottom)};
}

void neutralize(Layer &row,int local) {
    for (auto &effect:row.effects)
        if (effect.type==Fx::Noise && int(effect.value(0,std::max(0,local)))==Opacity)
            effect.enabled=false;
    row.opacity=1;
    row.motion.tracks[Opacity]={100,{}};
    row.visible=true;
    row.stack.blend=Blend::Normal;
    row.stack.mask=Mask::Show;
    row.stack.clipped=false;
}

// Keep the original hierarchy, rig, local clocks and camera while isolating
// the pixels. The PSD layer or folder will reapply its own compositing state.
QImage isolate(Document doc,int frame,int first,int end,bool chain) {
    doc.background=QColor();
    for (int i=0;i<doc.layers.size();++i)
        if (i<first || i>=end) doc.layers[i].visible=false;
    for (int p=stackParent(doc.layers,first);p>=0;p=stackParent(doc.layers,p))
        neutralize(doc.layers[p],layerFrame(doc,p,frame));
    if (!chain) neutralize(doc.layers[first],layerFrame(doc,first,frame));
    return doc.image(frame);
}

bool spatialEffects(const Layer &row) {
    return std::any_of(row.effects.cbegin(),row.effects.cend(),
                       [](const Effect &e){return e.enabled && spatialEffect(e.type);});
}

template<class Item> PsdLayer metadata(const Item &item) {
    return {item.name,{},{},item.stack,item.opacity,item.visible,item.locked,item.alphaLocked};
}

struct Capture {
    PsdFile file;
    qint64 pixels=0;
    bool append(PsdLayer row,const QImage &image={}) {
        if (!image.isNull()) {
            const auto rect=inkBounds(image);
            if (!rect.isEmpty()) {
                pixels+=qint64(rect.width())*rect.height();
                row.image=rect==image.rect()?image:image.copy(rect);
                row.offset=rect.topLeft();
            }
        }
        if (pixels>MaxPsdPixels || file.layers.size()>=MaxPsdLayers) {
            file.layers.clear();
            file.layersError="The layered frame exceeds 64 Mi pixels or 256 layers. Export the merged image instead.";
            return false;
        }
        // Preview the same quantized opacity that the 8-bit file will carry.
        row.opacity=qRound(row.opacity*255)/255.;
        file.layers.append(std::move(row));
        return true;
    }
};

bool simpleArtwork(const Drawing &drawing) {
    // Only expand an inner stack when the PSD can represent it as an isolated
    // folder. Cel's hide/invert masks need the original compositing pass.
    return std::none_of(drawing.artwork.cbegin(),drawing.artwork.cend(),
                        [](const Artwork &art){return art.stack.mask!=Mask::Show || (art.stack.group && art.animated());});
}
}

// PSD already compresses individual scanlines. Stream stored ZIP entries to
// the atomic destination, retaining only the small central directory.
bool writePsdAnimation(const Document &doc,int first,int last,PsdOutput mode,const QString &path,
                       QString &error,const std::function<bool(int)> &progress) {
    error.clear();
    const bool embed=mode==PsdOutput::EditableFrames || mode==PsdOutput::EditableVideo;
    if (embed) mode=mode==PsdOutput::EditableFrames ? PsdOutput::Frames : PsdOutput::Video;
    const bool zip=mode==PsdOutput::LayeredZip;
    if (first<0 || last<first || last>=doc.length || last-first>=(zip?65534:MaxPsdLayers)) {
        error=zip?"Choose up to 65,534 frames.":"Choose up to 256 frames or use the layered ZIP sequence.";
        return false;
    }
    QSaveFile output(path);
    if (zip && !output.open(QIODevice::WriteOnly)) {error=output.errorString();return false;}
    auto word=[](quint16 n){n=qToLittleEndian(n);return QByteArray(reinterpret_cast<const char *>(&n),2);};
    auto num=[](quint32 n){n=qToLittleEndian(n);return QByteArray(reinterpret_cast<const char *>(&n),4);};
    auto put=[&](const QByteArray &bytes){
        if (output.pos()+bytes.size()>0xffffffffll) {error="ZIP exceeds 4 GiB. Export smaller ranges.";return false;}
        if (output.write(bytes)!=bytes.size()) {error=output.errorString();return false;}
        return true;
    };
    QByteArray directory;
    Capture capture;
    auto &file=capture.file;
    file.rate=doc.fps;
    file.size=doc.outputSize();
    file.duration=double(last-first+1)/doc.fps;
    for (int i=first;i<=last;++i) {
        if (progress && !progress(i-first)) return false;
        const auto label=QString("%1").arg(i+1,6,10,QChar('0'));
        if (zip) {
            const auto frame=psdFrame(doc,i);
            if (frame.layers.isEmpty()) {error=frame.layersError;return false;}
            const auto bytes=encodePsd(frame,error);
            if (bytes.isEmpty()) return false;
            const auto name="frame-"+label.toLatin1()+".psd";
            const auto checksum=crc32(0,reinterpret_cast<const Bytef *>(bytes.constData()),bytes.size());
            const auto common=word(20)+word(0)+word(0)+word(0)+word(33)+num(checksum)+num(bytes.size())+
                              num(bytes.size())+word(name.size())+word(0);
            directory+=num(0x02014b50)+word(20)+common+QByteArray(10,0)+num(output.pos())+name;
            if (!put(num(0x04034b50)+common+name) || !put(bytes)) return false;
        } else {
            const auto image=doc.image(i);
            if (image.isNull()) {error="Could not render frame "+label;return false;}
            if (i==first) file.composite=image;
            PsdLayer layer{"Pluto frame "+label,{},{}};
            layer.exposure=i-first;
            layer.visible=mode==PsdOutput::Video || i==first;
            if (mode==PsdOutput::Frames) file.timeline.append({i-first+1,1./doc.fps});
            if (!capture.append(layer,image)) {error="Animation exceeds the PSD pixel budget. Use layered ZIP.";return false;}
        }
    }
    if (progress && !progress(last-first+1)) return false;
    if (embed && !archiveSource(doc,file.source,error)) return false;
    if (!zip) return writePsd(path,file,error);
    const auto pos=output.pos();
    if (!put(directory) || !put(num(0x06054b50)+num(0)+word(last-first+1)+word(last-first+1)+
                                num(directory.size())+num(pos)+word(0))) return false;
    if (!output.commit()) {error=output.errorString();return false;}
    return true;
}

PsdFile psdFrame(const Document &doc,int frame) {
    Capture capture;
    auto &file=capture.file;
    if (frame<0 || frame>=doc.length) { file.layersError="Frame is outside the scene."; return file; }
    file.size=doc.outputSize();
    file.composite=doc.image(frame);
    const auto &rows=doc.layers;
    if (doc.cameraRow()>=0 || doc.expanded()) file.warnings<<"The camera view is baked into the layer pixels.";
    for (int i=0;i<rows.size();) {
        const auto &row=rows[i];
        if (stackGuide(row) || row.referenceOnly) {
            if (row.referenceOnly) file.warnings<<row.name+" is reference-only and was omitted.";
            ++i;
            continue;
        }
        // An inverted or invisible clipping base has no Photoshop equivalent.
        // Bake just that chain, preserving unrelated siblings and folders.
        int base=i;
        while (base>=0 && rows[base].stack.clipped) base=nextPaint(rows,base);
        if (base>=0 && rows[base].stack.mask!=Mask::Show) {
            const int end=stackEnd(rows,base);
            PsdLayer flat{rows[base].name+" · Masked",{},{},Stack{row.stack.depth}};
            if (base!=i && nextPaint(rows,i)==base && row.stack.blend!=Blend::PassThrough)
                flat.stack.blend=row.stack.blend;
            else if (base!=i)
                file.warnings<<"Blends inside a combined mask may look different over other artwork.";
            file.warnings<<rows[base].name+" and its clipped layers were combined into one pixel layer.";
            if (!capture.append(flat,isolate(doc,frame,i,end,true))) return file;
            i=end;
            continue;
        }
        auto layer=metadata(row);
        const int local=layerFrame(doc,i,frame);
        if (local>=0) {
            const auto motion=modifiedMotion(row.motion,row.effects,local,doc.fps);
            layer.opacity*=motion.value(Opacity,local)/100.;
        }
        if (layer.stack.clipped && (base<0 || rows[base].referenceOnly)) {
            layer.visible=false;
            layer.stack.clipped=false;
            file.warnings<<row.name+" was hidden because its clipping base is missing.";
        }
        if (row.stack.group && !spatialEffects(row)) {
            if (!capture.append(layer)) return file;
            ++i;
            continue;
        }
        const auto *drawing=local<0?nullptr:row.at(local);
        const bool rigged=rigOwner(doc,i)>=0 && row.binding.mode!=BindMode::Off;
        // A whole-pixel camera crop can retain each artwork sublayer independently.
        const auto view=worldTransform(doc,doc.size,i,frame)*doc.cameraFrame(frame).inverted();
        const bool native=drawing && !rigged && !row.mesh && !spatialEffects(row) &&
            (view.isIdentity() || (doc.expanded() && view.type()<=QTransform::TxTranslate &&
             view.dx()==qRound(view.dx()) && view.dy()==qRound(view.dy())));
        if (native && simpleArtwork(*drawing)) {
            const auto &art=drawing->artwork.first();
            const bool folder=drawing->artwork.size()>1 || art.stack!=Stack{} || !art.visible ||
                              art.opacity!=1 || art.locked;
            if (folder) {
                layer.stack.group=true;
                layer.alphaLocked=false;
                if (!capture.append(layer)) return file;
            }
            for (const auto &child:drawing->artwork) {
                auto item=folder?metadata(child):layer;
                if (folder) item.stack.depth+=layer.stack.depth+1;
                item.alphaLocked|=child.alphaLocked || (row.alphaLocked && !item.stack.group);
                QImage image;
                if (child.special() || !child.pixels.tiles.isEmpty()) {
                    image=QImage(file.size,QImage::Format_ARGB32_Premultiplied);
                    image.fill(Qt::transparent);
                    QPainter p(&image);
                    p.setTransform(view);
                    artworkPixels(child,local,doc.fps,&doc).composite(p);
                    if (child.special()) file.warnings<<item.name+" — Editable artwork rendered to pixels.";
                    if (child.puppet) file.warnings<<item.name+" — Puppet Warp rendered to pixels.";
                }
                if (!capture.append(item,image)) return file;
            }
            ++i;
            continue;
        }
        QStringList baked;
        if (row.title) baked<<QString("text (%1)").arg(row.title->family);
        if (row.vectorArt) baked<<"vector paths";
        if (row.video) baked<<"video";
        if (!row.instance.source.isEmpty()) baked<<"symbol";
        if (row.mesh || rigged) baked<<"rig";
        if (row.stack.group) baked<<"folder contents";
        if (drawing && drawing->artwork.size()>1) baked<<"drawing sublayers";
        if (spatialEffects(row)) baked<<"effects";
        if (!baked.isEmpty()) file.warnings<<row.name+" — "+baked.join(", ")+" rendered to pixels.";
        const int end=stackEnd(rows,i);
        layer.stack.group=layer.stack.collapsed=false;
        if (layer.stack.blend==Blend::PassThrough) layer.stack.blend=Blend::Normal;
        if (!capture.append(layer,isolate(doc,frame,i,end,false))) return file;
        i=end;
    }
    if (doc.background.isValid() && doc.background.alpha()) {
        QImage bg(doc.outputSize(),QImage::Format_ARGB32_Premultiplied);
        bg.fill(doc.background);
        if (!capture.append({"Background",{},{},{},1,true,true},bg)) return file;
    }
    if (std::none_of(file.layers.cbegin(),file.layers.cend(),[](const PsdLayer &r){return !r.stack.group;}))
        capture.append(PsdLayer{"Empty frame",{},{}});
    if (file.layers.size()>MaxLayers)
        file.warnings<<QString("This file exceeds Pluto’s %1-row limit for reimporting editable layers.").arg(MaxLayers);
    return file;
}

QTransform psdPlacement(QSize source,QSize canvas,bool fit) {
    const double scale=fit?std::min(double(canvas.width())/source.width(),
                                    double(canvas.height())/source.height()):1.;
    QPointF origin((canvas.width()-source.width()*scale)/2.,(canvas.height()-source.height()*scale)/2.);
    if (scale==1.) origin=origin.toPoint();
    return QTransform(scale,0,0,scale,origin.x(),origin.y());
}

namespace {
// Rasterize directly into the intersecting tiles. Never allocate a canvas for
// every PSD layer, including for sparse strokes and negative layer offsets.
bool placePixels(Surface &surface,const PsdLayer &row,QSize source,bool fit,qint64 &budget) {
    if (row.image.isNull()) return true;
    const auto placement=psdPlacement(source,surface.size,fit);
    const auto target=placement.mapRect(QRectF(QPointF(),source));
    const auto image=placement.mapRect(QRectF(row.offset,row.image.size()));
    const auto bounds=target.intersected(image).toAlignedRect();
    for (int k=0;k<surface.tileCount();++k) {
        const auto rect=surface.tileRect(k);
        if (!rect.intersects(bounds)) continue;
        QImage tile(rect.size(),QImage::Format_ARGB32_Premultiplied);
        tile.fill(Qt::transparent);
        QPainter p(&tile);
        p.translate(-rect.topLeft());
        p.setClipRect(target);
        p.setRenderHint(QPainter::SmoothPixmapTransform,placement.m11()!=1.);
        p.drawImage(image,row.image);
        p.end();
        if (inkBounds(tile).isEmpty()) continue;
        budget-=rect.width()*rect.height();
        if (budget<0) return false;
        surface.tiles.insert(k,std::move(tile));
    }
    return true;
}
Title placeTitle(Title t,const QTransform &placement) {
    t.box=placement.mapRect(t.box);
    t.size*=placement.m11();
    t.width*=placement.m11();
    t.letterSpacing*=placement.m11();
    return t;
}

bool placeStyles(Drawing &drawing,const PsdLayer &layer,const QTransform &placement,QSize size) {
    if (layer.spans.isEmpty() || !qobject_cast<QGuiApplication *>(QCoreApplication::instance())) return false;
    QVector<Artwork> parts;
    double x=placement.map(QPointF(layer.offset)).x(),baseline=0;
    for (const auto &run:layer.spans) baseline=std::max(baseline,run.size*placement.m11());
    int i=0,previous=0;
    for (const auto &run:layer.spans) {
        const int line=layer.spanLines.value(i++);
        if (line!=previous) x=placement.map(QPointF(layer.offset)).x();
        previous=line;
        auto title=placeTitle(run,placement);
        const int pixels=std::clamp(qRound(title.size),12,256);
        const double scale=title.size/pixels;
        QFont font(title.family);
        font.setPixelSize(pixels);
        font.setBold(title.bold);font.setItalic(title.italic);
        font.setLetterSpacing(QFont::AbsoluteSpacing,title.letterSpacing/scale);
        const auto advance=QFontMetricsF(font).horizontalAdvance(title.text)*scale;
        title.box.moveTopLeft({x,title.box.top()+baseline-title.size+line*baseline*1.2});
        title.box.setWidth(advance+title.size);
        if (!validTitle(title)) return false;
        x+=advance;
        Artwork part;
        part.name=title.text.trimmed().left(64);
        part.pixels.size=size;
        part.title=std::move(title);
        parts.append(std::move(part));
    }
    drawing.artwork=std::move(parts);
    return true;
}

// Photoshop warps and Pluto's stage-space grid use different coordinates.
// Sample the bend into an ordinary editable Warp effect.
void warpText(Layer &row,const PsdLayer &layer,const QTransform &placement,QSize size) {
    if (layer.textWarp.isEmpty() || !layer.bend) return;
    const auto rect=placement.mapRect(QRectF(layer.offset,layer.image.size()));
    if (rect.isEmpty()) return;
    auto warp=makeEffect(Fx::Warp);
    for (int i=0;i<16;++i) {
        const auto x=std::clamp((size.width()*(i%4)/3.-rect.left())/rect.width(),0.,1.);
        const double y=size.height()*(i/4)/3.;
        double shape=-4*x*(1-x);
        if (layer.textWarp=="warpWave" || layer.textWarp=="warpFlag")
            shape=std::sin(2*std::numbers::pi*x);
        if (layer.textWarp=="warpBulge")
            shape*=std::clamp(2*(rect.center().y()-y)/rect.height(),-1.,1.);
        warp.params[2*i+1].base=std::clamp(shape*layer.bend*.5*rect.height()/size.height(),-200.,200.);
    }
    row.effects.append(warp);
}

void placeGraphics(Layer &row,const PsdLayer &source,const QTransform &placement) {
    if (source.title) {
        auto t=placeTitle(*source.title,placement);
        if (validTitle(t)) row.title=std::move(t);
    } else if (source.vectorArt) {
        auto art=*source.vectorArt;
        for (auto &shape:art.shapes) {
            shape.path=placement.map(shape.path);
            shape.width*=placement.m11();
            for (auto *g:{&shape.gradient,&shape.strokeGradient}) if (*g) {
                (*g)->start=placement.map((*g)->start);
                (*g)->end=placement.map((*g)->end);
            }
        }
        if (validVector(art)) row.vectorArt=std::move(art);
    }
}

// Preserve a masked source within the drawing so a mask cannot clip the
// neighboring PSD rows. Both alpha pixels and paths remain editable.
bool placeMasked(Drawing &drawing,const PsdLayer &src,QSize source,bool fit,qint64 &budget) {
    const auto size=drawing.artwork.first().pixels.size;
    const auto placement=psdPlacement(source,size,fit);
    const bool vector=src.vectorMask.has_value();
    const bool pixel=!src.mask.isNull() && !src.unmasked.isNull();
    if (!vector && !pixel) return false;
    auto &paint=drawing.artwork.first();
    Layer converted{1,src.name,true,false,{}};
    placeGraphics(converted,src,placement);
    if (converted.graphic()) setGraphic(paint,converted);
    else {
        PsdLayer original=src;
        if (!src.unmasked.isNull()) original.image=src.unmasked;
        if (!placePixels(paint.pixels,original,source,fit,budget)) return false;
    }
    paint.stack.clipped=true;
    if (vector) {
        VectorShape shape;
        shape.path=placement.map(*src.vectorMask);
        shape.fill=Qt::white;
        shape.width=0;
        Artwork mask;
        mask.name="Vector mask";
        mask.vectorArt=VectorArt{{shape}};
        if (!validVector(*mask.vectorArt)) return false;
        mask.pixels.size=size;
        mask.stack.mask=Mask::Hide;
        drawing.artwork.append(std::move(mask));
    }
    if (pixel) {
        if (vector) {
            for (auto &item:drawing.artwork) item.stack.depth++;
            Artwork group;
            group.name="Vector clip";group.stack.group=true;
            group.stack.clipped=true;group.pixels.size=size;
            drawing.artwork.prepend(group);
        }
        Artwork mask;
        mask.name="Pixel mask";mask.pixels.size=size;
        mask.stack.mask=Mask::Hide;
        PsdLayer channel{mask.name,src.mask,src.offset};
        if (!placePixels(mask.pixels,channel,source,fit,budget)) return false;
        drawing.artwork.append(std::move(mask));
    }
    return true;
}

std::optional<Document> embeddedSource(const PsdLayer &src,const QString &name) {
    if (src.embedded.startsWith("8BPS")) {
        QString error;
        const bool large=src.embedded.size()>=6 && src.embedded[5]==2;
        auto file=large?decodeEmbeddedPsb(src.embedded):decodePsd(src.embedded,error);
        if (!file) return {};
        // One level of original PSD layers. Do not recurse through nested
        // placed documents or activate any archived Pluto project.
        for (auto &item:file->layers) {
            item.smart=false;
            item.embedded.clear();
            item.filters.clear();
        }
        return psdDocument(*file,file->layers.isEmpty(),name,error,nullptr,0,false,{},true);
    }
    QBuffer bytes;
    bytes.setData(src.embedded);
    if (!bytes.open(QIODevice::ReadOnly)) return {};
    QImageReader reader(&bytes,src.embedded.startsWith("\x89PNG")?"png":"jpeg");
    reader.setAutoDetectImageFormat(false);
    if (!Document::supports(reader.size(),Rate)) return {};
    const auto dimensions=reader.size();
    const auto image=reader.read();
    if (image.isNull() || image.size()!=dimensions) return {};
    auto doc=Document::create(false,image.size(),Rate,name,1);
    doc.layers.first().drawings.first().artwork.first().pixels.importImage(image.convertToFormat(QImage::Format_ARGB32_Premultiplied));
    return doc;
}

bool placeObject(Document &doc,Layer &row,const PsdLayer &src,const QTransform &placement,
                 int first,int last,QMap<QString,QString> &definitions,qint64 &budget) {
    if (!src.smart || !src.mask.isNull() || src.vectorMask || src.image.isNull()) return false;
    const auto name=row.name.trimmed().isEmpty()?QString("Placed object"):row.name;
    const bool available=doc.symbols.size()+doc.excludedSources.size()<MaxSymbols;
    const auto id=definitions.value(src.smartId);
    const Symbol *definition=id.isEmpty()?nullptr:doc.symbol(id);
    const bool embedded=!src.embedded.isEmpty() && src.corners.size()==4;
    std::optional<Document> child;
    if (!definition && available && embedded) child=embeddedSource(src,name);
    if (!definition && !available) return false;
    const bool linked=definition || child.has_value();
    if (!linked) {
        if (!Document::supports(src.image.size(),doc.fps)) return false;
        child=Document::create(false,src.image.size(),doc.fps,name,1);
        child->layers.first().drawings.first().artwork.first().pixels.importImage(src.image);
    }
    const auto size=definition?definition->size:child->size;
    const auto tl=linked?src.corners[0]:QPointF(src.offset);
    const auto dx=linked?(src.corners[1]-tl)/size.width():QPointF(1,0);
    const auto dy=linked?(src.corners[3]-tl)/size.height():QPointF(0,1);
    const QTransform transform(dx.x(),dx.y(),dy.x(),dy.y(),tl.x(),tl.y());
    if (!transform.isInvertible()) return false;
    if (child) {
        if (!child->valid()) return false;
        qint64 pixels=0;
        for (const auto &line:child->layers) for (const auto &drawing:line.drawings)
            for (const auto &part:drawing.artwork) for (auto it=part.pixels.tiles.cbegin();it!=part.pixels.tiles.cend();++it)
                pixels+=qint64(it->width())*it->height();
        if (pixels>budget) return false;
        budget-=pixels;
        child->sceneName=name;
        doc.symbols.append({QUuid::createUuid().toString(QUuid::WithoutBraces),*child,size,child->fps});
        definition=&doc.symbols.last();
        if (linked) definitions.insert(src.smartId,definition->id);
    }
    // Symbol instances begin centered in the destination scene.
    row.parentOffset=QTransform::fromTranslate((size.width()-doc.size.width())*.5,(size.height()-doc.size.height())*.5)*
                     transform*placement;
    row.instance.source=definition->id;
    row.instance.inFrame=first;
    row.instance.start=first;
    row.instance.outFrame=last;
    row.instance.mode=Playback::Hold;
    row.alphaLocked=false;
    if (linked) {
        row.effects=src.filters;
        for (auto &fx:row.effects) {
            const int index=fx.type==Fx::Sharpness?1:0;
            const auto &spec=fxParams(fx.type).at(index);
            fx.params[index].base=std::clamp(fx.params[index].base*placement.m11(),spec.min,spec.max);
        }
    }
    return true;
}
}

std::optional<Document> psdDocument(const PsdFile &file,bool merged,QString name,QString &error,
                                    const Document *scene,int frame,bool fit,
                                    const std::optional<QVector<int>> &selectedRows,bool editable) {
    error.clear();
    if (name.trimmed().isEmpty()) name="Imported PSD";
    if (!Document::supports(file.size,Rate)) {error="Unsupported PSD canvas size.";return {};}
    if (merged && file.composite.isNull()) {error="This PSD has no merged preview.";return {};}
    const auto imported=merged?mergedPsd(file.composite,name):
                        selectedRows?selectedPsdLayers(file,*selectedRows):file;
    const auto &layers=imported.layers;
    if (layers.isEmpty()) {
        error=imported.layersError.isEmpty()?"This PSD has no editable layers.":imported.layersError;
        return {};
    }
    const int rate=scene?scene->fps:imported.rate?imported.rate:Rate;
    auto doc=scene?*scene:Document::create(false,file.size,rate,name);
    if (!scene) doc.layers.clear();
    if (frame<0 || frame>=doc.length) {error="The playhead is outside this scene.";return {};}
    const auto duration=imported.duration;
    if (duration>0) {
        if (frame+duration*rate>MaxFrames+.49) {error="The PSD timeline exceeds the project frame limit.";return {};}
        doc.length=std::max(scene?doc.length:1,frame+qRound(duration*rate));
    }
    const bool combine=separatePsdExposures(imported);
    const bool wrap=!combine && scene && layers.size()>1;
    if ((combine?1:layers.size())+int(wrap)+doc.layers.size()>MaxLayers) {
        error=QString("This import needs %1 rows. %2 of %3 are available.")
              .arg(layers.size()+int(wrap)).arg(MaxLayers-doc.layers.size()).arg(MaxLayers);
        return {};
    }
    QVector<Layer> added;
    if (wrap) {
        Layer group{doc.nextId++,name,true,false,{}};
        group.stack.group=true;
        added.append(group);
    }
    const auto placement=psdPlacement(file.size,doc.size,fit);
    qint64 budget=2*MaxPsdPixels;
    QMap<QString,QString> definitions;
    for (const auto &source:layers) {
        Layer row{doc.nextId++,source.name.isEmpty()?"Layer":source.name,source.visible,source.locked,{}};
        row.opacity=source.opacity;
        row.alphaLocked=source.alphaLocked;
        row.stack=source.stack;
        row.stack.depth+=int(wrap);
        int graphicEnd=doc.length;
        if (!row.stack.group) {
            double beginTime=source.start,endTime=source.end;
            if (combine && !imported.timeline.isEmpty()) {
                for (auto [id,d]:imported.timeline) {
                    if (source.states.value(id).visible.value_or(false)) {endTime=beginTime+d;break;}
                    beginTime+=d;
                }
            }
            const auto at=[&](double t){return frame+qRound(qBound(0.,t,duration)*doc.fps);};
            const int begin=at(beginTime);
            const int end=endTime>=0?at(endTime):duration>0?at(duration):doc.length;
            if (begin>=end) continue;
            const bool convert=editable && !combine && !merged;
            const bool masked=convert && (source.vectorMask || !source.mask.isNull());
            const bool symbol=convert && placeObject(doc,row,source,placement,begin,end,definitions,budget);
            if (convert && !masked && !symbol) placeGraphics(row,source,placement);
            if (row.graphic()) {
                row.alphaLocked=false;
                row.reveal.start=begin;
                graphicEnd=end;
                if (row.title) warpText(row,source,placement,doc.size);
            } else if (!symbol) {
                auto drawing=doc.blankDrawing(begin,end);
                bool converted=false;
                if (masked) {
                    auto copy=drawing;
                    auto remaining=budget;
                    if (placeMasked(copy,source,file.size,fit,remaining)) {
                        drawing=std::move(copy);budget=remaining;converted=true;
                    }
                } else if (convert && placeStyles(drawing,source,placement,doc.size)) {
                    warpText(row,source,placement,doc.size);
                    converted=true;
                }
                if (!converted && !placePixels(drawing.artwork.first().pixels,source,file.size,fit,budget)) {
                    error="The placed artwork exceeds the tile budget. Try the merged image.";
                    return {};
                }
                if (combine) {
                    if (added.isEmpty()) added.append(Layer{row.id,name,true,false,{}});
                    added.first().drawings.append(std::move(drawing));
                    continue;
                }
                row.drawings.append(std::move(drawing));
            }
        }
        psdMotion(imported,source,row,frame,doc.fps,placement.m11());
        if (row.graphic() && graphicEnd<MaxFrames) {
            auto &opacity=row.motion.tracks[Opacity];
            const auto last=opacity.value(graphicEnd-1);
            auto it=opacity.keys.lowerBound(graphicEnd);
            while (it!=opacity.keys.end()) it=opacity.keys.erase(it);
            opacity.keys.insert(graphicEnd-1,Key{last,Ease::Hold});
            opacity.keys.insert(graphicEnd,Key{0,Ease::Hold});
        }
        added.append(std::move(row));
    }
    if (added.size()<=int(wrap)) {error="No exposures fit the project rate.";return {};}
    doc.layers=added+doc.layers;
    if (!doc.valid()) { error="The layer structure cannot be represented in this scene.";return {}; }
    if (!fitsStorage(doc,error)) return {};
    return doc;
}

PsdDifference comparePsd(const QImage &a,const QImage &b) {
    if (a.isNull() || a.size()!=b.size()) return {-1,0};
    const auto first=a.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    const auto second=b.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    PsdDifference result;
    for (int y=0;y<a.height();++y) {
        const auto *p=first.constScanLine(y),*q=second.constScanLine(y);
        for (int x=0;x<a.width();++x) {
            int delta=0;
            for (int c=0;c<4;++c,++p,++q) delta=std::max(delta,std::abs(*p-*q));
            result.maximum=std::max(result.maximum,delta);
            if (delta>2) ++result.changed;
        }
    }
    return result;
}
}
