#include "psd_document.h"
#include "store.h"
#include "rig.h"
#include <QFile>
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

PsdFile mergedPsd(const QImage &image,const QString &name) {
    PsdFile file;
    file.size=image.size();
    file.composite=image;
    file.layers.append(PsdLayer{name,image,{}});
    return file;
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
                        [](const Artwork &art){return art.stack.mask!=Mask::Show;});
}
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
                if (!child.pixels.tiles.isEmpty()) {
                    image=QImage(file.size,QImage::Format_ARGB32_Premultiplied);
                    image.fill(Qt::transparent);
                    QPainter p(&image);
                    p.setTransform(view);
                    child.pixels.composite(p);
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

namespace {
// Rasterize directly into the intersecting tiles. Never allocate a canvas for
// every PSD layer, including for sparse strokes and negative layer offsets.
bool placePixels(Surface &surface,const PsdLayer &row,QSize source,bool fit,qint64 &budget) {
    if (row.image.isNull()) return true;
    const double scale=fit?std::min(double(surface.size.width())/source.width(),
                                    double(surface.size.height())/source.height()):1.;
    QPointF origin((surface.size.width()-source.width()*scale)/2.,
                   (surface.size.height()-source.height()*scale)/2.);
    if (scale==1.) origin=origin.toPoint();
    const QRectF target(origin,QSizeF(source)*scale);
    const QRectF image(origin+QPointF(row.offset)*scale,QSizeF(row.image.size())*scale);
    const auto bounds=target.intersected(image).toAlignedRect();
    for (int k=0;k<surface.tileCount();++k) {
        const auto rect=surface.tileRect(k);
        if (!rect.intersects(bounds)) continue;
        QImage tile(rect.size(),QImage::Format_ARGB32_Premultiplied);
        tile.fill(Qt::transparent);
        QPainter p(&tile);
        p.translate(-rect.topLeft());
        p.setClipRect(target);
        p.setRenderHint(QPainter::SmoothPixmapTransform,scale!=1.);
        p.drawImage(image,row.image);
        p.end();
        if (inkBounds(tile).isEmpty()) continue;
        budget-=rect.width()*rect.height();
        if (budget<0) return false;
        surface.tiles.insert(k,std::move(tile));
    }
    return true;
}
}

std::optional<Document> psdDocument(const PsdFile &file,bool merged,QString name,QString &error,
                                    const Document *scene,int frame,bool fit) {
    error.clear();
    if (name.trimmed().isEmpty()) name="Imported PSD";
    if (!Document::supports(file.size,Rate)) {error="Unsupported PSD canvas size.";return {};}
    if (merged && file.composite.isNull()) {error="This PSD has no merged preview.";return {};}
    if (!merged && file.layers.isEmpty()) {
        error=file.layersError.isEmpty()?"This PSD has no editable layers.":file.layersError;
        return {};
    }
    auto doc=scene?*scene:Document::create(false,file.size,Rate,name);
    if (!scene) doc.layers.clear();
    if (frame<0 || frame>=doc.length) {error="The playhead is outside this scene.";return {};}
    const auto layers=merged?mergedPsd(file.composite,name).layers:file.layers;
    const bool wrap=scene && layers.size()>1;
    if (layers.size()+int(wrap)+doc.layers.size()>MaxLayers) {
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
    qint64 budget=2*MaxPsdPixels;
    for (const auto &source:layers) {
        Layer row{doc.nextId++,source.name.isEmpty()?"Layer":source.name,source.visible,source.locked,{}};
        row.opacity=source.opacity;
        row.alphaLocked=source.alphaLocked;
        row.stack=source.stack;
        row.stack.depth+=int(wrap);
        if (!row.stack.group) {
            auto drawing=doc.blankDrawing(frame,doc.length);
            if (!placePixels(drawing.artwork.first().pixels,source,file.size,fit,budget)) {
                error="The placed artwork exceeds the tile budget. Try the merged image.";
                return {};
            }
            row.drawings.append(std::move(drawing));
        }
        added.append(std::move(row));
    }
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
