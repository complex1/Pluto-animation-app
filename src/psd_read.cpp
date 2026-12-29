#include "psd.h"
#include "psd_animation.h"
#include <QColorSpace>
#include <QtEndian>
#include <zlib.h>
#include <cstring>

namespace cel {
namespace {
struct Issue { QString message; };
[[noreturn]] void fail(const QString &message) { throw Issue{message}; }

// Give every length-prefixed section, channel and PackBits row its own
// bounded view. A bad layer cannot consume bytes from the merged preview.
struct Reader {
    QByteArrayView left;
    QByteArrayView take(qint64 n) {
        if (n<0 || n>left.size()) fail("Truncated PSD data or invalid record length.");
        auto bytes=left.first(n);
        left=left.sliced(n);
        return bytes;
    }
    template<class T> T number() { return qFromBigEndian<T>(take(sizeof(T)).data()); }
    int byte() { return uchar(take(1).front()); }
    int word() { return number<quint16>(); }
    quint32 length() { return number<quint32>(); }
    quint32 sizeField(bool large) {
        if (large && length()!=0) fail("Embedded object is too large.");
        return length();
    }
    Reader block(bool large=false) { return {take(sizeField(large))}; }
    QByteArrayView pascal(int alignment) {
        const int n=byte();
        auto value=take(n);
        take(alignment-1-n%alignment);
        return value;
    }
    QRect bounds() {
        const qint64 y=number<qint32>(),x=number<qint32>();
        const qint64 h=number<qint32>()-y,w=number<qint32>()-x;
        // A layer may extend outside the canvas, including negative origins.
        if (w<0 || w>30000 || h<0 || h>30000 || std::abs(x)>30000 || std::abs(y)>30000)
            fail("Invalid PSD layer or mask rectangle.");
        return QRect(int(x),int(y),int(w),int(h));
    }
};

void unpackRow(Reader row,char *out,int remaining) {
    while (!row.left.isEmpty()) {
        const int code=row.byte();
        if (code==128) continue;
        const int n=code<128 ? code+1 : 257-code;
        if (n>remaining) fail("A PSD PackBits run exceeds the row width.");
        if (code<128) std::memcpy(out,row.take(n).data(),n);
        else std::memset(out,row.byte(),n);
        out+=n;
        remaining-=n;
    }
    if (remaining) fail("Incomplete PSD PackBits row.");
}

// Layer channels are compressed individually. The merged image uses one
// compression code and one row length table or ZIP stream for all planes.
QByteArray pixels(Reader data,QSize size,int channels=1,bool large=false) {
    const int width=size.width(),rows=size.height()*channels;
    const qint64 count=qint64(width)*rows;
    if (count<=0 || count>MaxPsdBytes) fail("PSD channel data exceeds the decoding limit.");
    const int compression=data.word();
    if (compression==0) {
        // Raw planes can borrow the input file for the duration of decoding.
        return QByteArray::fromRawData(data.take(count).data(),count);
    }
    if (compression>3) fail("Unknown PSD compression.");
    QByteArray bytes(count,Qt::Uninitialized);
    char *dest=bytes.data();
    if (compression==1) {
        Reader table{data.take((large?4:2)*rows)};
        for (int row=0;row<rows;++row)
            unpackRow({data.take(large?table.length():table.word())},dest+row*width,width);
    } else {
        uLongf length=count;
        if (uncompress(reinterpret_cast<Bytef *>(dest),&length,
                       reinterpret_cast<const Bytef *>(data.left.data()),data.left.size())!=Z_OK ||
            length!=uLongf(count)) fail("Invalid PSD ZIP channel data.");
        if (compression==3) {
            auto *samples=reinterpret_cast<uchar *>(dest);
            for (int y=0;y<rows;++y,samples+=width)
                for (int x=1;x<width;++x) samples[x]+=samples[x-1];
        }
    }
    return bytes;
}

void warn(PsdFile &file,const QString &message) {
    if (!file.warnings.contains(message)) file.warnings.append(message);
}

struct Channel {
    int id;
    quint32 length;
    QByteArrayView data;
};
struct LayerRecord {
    PsdLayer layer;
    QVector<Channel> channels;
    QSize size;
    int divider=0;
    QByteArrayView blend;
    QRect mask;
    int maskId=-2,maskFlags=0,background=255,density=255;
    bool adjustment=false,unsupportedGraphic=false,large=false;
    QByteArrayView textTag,pathTag,fillTag,strokeTag;
};

void maskInfo(Reader mask,LayerRecord &r,PsdFile &file) {
    if (mask.left.isEmpty()) return;
    r.mask=mask.bounds();
    r.background=mask.byte();
    const int flags=mask.byte();
    r.maskFlags=flags;
    // When both pixel and vector masks exist, use the rendered (-3) mask
    // and its own bounds instead of applying two copies of the same mask.
    for (const auto &channel:r.channels) if (channel.id==-3) {
        r.maskId=-3;
        r.maskFlags=mask.byte();
        r.background=mask.byte();
        r.mask=mask.bounds();
        break;
    }
    if (flags&16) {
        const int params=mask.byte();
        if (params&1) r.density=mask.byte();
        if (params&14) warn(file,"Mask feather and vector mask settings may differ.");
    }
    if (r.maskFlags&1) r.mask.translate(r.layer.offset);
}

void layerTag(QByteArrayView key,Reader tag,LayerRecord &r,PsdFile &file) {
    auto &layer=r.layer;
    if (key=="shmd") readPsdMetadata(tag.left,file,layer);
    else if (key=="luni") {
        const auto n=tag.length();
        if (n>4096) fail("PSD layer name is too long.");
        QString name(n,Qt::Uninitialized);
        if (n) qFromBigEndian<quint16>(tag.take(n*2).data(),n,name.data());
        name.remove(QChar::Null);
        if (!name.isEmpty() && name.isValidUtf16()) layer.name=name;
    } else if (key=="lsct" || key=="lsdk") {
        const auto type=tag.length();
        if (type>3) fail("Invalid PSD section divider.");
        r.divider=int(type);
        if (tag.left.size()>=8 && tag.take(4)=="8BIM") r.blend=tag.take(4);
    } else if (key=="lspf") {
        const auto flags=tag.length();
        layer.alphaLocked|=bool(flags&1);
        // Cel has a single lock for position, pixels and nesting.
        layer.locked=flags&0x8000000eu;
    } else if (key=="iOpa") {
        const int fill=tag.byte();
        layer.opacity*=fill/255.;
        if (fill!=255) warn(file,"Fill opacity is combined with layer opacity.");
    } else if (key=="TySh" || key=="tySh" || key=="Txt2") {
        if (key=="TySh") r.textTag=tag.left;
        warn(file,"Text uses saved pixels by default. Unsupported styles stay rasterized.");
    } else if (key=="vmsk" || key=="vsms" || key=="vstk" || key=="vogk" ||
               key=="SoCo" || key=="vscg" || key=="PtFl" || key=="GdFl") {
        if (key=="vmsk" || key=="vsms") r.pathTag=tag.left;
        if (key=="SoCo" || key=="GdFl") r.fillTag=tag.left;
        if (key=="vscg" && (tag.left.startsWith("SoCo") || tag.left.startsWith("GdFl"))) r.fillTag=tag.left.sliced(4);
        if (key=="vstk") r.strokeTag=tag.left;
        warn(file,"Vector shapes use saved pixels by default. Dash patterns convert to solid strokes. Gradient interpolation and Boolean paths may differ.");
    } else if (key=="SoLd" || key=="SoLE" || key=="plLd" || key=="PlLd") {
        r.unsupportedGraphic=true;
        if (key=="SoLd" || !layer.smart) readPsdSmart(layer,tag.left);
        warn(file,"Smart objects can become symbols. Linked files are never opened.");
    } else if (key=="lrFX" || key=="lfx2" || key=="lmfx" || key=="lfxs" ||
               key=="FXid" || key=="FEid") {
        r.unsupportedGraphic=true;
        warn(file,"Layer effects and smart filters may be missing from editable layers.");
    } else if (key=="brit" || key=="levl" || key=="curv" || key=="expA" || key=="vibA" ||
               key=="hue " || key=="hue2" || key=="blnc" || key=="blwh" || key=="phfl" ||
               key=="mixr" || key=="clrL" || key=="nvrt" || key=="post" || key=="thrs" ||
               key=="grdm" || key=="selc") {
        r.adjustment=true;
        warn(file,"Adjustment layers are imported as empty rows.");
    }
}

LayerRecord readRecord(Reader &data,PsdFile &file,bool large) {
    LayerRecord r;
    r.large=large;
    auto &layer=r.layer;
    const QRect rect=data.bounds();
    layer.offset=rect.topLeft();
    r.size=rect.size();
    const int count=data.word();
    if (count>56) fail("Too many PSD layer channels.");
    for (int i=0;i<count;++i) {
        const int id=data.number<qint16>();
        for (const auto &channel:r.channels)
            if (channel.id==id) fail("Duplicate PSD layer channel.");
        r.channels.append({id,data.sizeField(large),{}});
    }
    if (data.take(4)!="8BIM") fail("Invalid PSD blend signature.");
    r.blend=data.take(4);
    layer.opacity=data.byte()/255.;
    layer.stack.clipped=data.byte()!=0;
    const int flags=data.byte();
    layer.visible=!(flags&2);
    layer.alphaLocked=flags&1;
    data.take(1);

    auto extra=data.block();
    maskInfo(extra.block(),r,file);
    auto ranges=extra.block();
    if (ranges.left.size()>8*(56+1)) fail("Too many PSD channel blending ranges.");
    while (ranges.left.size()>=4) {
        if (ranges.length()!=0x0000ffff) {
            warn(file,"Photoshop Blend If ranges are omitted.");
            break;
        }
    }
    layer.name=QString::fromLatin1(extra.pascal(4));
    for (int i=0;extra.left.size()>=12;++i) {
        if (i>=4096) fail("Too many metadata blocks in a PSD layer.");
        const auto signature=extra.take(4);
        if (signature!="8BIM" && signature!="8B64") fail("Invalid PSD layer tag signature.");
        const auto key=extra.take(4);
        const auto tag=extra.block();
        layerTag(key,tag,r,file);
        if (tag.left.size()%2 && extra.left.startsWith('\0')) extra.take(1);
    }
    layer.stack.group=r.divider==1 || r.divider==2;
    layer.stack.collapsed=r.divider==2;
    auto mode=psdBlendMode(r.blend);
    if (!mode || (*mode==Blend::PassThrough && !layer.stack.group)) {
        if (r.divider!=3) warn(file,"Unsupported blend modes use Normal.");
    } else layer.stack.blend=*mode;
    return r;
}

qint64 area(QSize size) { return qint64(size.width())*size.height(); }

QImage raster(LayerRecord &r,PsdFile &file,qint64 &maskBudget) {
    const Channel *mask=nullptr;
    for (const auto &channel:r.channels)
        if (channel.id==r.maskId) mask=&channel;
    if (mask && (r.maskFlags&2)) {
        warn(file,"Disabled layer masks are omitted.");
        mask=nullptr;
    }
    if (r.layer.stack.group) {
        if (mask) warn(file,"Group masks are omitted from editable layers.");
        return {};
    }
    if (r.adjustment || r.size.isEmpty()) return {};

    // Populate a single straight-alpha buffer one plane at a time. This keeps
    // one compressed layer from needing four extra full-size channel buffers.
    QImage image(r.size,QImage::Format_ARGB32);
    if (image.isNull()) fail("Could not allocate a PSD layer.");
    image.fill(Qt::black);
    auto *dest=reinterpret_cast<QRgb *>(image.bits());
    int rgb=0;
    for (const auto &channel:r.channels) {
        const int id=channel.id;
        if (id<-1 || id>2) continue;
        const int shift=16-id*8;
        if (id>=0) ++rgb;
        auto plane=pixels({channel.data},r.size,1,r.large);
        const auto *src=reinterpret_cast<const uchar *>(plane.constData());
        for (int i=0;i<plane.size();++i)
            dest[i]=(dest[i]&~(0xffu<<shift)) | (quint32(src[i])<<shift);
    }
    if (rgb!=3) fail("Missing RGB data in a PSD layer.");

    if (mask) {
        warn(file,"Pixel masks use baked transparency by default. Convert to separate the mask and source.");
        // Cap the extra editable representation independently from the saved image.
        const bool split=maskBudget>=area(r.mask.size())+area(r.size);
        if (split) {
            r.layer.unmasked=image.convertToFormat(QImage::Format_ARGB32_Premultiplied);
            r.layer.mask=QImage(r.size,QImage::Format_Alpha8);
            if (r.layer.unmasked.isNull() || r.layer.mask.isNull()) fail("Could not allocate a PSD mask.");
        }
        maskBudget-=area(r.mask.size());
        if (maskBudget<0) fail("PSD masks exceed the pixel budget.");
        const auto plane=r.mask.isEmpty() ? QByteArray{} : pixels({mask->data},r.mask.size(),1,r.large);
        const auto *src=reinterpret_cast<const uchar *>(plane.constData());
        const auto bounds=r.mask.translated(-r.layer.offset);
        for (int y=0;y<r.size.height();++y)
            for (int x=0;x<r.size.width();++x) {
                int value=r.background;
                if (!plane.isEmpty() && bounds.contains(x,y))
                    value=src[(y-bounds.y())*bounds.width()+x-bounds.x()];
                if (r.maskFlags&4) value=255-value;
                value=255-((255-value)*r.density+127)/255;
                if (split) r.layer.mask.scanLine(y)[x]=uchar(value);
                auto &pixel=dest[y*r.size.width()+x];
                const int alpha=(qAlpha(pixel)*value+127)/255;
                pixel=(pixel&0x00ffffffu) | (quint32(alpha)<<24);
            }
    }
    return std::move(image).convertToFormat(QImage::Format_ARGB32_Premultiplied);
}

void readLayers(Reader info,int count,PsdFile &file,bool large=false) {
    if (!count) fail("This PSD has no editable layers.");
    if (count>2*MaxPsdLayers) fail("Too many PSD layer records.");
    QVector<LayerRecord> records;
    qint64 budget=MaxPsdPixels,maskBudget=MaxPsdPixels;
    int rows=0;
    for (int i=0;i<count;++i) {
        auto r=readRecord(info,file,large);
        if (r.divider!=3 && ++rows>MaxPsdLayers) fail("Too many PSD layers.");
        if (!r.divider) budget-=area(r.size);
        if (budget<0) fail("PSD layers exceed the pixel budget.");
        records.append(std::move(r));
    }
    for (auto &r:records)
        for (auto &channel:r.channels) channel.data=info.take(channel.length);

    qint64 splitBudget=MaxPsdPixels/2;
    // PSD records are bottom to top. Reversing them puts group headers
    // before children and their hidden type-3 dividers after the children.
    int depth=0;
    for (auto it=records.rbegin();it!=records.rend();++it) {
        if (it->divider==3) {
            if (--depth<0) fail("Unmatched PSD group divider.");
            continue;
        }
        auto &layer=it->layer;
        layer.stack.depth=depth;
        if (layer.stack.group) ++depth;
        layer.image=raster(*it,file,maskBudget);
        if (!layer.mask.isNull()) {
            if (area(it->size)>splitBudget) {
                layer.mask={};layer.unmasked={};
                warn(file,"Some masks exceed the editable mask budget and remain baked.");
            } else splitBudget-=area(it->size);
        }
        if (!it->unsupportedGraphic && !layer.stack.group && !it->adjustment)
            readPsdGraphics(layer,file.size,it->textTag,it->pathTag,it->fillTag,it->strokeTag);
        // Bit 3 marks Photoshop's raster cache of a vector mask. Applying
        // that cache again would clip a moved path to its old silhouette.
        if (it->maskId==-2 && (it->maskFlags&8) && (layer.vectorArt || layer.vectorMask)) {
            layer.mask={};
            if (layer.vectorArt) layer.unmasked={};
        }
        if (!layer.spans.isEmpty()) warn(file,"Mixed text converts to separate editable style runs. Check spacing and fonts.");
        if (!layer.textWarp.isEmpty()) warn(file,"Text warp converts to an approximate editable Warp effect.");
        if (!layer.image.isNull() && !QRect(QPoint(),file.size).contains(QRect(layer.offset,it->size)))
            warn(file,"Layer pixels outside the canvas are cropped on import.");
        file.layers.append(std::move(layer));
    }
    if (depth) fail("Missing PSD group divider.");
}

struct Preview {
    bool enabled=true,spotChannels=false,transparency=false;
};

void resources(Reader data,PsdFile &file,Preview &preview) {
    for (int i=0;data.left.size()>=12;++i) {
        if (i>=65536) fail("Too many PSD image resources.");
        data.take(4); // 8BIM, or an application-specific signature
        const int id=data.word();
        data.pascal(2);
        auto value=data.block();
        if (value.left.size()%2) data.take(1);
        if (id==PlutoPsdResource && value.left.startsWith(PsdSourceMagic)) {
            file.source=QByteArray(value.left.data(),value.left.size());
            warn(file,"A Pluto source project is available. Importing the visible PSD does not restore its hidden data.");
        } else if (id==1075 || (id>=4000 && id<5000)) readPsdTimeline(value.left,file,id);
        if (id==1039) {
            static const auto srgb=QColorSpace(QColorSpace::SRgb).iccProfile();
            if (value.left!=srgb)
                warn(file,"Embedded ICC profile ignored. RGB values are treated as sRGB.");
        }
        if (id==1053 && value.left.size()>=4) preview.spotChannels=value.length()!=0;
        if (id==1057 && value.left.size()>=5) {
            value.take(4);
            preview.enabled=value.byte()!=0;
        }
    }
}

void layerSection(Reader data,PsdFile &file,Preview &preview) {
    Reader info{};
    if (!data.left.isEmpty()) info=data.block();
    QMap<QString,QByteArray> images;
    // A few writers store 8-bit layer data in the additional Layr block.
    if (data.left.size()>=4) data.block(); // global layer mask
    for (int i=0;data.left.size()>=12;++i) {
        if (i>=65536) fail("Too many global PSD metadata blocks.");
        const auto signature=data.take(4);
        if (signature!="8BIM" && signature!="8B64") break;
        const auto key=data.take(4);
        const auto value=data.block();
        if (key=="Mtrn") preview.transparency=true;
        if (key=="lnkD" || key=="lnk2" || key=="lnk3") readPsdEmbedded(value.left,images);
        if (key=="Layr" && info.left.isEmpty()) info=value;
        const auto pad=(4-value.left.size()%4)%4;
        if (pad && data.left.startsWith('\0')) data.take(pad);
    }
    const int count=info.left.isEmpty() ? 0 : info.number<qint16>();
    if (count<0 || (!count && !preview.spotChannels)) preview.transparency=true;
    readLayers(info,std::abs(count),file);
    for (auto &layer:file.layers) if (layer.smart) {
        if (layer.mask.isNull() && !layer.smartId.isEmpty()) layer.embedded=images.value(layer.smartId);
        if (layer.unsupportedFilters)
            warn(file,"Some smart filters cannot be converted. Check the preview or use saved pixels.");
        if (layer.embedded.isEmpty())
            warn(file,"Some objects use a saved-pixel symbol because placement, source or filter data is unsupported.");
        else warn(file,"Embedded objects use compatible PSD, PSB, PNG or JPEG sources where available. Filter appearance may vary.");
    }
}

QImage merged(Reader data,QSize size,int channels,bool transparency) {
    const auto bytes=pixels(data,size,channels);
    const int n=int(area(size));
    const auto *src=reinterpret_cast<const uchar *>(bytes.constData());
    QImage result(size,QImage::Format_ARGB32_Premultiplied);
    if (result.isNull()) fail("Could not allocate the PSD preview.");
    auto *dest=reinterpret_cast<QRgb *>(result.bits());
    for (int i=0;i<n;++i) {
        // The merged RGB channels have already been composited over white.
        // Removing that contribution leaves premultiplied components.
        const int a=transparency ? src[3*n+i] : 255;
        const int white=255-a;
        dest[i]=qRgba(std::max(0,src[i]-white),std::max(0,src[n+i]-white),
                      std::max(0,src[2*n+i]-white),a);
    }
    return result;
}
} // namespace

// Photoshop commonly stores even small embedded smart objects as PSBs.
// Only read bounded 8-bit RGB layer data. Do not load a second level of
// linked objects, application resources, or the padded composite preview.
std::optional<PsdFile> decodeEmbeddedPsb(const QByteArray &bytes) {
    try {
        Reader data{bytes};
        if (bytes.size()>32*1024*1024 || data.take(4)!="8BPS" || data.word()!=2) return {};
        data.take(6);
        const int channels=data.word();
        const auto height=data.length(),width=data.length();
        if (!width || !height || width>MaxDimension || height>MaxDimension ||
            channels<3 || channels>56 || data.word()!=8 || data.word()!=3) return {};
        data.block();data.block();
        auto info=data.block(true).block(true);
        const int count=info.number<qint16>();
        PsdFile file;
        file.size=QSize(int(width),int(height));
        readLayers(info,std::abs(count),file,true);
        return file;
    } catch (const Issue &) {return {};}
}

std::optional<PsdFile> decodePsd(const QByteArray &bytes,QString &error) {
    error.clear();
    try {
        Reader data{bytes};
        if (bytes.size()>MaxPsdBytes) fail("PSD file exceeds 256 MiB.");
        if (data.take(4)!="8BPS") fail("This is not a Photoshop document.");
        if (data.word()!=1) fail("Only PSD version 1 is supported. Save PSB files as PSD.");
        data.take(6);
        const int channels=data.word();
        const auto height=data.length(),width=data.length();
        if (!width || !height || width>MaxDimension || height>MaxDimension)
            fail(QString("PSD canvas dimensions must be 1 to %1 pixels.").arg(MaxDimension));
        if (channels<3 || channels>56 || data.word()!=8 || data.word()!=3)
            fail("Convert the PSD to RGB, 8 bits per channel before importing.");
        PsdFile file;
        file.size=QSize(int(width),int(height));
        Preview preview;
        data.block(); // color mode data
        resources(data.block(),file,preview);
        auto layers=data.block();
        try {
            layerSection(layers,file,preview);
        } catch (const Issue &issue) {
            file.layers.clear();
            file.layersError=issue.message;
        }
        const bool alpha=channels>=4 && preview.transparency;
        if (channels>3+int(alpha)) warn(file,"Extra alpha and spot channels are omitted.");
        try {
            if (!preview.enabled || data.left.isEmpty()) fail("The file has no merged image.");
            file.composite=merged(data,file.size,channels,alpha);
        } catch (const Issue &issue) {
            if (file.layers.isEmpty()) fail(file.layersError+" "+issue.message);
            warn(file,"Merged PSD preview unavailable. "+issue.message);
        }
        if (file.duration>0) file.warnings.prepend("Timeline detected. Import layers to keep timing. Merged image uses a single frame.");
        return file;
    } catch (const Issue &issue) {
        error=issue.message;
        return std::nullopt;
    }
}
} // namespace cel
