#include "video.h"
#include "sound.h"
#include <QtWidgets>
#include <iostream>
#include <stdexcept>
using namespace cel;

namespace {
#define CHECK(expr) do { if (!(expr)) throw std::runtime_error("Line "+std::to_string(__LINE__)+" " #expr); } while (false)

QByteArray encode(const QStringList &args) {
    QProcess p;
    p.start(ffmpegPath(),QStringList{"-v","error","-nostdin","-threads","2"}+args);
    CHECK(p.waitForFinished(20000));
    if (p.exitCode()!=0) throw std::runtime_error(p.readAllStandardError().constData());
    return p.readAllStandardOutput();
}

Session scene() {
    auto doc=Document::create(false,{96,64},20,"Test",8);
    doc.assetFolders={"Study"};
    return {Project{std::move(doc),{},0},{0,4,0},{},{},{},{}};
}

void placeReference(const QString &path) {
    auto s=scene();
    QString error;
    const auto info=probeVideo(path,error);
    CHECK(info && info->hasAudio && info->codec=="H264" && info->size==QSize(96,64));
    CHECK(info->durationMs==1000);
    VideoOptions o;
    o.startMs=400;
    o.durationMs=600;
    o.fps=10;
    o.fit={48,48};
    if (!importVideo(s,path,o,error,"Study")) throw std::runtime_error(error.toStdString());
    CHECK(s.version==1 && s.before.size()==1);
    auto &doc=s.project.doc;
    CHECK(doc.valid() && doc.symbols.size()==1 && doc.layers.size()==2 && doc.length==16);
    CHECK(doc.audio.isEmpty() && doc.audioAssets.isEmpty());
    const auto &source=doc.symbols.first();
    CHECK(source.video && source.folder=="Study" && source.size==QSize(48,32));
    CHECK(source.fps==10 && source.scene.length==6 && source.scene.layers.size()==1);
    const auto &row=doc.layers.first();
    CHECK(row.referenceOnly && row.opacity==.45 && row.instance.source==source.id);
    CHECK(row.instance.start==4 && row.instance.mode==Playback::Once && !row.instance.matchFrames);
    const auto &track=source.scene.layers.first().video;
    CHECK(track && track->frames.size()==6 && track->size==source.size);
    CHECK(track->frames[0].constData()==track->frames[1].constData());
    CHECK(track->image(-1).isNull() && track->image(6).isNull());
    // The trim starts in the gap between .2 s and .7 s. The last red frame
    // must remain on screen until blue is actually presented at .7 s.
    for (int index : {5,0,3,2,4,1,5,0}) {
        const auto color=track->image(index).pixelColor(24,16);
        CHECK(index<3 ? color.red()>240 && color.blue()<10 : color.blue()>240 && color.red()<10);
        for (int frame : {4+2*index,5+2*index}) {
            const auto preview=doc.image(frame,true).pixelColor(48,32);
            CHECK(preview.alpha()>=112 && preview.alpha()<=116);
            CHECK(index<3 ? preview.red()>240 : preview.blue()>240);
            CHECK(doc.image(frame).pixelColor(48,32).alpha()==0);
        }
    }
    CHECK(doc.image(3,true).pixelColor(48,32).alpha()==0 && doc.image(16,true).pixelColor(48,32).alpha()==0);
    CHECK(source.scene.audio.size()==1 && source.scene.audio.first().count==26460);
    CHECK(!doc.hasSound() && doc.hasSound(true));
    const auto &pcm=source.scene.audio.first().pcm;
    CHECK(pcm!=QByteArray(pcm.size(),0));
    CHECK(doc.mix(doc.fps,true)==QByteArray(frameSample(4,doc.fps)*2,0)+pcm);
    doc.layers.first().audioMuted=true;
    CHECK(!doc.hasSound(true) && doc.image(4,true).pixelColor(48,32).alpha()>0);
    doc.layers.first().audioMuted=false;
    doc.layers.first().referenceOnly=false;
    CHECK(doc.mix(doc.fps)==doc.mix(doc.fps,true) && doc.image(4).pixelColor(48,32).alpha()>0);
    doc.layers.first().referenceOnly=true;

    QTemporaryDir dir;
    CHECK(dir.isValid() && save(dir.path(),s.project,error));
    const auto restored=load(dir.path(),error);
    CHECK(restored && restored->doc.valid() && restored->doc.symbols.first().video);
    CHECK(restored->doc.image(10,true)==doc.image(10,true));
    CHECK(restored->doc.image(4)==doc.image(4));
    CHECK(restored->doc.mix(doc.fps,true)==doc.mix(doc.fps,true));
    CHECK(s.history(true) && doc.symbols.isEmpty() && doc.layers.size()==1 && doc.length==8);
    CHECK(s.history(false) && doc.symbols.size()==1 && doc.layers.size()==2 && doc.length==16);
}

void audioOnly(const QString &path) {
    auto s=scene();
    VideoOptions o;
    o.audioOnly=true;
    o.startMs=100;
    o.durationMs=300;
    QString error;
    const auto info=probeVideo(path,error);
    CHECK(info && info->audioDurationMs>info->durationMs);
    CHECK(importVideo(s,path,o,error,"Study"));
    const auto &doc=s.project.doc;
    CHECK(doc.symbols.isEmpty() && doc.layers.size()==1 && doc.length==10);
    CHECK(doc.audioAssets.size()==1 && doc.audio.size()==1);
    CHECK(doc.audioAssets.first().folder=="Study" && doc.audioAssets.first().pcm==doc.audio.first().pcm);
    CHECK(doc.audio.first().count==13230 && doc.audio.first().start==frameSample(4,20));
    // Delayed audio starts at .25 s, or .15 s into the selected range.
    const auto &pcm=doc.audio.first().pcm;
    CHECK(pcm.left(2*4410)==QByteArray(2*4410,0) && pcm.right(2*4410)!=QByteArray(2*4410,0));
    CHECK(s.history(true) && doc.audio.isEmpty() && doc.audioAssets.isEmpty());
    o.place=false;
    o.startMs=info->durationMs;
    o.durationMs=0;
    CHECK(importVideo(s,path,o,error));
    CHECK(doc.audio.isEmpty() && doc.audioAssets.size()==1 && doc.length==8 && !doc.audioAssets.first().pcm.isEmpty());
}

void stereoMovie(const QTemporaryDir &dir) {
    const auto path=dir.filePath("Pair.mov");
    encode({"-f","lavfi","-i","color=blue:size=64x48:rate=12:d=1",
            "-f","lavfi","-i","aevalsrc=0.5*sin(2*PI*440*t)|0.15*sin(2*PI*880*t):s=44100:d=1",
            "-c:v","libx264","-c:a","pcm_s16le",path});
    const auto pcm=encode({"-i",path,"-vn","-f","s16le","-"});
    CHECK(pcm.size()==SampleRate*4);
    auto s=scene();
    QString error;
    auto info=probeVideo(path,error);
    CHECK(info && info->hasAudio && info->audioChannels==2);
    VideoOptions o;
    o.referenceOnly=false;
    CHECK(importVideo(s,path,o,error));
    auto &doc=s.project.doc;
    const auto &clip=doc.symbols.first().scene.audio.first();
    CHECK(clip.channels==2 && clip.count==SampleRate && clip.pcm==pcm);
    CHECK(mixSceneRange(doc,doc.symbols,doc.fps,frameSample(4,doc.fps),SampleRate,false,2)==pcm);
    CHECK(s.history(true));
    o.audioOnly=true;
    o.startMs=250;
    o.durationMs=500;
    CHECK(importVideo(s,path,o,error));
    CHECK(doc.audioAssets.first().channels==2 && doc.audio.first().channels==2);
    CHECK(doc.audio.first().pcm==pcm.mid(SampleRate,2*SampleRate) && doc.audio.first().count==SampleRate/2);
    const auto project=dir.filePath("Pair.celproj");
    CHECK(save(project,s.project,error));
    const auto copy=load(project,error);
    CHECK(copy && copy->doc.audio==doc.audio && copy->doc.audioAssets==doc.audioAssets);
    doc.audio[0].channels=3;
    CHECK(!doc.valid());
    doc.audio[0].channels=2;
    doc.audio[0].count+=1;
    CHECK(!doc.valid());
}

void longMovie(const QTemporaryDir &dir) {
    const auto path=dir.filePath("Long.mp4");
    encode({"-f","lavfi","-i","color=yellow:size=16x16:rate=1:d=121",
            "-f","lavfi","-i","sine=duration=121","-c:v","libx264","-c:a","aac",path});
    auto s=scene();
    QString error;
    VideoOptions o;
    o.fps=36;
    if (!importVideo(s,path,o,error)) throw std::runtime_error(error.toStdString());
    const auto &source=s.project.doc.symbols.first();
    CHECK(source.scene.length==4356 && source.scene.audio.first().count==121*SampleRate);
    CHECK(s.project.doc.length==4+121*20);
    const auto project=dir.filePath("Long.celproj");
    CHECK(save(project,s.project,error));
    const auto copy=load(project,error);
    CHECK(copy && copy->doc.valid() && copy->doc.symbols.first().scene.audio==source.scene.audio);
    const auto &track=copy->doc.symbols.first().scene.layers.first().video;
    CHECK(track && track->frames.size()==4356 && track->image(4355).pixelColor(8,8).green()>230);
}

void silentMovie(const QString &path) {
    auto s=scene();
    VideoOptions o;
    o.place=false;
    o.fps=36;
    QString error;
    const auto info=probeVideo(path,error);
    CHECK(info && !info->hasAudio && info->size==QSize(64,96));
    CHECK(importVideo(s,path,o,error));
    const auto &doc=s.project.doc;
    CHECK(doc.valid() && doc.layers.size()==1 && doc.length==8 && doc.symbols.size()==1);
    const auto &source=doc.symbols.first();
    CHECK(source.scene.audio.isEmpty() && source.scene.length==36);
    CHECK(source.scene.layers.first().video->image(35).size()==QSize(64,96));
    o.audioOnly=true;
    CHECK(!importVideo(s,path,o,error) && !error.isEmpty() && s.version==1);
}

void invalidInputs(const QString &path,const QString &invalid) {
    auto s=scene();
    QString error;
    QFile file(invalid);
    CHECK(file.open(QIODevice::WriteOnly));
    file.write("not a movie");
    file.close();
    CHECK(!probeVideo(invalid,error) && !error.isEmpty());
    CHECK(!probeVideo("https://example.invalid/movie.mp4",error) && !error.isEmpty());
    CHECK(!importVideo(s,path,{},error,"Missing") && !error.isEmpty());
    for (auto o : {VideoOptions{.fps=37},VideoOptions{.startMs=1000},
                   VideoOptions{.durationMs=120001},VideoOptions{.opacity=2.0}}) {
        CHECK(!importVideo(s,path,o,error) && !error.isEmpty());
    }
    QWidget owner;
    QTimer::singleShot(0,&owner,[&] {
        if (auto *progress=owner.findChild<QProgressDialog *>())
            if (auto *cancel=progress->findChild<QPushButton *>()) cancel->click();
    });
    CHECK(!importVideo(s,path,{},error,{},&owner) && error.isEmpty());
    CHECK(!s.dirty() && s.before.isEmpty() && s.project.doc.symbols.isEmpty());
}

// Exercise the same modal controls as a drop onto the asset browser.
void dialog(const QString &path) {
    auto s=scene();
    QWidget owner;
    bool checked=false;
    int visits=0;
    QTimer poll;
    poll.setInterval(10);
    QObject::connect(&poll,&QTimer::timeout,[&] {
        auto *box=qobject_cast<QDialog *>(QApplication::activeModalWidget());
        if (!box || qobject_cast<QProgressDialog *>(box)) return;
        if (box->windowTitle()!="Import video" || visits++) {
            box->reject();
            return;
        }
        auto *ref=box->findChild<QCheckBox *>("videoReference");
        auto *alpha=box->findChild<QSpinBox *>("videoOpacity");
        auto *fps=box->findChild<QSpinBox *>("videoFps");
        auto *mode=box->findChild<QComboBox *>("videoMode");
        auto *summary=box->findChild<QLabel *>("videoSummary");
        if (!ref || !alpha || !fps || !mode || !ref->isChecked() || alpha->value()!=45 ||
            !summary || !summary->text().contains("Linked") || !summary->text().contains("excluded from exports") ||
            fps->maximum()!=36 || fps->value()!=20 || mode->count()!=3) {
            box->reject();
            return;
        }
        mode->setCurrentIndex(1);
        ref->setChecked(false);
        checked=alpha->value()==100 && summary->text().contains("No sound") &&
            summary->text().contains("96 × 64") && summary->text().contains("Picture included in exports");
        box->accept();
    });
    poll.start();
    const auto accepted=videoDialog(&owner,s,path);
    CHECK(checked && accepted && visits==1 && s.version==1);
    const auto &doc=s.project.doc;
    CHECK(doc.symbols.first().scene.audio.isEmpty() && doc.symbols.first().scene.length==20);
    CHECK(!s.row().referenceOnly && s.row().opacity==1 && doc.image(4).pixelColor(48,32).red()>240);
    CHECK(!videoDialog(&owner,s,path) && s.version==1 && visits==2);
}
} // namespace

int main(int argc,char **argv) {
    QApplication app(argc,argv);
    try {
        const auto ffmpeg=ffmpegPath();
        if (ffmpeg.isEmpty() || (QStandardPaths::findExecutable("ffprobe").isEmpty() &&
            QStandardPaths::findExecutable("ffprobe",{QFileInfo(ffmpeg).absolutePath()}).isEmpty())) {
            std::cerr<<"Video fixtures require FFmpeg and ffprobe\n";
            return 77;
        }
        QTemporaryDir dir;
        CHECK(dir.isValid());
        const auto encoders=encode({"-encoders"});
        if (!encoders.contains(" libx264 ") || !encoders.contains(" aac ")) return 77;
        const auto flags=encode({"-h","full"});
        if (encoders.contains(" libvpx-vp9 ") && encode({"-decoders"}).contains(" libvpx-vp9 ") &&
            encode({"-h","encoder=libvpx-vp9"}).contains("yuva420p")) {
            const auto webm=dir.filePath("Alpha.webm");
            encode({"-f","lavfi","-i","color=blue@0.5:size=64x48:rate=10:d=0.3,format=yuva420p",
                    "-c:v","libvpx-vp9","-auto-alt-ref","0","-pix_fmt","+yuva420p",webm});
            auto s=scene();
            QString error;
            const auto info=probeVideo(webm,error);
            CHECK(info && info->hasAlpha && info->codec=="VP9");
            VideoOptions o;
            o.preserveAlpha=true;
            o.referenceOnly=false;
            o.opacity=1;
            if (!importVideo(s,webm,o,error)) throw std::runtime_error(error.toStdString());
            CHECK(qAbs(s.project.doc.image(4).pixelColor(48,32).alpha()-128)<=4);
        }
        const auto path=dir.filePath("VFR study (1).MP4");
        const auto silent=dir.filePath("Portrait.m4v");
        const auto movie=dir.filePath("Study.mov");
        encode({"-f","lavfi","-i","color=red:size=96x64:rate=10:d=1,drawbox=color=blue:t=fill:"
                "enable='gte(t,0.7)',select='lt(t,0.3)+gte(t,0.7)'",
                "-f","lavfi","-i","sine=duration=1","-c:v","libx264",
                flags.contains("-fps_mode") ? "-fps_mode" : "-vsync","vfr","-c:a","aac",path});
        if (flags.contains("-display_rotation"))
            encode({"-display_rotation","90","-i",path,"-an","-c:v","copy",silent});
        else
            encode({"-i",path,"-an","-c:v","copy","-metadata:s:v:0","rotate=90",silent});
        encode({"-i",path,"-itsoffset","0.25","-i",path,"-map","0:v","-map","1:a","-c","copy",movie});
        invalidInputs(path,dir.filePath("Broken.mov"));
        silentMovie(silent);
        stereoMovie(dir);
        longMovie(dir);
        audioOnly(movie);
        dialog(movie);
        placeReference(path);
        if (encoders.contains(" png ")) {
            const auto alpha=dir.filePath("alpha.mov");
            encode({"-f","lavfi","-i","color=red@0.5:size=96x64:rate=10:d=0.3,format=rgba","-c:v","png",alpha});
            auto s=scene();
            VideoOptions o;
            o.fps=10;o.includeAudio=false;o.preserveAlpha=true;
            o.opacity=1.;o.referenceOnly=false;
            QString error;
            CHECK(importVideo(s,alpha,o,error));
            const auto actual=s.project.doc.image(4);
            CHECK(qAbs(actual.pixelColor(48,32).alpha()-128)<=1);
            const auto project=dir.filePath("Alpha.celproj");
            CHECK(save(project,s.project,error));
            const auto restored=load(project,error);
            CHECK(restored && restored->doc.image(4)==actual);
        }
        std::cout<<"Video import, VFR seeking, audio extraction, reference placement and round-trip passed\n";
        return 0;
    } catch (const std::exception &e) {
        std::cerr<<e.what()<<'\n';
        return 1;
    }
}
