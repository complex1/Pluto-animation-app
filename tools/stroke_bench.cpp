#include "stroke_bench.h"
#include "canvas.h"
#include "brush_library.h"
#include <QPainter>
#include <QApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QElapsedTimer>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPaintEvent>
#include <QSaveFile>
#include <QTabletEvent>
#include <algorithm>
#include <cmath>
#include <random>
#ifdef Q_OS_UNIX
#include <sys/resource.h>
#endif

namespace cel {
namespace {
double peakMiB() {
#ifdef Q_OS_UNIX
    rusage usage{};
    if (!getrusage(RUSAGE_SELF,&usage)) {
#ifdef Q_OS_MACOS
        return usage.ru_maxrss/1048576.;
#else
        return usage.ru_maxrss/1024.;
#endif
    }
#endif
    return -1.;
}

QJsonObject stats(QVector<double> values) {
    if (values.isEmpty()) return {};
    std::sort(values.begin(),values.end());
    auto percentile=[&](double p){return values.at(qsizetype(std::ceil(values.size()*p))-1);};
    return {{"count",values.size()},{"p50",percentile(.5)},{"p95",percentile(.95)},
            {"p99",percentile(.99)},{"max",values.last()},
            {"over25ms",int(std::count_if(values.cbegin(),values.cend(),[](double t){return t>25;}))}};
}

class PaintCounter final : public QObject {
public:
    int count=0;
    qint64 area=0;
    bool eventFilter(QObject *,QEvent *event) override {
        if (event->type()==QEvent::Paint) {
            const QRect rect=static_cast<QPaintEvent *>(event)->rect();
            ++count;
            area+=qint64(rect.width())*rect.height();
        }
        return false;
    }
};

QString digest(const Document &doc) {
    QCryptographicHash hash(QCryptographicHash::Sha256);
    for (const auto &layer:doc.layers) {
        // Retain the original single-layer benchmark's digest format.
        if (doc.layers.size()>1) {
            hash.addData(layer.name.toUtf8());
            hash.addData(QJsonDocument(encodeEffects(layer.effects)).toJson(QJsonDocument::Compact));
        }
        for (const auto &drawing:layer.drawings) {
            hash.addData(QByteArray::number(drawing.begin)+"/"+QByteArray::number(drawing.end)+":");
            for (const auto &art:drawing.artwork) {
                const auto &tiles=art.pixels.tiles;
                for (auto it=tiles.cbegin();it!=tiles.cend();++it) {
                    const auto image=it.value().convertToFormat(QImage::Format_RGBA8888);
                    hash.addData(QByteArray::number(it.key())+":");
                    hash.addData(QByteArrayView(reinterpret_cast<const char *>(image.constBits()),image.sizeInBytes()));
                }
            }
        }
    }
    return QString::fromLatin1(hash.result().toHex());
}

void flushPaint() {
    QApplication::processEvents();
    QCoreApplication::sendPostedEvents(nullptr,QEvent::UpdateRequest);
}
}

Document strokeProject(StrokeScene scene,int frames) {
    if (scene==StrokeScene::HD) return Document::create(false,{1920,1080},24,"Stroke load",frames);
    auto doc=Document::create(false,{3840,2160},24,"Aurora · 4K stroke load",frames);
    // One independently painted cel per frame over two held raster drawings.
    // The two 4K profiles differ only in the live filter stack.
    QImage plate(doc.size,QImage::Format_ARGB32_Premultiplied);
    plate.fill(Qt::transparent);
    {
        QPainter p(&plate);
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(Qt::NoPen);
        QLinearGradient sky(0,340,0,1730);
        sky.setColorAt(0,QColor("#ffecb8"));
        sky.setColorAt(1,QColor("#ed705b"));
        p.setBrush(sky);
        p.drawEllipse(QPoint(1920,1080),710,710);
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(QColor("#fdb988"),8));
        p.drawEllipse(QPoint(1920,1080),780,780);
    }
    Layer glow{doc.nextId++,"Halo",true,false,{doc.blankDrawing(0,frames)}};
    glow.drawings.first().artwork.first().pixels.importImage(plate);
    if (scene==StrokeScene::Studio4K)
        glow.effects={makeEffect(Fx::Blur),makeEffect(Fx::Shadow)};
    doc.layers.append(std::move(glow));
    {
        QPainter p(&plate);
        QLinearGradient sky(0,0,3840,2160);
        sky.setColorAt(0,QColor("#142347"));
        sky.setColorAt(.6,QColor("#155868"));
        sky.setColorAt(1,QColor("#382852"));
        p.fillRect(plate.rect(),sky);
    }
    Layer sky{doc.nextId++,"Sky",true,false,{doc.blankDrawing(0,frames)}};
    sky.drawings.first().artwork.first().pixels.importImage(plate);
    doc.layers.append(std::move(sky));
    return doc;
}

// Exercise the real editor, including timeline, inspector, pen handling and
// history. Dispatch every point. Drain Qt for each point of selected strokes,
// independently measuring those paints instead of charging batched work to them.
bool StrokeBench::run(int frames,int strokes,int ghosts,int stride,int period,bool overlap,StrokeScene scene) const {
    const QDir folder(QCoreApplication::arguments().at(3));
    if (!QDir().mkdir(folder.absolutePath())) {
        qWarning("Specify a new benchmark directory with an existing parent.");
        return false;
    }
    const bool uhd=scene!=StrokeScene::HD;
    const auto presets=BrushLibrary::defaults();
    const int presetIds[]={2,7,9}; // Dry pastel, Wet wash, Dual bristle
    const QColor palette[]={"#72e6d5","#acd8ee","#5eb3ba","#f3bc7b","#3f84b7","#7cacdb"};
    canvas.onion=ghosts>0;
    canvas.previous.count=std::max(1,ghosts);
    canvas.next.count=0;
    canvas.tool=Tool::Pen;
    canvas.brush={};
    canvas.penSize=16;
    canvas.fitStage();
    flushPaint();
    PaintCounter paints;
    canvas.installEventFilter(&paints);
    using C=QInputDevice::Capability;
    QPointingDevice pen("Stress stylus",501,QInputDevice::DeviceType::Stylus,QPointingDevice::PointerType::Pen,
                        C::Position | C::Pressure | C::XTilt | C::YTilt,1,1);
    constexpr int samples=8;
    std::mt19937 random(7321);
    QElapsedTimer clock;
    clock.start();
    auto now=[&]{return clock.nsecsElapsed()/1e6;};
    QJsonArray rows;
    for (int f=0;f<frames;++f) {
        if (uhd) {
            const auto &preset=presets.entries.at(presetIds[f%3]).preset;
            canvas.brush=preset.brush;
            canvas.penSize=qRound(preset.width);
            canvas.strength=qRound(preset.strength);
        }
        const double begin=now();
        selectFrame(f);
        flushPaint();
        const double seek=now()-begin;
        const auto transform=canvas.sceneTransform();
        const int visibleGhosts=canvas.onion ? int(canvas.onionFrames(-1).size()) : 0;
        if (visibleGhosts!=std::min(f,ghosts)) {
            qWarning("Unexpected number of visible ghosts %d at frame %d",visibleGhosts,f+1);
            return false;
        }
        QVector<double> down,move,up,dispatch,duringBackup;
        const bool checkpoint=period && ((f+1)%period==0 || f+1==frames);
        double requested=0,backupMs=0,totalMs=0;
        const auto requestBackup=[&] {
            requested=now();
            backup();
            backupMs=now()-requested;
        };
        int paintCount=0;
        qint64 area=0;
        for (int i=0;i<strokes;++i) {
            if (checkpoint && overlap && i==strokes/2) requestBackup();
            const bool timed=i%stride==0 || i+1==strokes;
            if (timed) flushPaint();
            const double x=90+random()%1740;
            const QPointF origin=QPointF(x,90+random()%900)*(uhd ? 2 : 1);
            double angle=(random()%6283)*.001;
            if (uhd) {
                const auto radial=origin-QPointF(1920,1080);
                angle=std::atan2(radial.y(),radial.x())+1.2+.09*angle+.2*std::sin(f*.3);
                canvas.color=palette[i%6];
            }
            const QPointF u(std::cos(angle),std::sin(angle)),v(-u.y(),u.x());
            const auto version=session.version;
            double cpu=0;
            for (int k=0;k<samples;++k) {
                const bool first=k==0,last=k==samples-1;
                const double step=uhd ? 20 : 10;
                const QPointF point=transform.map(origin+u*(step*k)+v*(step*std::sin(k*.6)));
                QTabletEvent event(first?QEvent::TabletPress:last?QEvent::TabletRelease:QEvent::TabletMove,
                    &pen,point,canvas.mapToGlobal(point),last?0.:.25+.7*std::sin(k*.44),k*3-10,25-4*k,
                    0,0,0,Qt::NoModifier,first||last?Qt::LeftButton:Qt::NoButton,last?Qt::NoButton:Qt::LeftButton);
                event.setTimestamp(100+((f*strokes+i)*samples+k)*6);
                const int before=paints.count;
                const auto pixels=paints.area;
                const double start=now();
                QApplication::sendEvent(&canvas,&event);
                cpu+=now()-start;
                if (timed) {
                    flushPaint();
                    const double elapsed=now()-start;
                    (first?down:last?up:move).append(elapsed);
                    if (overlap && requested>0) duringBackup.append(elapsed);
                    paintCount+=paints.count-before;
                    area+=paints.area-pixels;
                    if (paints.count==before) {
                        qWarning("Missing paint at frame %d stroke %d point %d",f+1,i+1,k);
                        return false;
                    }
                }
            }
            dispatch.append(cpu);
            if (canvas.tracing || session.trace.device!="pen" || session.trace.points.size()!=samples ||
                session.version!=version+1 || !session.artwork() || session.artwork()->pixels.tiles.isEmpty()) {
                qWarning("Stroke failed at frame %d stroke %d",f+1,i+1);
                return false;
            }
        }
        const double drawMs=now()-begin-seek-backupMs;
        if (checkpoint) {
            if (!overlap) requestBackup();
            if (!finishBackup()) {
                qWarning("Recovery failed at frame %d",f+1);
                return false;
            }
            totalMs=now()-requested;
        }
        const auto moves=stats(move);
        rows.append(QJsonObject{{"frame",f+1},{"ghosts",visibleGhosts},{"tiles",session.artwork()->pixels.tiles.size()},
            {"brush",canvas.brush.name},{"diameter",canvas.penSize},{"drawMs",drawMs},{"seekMs",seek},{"dispatchMs",stats(dispatch)},{"downMs",stats(down)},
            {"moveMs",moves},{"upMs",stats(up)},{"paints",paintCount},
            {"meanCanvasPercent",100.*area/paintCount/canvas.width()/canvas.height()},
            {"backupCallMs",backupMs},{"backupTotalMs",totalMs},{"afterRequestMs",stats(duringBackup)},
            {"peakMiB",peakMiB()}});
        qInfo("Frame %d/%d, %.0f ms drawing, p95 down/move/up %.2f/%.2f/%.2f ms, recovery %.1f/%.1f ms, %.0f MiB",
              f+1,frames,drawMs,stats(down)["p95"].toDouble(),moves["p95"].toDouble(),stats(up)["p95"].toDouble(),
              backupMs,totalMs,peakMiB());
    }
    const QString hash=digest(session.project.doc);
    if (!session.history(true) || !session.history(false) || digest(session.project.doc)!=hash) return false;
    const auto project=folder.filePath("Stroke load.celproj");
    QString error;
    auto copy=session.project;
    const double start=now();
    if (!save(project,copy,error)) { qWarning()<<error; return false; }
    const double saveMs=now()-start;
    const double loadStart=now();
    auto reopened=load(project,error);
    const double reloadMs=now()-loadStart;
    if (!reopened || reopened->recovered || digest(reopened->doc)!=hash) {
        qWarning()<<"Reload or pixel check failed"<<error;
        return false;
    }
    const auto &doc=session.project.doc;
    const QString profile=!uhd ? "hd" : scene==StrokeScene::Studio4K ? "studio-4k" : "brushes-4k";
    const QJsonObject report{{"profile",profile},{"width",doc.size.width()},{"height",doc.size.height()},
        {"layers",doc.layers.size()},{"frames",frames},{"strokesPerFrame",strokes},{"pointsPerStroke",samples},
        {"stride",stride},{"previous",ghosts},{"backupEvery",period},{"overlap",overlap},
        {"platform",QGuiApplication::platformName()},{"qt",qVersion()},
        {"dpr",canvas.devicePixelRatioF()},{"canvasWidth",canvas.width()},{"canvasHeight",canvas.height()},
        {"pngObjects",QDir(project+"/objects").entryList({"*.png"},QDir::Files).size()},
        {"reloadMs",reloadMs},{"peakAfterReloadMiB",peakMiB()},
        {"sha256",hash},{"saveMs",saveMs},{"framesMeasured",rows}};
    QSaveFile file(folder.filePath("report.json"));
    const auto bytes=QJsonDocument(report).toJson();
    return file.open(QIODevice::WriteOnly) && file.write(bytes)==bytes.size() && file.commit();
}
}
