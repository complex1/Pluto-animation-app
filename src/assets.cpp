#include "instance_visit.h"
#include "media_image.h"
#include "assets.h"
#include "ui_theme.h"
#include "sound.h"
#include "symbols.h"
#include "video.h"
#include "pen_text.h"
#include <QtWidgets>
#include <algorithm>
#include <utility>

namespace cel {
namespace assetops {
namespace {
QString newId() { return QUuid::createUuid().toString(QUuid::WithoutBraces); }
Result fail(const QString &reason) { return {{},reason}; }
Result missing() { return fail("Choose an asset first."); }

Result commit(Session &s,Document doc,const QString &id,std::optional<Selection> selection={}) {
    QString error;
    if (!doc.valid()) return fail("This change would leave an invalid project.");
    if (!fitsStorage(doc,error)) return fail(error);
    if (!s.commit(std::move(doc),selection.value_or(s.target))) return fail("Could not update project assets.");
    return {id,{}};
}

bool knownFolder(const Document &doc,const QString &folder) {
    return folder.isEmpty() || doc.assetFolders.contains(folder);
}
QString available(QString base,const QStringList &names) {
    auto name=base;
    for (int i=2;names.contains(name,Qt::CaseInsensitive);++i)
        name=base+" "+QString::number(i);
    return name;
}
const Entry *findEntry(const QVector<Entry> &items,const QString &id) {
    for (const auto &item : items) if (item.id==id) return &item;
    return nullptr;
}

bool isAudio(const QString &extension) {
    static const QStringList formats{"wav","mp3","aif","aiff","m4a","aac","flac","ogg","opus"};
    return formats.contains(extension.toLower());
}

// A still is an editable one-frame symbol. Each placement shares its pixels,
// and a later source edit updates all instances, including nested instances.
Result readImage(Document &doc,const QFileInfo &file,const QString &name,const QString &folder) {
    QString error;
    const auto frames=mediaImage(file.absoluteFilePath(),error,true);
    if (frames.isEmpty()) return fail(error);
    const auto image=frames.first().image;
    if (!Document::supports(image.size(),doc.fps))
        return fail(QString("Choose an image up to %1 px per side.").arg(MaxDimension));
    const auto id=newId();
    Symbol source{id,Document::create(false,image.size(),doc.fps,name,1),image.size(),doc.fps};
    source.scene.sceneName=name;
    source.folder=folder;
    if (frames.size()>1) {
        auto timeline=Document::create(false,image.size(),doc.fps,name,1);
        auto &drawings=timeline.layers.first().drawings;
        drawings.clear();
        qint64 millis=0;
        int begin=0;
        for (const auto &item:frames) {
            millis+=item.delayMs>0?item.delayMs:100;
            const qint64 end=qMax(qint64(begin)+1,(millis*doc.fps+500)/1000);
            if (end>MaxFrames) return fail("Animation exceeds the frame limit.");
            auto drawing=timeline.blankDrawing(begin,int(end));
            drawing.artwork.first().pixels.importImage(item.image);
            drawings.append(std::move(drawing));
            begin=int(end);
        }
        timeline.length=begin;
        timeline.sceneName=name;
        source.scene=std::move(timeline);
        if (doc.symbols.size()>=MaxSymbols) return fail("The visual asset library is full.");
        doc.symbols.append(std::move(source));
        return {id,{}};
    }
    source.image=true;
    auto &pixels=source.scene.layers.first().drawings.first().artwork.first().pixels;
    pixels.importImage(image);
    for (const auto &old : std::as_const(doc.symbols)) {
        // Compare only pristine stills. Editing, hiding or transforming an
        // existing source must not change the result of a fresh import.
        if (!old.image || old.size!=image.size() || old.scene.length!=1 || old.scene.background.isValid() ||
            old.scene.layers.size()!=1) continue;
        const auto &layer=old.scene.layers.first();
        const auto *pose=layer.at(0);
        if (!layer.visible || layer.opacity!=1 || !layer.motion.empty() || !layer.parentOffset.isIdentity() ||
            layer.stack!=Stack{} || !pose || pose->artwork.size()!=1) continue;
        const auto &art=pose->artwork.first();
        if (art.visible && art.opacity==1 && art.stack==Stack{} && art.pixels.tiles==pixels.tiles)
            return {old.id,{}};
    }
    if (doc.symbols.size()>=MaxSymbols)
        return fail(QString("This project already has %1 visual assets.").arg(MaxSymbols));
    doc.symbols.append(std::move(source));
    return {id,{}};
}
QString audioLimit() { return QString("A project can hold up to %1 saved sound assets.").arg(MaxAudioAssets); }

bool mayRemove(const Document &doc,const Entry &item) {
    if (item.fromTimeline) return false;
    if (!item.uses) return true;
    if (item.kind==Sound)
        for (const auto &other : doc.audioAssets)
            if (other.id!=item.id && other.channels==item.channels && other.pcm==item.pcm) return true;
    return false;
}
} // namespace

QVector<Entry> catalog(const Document &doc) {
    QVector<Entry> result;
    for (const auto &source : doc.symbols)
        result.append({source.id,source.scene.sceneName,source.folder,
                       source.video ? Video : source.image && source.scene.length==1 ? Image : Animation,
                       {},symbolops::uses(doc,source.id)});
    for (const auto &asset : doc.audioAssets)
        result.append({asset.id,asset.name,asset.folder,Sound,asset.pcm,0,false,asset.channels});

    // Existing projects may contain timeline audio without library metadata.
    // Expose the full recording once, regardless of splits, trims and mutes.
    // Include source timelines so a linked video soundtrack is available
    // for independent reuse without decoding the original movie again.
    for (int scene=0;scene<doc.sceneCount()+doc.symbols.size();++scene) {
        const auto &clips=scene<doc.sceneCount() ? doc.sceneAt(scene).audio
                                               : doc.symbols[scene-doc.sceneCount()].scene.audio;
        for (int i=0;i<clips.size();++i) {
            const auto &clip=clips[i];
            bool found=false;
            for (auto &item : result) {
                if (item.kind==Sound && item.channels==clip.channels && item.pcm==clip.pcm) {
                    ++item.uses;
                    found=true;
                }
            }
            if (!found) {
                auto id=QString("timeline-%1-%2").arg(scene).arg(i);
                while (findEntry(result,id)) id.prepend('_');
                result.append({id,clip.name,{},Sound,clip.pcm,1,true,clip.channels});
            }
        }
    }
    return result;
}

Result saveAssets(const Document &doc,const QStringList &ids,const QString &path) {
    if (ids.isEmpty()) return missing();
    if (QFileInfo::exists(path)) return fail("Choose a new asset library folder.");
    Project bundle{Document::create(false,doc.outputSize(),doc.fps,"Shared assets",1),{},0};
    const auto entries=catalog(doc);
    QSet<QString> included;
    std::function<void(const QString &)> include=[&](const QString &id){
        if (included.contains(id)) return;
        included.insert(id);
        if (auto *source=doc.symbol(id))
            for (const auto &layer:source->scene.layers)
                visitInstances(layer,[&](const Instance &ref){include(ref.source);});
    };
    for (const auto &id:ids) {
        const auto *item=findEntry(entries,id);
        if (!item) return missing();
        if (item->kind==Sound) bundle.doc.audioAssets.append({newId(),item->name,{},item->pcm,item->channels});
        else include(id);
    }
    for (auto source:doc.symbols) if (included.contains(source.id)) {
        source.folder.clear();
        bundle.doc.symbols.append(std::move(source));
    }
    QString error;
    if (!save(path,bundle,error)) return fail(error);
    return {ids.first(),{}};
}

Result mergeAssets(Session &s,const QString &path,const QString &folder) {
    QString error;
    auto library=load(path,error);
    if (!library) return fail(error);
    auto doc=s.project.doc;
    if (!knownFolder(doc,folder)) return fail("Choose an existing folder.");
    QStringList names;
    for (const auto &item:catalog(doc)) names.append(item.name);
    QMap<QString,QString> mapping;
    for (const auto &source:std::as_const(library->doc.symbols)) mapping.insert(source.id,newId());
    QString last;
    for (auto source:library->doc.symbols) {
        source.id=mapping.value(source.id);
        source.folder=folder;
        source.scene.sceneName=available(source.scene.sceneName,names);
        names.append(source.scene.sceneName);
        for (auto &layer:source.scene.layers)
            visitInstances(layer,[&](Instance &ref){ref.source=mapping.value(ref.source);});
        last=source.id;
        doc.symbols.append(std::move(source));
    }
    for (auto sound:library->doc.audioAssets) {
        sound.id=newId();
        sound.folder=folder;
        sound.name=available(sound.name,names);
        names.append(sound.name);
        last=sound.id;
        doc.audioAssets.append(std::move(sound));
    }
    if (last.isEmpty()) return fail("This project has no saved assets.");
    if (doc.symbols.size()>MaxSymbols || doc.audioAssets.size()>MaxAudioAssets)
        return fail("Not enough room in the library. Export a smaller selection.");
    return commit(s,std::move(doc),last);
}

Result importFiles(Session &s,const QStringList &paths,const QString &folder,QWidget *parent) {
    if (paths.isEmpty()) return fail("Select at least one file.");
    auto doc=s.project.doc;
    if (!knownFolder(doc,folder)) return fail("Choose an existing folder.");
    auto selection=s.target;
    QStringList names;
    const auto existing=catalog(doc);
    for (const auto &item : existing) names.append(item.name);
    QString selected;
    // Decode into a private document. A cancelled or invalid batch never
    // leaves the user with a partly imported selection.
    for (const auto &path : paths) {
        const QFileInfo file(path);
        const auto error=[&](const QString &message){return fail(file.fileName()+" — "+message);};
        if (!file.isFile() || !file.isReadable()) return error("Cannot read this file.");
        auto base=file.completeBaseName().trimmed();
        if (base.isEmpty()) base="Untitled";
        const auto name=available(base,names);
        if (isVideoFile(path)) {
            // Stage the video dialog's import too. A later cancellation or
            // unreadable item must roll back a mixed drop in its entirety.
            const auto before=doc.symbols.size();
            Session draft{Project{std::move(doc),{},0},selection,{},{},{},{}};
            if (parent) {
                if (!videoDialog(parent,draft,path,folder,false)) return fail("Import cancelled.");
            } else {
                VideoOptions options;
                options.fps=draft.project.doc.fps;
                options.fit=draft.project.doc.outputSize();
                options.place=false;
                QString reason;
                if (!importVideo(draft,path,options,reason,folder)) return error(reason);
            }
            doc=std::move(draft.project.doc);
            selection=draft.target;
            selected=doc.symbols.size()==before ? doc.audioAssets.last().id : doc.symbols.last().id;
        } else if (isAudio(file.suffix())) {
            QString reason;
            auto clip=decodeSound(path,0,reason,parent);
            if (!clip) return error(reason.isEmpty() ? QString("Import cancelled.") : reason);
            selected.clear();
            for (const auto &other : std::as_const(doc.audioAssets))
                if (other.channels==clip->channels && other.pcm==clip->pcm) { selected=other.id; break; }
            if (!selected.isEmpty()) continue;
            if (doc.audioAssets.size()>=MaxAudioAssets) return error(audioLimit());
            for (const auto &old : existing)
                if (old.kind==Sound && old.channels==clip->channels && old.pcm==clip->pcm) { clip->pcm=old.pcm; break; }
            selected=newId();
            doc.audioAssets.append({selected,name,folder,std::move(clip->pcm),clip->channels});
        } else {
            const auto previous=doc.symbols.size();
            auto result=readImage(doc,file,name,folder);
            if (!result) return error(result.error);
            selected=result.id;
            if (doc.symbols.size()==previous) continue;
        }
        names.append(name);
        // Bound memory while importing a directory of large files.
        QString reason;
        if (!fitsStorage(doc,reason)) return error(reason);
    }
    if (doc.symbols.size()==s.project.doc.symbols.size() &&
        doc.audioAssets.size()==s.project.doc.audioAssets.size()) return {selected,{}};
    return commit(s,std::move(doc),selected,selection);
}

Result changeFolder(Session &s,QString oldName,QString newName) {
    auto doc=s.project.doc;
    if (!knownFolder(doc,oldName)) return fail("Choose an existing folder.");
    const bool dissolve=newName.isEmpty();
    newName=newName.trimmed();
    if ((!dissolve && newName.isEmpty()) || (newName.isEmpty() && oldName.isEmpty()) || newName.size()>96)
        return fail("Use a folder name between 1 and 96 characters.");
    if (oldName==newName) return {newName,{}};
    if (!dissolve) {
        const int split=newName.lastIndexOf('/');
        if (newName.startsWith('/') || newName.endsWith('/') || newName.contains("//") ||
            (split>=0 && !knownFolder(doc,newName.left(split))) ||
            (!oldName.isEmpty() && newName.startsWith(oldName+"/")))
            return fail("Choose a valid parent folder outside this branch.");
    }
    for (const auto &folder : std::as_const(doc.assetFolders))
        if (folder!=oldName && folder.compare(newName,Qt::CaseInsensitive)==0)
            return fail("That folder already exists.");
    if (oldName.isEmpty()) {
        if (doc.assetFolders.size()>=MaxAssetFolders) return fail("The project folder limit has been reached.");
        int at=doc.assetFolders.size();
        if (newName.contains('/')) {
            const auto parent=newName.left(newName.lastIndexOf('/'));
            at=doc.assetFolders.indexOf(parent)+1;
            while (at<doc.assetFolders.size() && doc.assetFolders.at(at).startsWith(parent+"/")) ++at;
        }
        doc.assetFolders.insert(at,newName);
    } else {
        const auto update=[&](QString &folder) {
            if (folder==oldName) folder=newName;
            else if (folder.startsWith(oldName+"/"))
                folder=dissolve?QString{}:newName+folder.mid(oldName.size());
        };
        for (auto &folder:doc.assetFolders) update(folder);
        doc.assetFolders.removeAll(QString{});
        for (auto &source : doc.symbols) update(source.folder);
        for (auto &asset : doc.audioAssets) update(asset.folder);
    }
    return commit(s,std::move(doc),newName);
}

Result move(Session &s,const QStringList &ids,const QString &folder) {
    auto doc=s.project.doc;
    if (ids.isEmpty()) return missing();
    if (!knownFolder(doc,folder)) return fail("Choose an existing folder.");
    const auto items=catalog(doc);
    QString selected;
    bool changed=false;
    for (const auto &id : ids) {
        const auto *item=findEntry(items,id);
        if (!item) return missing();
        selected=id;
        if (item->folder==folder) continue;
        changed=true;
        if (item->fromTimeline) {
            if (doc.audioAssets.size()>=MaxAudioAssets) return fail(audioLimit());
            selected=newId();
            doc.audioAssets.append({selected,item->name,folder,item->pcm,item->channels});
        } else if (item->kind==Sound) {
            for (auto &asset : doc.audioAssets) if (asset.id==id) asset.folder=folder;
        } else {
            for (auto &source : doc.symbols) if (source.id==id) source.folder=folder;
        }
    }
    return changed ? commit(s,std::move(doc),selected) : Result{selected,{}};
}

Result rename(Session &s,const QString &id,QString name) {
    auto doc=s.project.doc;
    const auto items=catalog(doc);
    const auto *item=findEntry(items,id);
    if (!item) return missing();
    name=name.trimmed();
    if (name.isEmpty()) return fail("Choose a name.");
    if (name==item->name) return {id,{}};
    if (item->kind!=Sound) {
        const auto result=symbolops::rename(s,id,name);
        return {result.id,result.error};
    }
    if (item->fromTimeline) {
        if (doc.audioAssets.size()>=MaxAudioAssets) return fail(audioLimit());
        const auto key=newId();
        doc.audioAssets.append({key,name,item->folder,item->pcm,item->channels});
        return commit(s,std::move(doc),key);
    }
    for (auto &asset : doc.audioAssets) if (asset.id==id) asset.name=name;
    return commit(s,std::move(doc),id);
}

Result duplicate(Session &s,const QString &id) {
    auto doc=s.project.doc;
    const auto items=catalog(doc);
    const auto *item=findEntry(items,id);
    if (!item) return missing();
    QStringList names;
    for (const auto &entry : items) names.append(entry.name);
    const auto name=available(item->name+" copy",names), key=newId();
    if (item->kind==Sound) {
        if (doc.audioAssets.size()+int(item->fromTimeline)>=MaxAudioAssets) return fail(audioLimit());
        if (item->fromTimeline) doc.audioAssets.append({newId(),item->name,item->folder,item->pcm,item->channels});
        doc.audioAssets.append({key,name,item->folder,item->pcm,item->channels});
    } else {
        if (doc.symbols.size()>=MaxSymbols) return fail("Remove an unused clip or image first.");
        auto copy=*doc.symbol(id);
        copy.id=key;
        copy.scene.sceneName=name;
        doc.symbols.append(std::move(copy));
    }
    return commit(s,std::move(doc),key);
}

Result remove(Session &s,const QString &id) {
    auto doc=s.project.doc;
    const auto items=catalog(doc);
    const auto *item=findEntry(items,id);
    if (!item) return missing();
    if (!mayRemove(doc,*item)) return fail("Remove all placements of this asset first.");
    if (item->kind!=Sound) {
        const auto result=symbolops::remove(s,id);
        return {result.id,result.error};
    }
    doc.audioAssets.removeIf([&](const AudioAsset &asset){return asset.id==id;});
    return commit(s,std::move(doc),{});
}

Result place(Session &s,const QString &id) {
    auto doc=s.project.doc;
    const auto items=catalog(doc);
    const auto *item=findEntry(items,id);
    if (!item) return missing();
    if (item->kind!=Sound) {
        const auto result=symbolops::place(s,id);
        return {result.id,result.error};
    }
    if (doc.audio.size()>=32) return fail("The scene already has 32 sound clips.");
    doc.audio.append({item->name,item->pcm,frameSample(s.target.frame,doc.fps),0,int(item->pcm.size()/(2*item->channels)),0,false,{},item->channels});
    return commit(s,std::move(doc),id);
}
} // namespace assetops

namespace {
using assetops::Entry;

QString duration(qint64 units,int rate) {
    return QString::number(double(units)/rate,'f',2)+" s";
}
QString typeName(assetops::Kind kind) {
    if (kind==assetops::Video) return "Video";
    if (kind==assetops::Sound) return "Audio";
    return kind==assetops::Image ? "Image" : "Animation";
}

QPixmap framePreview(const Document &doc,int frame,QSize size) {
    QPixmap image(size*2);
    image.setDevicePixelRatio(2);
    image.fill(QColor(ui::well));
    QPainter p(&image);
    const auto fit=doc.outputSize().scaled(size,Qt::KeepAspectRatio).expandedTo({1,1});
    p.translate((size.width()-fit.width())*.5,(size.height()-fit.height())*.5);
    p.setClipRect(QRect({},fit));
    p.fillRect(QRect({},fit),QColor(ui::control));
    for (int y=0;y<fit.height();y+=8)
        for (int x=(y%16)?0:8;x<fit.width();x+=16)
            p.fillRect(x,y,8,8,QColor(ui::line));
    p.scale(double(fit.width())/doc.outputSize().width(),double(fit.height())/doc.outputSize().height());
    p.setRenderHint(QPainter::SmoothPixmapTransform);
    doc.render(p,frame,true);
    p.end();
    return image;
}

QPixmap waveform(const QByteArray &pcm,QSize size) {
    QPixmap image(size*2);
    image.setDevicePixelRatio(2);
    image.fill(QColor(ui::well));
    QPainter p(&image);
    const int samples=int(pcm.size()/2);
    p.translate(0,size.height()*.5);
    p.setPen(QPen(QColor(ui::waveform),1.2));
    for (int x=0;x<size.width();x+=2) {
        const int begin=int(qint64(x)*samples/size.width());
        const int end=int(qint64(x+2)*samples/size.width());
        int peak=0;
        for (int i=begin;i<std::min(end,samples);++i)
            peak=std::max(peak,std::abs(int(qFromLittleEndian<qint16>(pcm.constData()+i*2))));
        const int h=std::max(1,peak*size.height()/65536);
        p.drawLine(x,-h,x,h);
    }
    p.end();
    return image;
}

class Preview final : public QWidget {
    static constexpr int Width=272, Height=168;
    std::optional<Document> source;
    QByteArray audio;
    int channels=1;
    QPixmap wave;
    SoundPlayer player;
    QTimer timer;
    QElapsedTimer clock;
    int first=0;
    bool linkedSound=false;
    QLabel *picture=new QLabel, *title=new QLabel, *info=new QLabel, *cursor=new QLabel;
    QSlider *position=new QSlider(Qt::Horizontal);
    QPushButton *play=new QPushButton("Play");

    void render() {
        const int t=position->value();
        if (source) {
            picture->setPixmap(framePreview(*source,t,{Width,Height}));
            cursor->setText(QString("Frame %1 of %2").arg(t+1).arg(source->length));
        } else if (!audio.isEmpty()) {
            auto pix=wave;
            QPainter p(&pix);
            const int x=int(qint64(t)*Width/std::max(1,position->maximum()));
            p.setPen(QPen(QColor(ui::playhead),1.5));
            p.drawLine(x,0,x,Height);
            p.end();
            picture->setPixmap(pix);
            cursor->setText(duration(t,SampleRate)+"  /  "+duration(audio.size()/(2*channels),SampleRate));
        }
    }
    void toggle() {
        if (timer.isActive()) return stop();
        first=position->value()==position->maximum() ? 0 : position->value();
        position->setValue(first);
        if (linkedSound) {
            const auto begin=frameSample(first,source->fps);
            player.playRange(*source,source->fps,begin,frameSample(source->length,source->fps)-begin,source->symbols);
        }
        if (!audio.isEmpty()) player.play(audio.mid(first*2*channels),channels);
        play->setText("Pause");
        clock.start();
        timer.start(20);
    }
    void tick() {
        const auto sample=audio.isEmpty() && !linkedSound ? -1 : player.positionSamples();
        const int rate=source ? source->fps : SampleRate;
        const int t=sample<0 ? first+int(clock.elapsed()*rate/1000)
                             : int(((frameSample(first,rate)+sample+1)*rate-1)/SampleRate);
        const bool loop=source && !linkedSound;
        position->setValue(loop ? t%source->length : t);
        if (!loop && t>position->maximum()) stop();
    }
public:
    Preview() {
        auto *body=new QVBoxLayout(this);
        body->setContentsMargins(0,0,0,0);
        body->setSpacing(9);
        setFixedWidth(Width);
        picture->setFixedSize(Width,Height);
        picture->setAlignment(Qt::AlignCenter);
        picture->setStyleSheet(ui::style("background:@well;border-radius:6px;color:@muted;"));
        picture->setAccessibleName("Asset preview");
        picture->setWordWrap(true);
        body->addWidget(picture);
        position->setAccessibleName("Asset preview position");
        body->addWidget(position);
        auto *bar=new QHBoxLayout;
        bar->addWidget(play);
        bar->addWidget(cursor,1,Qt::AlignRight);
        play->setAutoDefault(false);
        body->addLayout(bar);
        body->addSpacing(6);
        title->setStyleSheet(ui::style("font-size:14px;font-weight:600;color:@text;"));
        title->setTextFormat(Qt::PlainText);
        info->setStyleSheet(ui::style("color:@muted;"));
        info->setTextFormat(Qt::PlainText);
        info->setWordWrap(true);
        body->addWidget(title);
        body->addWidget(info);
        body->addStretch();
        connect(play,&QPushButton::clicked,this,&Preview::toggle);
        connect(position,&QSlider::sliderPressed,this,&Preview::stop);
        connect(position,&QSlider::actionTriggered,this,&Preview::stop);
        connect(position,&QSlider::valueChanged,this,&Preview::render);
        connect(&timer,&QTimer::timeout,this,&Preview::tick);
    }
    void stop() {
        timer.stop();
        player.stop();
        play->setText("Play");
    }
    void showAsset(const Document &doc,const Entry *item,int count) {
        stop();
        source.reset();
        linkedSound=false;
        audio.clear();
        const QSignalBlocker block(position);
        int length=1;
        QString details;
        if (!item) {
            picture->setText(count ? QString("%1 assets selected").arg(count) : "Drop images, movies and audio here");
            title->setText(count ? "Move to a folder" : "Project library");
            details=count ? "Use Move to pick a folder, or Exchange to export this selection." :
                            "Animations, images, movies and sound are shared between scenes.";
        } else {
            title->setText(title->fontMetrics().elidedText(item->name,Qt::ElideRight,Width-2));
            if (const auto *symbol=doc.symbol(item->id)) {
                source=symbolDocument(*symbol,doc.symbols);
                linkedSound=source->hasSound(true);
                length=source->length;
                details=QString("%1   ·   %2 × %3 px").arg(typeName(item->kind))
                            .arg(source->size.width()).arg(source->size.height());
                if (length>1) details+=QString("\n%1 fps   ·   %2").arg(source->fps).arg(duration(length,source->fps));
                if (linkedSound) details+="   ·   Audio";
            } else {
                audio=item->pcm;
                channels=item->channels;
                length=int(audio.size()/(2*channels));
                wave=waveform(audio,{Width,Height});
                details=QString("Audio   ·   44.1 kHz %1   ·   ").arg(channels==2?"stereo":"mono")+duration(length,SampleRate);
            }
            if (item->fromTimeline) details+="   ·   From timeline";
        }
        title->setToolTip(item ? item->name : QString{});
        info->setText(details);
        position->setRange(0,length-1);
        position->setValue(0);
        position->setVisible(length>1);
        play->setVisible(length>1);
        cursor->setVisible(length>1);
        render();
    }
};

QLabel *caption(const QString &text) {
    auto *label=new QLabel(text);
    label->setStyleSheet(ui::style("font-size:11px;color:@muted;font-weight:600;"));
    return label;
}
QPushButton *button(QBoxLayout *layout,const QString &text) {
    auto *b=new QPushButton(text);
    b->setAutoDefault(false);
    layout->addWidget(b);
    return b;
}
QListWidget *list(const QString &name) {
    auto *view=new QListWidget;
    view->setAccessibleName(name);
    view->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    view->setTextElideMode(Qt::ElideRight);
    view->setStyleSheet(ui::style("QListWidget{background:@well;border:1px solid @line;border-radius:6px;outline:0;}"
                                  "QListWidget::item{padding:8px 6px;}"
                                  "QListWidget::item:selected{background:@selected;color:@onSelected;}"
                                  "QListWidget::item:!selected:hover{background:@hover;}"));
    return view;
}

class AssetBrowser final : public QDialog {
    Session &s;
    QVector<Entry> entries;
    QListWidget *folders=list("Asset folders"), *assets=list("Project assets");
    QLineEdit *search=new QLineEdit;
    QComboBox *type=new QComboBox,*sort=new QComboBox;
    QLabel *total=caption({}), *notice=new QLabel;
    Preview *preview=new Preview;
    QPushButton *rename, *remove, *duplicate, *move, *edit, *insert;
    QPushButton *placeMore,*instances;
    QPushButton *batch,*clear;
    QPersistentModelIndex pressed;
    QPoint origin;
    int scrollStart=0;
    bool scrolling=false,tablet=false;
    bool eventFilter(QObject *watched,QEvent *event) override {
        if (watched!=assets->viewport() || !batch->isChecked()) return QDialog::eventFilter(watched,event);
        const auto type=event->type();
        if (type==QEvent::WindowDeactivate || type==QEvent::Hide || type==QEvent::UngrabMouse ||
            type==QEvent::TabletLeaveProximity || type==QEvent::TouchCancel) pressed=QPersistentModelIndex();
        const bool pen=type==QEvent::TabletPress || type==QEvent::TabletMove || type==QEvent::TabletRelease;
        const bool down=type==QEvent::MouseButtonPress || type==QEvent::MouseButtonDblClick || type==QEvent::TabletPress;
        const bool up=type==QEvent::MouseButtonRelease || type==QEvent::TabletRelease;
        if (down || up || pen || type==QEvent::MouseMove) {
            auto *pointer=static_cast<QSinglePointEvent *>(event);
            const auto pos=pointer->position().toPoint();
            if (pressed.isValid() && pen!=tablet) {event->accept();return true;}
            if (down && pointer->button()==Qt::LeftButton) {
                tablet=pen;
                origin=pos;
                pressed=assets->indexAt(pos);
                scrollStart=assets->verticalScrollBar()->value();
                scrolling=false;
            } else if (!down && pressed.isValid()) {
                const auto delta=pos-origin;
                scrolling|=QPoint::dotProduct(delta,delta)>25;
                if (scrolling) assets->verticalScrollBar()->setValue(scrollStart-delta.y());
                if (up) {
                    const auto index=pressed;
                    pressed=QPersistentModelIndex();
                    if (!scrolling && assets->indexAt(pos)==index) {
                        auto *entry=assets->item(index.row());
                        entry->setSelected(!entry->isSelected());
                    }
                }
            } else if (!down && !up && !pointer->buttons()) return QDialog::eventFilter(watched,event);
            event->accept();
            return true;
        }
        return QDialog::eventFilter(watched,event);
    }
    QListWidget *locations=list("Asset placements");
    QVector<AssetLocation> targets;
    void showLocations() {
        locations->clear();
        targets.clear();
        const auto *entry=item();
        if (!entry || !instances->isChecked()) return;
        const auto &doc=s.project.doc;
        auto scan=[&](const Scene &scene,int index,QString source,int fps){
            auto add=[&](QString name,Selection target,int sound=-1){
                const auto path=QString("%1 %2 · %3 · F%4")
                    .arg(source.isEmpty()?QString("Scene %1").arg(index+1):"Symbol",scene.sceneName,name)
                    .arg(target.frame+1);
                auto *row=new QListWidgetItem(path,locations);
                row->setToolTip(path+"\nOpen this placement");
                targets.append({index,source,target,sound});
            };
            if (entry->kind==assetops::Sound) {
                for (int i=0;i<scene.audio.size();++i) {
                    const auto &clip=scene.audio.at(i);
                    if (clip.channels==entry->channels && clip.pcm==entry->pcm)
                        add(QString("Audio %1 · %2").arg(i+1).arg(clip.name),{0,int(((clip.start+1)*fps-1)/SampleRate),0},i);
                }
                return;
            }
            for (int i=0;i<scene.layers.size();++i) {
                const auto &layer=scene.layers.at(i);
                const auto name=QString("%1. %2").arg(i+1).arg(layer.name);
                if (layer.instance.source==entry->id) add(name,{i,layer.instance.first(),0});
                for (const auto &d:layer.drawings) for (int j=0;j<d.artwork.size();++j) {
                    const auto &art=d.artwork.at(j);
                    if (art.instance.source==entry->id)
                        add(name+" / "+art.name,{i,std::clamp(art.instance.first(),d.begin,d.end-1),j});
                }
            }
        };
        for (int i=0;i<doc.sceneCount();++i) scan(doc.sceneAt(i),i,{},doc.fps);
        for (const auto &symbol:doc.symbols) scan(symbol.scene,-1,symbol.id,symbol.fps);
    }
    QAction *renameFolder, *removeFolder;
    QMenu *destinations=new QMenu(this);
    QHash<QString,QIcon> icons;

    QString folder() const {
        return folders->currentItem() ? folders->currentItem()->data(Qt::UserRole).toString() : QString{};
    }
    QStringList selected() const {
        QStringList ids;
        for (auto *asset : assets->selectedItems()) ids.append(asset->data(Qt::UserRole).toString());
        return ids;
    }
    const Entry *item() const {
        const auto ids=selected();
        return ids.size()==1 ? assetops::findEntry(entries,ids.first()) : nullptr;
    }
    void status(const QString &message,bool error=false) {
        notice->setStyleSheet(ui::style(error ? "color:@danger;" : "color:@muted;"));
        notice->setToolTip(message);
        notice->setText(notice->fontMetrics().elidedText(message,Qt::ElideRight,std::max(notice->width(),310)));
    }
    void selectionChanged() {
        const auto *entry=item();
        const int n=int(assets->selectedItems().size());
        const bool marking=batch->isChecked();
        clear->setEnabled(n>0);
        total->setText(marking?QString("%1 selected").arg(n):
            QString("ASSETS    %1 / %2").arg(assets->count()).arg(entries.size()));
        if (marking) {
            const QSignalBlocker guard(assets);
            for (int i=0;i<assets->count();++i) {
                auto *row=assets->item(i);
                row->setCheckState(row->isSelected()?Qt::Checked:Qt::Unchecked);
            }
        }
        rename->setEnabled(entry);
        duplicate->setEnabled(entry);
        move->setEnabled(n>0);
        remove->setEnabled(entry && assetops::mayRemove(s.project.doc,*entry));
        remove->setToolTip(entry && !remove->isEnabled() ? "Remove all placements first." : QString{});
        edit->setEnabled(entry && entry->kind!=assetops::Sound);
        insert->setEnabled(entry);
        placeMore->setEnabled(entry);
        instances->setVisible(entry);
        instances->setEnabled(entry && entry->uses);
        if (entry) instances->setText(entry->uses==1?"1 placement":QString("%1 placements").arg(entry->uses));
        if (!entry || !entry->uses) instances->setChecked(false);
        showLocations();
        preview->showAsset(s.project.doc,entry,n);
        status(n>1 ? "Choose Move or Exchange." :
               entry && entry->kind==assetops::Video ? "Placed videos start as references and stay out of exports."
                                                    : "Drop images, movies or audio files here.");
    }
    QIcon thumbnail(const Entry &entry) {
        if (!icons.contains(entry.id)) {
            constexpr QSize size{64,42};
            const auto &doc=s.project.doc;
            const auto *source=doc.symbol(entry.id);
            const auto icon=source ? framePreview(symbolDocument(*source,doc.symbols),0,size)
                                   : waveform(entry.pcm,size);
            icons.insert(entry.id,QIcon(icon));
        }
        return icons.value(entry.id);
    }
    void filter(const QString &preferred={}) {
        const QSignalBlocker block(assets);
        const auto marked=selected();
        const auto current=preferred.isEmpty() ? selected().value(0) : preferred;
        const auto query=search->text().trimmed();
        const auto path=folder();
        const bool all=folders->currentRow()==0;
        renameFolder->setEnabled(!path.isEmpty());
        removeFolder->setEnabled(!path.isEmpty());
        assets->clear();
        int row=0;
        auto listing=entries;
        if (sort->currentIndex()) std::stable_sort(listing.begin(),listing.end(),[&](const Entry &a,const Entry &b){
            if (sort->currentIndex()==2 && a.kind!=b.kind) return a.kind<b.kind;
            if (sort->currentIndex()==3 && a.uses!=b.uses) return a.uses>b.uses;
            return a.name.localeAwareCompare(b.name)<0;
        });
        for (const auto &entry : listing) {
            if ((!all && entry.folder!=path && (path.isEmpty() || !entry.folder.startsWith(path+"/"))) || !entry.name.contains(query,Qt::CaseInsensitive) ||
                (type->currentIndex() && type->currentIndex()!=entry.kind+1)) continue;
            if (entry.id==current) row=assets->count();
            auto label=typeName(entry.kind);
            if (all && !entry.folder.isEmpty()) label+="   ·   "+entry.folder;
            auto *item=new QListWidgetItem(thumbnail(entry),entry.name+"\n"+label,assets);
            item->setToolTip(entry.name);
            item->setData(Qt::UserRole,entry.id);
            if (batch->isChecked()) item->setSelected(marked.contains(entry.id));
        }
        if (assets->count()) assets->setCurrentRow(row,batch->isChecked()?QItemSelectionModel::NoUpdate:
            QItemSelectionModel::ClearAndSelect);
        selectionChanged();
        if (!assets->count() && !entries.isEmpty()) status("No matches in this folder.");
    }
    void refresh(const QString &id={},int preferredFolder=-1) {
        if (batch->isChecked()) batch->setChecked(false);
        const auto &doc=s.project.doc;
        entries=assetops::catalog(doc);
        const QSignalBlocker block(folders);
        int index=preferredFolder<0 ? folders->currentRow() : preferredFolder;
        folders->clear();
        folders->addItems({"All assets","Unfiled"});
        for (const auto &name : doc.assetFolders) {
            const auto label=name.contains('/') ? QString(name.count('/')*2,' ')+QStringLiteral("↳ ")+name.section('/',-1):name;
            auto *entry=new QListWidgetItem(label,folders);
            entry->setData(Qt::UserRole,name);
            entry->setToolTip(name);
        }
        folders->setCurrentRow(std::clamp(index,0,folders->count()-1));
        filter(id);
    }
    bool report(const assetops::Result &result) {
        if (!result) status(result.error,true);
        return bool(result);
    }
    void reveal(const QString &id) {
        const QSignalBlocker searchBlock(search), typeBlock(type);
        search->clear();
        type->setCurrentIndex(0);
        const auto all=assetops::catalog(s.project.doc);
        const auto *entry=assetops::findEntry(all,id);
        refresh(id,entry && entry->folder!=folder() ? 0 : -1);
    }
    void importSelection(const QStringList &paths,const QString &location) {
        if (paths.isEmpty()) return;
        preview->stop();
        const auto version=s.version;
        const auto result=assetops::importFiles(s,paths,location,this);
        if (!report(result)) return;
        reveal(result.id);
        status(s.version==version ? "Already in this project. Selected the existing asset." :
                                    "Import complete.");
    }
    void changeFolder(bool create,bool dissolve=false,bool nested=false) {
        preview->stop();
        const auto oldName=create ? QString{} : folder();
        QString name;
        if (dissolve) {
            if (QMessageBox::question(this,"Remove folder","Move all contents to Unfiled and remove this folder and its subfolders?",
                QMessageBox::Yes|QMessageBox::Cancel,QMessageBox::Cancel)!=QMessageBox::Yes) return;
        } else {
            bool ok=false;
            QString suggested=create ? QString("New Folder") : oldName.section('/',-1);
            const auto prefix=nested ? folder()+"/" : QString{};
            for (int i=2;create && s.project.doc.assetFolders.contains(prefix+suggested,Qt::CaseInsensitive);++i)
                suggested=QString("New Folder %1").arg(i);
            name=penPrompt(this,create ? "New folder" : "Rename folder","Folder name",
                           QLineEdit::Normal,suggested,&ok).trimmed();
            if (!ok) return;
            if (name.isEmpty() || name.contains('/')) return status("Choose a folder name without a slash.",true);
            if (nested) name=folder()+"/"+name;
            else if (oldName.contains('/')) name=oldName.left(oldName.lastIndexOf('/')+1)+name;
        }
        if (!report(assetops::changeFolder(s,oldName,name))) return;
        refresh({},dissolve ? 1 : int(s.project.doc.assetFolders.indexOf(name))+2);
    }
    void moveAssets(QString location) {
        const auto result=assetops::move(s,selected(),location);
        if (!report(result)) return;
        refresh(result.id,location.isEmpty() ? 1 : int(s.project.doc.assetFolders.indexOf(location))+2);
    }
    void moveMenu() {
        destinations->clear();
        destinations->addAction("Unfiled",this,[this]{ moveAssets({}); });
        for (const auto &name : std::as_const(s.project.doc.assetFolders))
            destinations->addAction(name,this,[this,name]{ moveAssets(name); });
    }
    QListWidgetItem *dropFolder(const QDropEvent *event) const {
        const auto target=folders->viewport()->mapFrom(this,event->position().toPoint());
        return folders->itemAt(target);
    }
    void dragEnterEvent(QDragEnterEvent *event) override {
        if (event->source()==assets || event->mimeData()->hasUrls()) event->acceptProposedAction();
    }
    void dragMoveEvent(QDragMoveEvent *event) override {
        const auto *dest=dropFolder(event);
        if (event->source()==assets && (!dest || folders->row(dest)==0)) {
            event->ignore();
            return;
        }
        status(dest ? "Move into "+dest->text() : "Drop files to import here.");
        event->acceptProposedAction();
    }
    void dropEvent(QDropEvent *event) override {
        const auto *dest=dropFolder(event);
        const auto path=dest ? dest->data(Qt::UserRole).toString() : folder();
        if (event->source()==assets) {
            if (!dest || folders->row(dest)==0) return;
            // Commit the project edit ourselves, never remove rows in the
            // source QListWidget as a side effect of the drag.
            event->setDropAction(Qt::CopyAction);
            event->accept();
            moveAssets(path);
            return;
        }
        QStringList files;
        for (const auto &url : event->mimeData()->urls()) if (url.isLocalFile()) files.append(url.toLocalFile());
        if (files.isEmpty()) return;
        event->setDropAction(Qt::CopyAction);
        event->accept();
        importSelection(files,path);
    }
public:
    QString toEdit;
    AssetLocation location;
    AssetBrowser(QWidget *parent,Session &session) : QDialog(parent),s(session) {
        setWindowTitle("Project assets");
        setAcceptDrops(true);
        resize(850,488);
        auto *body=new QVBoxLayout(this);
        body->setContentsMargins(16,16,16,16);
        body->setSpacing(14);
        auto *head=new QHBoxLayout;
        body->addLayout(head);
        search->setPlaceholderText("Search assets");
        search->setAccessibleName("Search assets");
        penText(search);
        search->setClearButtonEnabled(true);
        search->setAcceptDrops(false);
        type->addItems({"All types","Animation","Images","Audio","Video"});
        type->setAccessibleName("Asset type");
        type->setMinimumWidth(120);
        head->addWidget(search,1);
        head->addWidget(type);
        sort->setAccessibleName("Asset order");
        sort->addItems({"Original order","Name","Type","Most used"});
        head->addWidget(sort);
        auto *view=button(head,"Grid");
        view->setCheckable(true);
        connect(view,&QPushButton::toggled,this,[this,view](bool grid) {
            view->setText(grid?"List":"Grid");
            assets->setViewMode(grid?QListView::IconMode:QListView::ListMode);
            assets->setMovement(QListView::Static);
            assets->setResizeMode(QListView::Adjust);
            assets->setGridSize(grid?QSize(140,106):QSize());
            assets->setDragDropMode(batch->isChecked()?QAbstractItemView::NoDragDrop:QAbstractItemView::DragOnly);
        });
        connect(sort,&QComboBox::currentIndexChanged,this,[this]{filter();});
        auto *add=button(head,"Import files…");
        auto *content=new QHBoxLayout;
        content->setSpacing(14);
        body->addLayout(content,1);

        auto *left=new QVBoxLayout;
        content->addLayout(left);
        left->addWidget(caption("FOLDERS"));
        folders->setFixedWidth(142);
        left->addWidget(folders,1);
        auto *folderTools=new QHBoxLayout;
        left->addLayout(folderTools);
        auto *create=button(folderTools,"+ Folder");
        auto *options=button(folderTools,"…");
        options->setAccessibleName("Folder options");
        auto *menu=new QMenu(options);
        options->setMenu(menu);
        auto *nested=menu->addAction("New subfolder…",this,[this]{changeFolder(true,false,true);});
        connect(menu,&QMenu::aboutToShow,this,[this,nested]{nested->setEnabled(!folder().isEmpty());});
        renameFolder=menu->addAction("Rename folder…");
        removeFolder=menu->addAction("Remove folder…");

        auto *middle=new QVBoxLayout;
        content->addLayout(middle,1);
        auto *selection=new QHBoxLayout;
        middle->addLayout(selection);
        selection->addWidget(total,1);
        clear=button(selection,"Clear");
        clear->setObjectName("assetClear");
        clear->hide();
        batch=button(selection,"Select");
        batch->setObjectName("assetSelect");
        batch->setCheckable(true);
        connect(clear,&QPushButton::clicked,assets,&QListWidget::clearSelection);
        connect(batch,&QPushButton::toggled,this,[this](bool on){
            pressed=QPersistentModelIndex();
            batch->setText(on?"Done":"Select");
            clear->setVisible(on);
            assets->setDragDropMode(on?QAbstractItemView::NoDragDrop:QAbstractItemView::DragOnly);
            if (on && assets->selectedItems().size()==1) assets->clearSelection();
            if (!on) {
                const QSignalBlocker block(assets);
                for (int i=0;i<assets->count();++i) assets->item(i)->setData(Qt::CheckStateRole,{});
            }
            selectionChanged();
        });
        assets->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
        assets->viewport()->installEventFilter(this);
        assets->setIconSize({64,42});
        assets->setMinimumWidth(316);
        assets->setSelectionMode(QAbstractItemView::ExtendedSelection);
        assets->setDragDropMode(QAbstractItemView::DragOnly);
        assets->setDefaultDropAction(Qt::CopyAction);
        middle->addWidget(assets,1);
        auto *tools=new QHBoxLayout;
        middle->addLayout(tools);
        rename=button(tools,"Rename…");
        duplicate=button(tools,"Duplicate");
        move=button(tools,"Move");
        move->setMenu(destinations);
        remove=button(tools,"Remove");
        auto *right=new QVBoxLayout;
        right->addWidget(caption("PREVIEW"));
        right->addWidget(preview,1);
        instances=button(right,"Placements");
        instances->setCheckable(true);
        instances->setObjectName("assetInstances");
        instances->setToolTip("Show all placements. Click one to open its scene or symbol.");
        locations->setObjectName("assetLocations");
        locations->setFixedHeight(108);
        locations->setFixedWidth(preview->width());
        locations->hide();
        right->addWidget(locations);
        connect(instances,&QPushButton::toggled,this,[this](bool visible){
            locations->setVisible(visible);
            showLocations();
        });
        auto locate=[this](QListWidgetItem *row){
            const int i=locations->row(row);
            if (i<0 || i>=targets.size()) return;
            location=targets.at(i);
            accept();
        };
        connect(locations,&QListWidget::itemClicked,this,locate);
        connect(locations,&QListWidget::itemActivated,this,locate);
        content->addLayout(right);
        auto *bottom=new QHBoxLayout;
        body->addLayout(bottom);
        auto *close=button(bottom,"Close");
        auto *share=button(bottom,"Exchange");
        auto *exchangeMenu=new QMenu(share);
        share->setMenu(exchangeMenu);
        exchangeMenu->addAction("Export selection…",this,[this]{
            const auto ids=selected();
            if (ids.isEmpty()) return status("Select assets to share.",true);
            auto path=QFileDialog::getSaveFileName(this,"New asset library","Assets.celproj","Pluto project (*.celproj)");
            if (path.isEmpty()) return;
            if (!path.endsWith(".celproj",Qt::CaseInsensitive)) path+=".celproj";
            const auto result=assetops::saveAssets(s.project.doc,ids,path);
            status(result?"Library saved.":result.error,!result);
        });
        exchangeMenu->addAction("Import library from project…",this,[this]{
            auto path=QFileDialog::getExistingDirectory(this,"Choose a .celproj folder");
            if (path.isEmpty()) return;
            auto result=assetops::mergeAssets(s,path,folder());
            if (report(result)) refresh(result.id);
        });
        notice->setTextFormat(Qt::PlainText);
        notice->setAccessibleName("Asset status");
        notice->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Preferred);
        bottom->addWidget(notice,1);
        edit=button(bottom,"Edit source");
        placeMore=button(bottom,"Place and continue");
        placeMore->setObjectName("assetPlaceMore");
        connect(placeMore,&QPushButton::clicked,this,[this]{
            const auto result=assetops::place(s,selected().value(0));
            if (!report(result)) return;
            refresh(result.id);
            status(QString("Placed at frame %1. Each placement has its own Undo.").arg(s.target.frame+1));
        });
        insert=button(bottom,QString("Place at frame %1").arg(s.target.frame+1));
        insert->setObjectName("accent");
        connect(close,&QPushButton::clicked,this,&QDialog::reject);
        connect(add,&QPushButton::clicked,this,[this] {
            preview->stop();
            const auto paths=QFileDialog::getOpenFileNames(this,"Import project assets",{},
                "Project media (*.png *.jpg *.jpeg *.bmp *.tif *.tiff *.gif *.webp *.heif *.heic *.mp4 *.m4v *.mov *.webm *.wav *.mp3 *.aif *.aiff *.m4a *.aac *.flac *.ogg *.opus)");
            importSelection(paths,folder());
        });
        connect(create,&QPushButton::clicked,this,[this]{ changeFolder(true); });
        connect(renameFolder,&QAction::triggered,this,[this]{ changeFolder(false); });
        connect(removeFolder,&QAction::triggered,this,[this]{ changeFolder(false,true); });
        connect(folders,&QListWidget::currentRowChanged,this,[this]{ filter(); });
        connect(assets,&QListWidget::itemSelectionChanged,this,&AssetBrowser::selectionChanged);
        connect(assets,&QListWidget::itemChanged,this,[this](QListWidgetItem *row){
            if (batch->isChecked()) row->setSelected(row->checkState()==Qt::Checked);
        });
        connect(assets,&QListWidget::itemActivated,this,[this]{ if (!batch->isChecked()) insert->click(); });
        connect(search,&QLineEdit::textChanged,this,[this]{ filter(); });
        connect(type,&QComboBox::currentIndexChanged,this,[this]{ filter(); });
        connect(destinations,&QMenu::aboutToShow,this,&AssetBrowser::moveMenu);
        connect(rename,&QPushButton::clicked,this,[this] {
            const auto *entry=item();
            if (!entry) return;
            preview->stop();
            bool ok=false;
            const auto name=penPrompt(this,"Rename asset","Name",QLineEdit::Normal,entry->name,&ok);
            if (!ok) return;
            const auto result=assetops::rename(s,entry->id,name);
            if (report(result)) reveal(result.id);
        });
        connect(duplicate,&QPushButton::clicked,this,[this] {
            const auto result=assetops::duplicate(s,selected().value(0));
            if (report(result)) reveal(result.id);
        });
        connect(remove,&QPushButton::clicked,this,[this] {
            preview->stop();
            if (QMessageBox::question(this,"Remove asset","Remove this asset from the project?",
                    QMessageBox::Yes|QMessageBox::Cancel,QMessageBox::Cancel)!=QMessageBox::Yes) return;
            const auto id=selected().value(0);
            if (report(assetops::remove(s,id))) { icons.remove(id); refresh(); }
        });
        connect(edit,&QPushButton::clicked,this,[this] {
            const auto *entry=item();
            if (entry && entry->kind!=assetops::Sound) {
                toEdit=entry->id;
                accept();
            }
        });
        connect(insert,&QPushButton::clicked,this,[this] {
            if (report(assetops::place(s,selected().value(0)))) accept();
        });
        refresh(s.row().instance.source,0);
    }
};
} // namespace
QString assetDialog(QWidget *parent,Session &s,AssetLocation *locate) {
    AssetBrowser browser(parent,s);
    browser.exec();
    if (locate) *locate=browser.location;
    return browser.toEdit;
}
} // namespace cel
