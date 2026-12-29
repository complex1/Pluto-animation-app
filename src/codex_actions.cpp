#include "codex_actions.h"
#include "rig.h"
#include "store.h"
#include "symbols.h"
#include <QBuffer>
#include <QColorSpace>
#include <QImageReader>
#include <QUuid>
#include <cmath>
#include <utility>

namespace cel {
namespace {
struct Issue { QString message; };
void require(bool ok,const QString &message) {
    if (!ok) throw Issue{message};
}

void fields(const QJsonObject &object, const QStringList &allowed) {
    for (auto it=object.begin();it!=object.end();++it)
        require(allowed.contains(it.key()),"Unexpected field: "+it.key().left(64));
}
QString nameOf(const QJsonObject &item) {
    const auto name=item["name"].toString();
    require(!name.isEmpty() && name.size()<=64 && name.trimmed()==name &&
            std::none_of(name.begin(),name.end(),[](QChar c){return c.category()==QChar::Other_Control;}),
            "Supply a trimmed name of 1 to 64 characters.");
    return name;
}
double number(const QJsonObject &o,const QString &field,double minimum,double maximum) {
    const auto value=o[field];
    require(value.isDouble() && value.toDouble()>=minimum && value.toDouble()<=maximum,
            QString("%1 must be a number from %2 to %3.").arg(field).arg(minimum).arg(maximum));
    return value.toDouble();
}
int positive(const QJsonObject &o,const QString &field) {
    const int value=o[field].toInt();
    require(value>0,field+" must be a positive integer.");
    return value;
}
QPointF point(const QJsonObject &o,const QString &field) {
    const auto p=o[field].toArray();
    require(p.size()==2 && p[0].isDouble() && p[1].isDouble() &&
            std::abs(p[0].toDouble())<=HandleLimit && std::abs(p[1].toDouble())<=HandleLimit,
            field+" must be an [x, y] point in rig coordinates.");
    return {p[0].toDouble(),p[1].toDouble()};
}
struct Timeline {
    Scene &scene;
    QSize size;
    int fps;
};
Timeline timeline(Document &doc,const QJsonObject &o) {
    if (!o.contains("source")) return {doc,doc.size,doc.fps};
    const auto id=o["source"].toString();
    for (auto &symbol:doc.symbols)
        if (symbol.id==id) return {symbol.scene,symbol.size,symbol.fps};
    throw Issue{"Unknown source. Use a symbol ID from this project."};
}

int rowOf(const Scene &scene,const QJsonValue &reference) {
    int found=-1;
    for (int i=0;i<scene.layers.size();++i) {
        const auto &row=scene.layers.at(i);
        if (reference.toInt()!=row.id && reference.toString()!=row.name) continue;
        require(found<0,"Multiple layers have that name. Use a layer ID.");
        found=i;
    }
    require(found>=0,"Layer not found. Use its ID or unique name on this timeline.");
    require(!stackLocked(scene.layers,found),"The layer or an enclosing group is locked.");
    return found;
}
Layer newLayer(Scene &scene,const QJsonObject &o) {
    const auto name=nameOf(o);
    require(scene.layers.size()<MaxLayers,"This timeline already has 128 layers.");
    for (const auto &row:std::as_const(scene.layers))
        require(row.name!=name,"Name already in use on this timeline: "+name);
    return {scene.nextId++,name,true,false,{}};
}

// A batch of many highly compressible images must still fit in memory.
// Charge both the source pixels and the actual destination tiles.
struct ImageBudget {
    qint64 decoded=64ll*1024*1024, placed=64ll*1024*1024;
    QImage decode(const QJsonValue &value) {
        const auto text=value.toString();
        require(!text.isEmpty() && text.size()<=16*1024*1024 && text.size()%4==0,
                "Expected a base64 PNG or JPEG, up to 12 MiB before encoding.");
        auto data=QByteArray::fromBase64Encoding(text.toLatin1(),QByteArray::AbortOnBase64DecodingErrors);
        require(bool(data),"Invalid base64 image data.");
        const bool png=data.decoded.startsWith("\x89PNG\r\n\x1a\n");
        require(png || data.decoded.startsWith("\xff\xd8\xff"),"Only PNG and JPEG images are accepted.");
        QBuffer buffer(&data.decoded);
        buffer.open(QIODevice::ReadOnly);
        QImageReader reader(&buffer,png?"png":"jpeg");
        reader.setAutoDetectImageFormat(false);
        reader.setAutoTransform(true);
        const auto size=reader.size();
        require(Document::supports(size,1),"Invalid image or dimensions over 4096 px.");
        decoded-=qint64(size.width())*size.height();
        require(decoded>=0,"The images exceed the 64 Mi pixel decode limit for one batch.");
        auto image=reader.read();
        require(!image.isNull() && (image.size()==size || image.size()==size.transposed()),
                "Image decoding failed.");
        if (image.colorSpace().isValid()) image.convertToColorSpace(QColorSpace::SRgb);
        image=std::move(image).convertToFormat(QImage::Format_ARGB32_Premultiplied);
        require(!image.isNull(),"Unable to allocate image pixels.");
        image.setDevicePixelRatio(1);
        return image;
    }

    void paint(Surface &surface,const QImage &image,QSize size) {
        const QRect target(QPoint((surface.size.width()-size.width())/2,
                                  (surface.size.height()-size.height())/2),size);
        for (int i=0;i<surface.tileCount();++i) {
            const auto rect=surface.tileRect(i);
            if (!rect.intersects(target)) continue;
            placed-=qint64(rect.width())*rect.height();
            require(placed>=0,"Imported artwork exceeds the 64 Mi pixel tile limit for one batch.");
            QImage tile(rect.size(),QImage::Format_ARGB32_Premultiplied);
            require(!tile.isNull(),"Unable to allocate artwork.");
            tile.fill(Qt::transparent);
            QPainter painter(&tile);
            painter.setRenderHint(QPainter::SmoothPixmapTransform);
            painter.drawImage(target.translated(-rect.topLeft()),image);
            painter.end();
            // Aligned cutout parts often occupy only a few tiles of a large stage.
            const auto *pixels=reinterpret_cast<const QRgb *>(tile.constBits());
            if (std::none_of(pixels,pixels+tile.width()*tile.height(),[](QRgb c){return qAlpha(c)!=0;}))
                continue;
            surface.tiles.insert(i,std::move(tile));
        }
    }
};

// Keep the artwork centered in its own coordinate system. Position and size
// remain editable in the layer transform, even for an off-center character.
QSize placement(Layer &row,const QJsonObject &o,QSize stage,QSize image,bool symbol) {
    const double x=o.contains("x")?number(o,"x",0,stage.width()):stage.width()*.5;
    const double y=o.contains("y")?number(o,"y",0,stage.height()):stage.height()*.5;
    const double fit=std::min({1.,double(stage.width())/image.width(),double(stage.height())/image.height()});
    const double width=o.contains("width")?number(o,"width",1,MaxCanvasDimension):fit*image.width();
    const double height=width*image.height()/image.width();
    require(height<=MaxCanvasDimension,"Requested image height exceeds the canvas limit.");
    // Raster pixels must fit their drawing surface. A symbol has its own canvas.
    // Upsample tiny sources only when the requested magnification exceeds 2000%.
    const double factor=std::max(symbol?1.:fit,width/(image.width()*20.));
    const QSize pixels(std::max(1,int(std::ceil(image.width()*factor-1e-8))),
                       std::max(1,int(std::ceil(image.height()*factor-1e-8))));
    const QSize limit=symbol?QSize(MaxDimension,MaxDimension):stage;
    require(pixels.width()<=limit.width() && pixels.height()<=limit.height(),
            "Reduce the imported image width to fit the available scale range.");
    auto &tracks=row.motion.tracks;
    tracks[PositionX].base=x-stage.width()*.5;
    tracks[PositionY].base=y-stage.height()*.5;
    tracks[ScaleX].base=100*width/pixels.width();
    tracks[ScaleY].base=100*height/pixels.height();
    return pixels;
}

void importImage(Timeline t,const QJsonObject &o,ImageBudget &budget) {
    fields(o,{"op","source","name","image","x","y","width"});
    auto row=newLayer(t.scene,o);
    const auto image=budget.decode(o["image"]);
    const auto size=placement(row,o,t.size,image.size(),false);
    Drawing drawing{t.scene.nextId++,0,t.scene.length};
    auto &art=drawing.artwork.first();
    art.name=row.name;
    art.pixels.size=t.size;
    budget.paint(art.pixels,image,size);
    row.drawings.append(std::move(drawing));
    t.scene.layers.prepend(std::move(row));
}

void expressions(Document &doc,Timeline t,const QJsonObject &o,ImageBudget &budget) {
    fields(o,{"op","source","name","poses","x","y","width"});
    require(doc.symbols.size()+doc.excludedSources.size()<MaxSymbols,"The symbol library is full.");
    auto instance=newLayer(t.scene,o);
    for (const auto &source:std::as_const(doc.symbols))
        require(source.scene.sceneName.compare(instance.name,Qt::CaseInsensitive)!=0,
                "A symbol already uses that name. Choose a unique expression set name.");
    const auto poses=o["poses"].toArray();
    require(!poses.isEmpty() && poses.size()<=32,"Supply 1 to 32 aligned pose images.");
    Symbol clip;
    clip.id=QUuid::createUuid().toString(QUuid::WithoutBraces);
    clip.fps=t.fps;
    auto &scene=clip.scene;
    scene.sceneName=instance.name;
    scene.length=int(poses.size());
    Layer posesRow{scene.nextId++,"Poses",true,false,{}};
    QSize original;
    for (int i=0;i<poses.size();++i) {
        const auto pose=poses[i].toObject();
        fields(pose,{"name","image"});
        const auto name=nameOf(pose);
        scene.markers.append({name,i,i+1});
        require(validMarkers(scene.markers),"Pose names must be unique.");
        const auto image=budget.decode(pose["image"]);
        if (!i) {
            original=image.size();
            clip.size=placement(instance,o,t.size,original,true);
        }
        require(original==image.size(),"All poses must have identical pixel dimensions.");
        Drawing drawing{scene.nextId++,i,i+1};
        auto &art=drawing.artwork.first();
        art.name=name;
        art.pixels.size=clip.size;
        budget.paint(art.pixels,image,clip.size);
        posesRow.drawings.append(std::move(drawing));
    }
    scene.layers.append(std::move(posesRow));
    instance.instance={clip.id,0,0,Playback::Freeze};
    t.scene.layers.prepend(std::move(instance));
    // Appending a symbol can invalidate t.scene if this was a nested edit.
    doc.symbols.append(std::move(clip));
}

Skeleton parseSkeleton(const QJsonObject &o) {
    const auto bones=o["bones"].toArray(),chains=o["ik"].toArray();
    require(!bones.isEmpty() && bones.size()<=MaxBones,"Supply 1 to 128 bones.");
    require(!o.contains("ik") || (o["ik"].isArray() && chains.size()<=bones.size()),
            "IK must be an array of chains, no more than one per bone.");
    Skeleton rig;
    QSet<QString> names;
    for (const auto value:bones) {
        const auto b=value.toObject();
        fields(b,{"id","name","parent","head","tail"});
        const auto name=nameOf(b);
        const int parent=b.contains("parent")?b["parent"].toInt(-1):0;
        require(parent>=0 && !names.contains(name),"Use unique bone names and non-negative parent IDs.");
        names.insert(name);
        rig.bones.append({positive(b,"id"),parent,name,point(b,"head"),point(b,"tail")});
    }
    for (const auto value:chains) {
        const auto c=value.toObject();
        fields(c,{"tip","count","target","flip"});
        require(!c.contains("flip") || c["flip"].isBool(),"IK flip must be a boolean.");
        IK ik;
        ik.tip=positive(c,"tip");
        if (c.contains("count")) ik.count=positive(c,"count");
        ik.target=point(c,"target");
        ik.flip=c["flip"].toBool();
        rig.chains.append(ik);
    }
    require(validSkeleton(rig),"Invalid bones or IK. Check unique IDs, parent links, nonzero lengths and disjoint chains.");
    return rig;
}

void createRig(Scene &scene,const QJsonObject &o) {
    fields(o,{"op","source","name","bones","parts","ik"});
    auto group=newLayer(scene,o);
    group.stack.group=true;
    group.skeleton=parseSkeleton(o);
    const auto parts=o["parts"].toArray();
    require(!parts.isEmpty() && parts.size()<=scene.layers.size(),"Supply at least one existing part.");
    QMap<int,int> bindings;
    auto &rows=scene.layers;
    for (const auto value:parts) {
        const auto part=value.toObject();
        fields(part,{"layer","bone"});
        const int index=rowOf(scene,part["layer"]),bone=positive(part,"bone");
        const auto &row=rows.at(index);
        require(!bindings.contains(index) && boneIndex(*group.skeleton,bone)>=0,
                "Bind each part once, to a declared bone ID.");
        require(!row.stack.depth && !row.stack.group && !row.stack.clipped && !row.skeleton &&
                !row.mesh && (!row.special() || !row.instance.source.isEmpty()),
                "Rig parts must be top-level raster or symbol layers without clipping, meshes or existing rigs.");
        bindings.insert(index,bone);
    }
    const int first=bindings.firstKey();
    require(bindings.lastKey()-first+1==bindings.size(),"Rig parts must be adjacent in the layer stack.");
    const int previous=previousPaint(rows,first);
    require(previous<0 || !rows.at(previous).stack.clipped,"A clip chain cannot be split by a new rig.");
    for (auto it=bindings.cbegin();it!=bindings.cend();++it) {
        auto &row=rows[it.key()];
        row.stack.depth=1;
        row.binding={BindMode::Rigid,{it.value()}};
    }
    rows.insert(first,std::move(group));
}

Ease easing(const QJsonObject &o) {
    if (!o.contains("ease")) return Ease::Linear;
    static const QMap<QString,Ease> names{
        {"linear",Ease::Linear},{"hold",Ease::Hold},{"in",Ease::EaseIn},
        {"out",Ease::EaseOut},{"in_out",Ease::EaseInOut},{"sine",Ease::Sine}
    };
    const auto it=names.constFind(o["ease"].toString());
    require(it!=names.cend(),"Unknown easing. Choose linear, hold, in, out, in_out or sine.");
    return it.value();
}

constexpr std::pair<const char *,Channel> editableChannels[]={
    {"x",PositionX},{"y",PositionY},{"rotation",Rotation},
    {"scaleX",ScaleX},{"scaleY",ScaleY},{"opacity",Opacity}
};
void keyLayer(Layer &row,const QJsonObject &o,int frame,Ease ease) {
    fields(o,{"op","source","layer","frame","ease","x","y","rotation","scaleX","scaleY","opacity"});
    bool changed=false;
    for (const auto &[field,channel]:editableChannels) {
        if (!o.contains(field)) continue;
        require(channel!=Opacity || !stackGuide(row),"Camera and transform layers have no opacity.");
        const bool cameraScale=row.camera && (channel==ScaleX || channel==ScaleY);
        const double value=number(o,field,cameraScale?1.:channelMin(channel),channelMax(channel));
        auto &keys=row.motion.tracks[channel].keys;
        if (frame && keys.isEmpty()) row.motion.setKey(channel,0);
        // Let Motion split any existing Bézier handles and paired position keys.
        row.motion.setKey(channel,frame);
        auto &key=keys[frame];
        key.value=value;
        key.ease=ease;
        changed=true;
    }
    require(changed,"Supply at least one transform or opacity value.");
}

void keyRig(Skeleton &rig,const QJsonObject &o,int frame,Ease ease) {
    if (o["op"]=="key_bone") {
        fields(o,{"op","source","layer","bone","frame","rotation","ease"});
        const int id=positive(o,"bone"),index=boneIndex(rig,id);
        require(index>=0,"Unknown bone ID on this rig.");
        for (const auto &ik:std::as_const(rig.chains))
            require(!chainIds(rig,ik).contains(id),"IK controls that bone. Use key_ik on the chain tip.");
        auto &bone=rig.bones[index];
        auto &track=bone.rotation;
        const double angle=number(o,"rotation",bone.minAngle,bone.maxAngle);
        if (frame && track.keys.isEmpty()) track.keys.insert(0,Key{track.base});
        auto &key=track.keys[frame];
        key.value=angle;
        key.ease=ease;
    } else {
        fields(o,{"op","source","layer","tip","frame","target","ease"});
        const int tip=positive(o,"tip");
        for (auto &ik:rig.chains) if (ik.tip==tip) {
            if (frame && ik.keys.isEmpty()) ik.keys.insert(0,{ik.target,Ease::Linear});
            ik.keys.insert(frame,{point(o,"target"),ease});
            return;
        }
        throw Issue{"Unknown IK chain tip on this rig."};
    }
}

void makeSymbol(Document &doc,const QJsonObject &o) {
    fields(o,{"op","layer","name"});
    const int row=rowOf(doc,o["layer"]);
    // Reuse the UI's conversion rules for rigs, masks and links crossing the
    // group's boundary. Its temporary undo stack never touches the editor.
    Session temp{Project{doc,{},0},{row,0,0},{},{},{},{}};
    const auto result=symbolops::convert(temp,nameOf(o));
    require(bool(result),result.error);
    doc=std::move(temp.project.doc);
}

void placeSymbol(Document &doc,Timeline t,const QJsonObject &o) {
    fields(o,{"op","source","symbol","name","frame"});
    const auto ref=o["symbol"].toString();
    const auto *clip=doc.symbol(ref);
    if (!clip) {
        for (const auto &item:std::as_const(doc.symbols)) if (item.scene.sceneName==ref) {
            require(!clip,"Multiple symbols have this name. Use a symbol ID.");
            clip=&item;
        }
    }
    require(clip && !clip->video,"Use a non-video symbol ID or its unique name.");
    const int first=positive(o,"frame")-1;
    require(first<t.scene.length,"Frame exceeds the timeline length.");
    auto layer=newLayer(t.scene,o);
    layer.instance={clip->id,first,0,Playback::Loop};
    t.scene.layers.prepend(std::move(layer));
}

void applyAction(Document &doc,const QJsonObject &o,ImageBudget &budget) {
    const auto op=o["op"].toString();
    if (op=="make_symbol") return makeSymbol(doc,o);
    const auto t=timeline(doc,o);
    if (op=="place_symbol") return placeSymbol(doc,t,o);
    if (op=="import_image") return importImage(t,o,budget);
    if (op=="create_expressions") return expressions(doc,t,o,budget);
    if (op=="create_rig") return createRig(t.scene,o);
    require(op=="set_pose" || op=="key_layer" || op=="key_bone" || op=="key_ik",
            "Unrecognized creative action.");
    const int index=rowOf(t.scene,o["layer"]),frame=positive(o,"frame")-1;
    require(frame<t.scene.length,"Frame exceeds the timeline length.");
    const auto warning=frameEditWarning(t.scene,index,frame);
    require(warning.isEmpty(),warning);
    auto &row=t.scene.layers[index];
    if (op=="set_pose") {
        fields(o,{"op","source","layer","frame","pose"});
        const auto *clip=doc.symbol(row.instance.source);
        require(clip,"Select a symbol instance to change its pose.");
        for (const auto &marker:clip->scene.markers) if (marker.name==o["pose"].toString()) {
            require(placeTime(row.instance,marker,frame,clip->fps,t.fps),
                    "The pose cannot be placed at this frame of the instance.");
            return;
        }
        throw Issue{"Unknown pose. Use a named marker from this instance’s source."};
    }
    if (op=="key_layer") return keyLayer(row,o,frame,easing(o));
    require(row.skeleton.has_value(),"Choose the layer that owns the rig.");
    require(rigFrame(t.scene,index,frame)==frame,"Choose an original frame of this rig’s playback.");
    keyRig(*row.skeleton,o,frame,easing(o));
}

QString layerKind(const Layer &row) {
    if (row.camera) return "camera";
    if (row.transformOnly) return "transform";
    if (row.stack.group) return row.skeleton?"rig":"group";
    if (!row.instance.source.isEmpty()) return "symbol";
    if (row.vectorArt) return "vector";
    if (row.title) return "text";
    if (row.video) return "video";
    return "raster";
}

QJsonArray coordinates(QPointF p) { return {p.x(),p.y()}; }
QJsonObject describe(const Scene &scene,QSize size,int fps) {
    QJsonArray layers,poses;
    for (const auto &marker:scene.markers)
        poses.append(QJsonObject{{"name",marker.name},{"first",marker.begin+1},{"last",marker.end},{"loop",marker.loop}});
    for (int i=0;i<scene.layers.size();++i) {
        const auto &row=scene.layers.at(i);
        QJsonObject layer{{"id",row.id},{"name",row.name},{"kind",layerKind(row)},{"depth",row.stack.depth},
                          {"locked",stackLocked(scene.layers,i)},{"visible",stackVisible(scene.layers,i)}};
        if (!row.motion.empty()) {
            QJsonObject start;
            for (const auto &[field,channel]:editableChannels)
                start[field]=row.motion.value(channel,0);
            layer["firstTransform"]=start;
        }
        if (!row.instance.source.isEmpty()) {
            layer["source"]=row.instance.source;
            layer["first"]=row.instance.first()+1;
            layer["last"]=std::min(row.instance.outFrame,scene.length);
            // Avoid returning an entire long dialogue track with every inspection.
            QJsonArray cues;
            for (auto it=row.instance.time.cbegin();it!=row.instance.time.cend();++it) {
                if (it->endpoint) continue;
                if (cues.size()==32) {layer["moreCues"]=true;break;}
                cues.append(QJsonObject{{"frame",it.key()+1},{"pose",it->name}});
            }
            layer["cues"]=cues;
        }
        if (row.skeleton) {
            QJsonArray bones,chains;
            for (const auto &b:row.skeleton->bones)
                bones.append(QJsonObject{{"id",b.id},{"name",b.name},{"parent",b.parent},{"head",coordinates(b.head)},
                                         {"tail",coordinates(b.tail)},{"minAngle",b.minAngle},{"maxAngle",b.maxAngle}});
            for (const auto &ik:row.skeleton->chains)
                chains.append(QJsonObject{{"tip",ik.tip},{"count",ik.count},{"target",coordinates(ik.target)},{"flip",ik.flip}});
            layer["bones"]=bones;
            layer["ik"]=chains;
        }
        if (!row.binding.bones.isEmpty()) {
            QJsonArray ids;
            for (int id:row.binding.bones) ids.append(id);
            layer["boneIds"]=ids;
        }
        layers.append(layer);
    }
    return {{"name",scene.sceneName},{"width",size.width()},{"height",size.height()},{"fps",fps},
            {"frames",scene.length},{"layers",layers},{"poses",poses}};
}
}

bool applyCodexActions(Document &draft,const QJsonArray &actions,QString &error) {
    error.clear();
    if (actions.isEmpty() || actions.size()>128) {
        error="Supply 1 to 128 actions.";
        return false;
    }
    auto next=draft;
    ImageBudget budget;
    for (int i=0;i<actions.size();++i) {
        try {
            applyAction(next,actions.at(i).toObject(),budget);
        } catch (const Issue &issue) {
            error=QString("Action %1: %2").arg(i+1).arg(issue.message);
            return false;
        }
    }
    if (!next.valid()) {
        error="This batch would create an invalid project or exceed a project limit.";
        return false;
    }
    if (!fitsStorage(next,error)) return false;
    draft=std::move(next);
    return true;
}

QJsonObject codexSceneInfo(const Document &doc) {
    auto info=describe(doc,doc.size,doc.fps);
    info["scene"]=doc.sceneName;
    info["name"]=doc.name;
    QJsonArray symbols;
    for (const auto &symbol:doc.symbols) {
        auto entry=describe(symbol.scene,symbol.size,symbol.fps);
        entry["id"]=symbol.id;
        entry["placements"]=symbolops::uses(doc,symbol.id);
        symbols.append(entry);
    }
    info["symbols"]=symbols;
    return info;
}
}
