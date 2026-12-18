#import <AppKit/AppKit.h>
#import <Metal/Metal.h>
#import <QuartzCore/CAMetalLayer.h>

#include "model.h"
#include <QCommandLineParser>
#include <QFile>
#include <QGuiApplication>
#include <QJsonDocument>
#include <QScreen>
#include <QTimer>
#include <QWindow>
#include <algorithm>
#include <cmath>
#include <iostream>

using namespace cel;

namespace {
QJsonObject stats(QVector<double> values) {
    std::sort(values.begin(), values.end());
    auto percentile = [&](double fraction) {
        auto i = qsizetype(std::ceil(values.size() * fraction)) - 1;
        return std::round(values.at(i) * 1000) / 1000;
    };
    return {{"n", int(values.size())}, {"p50", percentile(.50)},
            {"p95", percentile(.95)}, {"max", percentile(1)}};
}

// A drawable contains all ink through 'end'. A skipped drawable's samples
// first become visible on the next successfully presented cumulative frame.
struct Frame {
    qsizetype end;
    double presented = 0;
};

class Replay : public QWindow {
    CAMetalLayer *layer = nil;
    id<MTLCommandQueue> queue = nil;
    Stroke stroke;
    Surface ink;
    DabState brushState;
    QImage image{Width, Height, QImage::Format_ARGB32_Premultiplied};
    QVector<Frame> frames;
    QVector<double> arrivals;
    QTimer timer;
    double start = 0;
    qsizetype callbacks = 0;

    double due(qsizetype index) const {
        return start + (stroke.points[index].timeMs - stroke.points.first().timeMs) / 1000.;
    }
    void finish() {
        QVector<double> scheduled, dispatched;
        qsizetype sample = 0;
        int skipped = 0;
        for (const auto &frame : std::as_const(frames)) {
            if (!frame.presented) {
                ++skipped;
                continue;
            }
            while (sample < frame.end) {
                const double delay = frame.presented - arrivals[sample];
                if (delay < 0) {
                    qWarning("Presentation clock precedes dispatch");
                    QCoreApplication::exit(2);
                    return;
                }
                dispatched.append(1000 * delay);
                scheduled.append(1000 * (frame.presented - due(sample)));
                ++sample;
            }
        }
        if (sample != stroke.points.size()) {
            qWarning("Final samples were never presented");
            QCoreApplication::exit(2);
            return;
        }
        QJsonObject report{
            {"device", stroke.device}, {"samples", int(sample)}, {"display", screen()->name()},
            {"refreshHz", screen()->refreshRate()}, {"qt", qVersion()},
            {"renderer", "256 px CPU tiles on white, 1920x1080 BGRA to CAMetalLayer"},
            {"mode", "Timed replay of recorded samples"},
            {"drawableLimit", int(layer.maximumDrawableCount)},
            {"drawables", int(frames.size())}, {"skippedDrawables", skipped},
            {"dispatchToPresentedMs", stats(dispatched)}, {"scheduledToPresentedMs", stats(scheduled)}
        };
        std::cout << QJsonDocument(report).toJson().constData() << std::flush;
        QCoreApplication::exit(0);
    }
    void tick() {
        @autoreleasepool {
            const auto now = CACurrentMediaTime();
            while (arrivals.size() < stroke.points.size() && due(arrivals.size()) <= now) {
                const auto index = arrivals.size();
                arrivals.append(now);
                ink.paintSegment(stroke, index,&brushState);
            }
            if (frames.isEmpty() || frames.last().end != arrivals.size()) {
                if (!submit()) {
                    qWarning("Cannot submit a frame to Metal");
                    QCoreApplication::exit(2);
                    return;
                }
            }
            if (arrivals.size() == stroke.points.size()) {
                timer.stop();
                return;
            }
            const double remaining = due(arrivals.size()) - CACurrentMediaTime();
            timer.start(std::max(0, int(std::ceil(remaining * 1000))));
        }
    }
    bool submit() {
        image.fill(Qt::white);
        QPainter painter(&image);
        ink.composite(painter);
        painter.end();
        id<CAMetalDrawable> drawable = [layer nextDrawable];
        id<MTLBuffer> source = [layer.device newBufferWithBytes:image.constBits()
                                                      length:image.sizeInBytes()
                                                     options:MTLResourceStorageModeShared];
        id<MTLCommandBuffer> command = [queue commandBuffer];
        id<MTLBlitCommandEncoder> blit = [command blitCommandEncoder];
        if (!drawable || !source || !blit) return false;
        [blit copyFromBuffer:source sourceOffset:0 sourceBytesPerRow:image.bytesPerLine()
             sourceBytesPerImage:image.sizeInBytes() sourceSize:MTLSizeMake(Width, Height, 1)
             toTexture:drawable.texture destinationSlice:0 destinationLevel:0
             destinationOrigin:MTLOriginMake(0, 0, 0)];
        [blit endEncoding];
        const auto index = frames.size();
        frames.append(Frame{arrivals.size()});
        [drawable addPresentedHandler:^(id<MTLDrawable> result) {
            const double timestamp = result.presentedTime;
            dispatch_async(dispatch_get_main_queue(), ^{
                frames[index].presented = timestamp;
                ++callbacks;
                if (callbacks == frames.size() && arrivals.size() == stroke.points.size()) finish();
            });
        }];
        [command presentDrawable:drawable];
        [command commit];
        return true;
    }

public:
    Replay(Stroke trace, QScreen *display) : QWindow(display), stroke(std::move(trace)) {
        setSurfaceType(QSurface::MetalSurface);
        setFlags(Qt::Window | Qt::WindowStaysOnTopHint | Qt::WindowDoesNotAcceptFocus);
        setTitle("Pluto · Timed stroke replay");
        const QRect area = screen()->availableGeometry();
        const QSize size = QSize(960, 540).scaled(area.size() * .65, Qt::KeepAspectRatio);
        setGeometry(QRect(area.center() - QPoint(size.width()/2, size.height()/2), size));
        setMinimumSize(size);
        setMaximumSize(size);
        timer.setTimerType(Qt::PreciseTimer);
        timer.setSingleShot(true);
        connect(&timer, &QTimer::timeout, this, &Replay::tick);
    }
    void begin() {
        NSView *view = (__bridge NSView *)reinterpret_cast<void *>(winId());
        if (!(view.window.occlusionState & NSWindowOcclusionStateVisible)) {
            qWarning("The replay window is occluded");
            QCoreApplication::exit(2);
            return;
        }
        view.wantsLayer = YES;
        layer = [CAMetalLayer layer];
        layer.frame = view.bounds;
        [view.layer addSublayer:layer];
        layer.device = MTLCreateSystemDefaultDevice();
        layer.maximumDrawableCount = QCoreApplication::arguments().contains("--double-buffer") ? 2 : 3;
        layer.framebufferOnly = NO;
        layer.pixelFormat = MTLPixelFormatBGRA8Unorm;
        layer.drawableSize = CGSizeMake(Width, Height);
        queue = [layer.device newCommandQueue];
        start = CACurrentMediaTime();
        tick();
    }
};
}

int main(int argc, char **argv) {
    QGuiApplication app(argc, argv);
    QCommandLineParser cli;
    cli.addHelpOption();
    cli.addOption({"double-buffer", "Use two Metal drawables instead of three."});
    cli.addOption({"screen", "Use the display at this zero-based index.", "index"});
    cli.addOption({"list-screens", "List connected displays and exit."});
    cli.addPositionalArgument("trace", "Recorded stroke JSON file.");
    cli.process(app);
    const auto screens = app.screens();
    if (cli.isSet("list-screens")) {
        for (qsizetype i = 0; i < screens.size(); ++i)
            std::cout << i << "  " << screens[i]->name().toStdString() << "  "
                      << screens[i]->refreshRate() << " Hz\n";
        return 0;
    }
    QScreen *display = app.primaryScreen();
    if (cli.isSet("screen")) {
        bool ok = false;
        const auto index = cli.value("screen").toInt(&ok);
        if (!ok || !(display = screens.value(index))) return 3;
    }
    QFile file(cli.positionalArguments().value(0));
    if (cli.positionalArguments().size() != 1 || !file.open(QIODevice::ReadOnly) ||
        file.size() > 16 * 1024 * 1024) return 3;
    auto stroke = Stroke::parse(QJsonDocument::fromJson(file.readAll()).object());
    if (!stroke || stroke->erase) return 3;
    const auto duration = stroke->points.last().timeMs - stroke->points.first().timeMs;
    if (duration > 60000) return 3;
    if (app.platformName() != "cocoa" || !display) return 2;
    Replay replay(std::move(*stroke), display);
    replay.show();
    QTimer::singleShot(500, &replay, &Replay::begin);
    QTimer::singleShot(int(duration) + 5000, &app, [] { QCoreApplication::exit(2); });
    return app.exec();
}
