// Render silent projects or mix the audio of all scenes with Pluto's export pipeline.
// Build against studio_core and the same Qt installation as the desktop app.
#include "store.h"
#include <QGuiApplication>
#include <QPainter>
#include <cstdio>

int main(int argc,char **argv) {
    QGuiApplication app(argc,argv);
    const bool audio=argc==3 && QString::fromUtf8(argv[2])=="--mix";
    if (argc!=2 && !audio) return 2;
    QString error;
    auto project=cel::load(QString::fromUtf8(argv[1]),error);
    if (!project) {
        std::fprintf(stderr,"%s\n",qPrintable(error));
        return 1;
    }
    const auto &doc=project->doc;
    if (audio) {
        for (int i=0;i<doc.sceneCount();++i) {
            const auto &scene=doc.sceneAt(i);
            const auto count=cel::frameSample(scene.length,doc.fps);
            const auto sound=cel::mixSceneRange(scene,doc.symbols,doc.fps,0,count);
            const auto bytes=static_cast<size_t>(count*2);
            if (sound.size()!=count*2 || std::fwrite(sound.constData(),1,bytes,stdout)!=bytes) return 1;
        }
        return std::fflush(stdout)==0 ? 0 : 1;
    }
    if (doc.sceneCount()!=1 || doc.hasSound()) {
        std::fprintf(stderr,"Use Pluto's full movie export for sound or multiple scenes.\n");
        return 1;
    }
    QImage preview(doc.outputSize(),QImage::Format_ARGB32);
    if (preview.isNull()) return 1;
    for (int frame=0;frame<doc.length;++frame) {
        auto image=doc.image(frame);
        if (image.isNull()) return 1;
        // H.264 playback needs a matte for the transparent Firefly scene.
        preview.fill(QColor("#121329"));
        QPainter painter(&preview);
        painter.drawImage(QPoint(),image);
        painter.end();
        auto bytes=static_cast<size_t>(preview.sizeInBytes());
        if (std::fwrite(preview.constBits(),1,bytes,stdout)!=bytes) return 1;
    }
    return std::fflush(stdout)==0 ? 0 : 1;
}
