#include "video.h"
#include "sound.h"
#include <QtWidgets>
#include <cmath>

namespace cel {
namespace {
constexpr int MaxDurationMs=MaxClipSamples*1000LL/SampleRate;
const QStringList inputOptions{"-protocol_whitelist","file","-enable_drefs","0",
                               "-max_pixels","67108864","-f","mov"};

QString probePath() {
    const auto dir=QFileInfo(ffmpegPath()).absolutePath();
    const auto alongside=QStandardPaths::findExecutable("ffprobe",{dir});
    return alongside.isEmpty() ? QStandardPaths::findExecutable("ffprobe") : alongside;
}

// Consume each output chunk as it arrives. The movie stays local and FFmpeg
// never receives a shell command, URL, or user-supplied filter expression.
template<class Receive>
bool run(QWidget *parent,const QString &label,const QString &program,const QStringList &args,
         int timeoutMs,QString &error,Receive receive) {
    QProcess process;
    QEventLoop loop;
    QTimer timeout;
    QByteArray diagnostics;
    std::unique_ptr<QProgressDialog> progress;
    if (parent) {
        progress=std::make_unique<QProgressDialog>(label,"Cancel",0,0,parent);
        progress->setWindowModality(Qt::ApplicationModal);
        QTimer::singleShot(200,progress.get(),&QWidget::show);
        QObject::connect(progress.get(),&QProgressDialog::canceled,&process,&QProcess::kill);
    }
    QObject::connect(&process,&QProcess::readyReadStandardOutput,&loop,[&] {
        const auto chunk=process.readAllStandardOutput();
        if (error.isEmpty() && !receive(chunk,progress.get())) process.kill();
    });
    QObject::connect(&process,&QProcess::readyReadStandardError,&loop,[&] {
        diagnostics+=process.readAllStandardError().left(512-diagnostics.size());
    });
    QObject::connect(&process,&QProcess::finished,&loop,&QEventLoop::quit);
    QObject::connect(&process,&QProcess::errorOccurred,&loop,[&](QProcess::ProcessError e) {
        if (e==QProcess::FailedToStart) {
            error=process.errorString();
            loop.quit();
        }
    });
    timeout.setSingleShot(true);
    QObject::connect(&timeout,&QTimer::timeout,&loop,[&] {
        error="Reading the movie timed out. Try a shorter range or smaller size.";
        process.kill();
    });
    timeout.start(timeoutMs);
    process.start(program,args,QIODevice::ReadOnly);
    if (process.state()!=QProcess::NotRunning) loop.exec();
    if (progress && progress->wasCanceled()) {
        error.clear();
        return false;
    }
    if (error.isEmpty() && (process.exitStatus()!=QProcess::NormalExit || process.exitCode()!=0))
        error="Could not read the movie. "+QString::fromUtf8(diagnostics).trimmed();
    return error.isEmpty();
}

QSize displaySize(const QJsonObject &stream) {
    double width=stream["width"].toInt(),height=stream["height"].toInt();
    const auto ratio=stream["sample_aspect_ratio"].toString().split(':');
    if (ratio.size()==2 && ratio[0].toInt()>0 && ratio[1].toInt()>0)
        width*=double(ratio[0].toInt())/ratio[1].toInt();
    if (width<1 || height<1 || width>65536 || height>65536) return {};
    QSize size(qRound(width),qRound(height));
    for (const auto &data : stream["side_data_list"].toArray())
        if (data.toObject()["rotation"].toInt()%180!=0) size.transpose();
    return size;
}

QSize fitted(QSize src,QSize box) {
    if (box.isEmpty()) box={MaxDimension,MaxDimension};
    if (src.width()<=box.width() && src.height()<=box.height()) return src;
    const auto scaled=src.scaled(box,Qt::KeepAspectRatio);
    return scaled.expandedTo({1,1});
}

QStringList decodeArgs(const QString &path,int startMs,bool video) {
    QStringList args{"-v","error","-nostdin","-xerror","-threads","2","-filter_threads","1"};
    args+=inputOptions;
    if (startMs) {
        args << "-ss" << QString::number(startMs/1000.,'f',3);
        // Retain pre-roll. The fps filter selects the picture already visible
        // at the in point even when it lands between two VFR presentations.
        if (video) args << "-noaccurate_seek";
    }
    args << "-i" << QFileInfo(path).absoluteFilePath();
    return args;
}

int frameCount(int ms,int fps) {
    // Reported durations are rounded to milliseconds. Do not manufacture a
    // final frame when an exact frame boundary rounds a fraction of a ms up.
    return std::max(1,((ms*2-1)*fps+1999)/2000);
}

bool pictures(const QString &path,const VideoOptions &o,QSize size,VideoTrack &track,
              QString &error,QWidget *parent) {
    const int count=frameCount(o.durationMs,o.fps);
    const auto filter=QString("fps=%1:start_time=0:round=up:eof_action=pass,scale=%2:%3,setsar=1")
        .arg(o.fps).arg(size.width()).arg(size.height());
    auto args=decodeArgs(path,o.startMs,true);
    args << "-map" << "0:V:0" << "-vf" << filter << "-frames:v" << QString::number(count)
         << "-threads" << "2" << "-c:v" << "mjpeg" << "-q:v" << "3" << "-pix_fmt" << "yuvj444p"
         << "-f" << "mpjpeg" << "pipe:1";

    // Multipart JPEG gives us an explicit byte length for each indexed frame,
    // so we can enforce the budget without staging raw frames or temporary files.
    track.size=size;
    QByteArray data;
    QSet<QByteArray> distinct;
    qsizetype total=0;
    const auto ok=run(parent,"Importing video…",ffmpegPath(),args,180000,error,
        [&](const QByteArray &chunk,QProgressDialog *progress) {
            data+=chunk;
            while (true) {
                const auto header=data.first(std::min<qsizetype>(512,data.size()));
                const auto end=header.indexOf("\r\n\r\n");
                if (end<0 && data.size()<512) break;
                constexpr QByteArrayView key="Content-length: ";
                const auto field=header.indexOf(key);
                const auto start=field+key.size();
                const int length=field<0 || end<=start ? 0 : header.mid(start,end-start).toInt();
                if (length<1 || length>MaxVideoBytes || track.frames.size()>=count) {
                    error="The decoder returned an invalid picture stream.";
                    return false;
                }
                if (data.size()<end+4+length) break;
                // Holds and duplicated VFR samples share one compressed image.
                const auto picture=data.mid(end+4,length);
                auto found=distinct.constFind(picture);
                if (found==distinct.cend()) {
                    total+=length;
                    if (total>MaxVideoBytes) {
                        error="Video exceeds 256 MiB. Choose a shorter range, smaller size or lower frame rate.";
                        return false;
                    }
                    found=distinct.insert(picture);
                }
                track.frames.append(*found);
                data.remove(0,end+4+length);
                if (progress && track.frames.size()%10==0)
                    progress->setLabelText(QString("Importing video… %1 of %2 frames").arg(track.frames.size()).arg(count));
            }
            return true;
        });
    if (ok && (track.frames.size()!=count || track.image(0).isNull()))
        error="Could not read every requested picture. Try a shorter range or check the movie.";
    return ok && error.isEmpty();
}

bool soundtrack(const QString &path,const VideoOptions &o,AudioClip &clip,QString &error,QWidget *parent) {
    const int samples=qRound(o.durationMs*double(SampleRate)/1000);
    // first_pts also preserves initial silence when the sound starts later.
    auto args=decodeArgs(path,o.startMs,false);
    args << "-map" << "0:a:0" << "-af"
         << QString("aresample=%1:async=1:first_pts=0,atrim=end_sample=%2").arg(SampleRate).arg(samples)
         << "-ac" << "1" << "-ar" << QString::number(SampleRate) << "-f" << "s16le" << "pipe:1";
    const auto ok=run(parent,"Extracting audio…",ffmpegPath(),args,60000,error,
        [&](const QByteArray &chunk,QProgressDialog *) {
            if (clip.pcm.size()+chunk.size()>2*samples) {
                error="Audio exceeds the selected duration.";
                return false;
            }
            clip.pcm+=chunk;
            return true;
        });
    if (ok && (clip.pcm.isEmpty() || clip.pcm.size()%2))
        error="There is no usable sound in this range. Try video only.";
    clip.count=int(clip.pcm.size()/2);
    return ok && error.isEmpty();
}

QString availableName(const Document &doc,const QString &path) {
    auto names=doc.excludedSources;
    for (const auto &symbol : doc.symbols) names.append(symbol.scene.sceneName);
    for (const auto &asset : doc.audioAssets) names.append(asset.name);
    auto base=QFileInfo(path).completeBaseName().trimmed();
    if (base.isEmpty()) base="Movie";
    auto name=base;
    for (int i=2;names.contains(name,Qt::CaseInsensitive);++i) name=base+" "+QString::number(i);
    return name;
}

bool insert(Session &s,const QString &path,const VideoInfo &info,VideoOptions o,QString &error,
            const QString &folder,QWidget *parent) {
    const auto version=s.version;
    auto doc=s.project.doc;
    auto target=s.target;
    const int end=o.audioOnly && info.hasAudio ? info.audioDurationMs : info.durationMs;
    if (!o.durationMs && o.startMs>=0) o.durationMs=end-o.startMs;
    if (o.startMs<0 || o.durationMs<1 || o.durationMs>MaxDurationMs || o.startMs>end-o.durationMs)
        error="Select a range within the movie up to 120 seconds long.";
    else if (!folder.isEmpty() && !doc.assetFolders.contains(folder))
        error="Select an existing asset folder.";
    else if (o.audioOnly) {
        if (!info.hasAudio) error="This movie has no soundtrack.";
        else if (doc.audioAssets.size()>=MaxAudioAssets) error="The sound library is full.";
        else if (o.place && doc.audio.size()>=32) error="A timeline can hold up to 32 sounds.";
    } else if (doc.symbols.size()+doc.excludedSources.size()>=MaxSymbols)
        error="The project library is full. Remove an unused source first.";
    else if (o.place && doc.layers.size()>=MaxLayers) error="Remove a layer or import to the library only.";
    else if (!Document::supports(o.fit==QSize{} ? QSize(1,1) : o.fit,o.fps) ||
             !(o.opacity>=0 && o.opacity<=1) || frameCount(o.durationMs,o.fps)>MaxVideoFrames)
        error=QString("Choose 1–%1 fps, a size up to %2 px and opacity from 0 to 100%.").arg(MaxFps).arg(MaxDimension);
    if (!error.isEmpty()) return false;

    const auto name=availableName(doc,path);
    const auto id=QUuid::createUuid().toString(QUuid::WithoutBraces);
    const int frames=o.audioOnly ? frameCount(o.durationMs,doc.fps) :
        (frameCount(o.durationMs,o.fps)*doc.fps+o.fps-1)/o.fps;
    if (o.place) {
        if (target.frame+frames>MaxFrames) {
            error="The clip would exceed the timeline limit. Choose an earlier frame or shorter range.";
            return false;
        }
        doc.length=std::max(doc.length,target.frame+frames);
    }

    VideoTrack track;
    if (!o.audioOnly && !pictures(path,o,fitted(info.size,o.fit),track,error,parent)) return false;
    AudioClip audio;
    audio.name=name;
    if ((o.audioOnly || o.includeAudio) && info.hasAudio && !soundtrack(path,o,audio,error,parent)) return false;
    if (o.audioOnly) {
        doc.audioAssets.append({id,name,folder,audio.pcm});
        if (o.place) {
            audio.start=frameSample(target.frame,doc.fps);
            doc.audio.append(std::move(audio));
        }
    } else {
        Symbol source{id,{},track.size,o.fps,folder};
        source.video=true;
        source.scene.sceneName=name;
        source.scene.length=int(track.frames.size());
        Layer picture{source.scene.nextId++,"Picture",true,false,{}};
        picture.video=std::move(track);
        source.scene.layers.append(std::move(picture));
        if (audio.count) source.scene.audio.append(std::move(audio));
        doc.symbols.append(std::move(source));
        if (o.place) {
            // Keep the overlay outside groups so the playhead always maps
            // directly to the first imported frame, even in a retimed group.
            Layer instance{doc.nextId++,name,true,false,{}};
            instance.instance.source=id;
            instance.instance.start=target.frame;
            instance.instance.mode=Playback::Once;
            instance.referenceOnly=o.referenceOnly;
            instance.opacity=o.opacity;
            doc.layers.prepend(std::move(instance));
            target.row=target.art=0;
        }
    }
    if (s.version!=version) error="The project changed during import. Try again.";
    else if (!fitsStorage(doc,error)) return false;
    else if (!s.commit(std::move(doc),target)) error="Could not add this movie to the project.";
    return error.isEmpty();
}
} // namespace

bool isVideoFile(const QString &path) {
    static const QStringList formats{"mp4","m4v","mov"};
    return formats.contains(QFileInfo(path).suffix(),Qt::CaseInsensitive);
}

std::optional<VideoInfo> probeVideo(const QString &path,QString &error,QWidget *parent) {
    error.clear();
    const QFileInfo file(path);
    const auto probe=probePath();
    if (!isVideoFile(path) || !file.isFile() || !file.isReadable())
        error="Choose a readable local MP4, M4V or MOV file.";
    else if (ffmpegPath().isEmpty() || probe.isEmpty()) error="Install FFmpeg and ffprobe to import movies.";
    if (!error.isEmpty()) return {};

    QStringList args{"-v","error"};
    args+=inputOptions;
    args << "-show_entries"
         << "format=duration,start_time:stream=codec_type,codec_name,width,height,duration,start_time,sample_aspect_ratio:"
            "stream_disposition=attached_pic,timed_thumbnails:stream_side_data=rotation"
         << "-of" << "json" << file.absoluteFilePath();
    QByteArray metadata;
    if (!run(parent,"Reading movie…",probe,args,15000,error,
        [&](const QByteArray &chunk,QProgressDialog *) {
            if (metadata.size()+chunk.size()>1024*1024) {
                error="This movie has too many tracks.";
                return false;
            }
            metadata+=chunk;
            return true;
        })) return {};
    const auto root=QJsonDocument::fromJson(metadata).object();
    const auto format=root["format"].toObject();
    VideoInfo info;
    auto endMs=[&](const QJsonObject &stream) {
        double seconds=stream["duration"].toString().toDouble();
        if (seconds>0)
            seconds+=stream["start_time"].toString().toDouble()-format["start_time"].toString().toDouble();
        else seconds=format["duration"].toString().toDouble();
        if (!(seconds>0 && seconds<=2147483)) return 0;
        return std::max(1,qRound(seconds*1000));
    };
    for (const auto &entry : root["streams"].toArray()) {
        const auto stream=entry.toObject();
        const auto flags=stream["disposition"].toObject();
        if (stream["codec_type"]=="audio" && !info.hasAudio) {
            info.hasAudio=true;
            info.audioDurationMs=endMs(stream);
        }
        if (!info.size.isEmpty() || stream["codec_type"]!="video" ||
            flags["attached_pic"].toInt() || flags["timed_thumbnails"].toInt()) continue;
        info.size=displaySize(stream);
        info.codec=stream["codec_name"].toString().toUpper();
        info.durationMs=endMs(stream);
    }
    if (info.size.isEmpty() || !info.durationMs)
        error="No readable video track with a known duration. Try an H.264 movie.";
    if (!error.isEmpty()) return {};
    if (info.hasAudio && !info.audioDurationMs) info.audioDurationMs=info.durationMs;
    return info;
}

bool importVideo(Session &s,const QString &path,const VideoOptions &options,QString &error,
                 const QString &folder,QWidget *parent) {
    const auto info=probeVideo(path,error,parent);
    return info && insert(s,path,*info,options,error,folder,parent);
}

bool videoDialog(QWidget *parent,Session &s,QString path,QString folder,bool placeByDefault) {
    const QString title="Import video";
    if (path.isEmpty()) path=QFileDialog::getOpenFileName(parent,title,{},"Movie (*.mp4 *.m4v *.mov)");
    if (path.isEmpty()) return false;
    QString error;
    const auto info=probeVideo(path,error,parent);
    if (!info) {
        if (!error.isEmpty()) QMessageBox::warning(parent,title,error);
        return false;
    }

    QDialog dialog(parent);
    dialog.setWindowTitle(title);
    dialog.setMinimumWidth(472);
    auto *layout=new QVBoxLayout(&dialog);
    layout->setSpacing(12);
    auto *header=new QHBoxLayout;
    layout->addLayout(header);
    VideoTrack poster;
    VideoOptions still;
    still.durationMs=1;
    if (pictures(path,still,fitted(info->size,{160,90}),poster,error,parent)) {
        auto *preview=new QLabel;
        preview->setPixmap(QPixmap::fromImage(poster.image(0)));
        header->addWidget(preview);
    }
    // A missing poster should still allow extraction of a usable soundtrack.
    if (!error.isEmpty()) error.clear();
    else if (poster.frames.isEmpty()) return false;
    auto *summary=new QVBoxLayout;
    summary->setSpacing(4);
    header->addLayout(summary,1);
    const auto name=QFileInfo(path).fileName();
    auto *file=new QLabel;
    file->setTextFormat(Qt::PlainText);
    file->setText(file->fontMetrics().elidedText(name,Qt::ElideMiddle,260));
    file->setStyleSheet("font-weight:600;font-size:14px");
    summary->addWidget(file);
    summary->addWidget(new QLabel(QString("%1   ·   %2 × %3   ·   %4 s")
        .arg(info->codec).arg(info->size.width()).arg(info->size.height()).arg(info->durationMs/1000.,0,'f',3)));
    summary->addWidget(new QLabel(info->hasAudio ? "Soundtrack available" : "Silent movie"));

    auto *form=new QFormLayout;
    form->setFieldGrowthPolicy(QFormLayout::ExpandingFieldsGrow);
    layout->addLayout(form);
    auto *mode=new QComboBox;
    mode->setObjectName("videoMode");
    if (info->hasAudio) mode->addItem("Video and linked audio","both");
    mode->addItem("Video only","picture");
    if (info->hasAudio) mode->addItem("Audio only","audio");
    form->addRow("Import",mode);
    auto seconds=[&](QString label,QString field,int minimum,int maximum) {
        auto *box=new QDoubleSpinBox;
        box->setObjectName(field);
        box->setDecimals(3);
        box->setRange(minimum/1000.,maximum/1000.);
        box->setSingleStep(.1);
        box->setSuffix(" s");
        box->setKeyboardTracking(false);
        form->addRow(label,box);
        return box;
    };
    auto *start=seconds("Start in movie","videoStart",0,info->durationMs-1);
    auto *duration=seconds("Duration","videoDuration",1,std::min(MaxDurationMs,info->durationMs));
    duration->setValue(duration->maximum());
    auto *size=new QComboBox;
    size->setObjectName("videoSize");
    size->addItem("Fit camera frame",s.project.doc.outputSize());
    size->addItem("Original size (up to 4096 px)",QSize(MaxDimension,MaxDimension));
    size->addItem("Up to 1920 × 1080",QSize(1920,1080));
    size->addItem("Up to 1280 × 720",QSize(1280,720));
    size->addItem("Up to 960 × 540",QSize(960,540));
    form->addRow("Picture size",size);
    auto *fps=new QSpinBox;
    fps->setObjectName("videoFps");
    fps->setRange(1,MaxFps);
    fps->setSuffix(" fps");
    fps->setValue(s.project.doc.fps);
    form->addRow("Clip rate",fps);
    auto *place=new QCheckBox(QString("Place at frame %1").arg(s.target.frame+1));
    place->setObjectName("videoPlace");
    place->setChecked(placeByDefault);
    form->addRow("Timeline",place);
    auto *reference=new QCheckBox("Reference only · omit picture and sound on export");
    reference->setObjectName("videoReference");
    reference->setChecked(true);
    form->addRow("",reference);
    auto *opacity=new QSpinBox;
    opacity->setObjectName("videoOpacity");
    opacity->setRange(0,100);
    opacity->setSuffix("%");
    opacity->setValue(45);
    form->addRow("Layer opacity",opacity);
    auto *details=new QLabel;
    details->setWordWrap(true);
    details->setMinimumHeight(48);
    layout->addWidget(details);
    auto *buttons=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel);
    buttons->button(QDialogButtonBox::Ok)->setText("Import");
    buttons->button(QDialogButtonBox::Ok)->setObjectName("accent");
    layout->addWidget(buttons);
    QObject::connect(buttons,&QDialogButtonBox::accepted,&dialog,&QDialog::accept);
    QObject::connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
    VideoOptions o;
    auto refresh=[&] {
        const QSignalBlocker startBlock(start),durationBlock(duration);
        const bool toEnd=duration->value()==duration->maximum();
        o.audioOnly=mode->currentData()=="audio";
        const int end=o.audioOnly ? info->audioDurationMs : info->durationMs;
        start->setMaximum((end-1)/1000.);
        o.startMs=qRound(start->value()*1000);
        duration->setMaximum(std::min(MaxDurationMs,end-o.startMs)/1000.);
        if (toEnd) duration->setValue(duration->maximum());
        o.durationMs=qRound(duration->value()*1000);
        o.includeAudio=mode->currentData()=="both";
        o.fit=size->currentData().toSize();
        o.fps=fps->value();
        o.place=place->isChecked();
        o.referenceOnly=reference->isChecked();
        o.opacity=opacity->value()/100.;
        fps->setEnabled(!o.audioOnly);
        size->setEnabled(!o.audioOnly);
        reference->setEnabled(!o.audioOnly && o.place);
        opacity->setEnabled(!o.audioOnly && o.place);
        const auto target=fitted(info->size,o.fit);
        details->setText(o.audioOnly
            ? "Saves a reusable mono sound at 44.1 kHz. Select up to 120 seconds."
            : QString("Saves a reusable clip with %1 opaque JPEG frames at %2 × %3. "
                      "Select up to 120 seconds. Projects hold up to 256 MiB of video.")
                .arg(frameCount(o.durationMs,o.fps)).arg(target.width()).arg(target.height()));
    };
    QObject::connect(reference,&QCheckBox::toggled,&dialog,[&](bool on) {
        if (opacity->value()==(on ? 100 : 45)) opacity->setValue(on ? 45 : 100);
        refresh();
    });
    QObject::connect(mode,&QComboBox::currentIndexChanged,&dialog,refresh);
    QObject::connect(size,&QComboBox::currentIndexChanged,&dialog,refresh);
    QObject::connect(fps,&QSpinBox::valueChanged,&dialog,refresh);
    QObject::connect(place,&QCheckBox::toggled,&dialog,refresh);
    QObject::connect(opacity,&QSpinBox::valueChanged,&dialog,refresh);
    QObject::connect(start,&QDoubleSpinBox::valueChanged,&dialog,refresh);
    QObject::connect(duration,&QDoubleSpinBox::valueChanged,&dialog,refresh);
    refresh();
    while (dialog.exec()==QDialog::Accepted) {
        refresh();
        error.clear();
        if (insert(s,path,*info,o,error,folder,parent)) return true;
        if (error.isEmpty()) return false;
        QMessageBox::warning(parent,title,error);
    }
    return false;
}
} // namespace cel
