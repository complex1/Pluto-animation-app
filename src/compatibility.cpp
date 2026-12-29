#include "compatibility.h"
#include "store.h"
#include <QDir>
#include <QFileInfo>
#include <QTemporaryDir>

namespace cel {
SequenceResult compatibilityCopy(const Document &source,const QString &target,
                                 const std::function<bool(int)> &progress) {
    const auto failure=[](QString why){return SequenceResult{SequenceStatus::Failed,why};};
    const QFileInfo destination(target);
    if (destination.exists() || destination.isSymLink() || !target.endsWith(".celproj",Qt::CaseInsensitive))
        return failure("Choose an unused .celproj folder name.");
    if (!Document::supports(source.outputSize(),source.fps))
        return failure("The camera size is outside the range for a standalone scene.");
    auto doc=Document::create(false,source.outputSize(),source.fps,source.name,source.length);
    doc.sceneName=source.sceneName;
    auto &layer=doc.layers.first();
    layer.name="Rendered scene";
    layer.drawings.clear();
    if (source.hasSound()) {
        const qint64 total=frameSample(source.length,source.fps);
        if (total>64*1024*1024) return failure("The mixed soundtrack exceeds the earlier 128 MiB audio limit.");
        constexpr int limit=120*SampleRate;
        for (qint64 at=0;at<total;at+=limit) {
            const int count=int(std::min<qint64>(total-at,limit));
            auto mono=source.mixRange(source.fps,at,count);
            if (mono.size()!=2*count) return failure("Could not mix this scene for earlier versions.");
            doc.audio.append({"Soundtrack",std::move(mono),at,0,count});
        }
    }
    int objects=0;
    QImage prior;
    for (int f=0;f<source.length;++f) {
        if (progress && !progress(f)) return {SequenceStatus::Cancelled,{}};
        auto image=source.image(f);
        if (image.isNull()) return failure("A frame could not be rendered.");
        if (image==prior) {
            layer.drawings.last().end=f+1;
            continue;
        }
        auto drawing=doc.blankDrawing(f,f+1);
        auto &pixels=drawing.artwork.first().pixels;
        pixels.importImage(image);
        for (auto it=pixels.tiles.begin();it!=pixels.tiles.end();++it) {
            if (!layer.drawings.isEmpty()) {
                const auto &last=layer.drawings.last().artwork.first().pixels.tiles;
                auto match=last.constFind(it.key());
                if (match!=last.cend() && match.value()==it.value()) {
                    it.value()=match.value();
                    continue;
                }
            }
            if (++objects>MaxObjects) return failure("Too many different raster tiles. Export a shorter scene or a PNG sequence.");
        }
        layer.drawings.append(std::move(drawing));
        prior=std::move(image);
    }
    QTemporaryDir staging(destination.absoluteDir().filePath(".pluto-compat-XXXXXX"));
    if (!staging.isValid()) return failure("Cannot write a staged project in this folder.");
    const auto path=staging.filePath("scene.celproj");
    Project project{std::move(doc),{},0};
    QString why;
    if (!save(path,project,why)) return failure(why);
    if (progress && !progress(source.length)) return {SequenceStatus::Cancelled,{}};
    if (!QDir().rename(path,destination.absoluteFilePath())) return failure("Could not publish the compatibility project.");
    return {SequenceStatus::Completed,target};
}
}
