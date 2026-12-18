#include "qt_runtime.h"
#include "model.h"
#include <QGuiApplication>
#include <QJsonDocument>
#include <QJsonArray>
#include <QSysInfo>
#include <QThread>
#include <QFile>
#include <chrono>
#include <iostream>
#include <cmath>
#include <random>
#include <thread>
#include <memory>
#ifdef STUDIO_GL
#include <QOffscreenSurface>
#include <QOpenGLContext>
#include <QOpenGLPaintDevice>
#include <QOpenGLFramebufferObject>
#include <QOpenGLFunctions>
#endif
#ifdef Q_OS_MACOS
#include <CoreAudio/CoreAudio.h>
#include <sys/resource.h>
#include <mach/mach.h>
#include <sys/sysctl.h>
#elif defined(Q_OS_WIN)
#include <windows.h>
#include <psapi.h>
#include <mmdeviceapi.h>
#include <audioclient.h>
#endif
using namespace cel;
using Clock=std::chrono::steady_clock;
using Ms=std::chrono::duration<double,std::milli>;

static double peak() {
#ifdef Q_OS_MACOS
    rusage info{};
    if(getrusage(RUSAGE_SELF,&info)==0) return info.ru_maxrss/1048576.;
#elif defined(Q_OS_WIN)
    PROCESS_MEMORY_COUNTERS pm{};
    if(GetProcessMemoryInfo(GetCurrentProcess(),&pm,sizeof(pm))) return pm.PeakWorkingSetSize/1048576.;
#endif
    return -1;
}
static QJsonObject audio() {
    QJsonObject data{{"status","No default audio endpoint could be queried"}};
#ifdef Q_OS_MACOS
    auto get=[](AudioObjectID device,AudioObjectPropertySelector key,auto &value,
                AudioObjectPropertyScope scope=kAudioObjectPropertyScopeOutput) {
        UInt32 size=sizeof(value);
        AudioObjectPropertyAddress prop{key,scope,kAudioObjectPropertyElementMain};
        return AudioObjectGetPropertyData(device,&prop,0,nullptr,&size,&value)==noErr;
    };
    AudioObjectID output=0;
    if(!get(kAudioObjectSystemObject,kAudioHardwarePropertyDefaultOutputDevice,output,kAudioObjectPropertyScopeGlobal)|| !output) return data;
    Float64 rate=0;UInt32 dur=0,offset=0,lag=0;
    if(get(output,kAudioDevicePropertyNominalSampleRate,rate,kAudioObjectPropertyScopeGlobal)&&rate>0 &&
       get(output,kAudioDevicePropertyBufferFrameSize,dur,kAudioObjectPropertyScopeGlobal) &&
       get(output,kAudioDevicePropertySafetyOffset,offset) && get(output,kAudioDevicePropertyLatency,lag))
        data={{"status","Core Audio device estimate only"},{"sampleRate",rate},{"buffer",int(dur)},
              {"safety",int(offset)},{"device",int(lag)},{"estimatedMs",1000.*(dur+offset+lag)/rate}};
#elif defined(Q_OS_WIN)
    HRESULT hr=CoInitializeEx(nullptr,COINIT_MULTITHREADED);
    IMMDeviceEnumerator *enumerator=nullptr;IMMDevice *output=nullptr;IAudioClient *client=nullptr;
    WAVEFORMATEX *format=nullptr;REFERENCE_TIME latency=0;
    if(SUCCEEDED(CoCreateInstance(__uuidof(MMDeviceEnumerator),nullptr,CLSCTX_ALL,IID_PPV_ARGS(&enumerator))) &&
       SUCCEEDED(enumerator->GetDefaultAudioEndpoint(eRender,eMultimedia,&output)) &&
       SUCCEEDED(output->Activate(__uuidof(IAudioClient),CLSCTX_ALL,nullptr,reinterpret_cast<void**>(&client))) &&
       SUCCEEDED(client->GetMixFormat(&format)) &&
       SUCCEEDED(client->Initialize(AUDCLNT_SHAREMODE_SHARED,0,1000000,0,format,nullptr)) &&
       SUCCEEDED(client->GetStreamLatency(&latency)))
        data={{"status","WASAPI shared stream estimate only"},{"estimatedMs",latency/10000.}};
    CoTaskMemFree(format);
    if(client) client->Release();
    if(output) output->Release();
    if(enumerator) enumerator->Release();
    if(SUCCEEDED(hr)) CoUninitialize();
#endif
    return data;
}
static QJsonObject stats(QVector<double> v) {
    std::sort(v.begin(),v.end());
    auto q=[&](double x){return std::round(v.at(int(std::ceil(x*v.size()))-1)*1000)/1000;};
    return {{"n",int(v.size())},{"p50",q(.5)},{"p95",q(.95)},{"max",q(1)}};
}
struct Target {
    QImage cpu{Width,Height,QImage::Format_ARGB32_Premultiplied};
    QPaintDevice *device=&cpu;
    QString label="Qt raster / QImage";
#ifdef STUDIO_GL
    QOffscreenSurface surface;
    QOpenGLContext context;
    std::unique_ptr<QOpenGLFramebufferObject> buffer;
    std::unique_ptr<QOpenGLPaintDevice> gl;
#endif
    bool accelerate() {
#ifdef STUDIO_GL
        if(!QGuiApplication::primaryScreen() || !context.create()) return false;
        surface.setFormat(context.format());surface.create();
        if(!surface.isValid() || !context.makeCurrent(&surface)) return false;
        buffer=std::make_unique<QOpenGLFramebufferObject>(Width,Height);
        if(!buffer->isValid() || !buffer->bind()) return false;
        gl=std::make_unique<QOpenGLPaintDevice>(Width,Height);device=gl.get();
        label="GL FBO / "+QString::fromLatin1(reinterpret_cast<const char*>(context.functions()->glGetString(GL_RENDERER)));
        return true;
#else
        return false;
#endif
    }
    void sync() {
#ifdef STUDIO_GL
        if(gl) context.functions()->glFinish();
#endif
    }
};
struct Fixture {
    QVector<Surface> layers,poses;
    Stroke input;
    DabState brushState;
    explicit Fixture(int edge) {
        QImage im(Width,Height,QImage::Format_ARGB32_Premultiplied);
        for(int i=0;i<8;++i) {
            im.fill(i?QColor(64,12*i,192,16):QColor("#e0d9d0"));
            QPainter p(&im);p.setBrush(QColor::fromHsv(i*43,160,208,170));
            for(int j=0;j<20;++j) p.drawEllipse(QPointF(100*j,50+120*i),45.,45.);
            p.end();
            Surface layer{edge,{}};
            layer.importImage(im);layers.append(layer);
        }
        // Eight tracks with two-frame holds. One track also changes a sparse foreground pose.
        for(int i=0;i<120;++i) {
            Stroke path;path.width=33;path.color=QColor("#63334c");
            int x=32+15*i;
            for(int k=0;k<6;++k)
                path.points.append({quint64(k),QPointF(x+k*7,488+285*std::sin(.12*i)+k*14),.8,0,0,{}});
            Surface pose{edge,{}};
            pose.replay(path);poses.append(pose);
        }
        for(int j=0;j<128;++j)
            input.points.append({quint64(j*5),QPointF(52+j*14,516+110*std::sin(j*.086)),.5+.44*std::sin(j*.12),5,4,{}});
    }
    double draw(Target &target,int frame,bool ghost=false,int sample=-1) {
        auto start=Clock::now();
        const int pose=(frame%240)/2;
        if(sample>=0) layers.last().paintSegment(input,sample,&brushState);
        QPainter p(target.device);
        for(auto &l:layers) l.composite(p);
        poses[pose].composite(p);
        if(ghost) {
            p.setOpacity(.28);
            poses[(pose+119)%120].composite(p);poses[(pose+1)%120].composite(p);
        }
        p.end();target.sync();
        return Ms(Clock::now()-start).count();
    }
};
QJsonObject measure(Target &target,int edge,bool pace,const std::optional<Stroke> &trace) {
    Fixture scene(edge);
    if(trace) scene.input=*trace;
    QVector<double> cold,warm,ghost,stroke,play,late;
    std::mt19937 rng(302);
    QVector<int> indices;
    for(int i=0;i<100;++i) indices.append(int(rng()%240));
    for(int i:indices) cold.append(scene.draw(target,i));
    for(int i:indices) warm.append(scene.draw(target,i));
    for(int i=0;i<48;++i) ghost.append(scene.draw(target,i,true));
    for(int j=0;j<scene.input.points.size();++j) stroke.append(scene.draw(target,j,false,j));
    int missed=0;
    auto epoch=Clock::now();
    for(int i=0;i<(pace?720:120);++i) {
        if(pace) std::this_thread::sleep_until(epoch+std::chrono::microseconds(1000000LL*i/24));
        play.append(scene.draw(target,i));
        double lag=Ms(Clock::now()-epoch).count()-i*1000./24;
        if(pace && lag>=1000./24) ++missed;
        late.append(lag);
    }
    QJsonObject report{{"edge",edge},{"coldSeek",stats(cold)},{"warmSeek",stats(warm)},{"ghost",stats(ghost)},
        {"syntheticSampleThroughRender",stats(stroke)},{"playback",stats(play)},{"processPeakMiB",peak()},
        {"paced",pace}};
    if(pace) {
        report["missedDeadlines"]=missed;report["completionAfterScheduledStart"]=stats(late);
        report["finalFrameFinishedMs"]=Ms(Clock::now()-epoch).count();
    }
    return report;
}
int main(int argc,char **argv) {
    useBundledQt(argv[0]);
    QGuiApplication app(argc,argv);
    const auto args=app.arguments();
    auto output=[](const QJsonObject &obj){std::cout<<QJsonDocument(obj).toJson().constData()<<std::flush;};
    QJsonObject report{{"os",QSysInfo::prettyProductName()},{"arch",QSysInfo::currentCpuArchitecture()},
        {"qt",qVersion()},{"platform",app.platformName()},{"threads",QThread::idealThreadCount()},
        {"audio",audio()},{"units","milliseconds unless labeled"},{"seed",302},{"resolution","1920x1080"}};
#ifdef Q_OS_MACOS
    char cpu[256]{};size_t n=sizeof(cpu);
    if(sysctlbyname("machdep.cpu.brand_string",cpu,&n,nullptr,0)==0) report["cpu"]=QString::fromUtf8(cpu);
    quint64 mem=0; n=sizeof(mem);
    if(sysctlbyname("hw.memsize",&mem,&n,nullptr,0)==0) report["ramGiB"]=double(mem)/(1<<30);
#endif
    std::optional<Stroke> trace;
    if(args.contains("--trace")) {
        QFile file(args.value(args.indexOf("--trace")+1));
        if(!file.open(QIODevice::ReadOnly) || file.size()>16*1024*1024 ||
           !(trace=Stroke::parse(QJsonDocument::fromJson(file.readAll()).object()))) {
            std::cerr<<"Invalid trace file"<<std::endl;return 3;
        }
        report["traceDevice"]=trace->device;
        report["traceSamples"]=int(trace->points.size());
    }
    if(args.contains("--gl") && !QGuiApplication::primaryScreen()) {
        report["backend"]="No desktop display available";output(report);return 2;
    }
    Target target;
    if(args.contains("--gl") && !target.accelerate()) {
        report["backend"]="Unavailable GL context or framebuffer";output(report);return 2;
    }
    report["backend"]=target.label;
    QJsonArray results;
    for(int edge:{128,256,512}) {
        if(args.contains("--pace") && edge!=256) continue;
        results.append(measure(target,edge,args.contains("--pace"),trace));
    }
    report["results"]=results;
    output(report);return 0;
}
