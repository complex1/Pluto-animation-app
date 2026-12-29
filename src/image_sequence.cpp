#include "image_sequence.h"

#include <QBitArray>
#include <QColorSpace>
#include <QDataStream>
#include <QDir>
#include <QFile>
#include <QImageWriter>
#include <QRegularExpression>
#include <QTemporaryDir>
#include <QtEndian>
#include <algorithm>

namespace cel {
QString imageExtension(ImageFormat format) {
    switch (format) {
    case ImageFormat::Png: return "png";
    case ImageFormat::Jpeg: return "jpg";
    case ImageFormat::Tiff: return "tif";
    case ImageFormat::Bmp: return "bmp";
    case ImageFormat::Tga: return "tga";
    }
    return {};
}

namespace {
bool needsMatte(ImageFormat format) {
    return format==ImageFormat::Jpeg || format==ImageFormat::Bmp;
}

struct SampleFrame {
    int scene, local, number; // zero-based local frame, one-based source number
    int row=-1,held=0;
};

// Trim in timeline space before visiting a held exposure. A repeating group
// only needs one cycle, even if the scene plays that cycle thousands of times.
void collectDrawings(QVector<SampleFrame> &list,const Scene &scene,int index,int offset,int first,int end) {
    for (int row=0;row<scene.layers.size();++row) {
        const auto &layer=scene.layers.at(row);
        if (layer.drawings.isEmpty() || !stackVisible(scene.layers,row) || layer.referenceOnly) continue;
        QVector<int> clocks;
        for (int parent=stackParent(scene.layers,row);parent>=0;parent=stackParent(scene.layers,parent))
            if (scene.layers[parent].playback) clocks.append(parent);
        int begin=first, stop=end;
        bool repeats=false;
        for (auto it=clocks.crbegin();it!=clocks.crend();++it) {
            const auto &clock=*scene.layers[*it].playback;
            begin=std::max(begin,clock.begin);
            stop=std::min(stop,groupEnd(clock,scene.length));
            if (clock.mode!=Playback::Once) {
                const int span=clock.end-clock.begin;
                const int cycle=clock.mode==Playback::PingPong && span>1 ? 2*span-2 : span;
                stop=std::min(stop,begin+cycle);
                repeats=true;
                break;
            }
        }
        if (begin>=stop) continue;
        auto add=[&](int local){list.append({index,local,offset+local+1,row});};
        if (!repeats) {
            for (const auto &drawing:layer.drawings) {
                if (drawing.begin>=stop) break;
                if (drawing.end>begin) {
                    add(std::max(begin,drawing.begin));
                    list.last().held=std::min(stop,drawing.end)-list.last().local-1;
                }
            }
        } else {
            QBitArray seen(layer.drawings.size());
            for (int t=begin;t<stop;++t) {
                const int source=layerFrame(scene,row,t);
                const int cel=source<0 ? -1 : layer.indexAt(source);
                if (cel>=0 && !seen.testBit(cel)) {
                    seen.setBit(cel);
                    add(t);
                }
            }
        }
    }
}

// Regular sequences retain only cumulative scene boundaries. Drawing mode
// stores one entry per selected exposure, never one per frame of a hold.
struct Batch {
    int firstScene=0,count=0;
    QVector<int> ends;
    QVector<SampleFrame> drawings;
    QString error;

    Batch(const Document &doc,const ImageOptions &opt) {
        firstScene=opt.allScenes ? 0 : doc.activeScene;
        const int stop=opt.allScenes ? doc.sceneCount() : firstScene+1;
        int total=0;
        for (int i=firstScene;i<stop;++i) {
            total+=doc.sceneAt(i).length;
            ends.append(total);
        }
        if (opt.first<1 || opt.first>opt.last || opt.last>total) {
            error="Choose a valid frame range.";
            return;
        }
        if (!opt.drawingsOnly) {
            if (opt.step<1 || opt.step>MaxFrames) {
                error="Choose a frame step from 1 to 100000.";
                return;
            }
            count=1+(opt.last-opt.first)/opt.step;
            return;
        }
        int offset=0;
        for (int i=firstScene;i<stop;++i) {
            const auto &scene=doc.sceneAt(i);
            const int begin=std::max(0,opt.first-1-offset);
            const int end=std::min(scene.length,opt.last-offset);
            if (begin<end) collectDrawings(drawings,scene,i,offset,begin,end);
            offset+=scene.length;
        }
        std::sort(drawings.begin(),drawings.end(),[](const SampleFrame &a,const SampleFrame &b) {
            return a.number==b.number ? a.row<b.row : a.number<b.number;
        });
        count=int(drawings.size());
        if (!count) error="No visible drawings in this range. Choose frames to include other layer types.";
    }

    SampleFrame at(const ImageOptions &opt,int index) const {
        if (opt.drawingsOnly) return drawings.at(index);
        const int frame=opt.first-1+index*opt.step;
        const int i=int(std::upper_bound(ends.cbegin(),ends.cend(),frame)-ends.cbegin());
        return {firstScene+i,frame-(i ? ends[i-1] : 0),frame+1};
    }
};

const QRegularExpression forbidden(R"([\\/:*?"<>|\x00-\x1f])");
const QRegularExpression reserved(R"(^(con|prn|aux|nul|com[1-9]|lpt[1-9]) *(\.|$))",
                                  QRegularExpression::CaseInsensitiveOption);

QString fileName(const Document &doc,const ImageOptions &opt,const Batch &batch,int index) {
    const auto sample=batch.at(opt,index);
    const qint64 last=opt.start<0 ? batch.at(opt,batch.count-1).number : qint64(opt.start)+batch.count-1;
    const int width=std::max(opt.padding,int(QString::number(last).size()));
    const qint64 n=opt.start<0 ? sample.number : qint64(opt.start)+index;
    const auto number=QString::number(n).rightJustified(width,'0');
    QString stem=opt.prefix+"-"+number;
    const auto suffix="."+imageExtension(opt.format);
    if (sample.row>=0) {
        // Include a stable row number even if two names sanitize identically.
        stem+=QString("-L%1-").arg(sample.row+1,2,10,QChar('0'));
        auto label=doc.sceneAt(sample.scene).layers.at(sample.row).name.left(100).trimmed();
        label.replace(forbidden,"_");
        const int remaining=255-int(QFile::encodeName(stem+suffix).size());
        while (!label.isEmpty() && (label.back().isHighSurrogate() || QFile::encodeName(label).size()>remaining))
            label.chop(1);
        // Even the fallback fits if only one byte remains. Every row has
        // the same width before its label, so this bound holds across a batch.
        stem+=label.isEmpty() ? QString("_") : label;
    }
    return stem+suffix;
}

ImagePlan describe(const Document &doc,const ImageOptions &opt,const Batch &batch) {
    ImagePlan plan;
    plan.count=batch.count;
    if (!batch.error.isEmpty()) plan.error=batch.error;
    else if (!Document::supports(opt.size,doc.fps)) plan.error="Choose an image size from 1 to 4096 px per side.";
    else if (imageExtension(opt.format).isEmpty()) plan.error="Choose a supported image format.";
    else if (opt.start < -1 || opt.padding<1 || opt.padding>12) plan.error="Choose valid numbering and 1 to 12 digits.";
    else if (opt.format==ImageFormat::Jpeg && (opt.quality<1 || opt.quality>100))
        plan.error="Choose JPEG quality from 1 to 100.";
    else if (needsMatte(opt.format) && (!opt.matte.isValid() || opt.matte.alpha()!=255))
        plan.error="Choose an opaque matte for JPEG or BMP.";
    if (!plan.error.isEmpty()) return plan;
    const auto &name=opt.prefix;
    if (name.trimmed().isEmpty() || name!=name.trimmed() || name.endsWith('.') || !name.isValidUtf16() ||
        name.contains(forbidden) || name.contains(reserved)) {
        plan.error="Use a valid sequence name without path separators.";
        return plan;
    }
    plan.firstName=fileName(doc,opt,batch,0);
    plan.lastName=fileName(doc,opt,batch,batch.count-1);
    const auto example=[&](int index){
        const auto sample=batch.at(opt,index);
        plan.examples.append({fileName(doc,opt,batch,index),sample.number,sample.scene,sample.local+1,sample.held});
    };
    for (int i=0;i<std::min(batch.count,3);++i) example(i);
    if (batch.count>3) example(batch.count-1);
    if (QFile::encodeName(plan.firstName).size()>255 || QFile::encodeName(plan.lastName).size()>255)
        plan.error="Use a shorter sequence name.";
    else if (opt.directory.isEmpty() || !QFileInfo(opt.directory).isDir())
        plan.error="Select an existing destination folder.";
    else {
        const QFileInfo target(QDir(opt.directory),name);
        if (target.exists() || target.isSymLink())
            plan.error="That name is already in use. Choose a new name or another destination.";
    }
    return plan;
}

QImage render(Document doc,SampleFrame sample,const ImageOptions &opt,QSize size) {
    if (!doc.switchScene(sample.scene) || !Document::supports(size,doc.fps)) return {};
    if (opt.omitBackground || sample.row>=0) doc.background=QColor();
    if (sample.row>=0) {
        // Keep the dependency graph for camera, rigs, clocks and transforms.
        // Independent drawings must not pick up adjacent layers' mask pixels.
        for (auto &row:doc.layers) row.visible=false;
        for (int i=sample.row;i>=0;i=stackParent(doc.layers,i)) {
            auto &row=doc.layers[i];
            row.visible=true;
            row.stack.clipped=false;
            row.stack.mask=Mask::Show;
            row.stack.blend=Blend::Normal;
        }
    }
    auto image=exportFrame(doc,sample.local,size,opt.nearest?1:opt.sampling);
    if (image.isNull() || !needsMatte(opt.format)) return image;

    QImage flat(size,QImage::Format_RGB32);
    if (flat.isNull()) return {};
    flat.setColorSpace(QColorSpace::SRgb);
    flat.fill(opt.matte);
    QPainter painter(&flat);
    painter.drawImage(0,0,image);
    painter.end();
    return flat;
}

// Qt's optional image plugins vary across platforms. Write baseline TIFF
// with one interleaved, uncompressed strip and unassociated alpha.
bool writeTiff(QFile &file,const QImage &image) {
    const auto rgba=image.convertToFormat(QImage::Format_RGBA8888);
    if (rgba.isNull()) return false;
    QDataStream out(&file);
    out.setByteOrder(QDataStream::LittleEndian);
    constexpr quint16 fields=14, shortType=3, longType=4, rationalType=5;
    constexpr quint32 bits=8+2+12*fields+4, resolution=bits+8, strip=resolution+8;
    out<<quint16(0x4949)<<quint16(42)<<quint32(8)<<fields;
    auto tag=[&](quint16 id,quint16 type,quint32 count,quint32 value) {out<<id<<type<<count<<value;};
    tag(256,longType,1,rgba.width());
    tag(257,longType,1,rgba.height());
    tag(258,shortType,4,bits);
    tag(259,shortType,1,1);
    tag(262,shortType,1,2); // RGB
    tag(273,longType,1,strip);
    tag(277,shortType,1,4);
    tag(278,longType,1,rgba.height());
    tag(279,longType,1,rgba.sizeInBytes());
    tag(282,rationalType,1,resolution);
    tag(283,rationalType,1,resolution);
    tag(284,shortType,1,1);
    tag(296,shortType,1,2);
    tag(338,shortType,1,2); // straight alpha
    out<<quint32(0)<<quint16(8)<<quint16(8)<<quint16(8)<<quint16(8)<<quint32(72)<<quint32(1);
    return out.status()==QDataStream::Ok && file.write(reinterpret_cast<const char *>(rgba.constBits()),
                                                       rgba.sizeInBytes())==rgba.sizeInBytes();
}

bool writeTga(QFile &file,const QImage &image) {
    const auto bgra=image.convertToFormat(QImage::Format_RGBA8888).rgbSwapped();
    if (bgra.isNull()) return false;
    QByteArray header(18,'\0');
    header[2]=2; // uncompressed true color
    qToLittleEndian<quint16>(image.width(),header.data()+12);
    qToLittleEndian<quint16>(image.height(),header.data()+14);
    header[16]=32;
    header[17]=0x28; // top left, eight attribute bits
    if (file.write(header)!=header.size() ||
        file.write(reinterpret_cast<const char *>(bgra.constBits()),bgra.sizeInBytes())!=bgra.sizeInBytes()) return false;
    QByteArray footer(495+26,'\0');
    qToLittleEndian<quint16>(495,footer.data());
    footer[494]=3; // useful, unassociated alpha
    qToLittleEndian<quint32>(18+bgra.sizeInBytes(),footer.data()+495);
    footer.replace(495+8,17,"TRUEVISION-XFILE.");
    return file.write(footer)==footer.size();
}

bool save(QFile &file,const QImage &image,const ImageOptions &opt,QString &error) {
    if (!file.open(QIODevice::WriteOnly|QIODevice::NewOnly)) return false;
    bool ok=false;
    if (opt.format==ImageFormat::Tiff) ok=writeTiff(file,image);
    else if (opt.format==ImageFormat::Tga) ok=writeTga(file,image);
    else {
        QImageWriter writer(&file,imageExtension(opt.format).toLatin1());
        if (opt.format==ImageFormat::Jpeg) writer.setQuality(opt.quality);
        ok=writer.write(image);
        if (!ok) error=writer.errorString();
    }
    if (!ok || !file.flush()) return false;
    file.close();
    return file.error()==QFile::NoError;
}
}

ImagePlan imagePlan(const Document &doc,const ImageOptions &options) {
    return describe(doc,options,Batch(doc,options));
}

int sequenceSourceFrame(const Document &doc,const ImageOptions &options,int index) {
    const Batch batch(doc,options);
    return index>=0 && index<batch.count ? batch.at(options,index).number : 0;
}

QImage sequencePreview(const Document &doc,const ImageOptions &options,int index,QSize previewSize,QString *name) {
    const Batch batch(doc,options);
    if (index<0 || index>=batch.count) return {};
    if (name) *name=fileName(doc,options,batch,index);
    return render(doc,batch.at(options,index),options,previewSize);
}

SequenceResult writeImageSequence(Document snapshot,ImageOptions options,
                                  const std::function<bool(int)> &progress) {
    auto fail=[](const QString &message){return SequenceResult{SequenceStatus::Failed,message};};
    if (!snapshot.valid()) return fail("The project cannot be rendered.");
    const Batch batch(snapshot,options);
    const auto plan=describe(snapshot,options,batch);
    if (!plan.error.isEmpty()) return fail(plan.error);
    const auto directory=QDir(options.directory);
    const auto destination=directory.absoluteFilePath(options.prefix);
    const SequenceResult cancelled{SequenceStatus::Cancelled,{}};
    if (progress && !progress(0)) return cancelled;
    QTemporaryDir stage(directory.absoluteFilePath(".cel-images-XXXXXX"));
    if (!stage.isValid()) return fail(stage.errorString());
    for (int index=0;index<plan.count;++index) {
        const auto sample=batch.at(options,index);
        const auto image=render(snapshot,sample,options,options.size);
        if (image.isNull()) return fail(QString("Cannot render frame %1.").arg(sample.number));
        const auto name=fileName(snapshot,options,batch,index);
        QFile file(stage.filePath(name));
        QString error;
        if (!save(file,image,options,error))
            return fail("Cannot write "+name+". "+(error.isEmpty() ? file.errorString() : error));
        if (progress && !progress(index+1)) return cancelled;
    }
    if (!publishExport(stage.path(),destination))
        return fail("Cannot create the output folder. Check the name and permissions.");
    stage.setAutoRemove(false);
    return {SequenceStatus::Completed,QDir::toNativeSeparators(destination)};
}

SequenceResult writePngSequence(Document snapshot,SequenceOptions options,
                                const std::function<bool(int)> &progress) {
    ImageOptions images;
    static_cast<SequenceOptions &>(images)=std::move(options);
    return writeImageSequence(std::move(snapshot),std::move(images),progress);
}
}
