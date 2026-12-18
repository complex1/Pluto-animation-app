// Real Canvas render completion, including frame evaluation, rather than display latency.
// Run on a quiet machine with the same platform, display scale and projects on both builds.
#include "canvas.h"
#include <QApplication>
#include <QCryptographicHash>
#include <QElapsedTimer>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QMouseEvent>
#include <cmath>
#include <iostream>
#include <stdexcept>
#ifdef Q_OS_MACOS
#include <sys/resource.h>
#endif

using namespace cel;
namespace {
struct Samples {
    QList<double> ms;
    QCryptographicHash pixels{QCryptographicHash::Sha256};
    template<class F> void measure(F draw,const QImage &image) {
        QElapsedTimer clock;
        clock.start();
        draw();
        ms.append(double(clock.nsecsElapsed())/1.e6);
        // Hash outside the timed region. Check every pixel, including alpha.
        if (image.isNull()) throw std::runtime_error("Empty render");
        pixels.addData(QByteArrayView(reinterpret_cast<const char *>(image.constBits()),image.sizeInBytes()));
    }
    QJsonObject report() {
        std::sort(ms.begin(),ms.end());
        double total=0;
        for (auto t:ms) total+=t;
        return {{"count",int(ms.size())},{"meanMs",total/ms.size()},
                {"medianMs",ms.at((ms.size()-1)/2)},{"p95Ms",ms.at(qCeil(ms.size()*.95)-1)},
                {"sha256",QString::fromLatin1(pixels.result().toHex())}};
    }
};

QJsonObject run(const QString &path) {
    QString error;
    auto project=load(path,error);
    if (!project || project->recovered) throw std::runtime_error((path+" "+error).toStdString());
    Session s{std::move(*project),{},{},{},{},{}};
    Canvas c(s);
    c.prepare=c.changed=c.monitor=[] {};
    c.resize(960,560);
    c.ensurePolished();
    const double dpr=c.devicePixelRatioF();
    QImage image(c.size()*dpr,QImage::Format_ARGB32_Premultiplied);
    if (image.isNull()) throw std::runtime_error("Viewport allocation failed");
    image.setDevicePixelRatio(dpr);
    image.fill(Qt::transparent);
    c.render(&image);
    const auto &doc=s.project.doc;
    const int frames=std::min(24,doc.length);
    QJsonObject result{{"scene",QFileInfo(path).fileName()},{"width",doc.size.width()},
                       {"height",doc.size.height()},{"fps",doc.fps},{"dpr",dpr}};
    c.playing=true;
    for (const QString loop:{"first","repeat"}) {
        Samples paint,nav;
        for (int f=0;f<frames;++f) {
            paint.measure([&]{s.select({0,f});c.render(&image);},image);
            QImage small;
            nav.measure([&]{small=c.navigatorPreview(doc.outputSize().scaled({260,160},Qt::KeepAspectRatio));},small);
        }
        result.insert(loop,paint.report());
        result.insert(loop+"Navigator",nav.report());
    }
    c.playing=false;
    s.select({0,0});
    c.setViewScale(4.*c.fitScale());
    Samples pan;
    for (int i=0;i<12;++i) {
        pan.measure([&]{
            c.centerOnStage({doc.size.width()*(.32+i*.03),doc.size.height()*.55});
            c.render(&image);
        },image);
    }
    result.insert("pan",pan.report());
    if (!s.addRow("Benchmark")) throw std::runtime_error("Cannot add drawing layer");
    c.resetView();
    c.render(&image);
    Samples draw;
    for (int i=0;i<32;++i) {
        const QPointF pt(365+7*i,270+30*std::sin(i*.19));
        const QRegion dirty(QRect(pt.toPoint()-QPoint(48,48),QSize(96,96)));
        draw.measure([&]{
            auto type=i==0 ? QEvent::MouseButtonPress : i==31 ? QEvent::MouseButtonRelease : QEvent::MouseMove;
            QMouseEvent event(type,pt,pt,pt,type==QEvent::MouseMove ? Qt::NoButton : Qt::LeftButton,
                              i==31 ? Qt::NoButton : Qt::LeftButton,Qt::NoModifier,Qt::MouseEventNotSynthesized);
            event.setTimestamp(100+8*i);
            QApplication::sendEvent(&c,&event);
            c.render(&image,dirty.boundingRect().topLeft(),dirty);
        },image);
    }
    if (s.trace.points.size()!=32 || c.tracing) throw std::runtime_error("Stroke was interrupted");
    result.insert("stroke",draw.report());
    return result;
}
}

int main(int argc,char **argv) {
    QApplication app(argc,argv);
    if (argc<2) {
        std::cerr<<"Usage: workspace_bench project.celproj [more.celproj ...]\n";
        return 2;
    }
    try {
        QJsonArray runs;
        for (const auto &path:app.arguments().mid(1)) {
            std::cerr<<QFileInfo(path).fileName().toStdString()<<"\n";
            runs.append(run(path));
        }
        QJsonObject root{{"platform",QApplication::platformName()},{"qt",qVersion()},{"runs",runs}};
#ifdef Q_OS_MACOS
        rusage usage{};
        if (getrusage(RUSAGE_SELF,&usage)==0) root.insert("peakProcessMiB",usage.ru_maxrss/1048576.);
#endif
        std::cout<<QJsonDocument(root).toJson().toStdString();
    } catch (const std::exception &e) {
        std::cerr<<e.what()<<"\n";
        return 1;
    }
}
