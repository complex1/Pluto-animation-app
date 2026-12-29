#include "movie.h"
#include "sound.h"
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QProcess>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QtEndian>
#include <cmath>
#include <iostream>
#include <stdexcept>

using namespace cel;
namespace {
void check(bool ok, const char *message) {
    if (!ok) throw std::runtime_error(message);
}

QByteArray run(const QString &tool, const QStringList &args) {
    QProcess process;
    process.start(tool,args);
    if (!process.waitForFinished(30000) || process.exitStatus()!=QProcess::NormalExit || process.exitCode())
        throw std::runtime_error(process.readAllStandardError().toStdString());
    return process.readAllStandardOutput();
}

QJsonArray tracks(const QString &probe, const QString &path) {
    const auto bytes=run(probe,{"-v","error","-show_entries",
        "stream=codec_name,profile,codec_tag_string,pix_fmt,width,height,duration,r_frame_rate:stream_tags=alpha_mode","-of","json",path});
    return QJsonDocument::fromJson(bytes).object()["streams"].toArray();
}

Document fixture() {
    auto doc=Document::create(false,{65,35},12,"Alpha",3);
    auto paint=[&](QColor color) {
        QImage image(doc.size,QImage::Format_ARGB32_Premultiplied);
        image.fill(Qt::transparent);
        QPainter painter(&image);
        int x=13;
        for (int alpha : {64,128,192,255}) {
            color.setAlpha(alpha);
            painter.fillRect(x,0,13,doc.size.height(),color);
            x+=13;
        }
        painter.end();
        doc.layers.first().drawings.first().artwork.first().pixels.importImage(image);
    };
    doc.background=Qt::green;
    paint(Qt::red);
    check(doc.addScene("Second"),"Second scene");
    doc.length=4;
    doc.background=Qt::yellow;
    paint(Qt::blue);

    AudioClip cue;
    cue.name="Click";
    cue.start=0;
    cue.count=441;
    cue.pcm.resize(cue.count*2);
    for (int i=0;i<cue.count;++i)
        qToLittleEndian<qint16>(qRound(20000*std::sin(i*.14)),cue.pcm.data()+2*i);
    doc.audio.append(cue);
    check(doc.valid(),"Invalid movie fixture");
    return doc;
}

void encode(const Document &doc,const MovieOptions &settings) {
    int last=0;
    const auto result=writeMovie(doc,settings,[&](int done) {
        check(done>=last && done<=settings.last-settings.first+1,"Unexpected movie progress");
        last=done;
        check(!QFile::exists(settings.path),"Partial MOV became visible");
        return true;
    });
    if (result.status!=SequenceStatus::Completed) throw std::runtime_error(result.message.toStdString());
    check(last==settings.last-settings.first+1,"Incomplete movie progress");
}

void roundTrip(QDir dir,const QString &probe,bool audio) {
    const auto doc=fixture();
    MovieOptions options{dir.filePath("Fumé.MOV"),true,2,5,doc.size,24,audio,true,true};
    encode(doc,options);
    check(doc.background==Qt::yellow && doc.sceneAt(0).background==Qt::green && doc.activeScene==1,
          "Background override mutated the project");
    auto streams=tracks(probe,options.path);
    check(streams.size()==(audio?2:1),"Incorrect stream count");
    const auto video=streams.at(0).toObject();
    check(video["codec_name"]=="prores" && video["profile"]=="4444" && video["codec_tag_string"]=="ap4h",
          "Not a ProRes 4444 stream");
    check(video["pix_fmt"].toString().startsWith("yuva444") && video["width"]==65 && video["height"]==35,
          "Alpha format or odd dimensions were lost");
    check(video["r_frame_rate"]=="24/1" && std::abs(video["duration"].toString().toDouble()-8./24)<.001,
          "Frame-rate conversion changed duration");
    const auto frames=run(ffmpegPath(),{"-v","error","-i",options.path,"-an","-pix_fmt","rgba","-f","rawvideo","-"});
    constexpr int stride=65*35*4;
    check(frames.size()==8*stride,"Wrong decoded frame count");
    for (int i=0;i<8;++i) {
        const auto *pixels=reinterpret_cast<const uchar *>(frames.constData())+i*stride;
        int x=6;
        for (int expected : {0,64,128,192,255}) {
            const auto *pixel=pixels+(17*65+x)*4;
            check(std::abs(int(pixel[3])-expected)<=2,"Unexpected opacity in the decoded movie");
            if (expected) {
                // A black or white matte, premultiplied RGB, or an off-by-one
                // cut changes the color in at least one of these five bands.
                const int color=i<4?0:2;
                check(pixel[color]>=245 && pixel[1]<=10 && pixel[2-color]<=10,
                      "Incorrect straight color or scene boundary");
            }
            x+=13;
        }
    }
    if (audio) {
        check(streams.at(1).toObject()["codec_name"]=="aac","Missing audio in transparent MOV");
        const auto pcm=run(ffmpegPath(),{"-v","error","-i",options.path,"-vn","-ar","44100","-ac","1","-f","s16le","-"});
        int onset=0;
        while (onset<pcm.size()/2 && std::abs(int(qFromLittleEndian<qint16>(pcm.constData()+2*onset)))<5000) ++onset;
        check(onset<pcm.size()/2 && std::abs(onset-frameSample(2,doc.fps))<SampleRate/options.fps,
              "Audio cue drifted across the scene boundary");
    }

    options={dir.filePath("single.mov"),false,1,1,{130,70},12,false,true,false};
    encode(doc,options);
    check(tracks(probe,options.path).size()==1,"Muted export contains sound");
    const auto opaque=run(ffmpegPath(),{"-v","error","-i",options.path,"-pix_fmt","rgba","-f","rawvideo","-"});
    const auto *pixel=reinterpret_cast<const uchar *>(opaque.constData());
    check(opaque.size()==130*70*4 && pixel[0]>240 && pixel[1]>240 && pixel[2]<12 && pixel[3]==255,
          "Retained scene color failed to render");
    check(writeMovie(doc,options).status==SequenceStatus::Failed,"Overwrote existing MOV");
}

void webm(QDir dir,const QString &probe) {
    if (!webmAlphaError(false).isEmpty() ||
        !run(ffmpegPath(),{"-hide_banner","-decoders"}).contains(" libvpx-vp9 ")) return;
    const auto doc=fixture();
    const bool sound=webmAlphaError(true).isEmpty();
    MovieOptions o{dir.filePath("Transparent.webm"),false,1,3,doc.size,12,sound,false,true};
    o.webmAlpha=true;
    encode(doc,o);
    const auto streams=tracks(probe,o.path);
    check(streams.size()==(sound?2:1),"Unexpected WebM stream count");
    const auto stream=streams.first().toObject();
    check(stream["codec_name"]=="vp9" &&
          stream["tags"].toObject()["alpha_mode"]=="1","VP9 alpha was lost");
    if (sound) check(streams.last().toObject()["codec_name"]=="opus","WebM lost its Opus track");
    const auto data=run(ffmpegPath(),{"-v","error","-c:v","libvpx-vp9","-i",o.path,"-an",
                                      "-vf","alphaextract","-f","rawvideo","-"});
    check(data.size()==3*65*35,"WebM frame count or resolution changed");
    for (int i=0;i<3;++i) {
        int x=6;
        for (int alpha:{0,64,128,192,255}) {
            const auto value=static_cast<uchar>(data.at(i*65*35+17*65+x));
            check(std::abs(int(value)-alpha)<=5,"VP9 decoded an incorrect alpha level");
            x+=13;
        }
    }
    o.path=dir.filePath("Invalid.mov");
    check(writeMovie(doc,o).status==SequenceStatus::Failed,"Accepted wrong WebM extension");
}

void safeguards(QDir dir) {
    auto doc=fixture();
    MovieOptions options{dir.filePath("wrong.mp4"),false,1,4,doc.size,12,false,true,true};
    check(writeMovie(doc,options).status==SequenceStatus::Failed,"Accepted MOV output with MP4 extension");
    options.path=dir.filePath("cancelled.mov");
    options.fps=MaxFps+1;
    check(writeMovie(doc,options).status==SequenceStatus::Failed,"Accepted unsupported frame rate");
    options.fps=12;
    const auto files=[&]{return dir.entryList(QDir::AllEntries|QDir::NoDotAndDotDot|QDir::Hidden);};
    const auto before=files();
    for (int step : {0,2,4}) {
        const auto result=writeMovie(doc,options,[&](int done){return done<step;});
        check(result.status==SequenceStatus::Cancelled && files()==before,"Cancellation leaked movie data");
    }
}
} // namespace

int main(int argc,char **argv) {
    QCoreApplication app(argc,argv);
    try {
        auto probe=QStandardPaths::findExecutable("ffprobe",{QFileInfo(ffmpegPath()).absolutePath()});
        if (probe.isEmpty()) probe=QStandardPaths::findExecutable("ffprobe");
        if (probe.isEmpty()) return 77;
        QTemporaryDir root;
        check(root.isValid(),"Cannot create movie test folder");
        webm(QDir(root.path()),probe);
        const auto error=alphaMovieError();
        if (!error.isEmpty()) {
            check(error.contains("PNG"),"Missing transparent PNG fallback advice");
            std::cout<<error.toStdString()<<'\n';
            return 77;
        }
        const bool audio=run(ffmpegPath(),{"-hide_banner","-encoders"}).contains(" aac ");
        roundTrip(QDir(root.path()),probe,audio);
        safeguards(QDir(root.path()));
        std::cout<<"ProRes 4444 round trip passed with five alpha levels, scene cut, scaling, cancellation"
                 <<(audio?" and synchronized AAC":"")<<'\n';
    } catch (const std::exception &e) {
        std::cerr<<e.what()<<'\n';
        return 1;
    }
}
