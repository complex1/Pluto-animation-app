#include "psd.h"
#include "psd_animation.h"
#include <QColorSpace>
#include <QtEndian>
#include <array>
#include <cmath>

namespace cel {
namespace {
// Four-byte keys in Blend enum order. The trailing spaces are significant.
constexpr const char *BlendKeys[]={
    "norm","mul ","scrn","pass","dark","idiv","lbrn","dkCl","lite","div ","lddg","lgCl",
    "over","sLit","hLit","vLit","lLit","pLit","hMix","diff","smud","fsub","fdiv",
    "hue ","sat ","colr","lum "
};
static_assert(std::size(BlendKeys)==int(Blend::Count));

struct Record {
    const PsdLayer *layer=nullptr; // null is a bounding section divider
    std::array<qsizetype,4> lengths{};
};

QString prepare(const PsdFile &file,QVector<Record> &records) {
    if (file.size.isEmpty() || file.size.width()>MaxDimension || file.size.height()>MaxDimension)
        return "Invalid PSD canvas size.";
    if (file.composite.isNull() || file.composite.size()!=file.size)
        return "PSD export requires a full-canvas composite.";
    if (file.layers.isEmpty() || file.layers.size()>MaxPsdLayers)
        return QString("PSD export requires 1 to %1 layers.").arg(MaxPsdLayers);
    int depth=0;
    qint64 pixels=0;
    for (const auto &layer:file.layers) {
        const auto &s=layer.stack;
        if (s.depth<0 || s.depth>depth || s.blend<Blend::Normal || s.blend>=Blend::Count ||
            (!s.group && (s.collapsed || s.blend==Blend::PassThrough)) ||
            (s.group && !layer.image.isNull()))
            return "Invalid PSD group structure or blend mode.";
        if (!std::isfinite(layer.opacity) || layer.opacity<0 || layer.opacity>1)
            return "Invalid PSD layer opacity.";
        if (layer.name.size()>4096 || !layer.name.isValidUtf16() || layer.name.contains(QChar::Null))
            return "Invalid or oversized PSD layer name.";
        const auto &image=layer.image;
        if (image.width()>30000 || image.height()>30000 ||
            std::abs(qint64(layer.offset.x()))>30000 || std::abs(qint64(layer.offset.y()))>30000)
            return "PSD layer bounds exceed the supported range.";
        pixels+=qint64(image.width())*image.height();
        if (pixels>MaxPsdPixels) return "PSD layers exceed the combined pixel limit.";
        while (depth>s.depth) {
            records.push_back({});
            --depth;
        }
        records.push_back({&layer});
        if (s.group) ++depth;
    }
    for (;depth>0;--depth) records.push_back({});
    // Photoshop stores the stack bottom first, including both ends of each group.
    std::reverse(records.begin(),records.end());
    return {};
}

// PackBits packets may not span scanlines. A literal packet can include pairs,
// leaving runs of three or more equal samples for repeat packets.
void packRow(QByteArray &out,const char *row,int width) {
    int literal=0;
    for (int x=0;x<width;) {
        int end=x+1;
        while (end<width && end-x<128 && row[end]==row[x]) ++end;
        if (end-x>=3) {
            if (x>literal) out.append(char(x-literal-1)).append(row+literal,x-literal);
            out.append(char(1-(end-x))).append(row[x]);
            x=literal=end;
        } else {
            ++x;
            if (x-literal==128 || x==width) {
                out.append(char(x-literal-1)).append(row+literal,x-literal);
                literal=x;
            }
        }
    }
}

struct Writer {
    QByteArray data;
    void u16(quint16 v) {
        v=qToBigEndian(v);
        data.append(reinterpret_cast<const char *>(&v),2);
    }
    void u32(quint32 v) {
        v=qToBigEndian(v);
        data.append(reinterpret_cast<const char *>(&v),4);
    }
    qsizetype begin() {
        const auto at=data.size();
        u32(0);
        return at;
    }
    void end(qsizetype at) {
        qToBigEndian<quint32>(data.size()-at-4,data.data()+at);
    }
    void unicode(const QString &text) {
        u32(text.size());
        for (QChar c:text) u16(c.unicode());
    }
    void header(const PsdFile &file) {
        const auto size=file.size;
        data.append("8BPS");
        u16(1);
        data.append(6,'\0');
        u16(4);
        u32(size.height());
        u32(size.width());
        u16(8);
        u16(3); // RGB
        u32(0); // no color mode data
        const auto resources=begin();
        const auto profile=QColorSpace(QColorSpace::SRgb).iccProfile();
        if (!profile.isEmpty()) {
            data.append("8BIM");
            u16(1039);
            u16(0); // empty, padded resource name
            u32(profile.size());
            data.append(profile);
            if (profile.size()%2) data.append('\0');
        }
        data.append("8BIM");
        u16(1057); // Version Info, with real merged image
        u16(0);
        const auto version=begin();
        u32(1);
        data.append(char(1));
        unicode("Pluto");
        unicode("Pluto");
        u32(1);
        end(version);
        data.append('\0'); // image resource sizes exclude even padding
        data.append(psdTimelineResource(file));
        if (!file.source.isEmpty()) {
            data.append("8BIM");
            u16(PlutoPsdResource);
            u16(0);
            u32(file.source.size());
            data.append(file.source);
            if (file.source.size()%2) data.append('\0');
        }
        end(resources);
    }

    void record(Record &rec,int id,const PsdFile &file) {
        const PsdLayer divider{QStringLiteral("</Layer group>"),{},{}};
        const auto &layer=rec.layer ? *rec.layer : divider;
        const auto &stack=layer.stack;
        const auto origin=layer.offset;
        u32(origin.y());
        u32(origin.x());
        u32(origin.y()+layer.image.height());
        u32(origin.x()+layer.image.width());
        u16(4);
        for (int c=0;c<4;++c) {
            u16(c==3 ? -1 : c); // transparency channel is -1
            rec.lengths[c]=begin();
        }
        data.append("8BIM");
        data.append(psdBlendKey(stack.blend==Blend::PassThrough ? Blend::Normal : stack.blend));
        data.append(char(qRound(layer.opacity*255)));
        data.append(char(stack.clipped));
        data.append(char((layer.alphaLocked ? 1 : 0) | (!layer.visible ? 2 : 0) |
                         8 | (stack.group || !rec.layer ? 16 : 0)));
        data.append('\0');
        const auto extra=begin();
        u32(0); // layer mask
        u32(0); // blending ranges
        // ASCII fallback for old readers. The authoritative name is UTF-16.
        const auto len=std::min<qsizetype>(255,layer.name.size());
        data.append(char(len));
        for (int i=0;i<len;++i) {
            const auto ch=layer.name[i].unicode();
            data.append(ch>=32 && ch<127 ? char(ch) : '?');
        }
        data.append(3-len%4,'\0');
        data.append("8BIMluni");
        const auto name=begin();
        unicode(layer.name);
        end(name);
        data.append("8BIMlyid");
        u32(4);
        u32(id);
        if (layer.locked || layer.alphaLocked) {
            data.append("8BIMlspf");
            u32(4);
            u32(layer.locked ? 0x80000000u : 1u);
        }
        if (stack.group || !rec.layer) {
            data.append("8BIMlsct");
            u32(rec.layer ? 12 : 4);
            u32(!rec.layer ? 3 : stack.collapsed ? 2 : 1);
            if (rec.layer) data.append("8BIM").append(psdBlendKey(stack.blend));
        }
        data.append(psdLayerMetadata(file,layer,id));
        end(extra);
    }

    // Layer channels each have a compression header. The merged image shares
    // a single header and row-length table across all four planes.
    bool planes(const QImage &rgba,int first,int count) {
        const int width=rgba.width(),height=rgba.height(),rows=height*count;
        const auto start=data.size();
        const auto rawEnd=start+2+qsizetype(width)*rows;
        const auto tableEnd=start+2+2*rows;
        auto scanline=[&](int row,char *dst) {
            const auto *src=rgba.constScanLine(row%height);
            const int c=first+row/height;
            // The merged image is premultiplied and needs a white matte.
            // Each individual layer already has straight RGBA channels.
            if (count==4 && c<3) {
                for (int x=0;x<width;++x) dst[x]=char(src[4*x+c]+255-src[4*x+3]);
            } else {
                for (int x=0;x<width;++x) dst[x]=char(src[4*x+c]);
            }
        };
        if (tableEnd<rawEnd && tableEnd<=MaxPsdBytes) {
            u16(1);
            data.resize(tableEnd);
            QByteArray row(width,Qt::Uninitialized),packet;
            for (int k=0;k<rows;++k) {
                scanline(k,row.data());
                packet.resize(0);
                packRow(packet,row.constData(),width);
                if (data.size()+packet.size()>=rawEnd) break;
                if (data.size()+packet.size()>MaxPsdBytes) return false;
                qToBigEndian<quint16>(packet.size(),data.data()+start+2+2*k);
                data.append(packet);
                if (k==rows-1) return true;
            }
        }
        // Incompressible channels are written raw, including empty channels.
        if (rawEnd>MaxPsdBytes) return false;
        data.resize(rawEnd);
        auto *dst=data.data()+start;
        qToBigEndian<quint16>(0,dst);
        for (int k=0;k<rows;++k) scanline(k,dst+2+k*width);
        return true;
    }

    bool write(const PsdFile &file,QVector<Record> &records) {
        header(file);
        const auto layerMask=begin();
        const auto info=begin();
        u16(-records.size()); // negative count marks merged alpha as transparency
        int id=1;
        for (auto &rec:records) record(rec,id++,file);
        for (const auto &rec:records) {
            const auto image=rec.layer ? rec.layer->image.convertToFormat(QImage::Format_RGBA8888) : QImage{};
            if (image.isNull() && rec.layer && !rec.layer->image.isNull()) return false;
            for (int c=0;c<4;++c) {
                const auto start=data.size();
                if (!planes(image,c,1)) return false;
                // Include any pad byte in the declared channel length. This
                // keeps readers that scan channels sequentially in sync too.
                if ((data.size()-start)%2) data.append('\0');
                qToBigEndian<quint32>(data.size()-start,data.data()+rec.lengths[c]);
            }
        }
        end(info);
        u32(0); // global layer mask
        end(layerMask);
        const auto preview=file.composite.convertToFormat(QImage::Format_RGBA8888_Premultiplied);
        return !preview.isNull() && planes(preview,0,4);
    }
};
}

QByteArray psdBlendKey(Blend blend) {
    if (blend<Blend::Normal || blend>=Blend::Count) return {};
    return QByteArray(BlendKeys[int(blend)],4);
}

std::optional<Blend> psdBlendMode(QByteArrayView key) {
    for (int i=0;i<int(Blend::Count);++i)
        if (key==QByteArrayView(BlendKeys[i],4)) return Blend(i);
    return std::nullopt;
}

QByteArray encodePsd(const PsdFile &file,QString &error) {
    if (file.source.size()>MaxPsdBytes) {error="Embedded project exceeds the PSD limit.";return {};}
    QVector<Record> records;
    error=prepare(file,records);
    if (!error.isEmpty()) return {};
    Writer writer;
    if (!writer.write(file,records)) {
        error="PSD export exceeded the 256 MiB file limit or ran out of memory.";
        return {};
    }
    return std::move(writer.data);
}
} // namespace cel
