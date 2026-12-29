#include "gif.h"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QTemporaryDir>
#include <algorithm>
#include <array>
#include <cmath>

namespace cel {
namespace {
qint64 sourceCount(const GifOptions &o,int rate) {
    if (rate<1 || rate>MaxFps || o.fps<1 || o.fps>MaxFps ||
        o.first<1 || o.last<o.first || o.last>MaxFrames*MaxScenes) return 0;
    return o.last-o.first+1;
}
bool validPalette(const GifOptions &o) {
    return o.depth>=2 && o.depth<=8 && o.quality>=1 && o.quality<=100 &&
           o.cutoff>=0 && o.cutoff<=255 && (o.cutoff || (o.matte.isValid() && o.matte.alpha()==255));
}

// Histogram buckets accumulate full-precision RGB before reducing the palette.
// Very small palettes and flat artwork bypass the histogram entirely.
using Color=std::array<int,3>;
Color channels(QRgb c) { return {qRed(c),qGreen(c),qBlue(c)}; }
QRgb rgb(Color c) { return qRgb(c[0],c[1],c[2]); }
struct Sum {
    std::array<qint64,3> sum{};
    int count=0;
    void add(Color pixel,int weight=1) {
        for (int i=0;i<3;++i) sum[i]+=qint64(pixel[i])*weight;
        count+=weight;
    }
    Color mean() const {
        Color result;
        for (int i=0;i<3;++i) result[i]=int((sum[i]+count/2)/count);
        return result;
    }
};
struct SampleColor {
    Color color;
    int weight;
};

// Split the box with the largest remaining channel variance, at its weighted
// median. This spends palette entries where the image actually needs them.
struct Box {
    int first,end;
    Sum total{};
    int axis=0;
    double variance=-1;
    Box(const QVector<SampleColor> &samples,int begin,int limit):first(begin),end(limit) {
        std::array<qint64,3> squares{};
        for (int j=first;j<end;++j) {
            const auto &s=samples[j];
            total.add(s.color,s.weight);
            for (int i=0;i<3;++i)
                squares[i]+=qint64(s.color[i])*s.color[i]*s.weight;
        }
        if (end==first+1) return;
        for (int i=0;i<3;++i) {
            const auto v=squares[i]-double(total.sum[i])*total.sum[i]/total.count;
            if (v>variance) { variance=v; axis=i; }
        }
    }
    int split(QVector<SampleColor> &samples) const {
        std::sort(samples.begin()+first,samples.begin()+end,[this](const auto &a,const auto &b) {
            if (a.color[axis]!=b.color[axis]) return a.color[axis]<b.color[axis];
            return a.color<b.color;
        });
        int weight=0;
        for (int j=first;j<end-1;++j) {
            weight+=samples[j].weight;
            if (2*weight>=total.count) return j+1;
        }
        return end-1;
    }
};

int nearest(Color color,const QVector<Color> &palette) {
    int best=0,distance=3*256*256;
    for (int i=0;i<palette.size();++i) {
        const auto &c=palette[i];
        const int r=color[0]-c[0],g=color[1]-c[1],b=color[2]-c[2];
        const int d=r*r+g*g+b*b;
        if (d<distance) { distance=d; best=i; }
    }
    return best;
}

QVector<Color> quantize(const QVector<Sum> &bins,int limit,int passes) {
    QVector<SampleColor> samples;
    for (const auto &bin:bins)
        if (bin.count) samples.append(SampleColor{bin.mean(),bin.count});
    QVector<Box> boxes;
    boxes.append(Box(samples,0,int(samples.size())));
    while (boxes.size()<limit && boxes.size()<samples.size()) {
        auto &box=*std::max_element(boxes.begin(),boxes.end(),
            [](const Box &a,const Box &b){return a.variance<b.variance;});
        const int mid=box.split(samples),last=box.end;
        box=Box(samples,box.first,mid);
        boxes.append(Box(samples,mid,last));
    }
    QVector<Color> palette;
    for (const auto &box:std::as_const(boxes)) palette.append(box.total.mean());
    for (int pass=0;pass<passes && palette.size()<samples.size();++pass) {
        QVector<Sum> clusters(palette.size());
        for (const auto &s:std::as_const(samples)) {
            auto &cluster=clusters[nearest(s.color,palette)];
            cluster.add(s.color,s.weight);
        }
        bool changed=false;
        for (int i=0;i<palette.size();++i) {
            if (!clusters[i].count) continue;
            const auto next=clusters[i].mean();
            changed|=next!=palette[i];
            palette[i]=next;
        }
        if (!changed) break;
    }
    return palette;
}

QImage indexed(const QImage &image,const GifOptions &o) {
    if (image.isNull() || !validPalette(o)) return {};
    QImage pixels;
    if (o.cutoff) pixels=image.convertToFormat(QImage::Format_ARGB32);
    else {
        pixels=QImage(image.size(),QImage::Format_ARGB32);
        if (pixels.isNull()) return {};
        pixels.fill(o.matte);
        QPainter painter(&pixels);
        painter.drawImage(pixels.rect(),image);
    }
    if (pixels.isNull()) return {};
    QImage result(image.size(),QImage::Format_Indexed8);
    if (result.isNull()) return {};
    // Use one stable transparent index in every frame, including opaque
    // frames. A later transparent frame must clear the previous silhouette.
    const int offset=int(o.cutoff>0),capacity=(1<<o.depth)-offset;
    result.setColorTable(QVector<QRgb>(1<<o.depth,qRgb(0,0,0)));
    if (offset) result.setColor(0,qRgba(0,0,0,0));
    QHash<QRgb,int> exact;
    bool overflow=false;
    for (int y=0;y<pixels.height() && !overflow;++y) {
        const auto *src=reinterpret_cast<const QRgb *>(pixels.constScanLine(y));
        auto *dest=result.scanLine(y);
        for (int x=0;x<pixels.width();++x) {
            if (qAlpha(src[x])<o.cutoff) { dest[x]=0;continue; }
            const QRgb color=src[x]|0xff000000u;
            int index=exact.value(color,-1);
            if (index<0) {
                index=int(exact.size())+offset;
                if (index>=capacity+offset) { overflow=true;break; }
                exact.insert(color,index);
                result.setColor(index,color);
            }
            dest[x]=uchar(index);
        }
    }
    if (!overflow) return result;

    const int bits=o.quality>95 ? 6 : o.quality>25 ? 5 : 4;
    const auto key=[=](Color c) {
        return ((c[0]>>(8-bits))<<(2*bits)) | ((c[1]>>(8-bits))<<bits) | (c[2]>>(8-bits));
    };
    QVector<Sum> bins(1<<(3*bits));
    for (int y=0;y<pixels.height();++y) {
        const auto *line=reinterpret_cast<const QRgb *>(pixels.constScanLine(y));
        for (int x=0;x<pixels.width();++x) {
            if (qAlpha(line[x])<o.cutoff) continue;
            const auto c=channels(line[x]);
            bins[key(c)].add(c);
        }
    }
    const auto palette=quantize(bins,capacity,(o.quality-1)/25);
    for (int i=0;i<palette.size();++i) result.setColor(i+offset,rgb(palette[i]));
    QVector<int> cache(bins.size(),-1);
    QVector<Color> errors(pixels.width()+2),below(pixels.width()+2);
    for (int y=0;y<pixels.height();++y) {
        const auto *line=reinterpret_cast<const QRgb *>(pixels.constScanLine(y));
        auto *dest=result.scanLine(y);
        // Serpentine Floyd–Steinberg diffusion avoids a directional bias.
        const int dx=(o.dither && y%2)?-1:1;
        for (int x=dx==1?0:pixels.width()-1;x>=0 && x<pixels.width();x+=dx) {
            if (qAlpha(line[x])<o.cutoff) { dest[x]=0;continue; }
            auto c=channels(line[x]);
            if (o.dither)
                for (int i=0;i<3;++i) c[i]=std::clamp(c[i]+errors[x+1][i]/16,0,255);
            auto &index=cache[key(c)];
            if (index<0) index=nearest(c,palette);
            dest[x]=uchar(index+offset);
            if (!o.dither) continue;
            for (int i=0;i<3;++i) {
                const int e=c[i]-palette[index][i];
                errors[x+1+dx][i]+=7*e;
                below[x+1-dx][i]+=3*e;
                below[x+1][i]+=5*e;
                below[x+1+dx][i]+=e;
            }
        }
        if (o.dither) {
            errors.swap(below);
            below.fill(Color{});
        }
    }
    return result;
}

void word(QByteArray &bytes,int value) {
    bytes.append(char(value & 255)).append(char(value>>8));
}

// GIF89a LZW codes are written low bit first, in packets of at most 255
// bytes. A dictionary key is a 12-bit prefix followed by an 8-bit index.
void compress(QByteArray &bytes,const QImage &image,int depth) {
    bytes.append(char(depth));
    const int clear=1<<depth,stop=clear+1;
    int next=stop+1,width=depth+1;
    std::array<quint32,8192> table{};
    quint32 buffer=0;
    int bits=0;
    auto packet=bytes.size();
    bytes.append('\0');
    auto put=[&](char byte) {
        if (bytes.size()-packet==256) {
            bytes[packet]=char(255);
            packet=bytes.size();
            bytes.append('\0');
        }
        bytes.append(byte);
    };
    auto code=[&](int n) {
        buffer|=quint32(n)<<bits;
        bits+=width;
        while (bits>=8) {
            put(char(buffer & 255));
            buffer>>=8;
            bits-=8;
        }
        // The decoder installs the previous entry after reading this code.
        if (next==(1<<width) && width<12) ++width;
    };
    code(clear);
    int prefix=image.constScanLine(0)[0];
    for (int y=0;y<image.height();++y) {
        const auto *row=image.constScanLine(y);
        for (int x=y?0:1;x<image.width();++x) {
            const quint32 key=quint32(prefix<<8)|row[x];
            auto slot=(key*2654435761u)>>19;
            while (table[slot] && (table[slot]>>12)!=key) slot=(slot+1)&8191;
            if (table[slot]) { prefix=table[slot]&4095;continue; }
            code(prefix);
            if (next<4096) table[slot]=(key<<12)|quint32(next++);
            else {
                code(clear);
                table.fill(0);
                next=stop+1;
                width=depth+1;
            }
            prefix=row[x];
        }
    }
    code(prefix);
    code(stop);
    if (bits) put(char(buffer & 255));
    bytes[packet]=char(bytes.size()-packet-1);
    bytes.append('\0');
}

void colorTable(QByteArray &bytes,const QImage &image) {
    for (const auto c:image.colorTable())
        bytes.append(char(qRed(c))).append(char(qGreen(c))).append(char(qBlue(c)));
}

QByteArray header(const QImage &image,const GifOptions &o) {
    QByteArray bytes("GIF89a");
    word(bytes,image.width());
    word(bytes,image.height());
    bytes.append(char(0xf0|(o.depth-1))); // global table from the first frame
    word(bytes,0); // background index and square pixels
    colorTable(bytes,image);
    if (o.loop) bytes.append("\x21\xff\x0bNETSCAPE2.0\x03\x01\x00\x00\x00",19);
    return bytes;
}

QByteArray frameData(const QImage &image,const GifOptions &o,bool first) {
    QByteArray bytes;
    // For transparent GIFs, restore the canvas to index zero after each frame.
    bytes.append("\x21\xf9\x04",3).append(char(o.cutoff?9:4));
    word(bytes,0); // delay, updated for each occurrence of a repeated frame
    word(bytes,0); // transparent color index and extension terminator
    bytes.append(',');
    word(bytes,0);
    word(bytes,0);
    word(bytes,image.width());
    word(bytes,image.height());
    bytes.append(first?'\0':char(0x80|(o.depth-1)));
    if (!first) colorTable(bytes,image);
    compress(bytes,image,o.depth);
    return bytes;
}
} // namespace

int gifFrames(const GifOptions &o,int projectRate) {
    const auto length=sourceCount(o,projectRate);
    return length?std::max(1,int((length*o.fps+projectRate/2)/projectRate)):0;
}
int gifCentiseconds(const GifOptions &o,int projectRate) {
    const auto length=sourceCount(o,projectRate);
    return length?int((length*100+projectRate/2)/projectRate):0;
}
int gifBoundary(const GifOptions &o,int projectRate,int i) {
    const int frames=gifFrames(o,projectRate);
    if (!frames || i<0 || i>frames) return 0;
    const qint64 denominator=qint64(frames)*projectRate;
    return int((qint64(i)*(o.last-o.first+1)*100+denominator/2)/denominator);
}
int gifSourceFrame(const GifOptions &o,int projectRate,int index) {
    const int frames=gifFrames(o,projectRate);
    if (index<0 || index>=frames) return 0;
    return o.first+int(qint64(index)*(o.last-o.first+1)/frames);
}
QImage gifPreview(const QImage &image,const GifOptions &o) {
    return indexed(image,o).convertToFormat(QImage::Format_ARGB32);
}

SequenceResult writeGif(Document snapshot,GifOptions o,const std::function<bool(int)> &progress) {
    auto fail=[](QString reason) { return SequenceResult{SequenceStatus::Failed,reason}; };
    if (!snapshot.valid()) return fail("The project cannot be rendered.");
    if (!Document::supports(o.size,o.fps) || !validPalette(o))
        return fail("Choose a supported GIF size, frame rate, palette and transparency cutoff.");
    int scene=o.allScenes?0:snapshot.activeScene;
    int length=0;
    for (int i=scene;i<(o.allScenes?snapshot.sceneCount():scene+1);++i)
        length+=snapshot.sceneAt(i).length;
    const int frames=gifFrames(o,snapshot.fps);
    if (!frames || o.last>length) return fail("Choose a valid GIF frame range.");
    QFileInfo target(o.path);
    if (target.suffix().compare("gif",Qt::CaseInsensitive) || !target.absoluteDir().exists())
        return fail("Select a GIF file in an existing folder.");
    if (target.exists() || target.isSymLink()) return fail("The file already exists. Choose another name.");

    const SequenceResult cancelled{SequenceStatus::Cancelled,{}};
    if (progress && !progress(0)) return cancelled;
    QTemporaryDir staging(target.absoluteDir().filePath(".cel-gif-XXXXXX"));
    if (!staging.isValid()) return fail(staging.errorString());
    QFile output(staging.filePath("output.gif"));
    if (!output.open(QIODevice::WriteOnly|QIODevice::NewOnly)) return fail(output.errorString());

    // Round cumulative boundaries against the source duration, even if the
    // requested frame rate does not divide 100 or we resample across scenes.
    int previous=0,sceneStart=1;
    QByteArray data;
    for (int i=0;i<frames;++i) {
        const int source=gifSourceFrame(o,snapshot.fps,i);
        if (source!=previous) {
            while (source-sceneStart>=snapshot.sceneAt(scene).length) {
                sceneStart+=snapshot.sceneAt(scene).length;
                ++scene;
            }
            if (!snapshot.switchScene(scene)) return fail("Cannot render the selected scene.");
            if (o.omitBackground) snapshot.background=QColor();
            const auto image=indexed(exportFrame(snapshot,source-sceneStart,o.size,o.sampling),o);
            if (image.isNull()) return fail(QString("Cannot render GIF frame %1.").arg(source));
            if (!i) {
                const auto bytes=header(image,o);
                if (output.write(bytes)!=bytes.size()) return fail(output.errorString());
            }
            data=frameData(image,o,!i);
            previous=source;
        }
        const int delay=gifBoundary(o,snapshot.fps,i+1)-gifBoundary(o,snapshot.fps,i);
        data[4]=char(delay & 255);
        data[5]=char(delay>>8);
        if (output.write(data)!=data.size()) return fail(output.errorString());
        if (progress && !progress(i+1)) return cancelled;
    }
    if (!output.putChar(';') || !output.flush()) return fail(output.errorString());
    output.close();
    if (!publishExport(output.fileName(),target.absoluteFilePath()))
        return fail("Cannot create the GIF. Check the file name and folder permissions.");
    return {SequenceStatus::Completed,QDir::toNativeSeparators(target.absoluteFilePath())};
}
}
