#include "abr.h"
#include <QtEndian>
#include <zlib.h>
#include <algorithm>
#include <bit>
#include <cmath>
#include <cstring>

namespace cel {
namespace {
// The review panel can select a subset from files larger than the library.
constexpr int maxBrushes=512, maxFile=64*1024*1024;
struct Issue { QString reason; };
[[noreturn]] void fail(const QString &message) { throw Issue{message}; }

// All lengths are local to their enclosing record. In particular, a short
// PackBits row must never borrow bytes from a following row or sample.
struct Reader {
    QByteArrayView left;
    QByteArrayView take(qint64 n) {
        if (n<0 || n>left.size()) fail("The ABR file is incomplete or has an invalid record length.");
        const auto bytes=left.first(n);
        left=left.sliced(n);
        return bytes;
    }
    template<class T> T number() {return qFromBigEndian<T>(take(sizeof(T)).data());}
    int byte() {return uchar(take(1).front());}
    int word() {return number<quint16>();}
    quint32 length() {return number<quint32>();}
    QByteArrayView id() {
        const auto n=length();
        return take(n ? n : 4);
    }
    QString text() {
        const auto n=length();
        if (n>4096) fail("An ABR text field is too long.");
        const auto bytes=take(2*n);
        QString value(n,Qt::Uninitialized);
        if (n) qFromBigEndian<quint16>(bytes.data(),n,value.data());
        value.remove(QChar::Null);
        return value.simplified();
    }
    Reader record(bool padded) {
        const auto n=length();
        Reader child{take(n)};
        if (padded && !left.isEmpty() && n%4 && !left.startsWith("8BIM")) take(4-n%4);
        return child;
    }
};

struct Shape {
    QString name,id;
    double diameter=0,spacing=25,angle=0,roundness=100,hardness=100;
    bool computed=false,flipX=false,flipY=false,spacingOn=true;
};
struct Sampled {
    QString id;
    QImage coverage;
    int diameter=0;
    bool used=false;
    bool reducedDepth=false;
};
struct Pattern {
    QString id,name;
    QImage grain;
    double compensation=1;
};

// Names can repeat at different levels. Keep descriptor scopes separate so
// dual tip properties, dynamics and tool overrides cannot replace the shape.
class Descriptors {
    Reader r;
    int &remaining;
    QVector<QJsonObject> presets;

    QJsonObject object(int depth,bool keep) {
        r.text();
        const auto kind=r.id();
        if (kind.size()>4096) fail("An ABR descriptor class is too long.");
        const auto count=r.length();
        if (count>4096) fail("An ABR descriptor has too many fields.");
        QJsonObject data;
        for (quint32 i=0;i<count;++i) {
            const auto key=r.id();
            if (key.size()>4096) fail("An ABR descriptor key is too long.");
            const auto type=r.take(4);
            const bool rootList=depth==0 && key=="Brsh" && type=="VlLs";
            const bool save=keep && depth>0;
            const auto field=value(type,depth+1,save,rootList);
            if (save && !field.isUndefined()) data.insert(QString::fromLatin1(key),field);
        }
        if (keep) data.insert("$class",QString::fromLatin1(kind));
        return data;
    }
    QJsonValue value(QByteArrayView type,int depth,bool keep,bool rootList=false) {
        if (depth>32 || --remaining<0) fail("ABR preset metadata exceeds the reader limits.");
        if (type=="Objc" || type=="GlbO") return object(depth,keep);
        if (type=="VlLs") {
            const auto count=r.length();
            for (quint32 i=0;i<count;++i) {
                const auto item=r.take(4);
                const bool preset=rootList && (item=="Objc" || item=="GlbO");
                const auto parsed=value(item,depth+1,preset);
                if (preset) {
                    if (presets.size()>=maxBrushes) fail("Too many ABR preset descriptors.");
                    presets.append(parsed.toObject());
                }
            }
        } else if (type=="TEXT") return r.text();
        else if (type=="bool") return r.byte()!=0;
        else if (type=="long" || type=="doub" || type=="UntF" || type=="UnFl") {
            if (type=="UntF" || type=="UnFl") r.take(4);
            const double number=type=="long" ? double(r.number<qint32>()) :
                type=="UnFl" ? double(std::bit_cast<float>(r.length())) :
                std::bit_cast<double>(r.number<quint64>());
            if (std::isfinite(number)) return number;
        } else if (type=="enum") {
            r.id();
            const auto choice=r.id();
            if (choice.size()>4096) fail("An ABR option is too long.");
            return QString::fromLatin1(choice);
        } else if (type=="comp") r.take(8);
        else if (type=="type" || type=="GlbC") {r.text();r.id();}
        else if (type=="alis" || type=="tdta") r.take(r.length());
        else if (type=="ObAr") {
            r.take(4);r.text();r.id();
            const auto count=r.length();
            for (quint32 i=0;i<count;++i) {
                if (--remaining<0) fail("ABR object array is too long.");
                r.id();r.take(8);r.take(qint64(r.length())*8);
            }
        } else fail("Unknown Photoshop descriptor field.");
        return QJsonValue::Undefined;
    }
public:
    explicit Descriptors(Reader section,int &available):r(section),remaining(available) {}
    QVector<QJsonObject> read() {
        if (r.length()!=16) fail("Unknown Photoshop descriptor version.");
        object(0,true);
        return std::move(presets);
    }
};

Shape readShape(const QJsonObject &preset) {
    const auto tip=preset.value("Brsh").toObject();
    Shape shape;
    shape.computed=tip.value("$class")=="computedBrush";
    shape.name=preset.value("Nm  ").toString();
    if (shape.name.isEmpty()) shape.name=tip.value("Nm  ").toString();
    shape.id=tip.value("sampledData").toString();
    shape.diameter=tip.value("Dmtr").toDouble();
    shape.spacing=tip.value("Spcn").toDouble(preset.value("Spcn").toDouble(25));
    shape.angle=tip.value("Angl").toDouble();
    shape.roundness=tip.value("Rndn").toDouble(100);
    shape.hardness=tip.value("Hrdn").toDouble(100);
    shape.flipX=tip.value("flipX").toBool();
    shape.flipY=tip.value("flipY").toBool();
    shape.spacingOn=tip.value("Intr").toBool(true);
    return shape;
}

void unpack(Reader row,char *out,int width) {
    int written=0;
    while (!row.left.isEmpty()) {
        const int code=row.byte();
        if (code==128) continue;
        const int count=code<128 ? code+1 : 257-code;
        if (count>width-written) fail("An ABR compressed row is too long.");
        if (code<128) std::memcpy(out+written,row.take(count).data(),count);
        else std::memset(out+written,row.byte(),count);
        written+=count;
    }
    if (written!=width) fail("An ABR compressed row is incomplete.");
}

QImage computedTip(double hardness) {
    // Match the hard central disk. Approximate Photoshop's soft falloff
    // with a smooth transition to transparent at the outer radius.
    constexpr int side=128;
    QImage mask(side,side,QImage::Format_Grayscale8);
    const double core=std::clamp(hardness/100.,0.,1.);
    for (int y=0;y<side;++y) {
        auto *line=mask.scanLine(y);
        for (int x=0;x<side;++x) {
            const double d=std::hypot(x+.5-side/2,y+.5-side/2)/(side/2);
            const double t=d>=1 ? 0 : d<=core ? 1 : (1-d)/(1-core);
            line[x]=uchar(qRound(255*t*t*(3-2*t)));
        }
    }
    return mask;
}

class Importer {
    AbrImport result;
    qint64 budget=128*1024*1024;
    int resized=0,converted=0,computed=0,skipped=0,large=0,clamped=0;
    bool metadataLost=false;

    QVector<Sampled> samples;
    QVector<Pattern> patterns;
    qint64 patternBudget=64*1024*1024;
    int patternErrors=0,missingGrain=0,missingDual=0;
    bool unsupportedDualMode=false,otherControls=false,limited=false;
    QStringList conversionNotes;

    // Decode a tip or a single pattern plane. An unsupported optional
    // pattern cannot consume the memory reserved for the primary masks.
    QImage plane(Reader r,int w,int h,int depth,int compression,qint64 &remaining) {
        const int stride=(w*depth+7)/8;
        const auto bytes=qint64(stride)*h;
        const auto cost=std::max(bytes,qint64((w+3)&~3)*h);
        if (cost>remaining) fail("The decoded ABR image data exceeds the import limit.");
        remaining-=cost;
        QByteArray packed;
        QByteArrayView pixels;
        if (compression==0) pixels=r.take(bytes);
        else if (compression==1) {
            Reader sizes{r.take(2*h)};
            packed.resize(bytes);
            for (int y=0;y<h;++y)
                unpack({r.take(sizes.word())},packed.data()+y*stride,stride);
            pixels=packed;
        } else {
            packed.resize(bytes);
            uLongf size=uLongf(bytes);
            auto *out=reinterpret_cast<Bytef *>(packed.data());
            if (uncompress(out,&size,reinterpret_cast<const Bytef *>(r.left.data()),uLong(r.left.size()))!=Z_OK ||
                size!=uLongf(bytes)) fail("Invalid compressed ABR pattern data.");
            if (compression==3) {
                if (depth==1) fail("Unsupported bitmap prediction.");
                for (int y=0;y<h;++y) {
                    auto *row=out+y*stride;
                    if (depth==8) {
                        for (int x=1;x<w;++x) row[x]+=row[x-1];
                    } else {
                        quint16 value=0;
                        for (int x=0;x<w;++x) {
                            value+=qFromBigEndian<quint16>(row+x*2);
                            qToBigEndian(value,row+x*2);
                        }
                    }
                }
            }
            pixels=packed;
        }
        QImage mask(w,h,QImage::Format_Grayscale8);
        if (mask.isNull()) fail("Cannot allocate space for an ABR image.");
        if (depth==1) {
            for (int y=0;y<h;++y) {
                auto *line=mask.scanLine(y);
                const auto *row=pixels.data()+y*stride;
                for (int x=0;x<w;++x) line[x]=(row[x/8] & (128>>(x%8))) ? 255 : 0;
            }
        } else if (depth==8) {
            for (int y=0;y<h;++y) std::memcpy(mask.scanLine(y),pixels.data()+y*stride,w);
        } else {
            // Photoshop may use the 0..32768 or the full 16-bit range.
            ++converted;
            int full=32768;
            for (int i=0;i<bytes;i+=2)
                if (qFromBigEndian<quint16>(pixels.data()+i)>32768) {full=65535;break;}
            Reader values{pixels};
            for (int y=0;y<h;++y) {
                auto *line=mask.scanLine(y);
                for (int x=0;x<w;++x) line[x]=uchar((values.word()*255+full/2)/full);
            }
        }
        return mask;
    }

    QImage reduce(QImage mask) {
        if (mask.width()>MaxTexture || mask.height()>MaxTexture) {
            ++resized;
            const auto size=mask.size().scaled(MaxTexture,MaxTexture,Qt::KeepAspectRatio).expandedTo({1,1});
            mask=mask.scaled(size,Qt::IgnoreAspectRatio,Qt::SmoothTransformation).convertToFormat(QImage::Format_Grayscale8);
            if (mask.isNull()) fail("Could not resize this ABR image.");
        }
        return mask;
    }

    Sampled sample(Reader r,QString id) {
        const qint64 top=r.number<qint32>(),left=r.number<qint32>();
        const auto h=r.number<qint32>()-top,w=r.number<qint32>()-left;
        if (w<=0 || h<=0) fail("An ABR tip has invalid bounds.");
        if (w>16384 || h>16384 || w*h>32000000) {++large;return {};}
        const auto depth=r.word(),compression=r.byte();
        if ((depth!=1 && depth!=8 && depth!=16) || compression>1) {++skipped;return {};}
        auto mask=plane(r,int(w),int(h),depth,compression,budget);
        return {id,reduce(std::move(mask)),int(std::max(w,h)),false,depth==16};
    }

    // Patterns use the Photoshop virtual memory array list. Color planes
    // precede optional masks. Convert to a single editable grayscale grain.
    Pattern pattern(Reader r) {
        if (r.length()!=1) fail("Unknown ABR pattern format.");
        const auto mode=r.length();
        if (mode>4) fail("Unsupported ABR pattern color space.");
        r.take(4);
        Pattern result;
        result.name=r.text();
        result.id=QString::fromLatin1(r.take(r.byte()));
        QByteArrayView palette;
        if (mode==2) {
            palette=r.take(768);
            if (r.left.size()>=8 && qFromBigEndian<quint32>(r.left.data())!=3) r.take(4);
        }
        if (r.length()!=3) fail("Unknown ABR pattern planes.");
        auto arrays=r.record(false);
        const auto rect=arrays.take(16);
        Reader bounds{rect};
        const qint64 top=bounds.number<qint32>(),left=bounds.number<qint32>();
        const auto h=bounds.number<qint32>()-top,w=bounds.number<qint32>()-left;
        if (w<=0 || h<=0 || w>16384 || h>16384 || w*h>32000000) fail("Invalid ABR pattern bounds.");
        const auto count=arrays.length();
        if (count>64) fail("Too many ABR pattern channels.");
        const int colors=mode==3?3:mode==4?4:1;
        QVector<QImage> channels;
        for (quint32 i=0;i<count+2;++i) {
            if (!arrays.length()) continue;
            auto channel=arrays.record(false);
            if (channel.left.isEmpty()) continue;
            const auto depth=channel.length();
            if ((depth!=1 && depth!=8 && depth!=16) || channel.take(16)!=rect || channel.word()!=int(depth))
                fail("Unsupported ABR pattern channel.");
            const int compression=channel.byte();
            if (compression>3 || channels.size()>colors) fail("Unsupported ABR pattern data.");
            channels.append(plane(channel,int(w),int(h),int(depth),compression,patternBudget));
        }
        if (channels.size()<colors) fail("Incomplete ABR pattern.");
        auto gray=std::move(channels[0]);
        if (mode>=2 || channels.size()>colors) {
            for (int y=0;y<h;++y) {
                auto *line=gray.scanLine(y);
                const auto *alpha=channels.size()>colors ? channels.at(colors).constScanLine(y) : nullptr;
                const auto *b=colors>1 ? channels.at(1).constScanLine(y) : nullptr;
                const auto *c=colors>1 ? channels.at(2).constScanLine(y) : nullptr;
                const auto *k=colors>3 ? channels.at(3).constScanLine(y) : nullptr;
                for (int x=0;x<w;++x) {
                    int value=line[x];
                    if (mode==2) {
                        const auto *rgb=reinterpret_cast<const uchar *>(palette.data()+3*value);
                        value=qGray(rgb[0],rgb[1],rgb[2]);
                    } else if (colors>1) {
                        value=qGray(value,b[x],c[x]);
                        if (k) value=(value*k[x]+127)/255;
                    }
                    line[x]=uchar(alpha?(value*alpha[x]+127)/255:value);
                }
            }
        }
        result.compensation=std::max(1.,double(std::max(w,h))/MaxTexture);
        result.grain=reduce(std::move(gray));
        return result;
    }

    Sampled *lookup(const Shape &shape) {
        if (!shape.computed && !shape.id.isEmpty())
            for (auto &v:samples) if (v.id==shape.id && !v.coverage.isNull()) return &v;
        return nullptr;
    }

    double stamp(BrushStamp &brush,const Shape &shape,Sampled *sampled) {
        double diameter=shape.diameter;
        if (shape.computed) {
            ++computed;
            conversionNotes<<"Computed tip approximated";
            brush.tip=computedTip(shape.hardness);
        } else {
            if (sampled->reducedDepth) conversionNotes<<"Converted 16-bit mask";
            if (sampled->diameter>MaxTexture) conversionNotes<<"Reduced tip size";
            sampled->used=true;
            brush.tip=sampled->coverage;
            if (diameter<=0) diameter=sampled->diameter;
        }
        const double spacing=shape.spacingOn ? shape.spacing : 0;
        const double width=std::clamp(diameter,1.,double(MaxBrushSize));
        brush.spacing=std::clamp(spacing,1.,200.);
        brush.dynamics.compression=100-std::clamp(shape.roundness,5.,100.);
        brush.angle=std::remainder(-shape.angle,360.);
        brush.flipTipX=shape.flipX;
        brush.flipTipY=shape.flipY;
        if (width!=diameter || spacing!=brush.spacing || shape.roundness<5 || shape.roundness>100) ++clamped;
        return width;
    }

    double fit(double n,double lo=0,double hi=100) {
        limited|=n<lo || n>hi;
        return std::clamp(n,lo,hi);
    }

    // bVTy values 2, 3, 6 and 8 are pressure, tilt, stroke direction
    // and stylus rotation respectively. Some controls only have meaning
    // for a particular channel, e.g. follow direction on stamp angle.
    void response(BrushResponse &target,const QJsonObject &variation,double minimum=0) {
        target={};
        target.minimum=fit(variation.value("Mnm ").toDouble(minimum));
        target.jitter=fit(variation.value("jitter").toDouble());
        switch (variation.value("bVTy").toInt()) {
        case 0: break;
        case 2: target.pressure=100;break;
        case 3: target.tilt=-100;break;
        case 8: target.roll=-100;break;
        default: otherControls=true;break;
        }
    }

    void scatter(BrushStamp &tip,const QJsonObject &data) {
        if (!data.value("useScatter").toBool()) return;
        auto &d=tip.dynamics;
        const auto count=data.value("countDynamics").toObject();
        const auto scatter=data.value("scatterDynamics").toObject();
        d.count=qRound(fit(data.value("Cnt ").toDouble(1),1,8));
        d.direction=data.value("bothAxes").toBool()?ScatterMode::Radial:ScatterMode::Across;
        d.countJitter=fit(count.value("jitter").toDouble());
        if (count.value("bVTy").toInt()) otherControls=true;
        d.scatter=fit(scatter.value("jitter").toDouble(),0,300);
        switch (scatter.value("bVTy").toInt()) {
        case 0: break;
        case 2: d.scatter*=.5;d.scatterPressure=100;break;
        case 3: d.scatterTilt=-100;break;
        default: otherControls=true;break;
        }
    }

    void texture(BrushStamp &tip,const QJsonObject &data) {
        if (!data.value("useTexture").toBool()) return;
        const auto ref=data.value("Txtr").toObject();
        const auto id=ref.value("Idnt").toString(),name=ref.value("Nm  ").toString();
        const auto found=std::find_if(patterns.cbegin(),patterns.cend(),[&](const auto &pattern) {
            return !id.isEmpty()?pattern.id==id:!name.isEmpty() && pattern.name==name;
        });
        if (found==patterns.cend()) {++missingGrain;conversionNotes<<"Missing texture";return;}
        if (found->compensation>1) conversionNotes<<"Reduced texture size";
        tip.grain=found->grain;
        tip.invertGrain=data.value("InvT").toBool();
        tip.mode=data.value("TxtC").toBool()?GrainMode::Stamp:GrainMode::Paper;
        tip.scale=fit(data.value("textureScale").toDouble(100)*
                      (tip.mode==GrainMode::Stamp?1:found->compensation),5,500);
        tip.brightness=fit(data.value("textureBrightness").toDouble(),-100);
        tip.contrast=fit(data.value("textureContrast").toDouble(),-100);
        tip.depth=fit(data.value("textureDepth").toDouble(100));
        const auto variation=data.value("textureDepthDynamics").toObject();
        tip.depthJitter=fit(variation.value("jitter").toDouble());
        const auto min=fit(data.value("minimumDepth").toDouble(variation.value("Mnm ").toDouble()));
        const double range=tip.depth*(1-min/100.);
        switch (variation.value("bVTy").toInt()) {
        case 0: break;
        case 2: tip.depthPressure=range;break;
        case 3: tip.depthTilt=-range;break;
        default: otherControls=true;break;
        }
    }

    void dynamics(AbrPreset &value,const QJsonObject &data) {
        auto &b=value.brush;
        auto &d=b.dynamics;
        const auto tool=data.value("toolOptions").toObject();
        value.strength=fit(tool.value("Opct").toDouble(100),1);
        const auto variation=[&](const QString &key) {
            return (data.contains(key)?data:tool).value(key).toObject();
        };
        if (data.value("useTipDynamics").toBool(data.contains("szVr") || tool.contains("szVr"))) {
            response(d.size,variation("szVr"));
            d.size.minimum=fit(data.value("minimumDiameter").toDouble(d.size.minimum));
            const auto angle=data.value("angleDynamics").toObject();
            b.rotationJitter=fit(angle.value("jitter").toDouble())*1.8;
            switch (angle.value("bVTy").toInt()) {
            case 0: break;
            case 6: b.follow=true;break;
            case 8: d.rotationRoll=100;break;
            default: otherControls=true;break;
            }
            const auto roundness=data.value("roundnessDynamics").toObject();
            otherControls|=roundness.value("bVTy").toInt()!=0 || roundness.value("jitter").toDouble()!=0 ||
                data.value("brushProjection").toBool();
        } else if (data.contains("useTipDynamics")) d.size={};
        if (data.value("usePaintDynamics").toBool(true)) {
            response(d.opacity,variation("opVr"));
            response(d.flow,variation("prVr"));
        }
        if (tool.value("usePressureOverridesSize").toBool()) d.size.pressure=100;
        if (tool.value("usePressureOverridesOpacity").toBool()) d.opacity.pressure=100;
        d.flow.maximum=d.flow.base=fit(tool.value("flow").toDouble(100));
        d.flow.minimum*=d.flow.maximum*.01;
        if (data.value("useColorDynamics").toBool()) {
            b.perDab=data.value("colorDynamicsPerTip").toBool();
            b.hue=fit(data.value("H   ").toDouble())*1.8;
            b.saturation=fit(data.value("Strt").toDouble());
            b.brightnessJitter=fit(data.value("Brgh").toDouble());
            const auto mix=data.value("clVr").toObject();
            b.mixJitter=fit(mix.value("jitter").toDouble());
            b.mix=b.mixJitter*.5;
            otherControls|=mix.value("bVTy").toInt()!=0 || data.value("purity").toDouble()!=0;
        }
        otherControls|=data.value("useBrushPose").toBool() || data.value("Wtdg").toBool() ||
            data.value("Nose").toBool() || tool.value("wetness").toDouble()!=0;
        scatter(b,data);
        texture(b,data);
        const auto second=data.value("dualBrush").toObject();
        if (!second.value("useDualBrush").toBool(data.value("useDualBrush").toBool())) return;
        const auto shape=readShape(second);
        auto *mask=lookup(shape);
        if (!shape.computed && !mask) {++missingDual;conversionNotes<<"Missing second tip";return;}
        auto &dual=b.dual;
        auto &tip=dual.secondary;
        dual.enabled=true;
        const auto diameter=stamp(tip,shape,mask);
        dual.size=fit(100.*diameter/value.width,10,200);
        tip.dynamics.size=d.size;
        if (second.value("Flip").toBool()) tip.flipTipX=!tip.flipTipX;
        scatter(tip,second);
        texture(tip,second);
        const auto mode=second.value("BlnM").toString();
        if (mode=="Drkn" || mode=="darken") dual.mode=DualMode::Darken;
        else if (mode=="Lghn" || mode=="lighten") dual.mode=DualMode::Lighten;
        else if (mode=="Scrn" || mode=="screen") dual.mode=DualMode::Screen;
        else if (mode=="linearDodge" || mode=="Add ") dual.mode=DualMode::Add;
        else if (mode=="Sbtr" || mode=="subtract") dual.mode=DualMode::Subtract;
        else if (mode=="Dfrn" || mode=="difference") dual.mode=DualMode::Difference;
        else if (mode=="Ovrl" || mode=="overlay") dual.mode=DualMode::Overlay;
        else if (!mode.isEmpty() && mode!="Mltp" && mode!="multiply") unsupportedDualMode=true;
    }

    void add(const Shape &shape,Sampled *sampled=nullptr,const QJsonObject &data={}) {
        if (result.presets.size()>=maxBrushes) fail("Choose an ABR with up to 512 brushes.");
        if (!shape.computed && (!sampled || sampled->coverage.isNull())) return;
        AbrPreset value;
        conversionNotes.clear();
        const bool priorBlend=unsupportedDualMode,priorControls=otherControls,priorLimit=limited;
        const int priorClamps=clamped;
        unsupportedDualMode=otherControls=limited=false;
        auto &brush=value.brush;
        brush.name=shape.name.left(80);
        if (!brush.name.isValidUtf16() || brush.name.trimmed().isEmpty())
            brush.name=QString("ABR brush %1").arg(result.presets.size()+1);
        value.width=stamp(brush,shape,sampled);
        brush.maxSize=std::max(brush.maxSize,int(std::ceil(value.width)));
        if (!data.isEmpty()) dynamics(value,data);
        if (unsupportedDualMode) conversionNotes<<"Dual blend changed to Multiply";
        if (limited || clamped!=priorClamps) conversionNotes<<"Settings limited to supported ranges";
        if (otherControls) conversionNotes<<"Unsupported dynamics or tool settings";
        if (metadataLost && data.isEmpty()) conversionNotes<<"Original settings unreadable";
        unsupportedDualMode|=priorBlend;
        otherControls|=priorControls;
        limited|=priorLimit;
        conversionNotes.removeDuplicates();
        value.warnings=conversionNotes;
        if (!validBrush(brush)) fail("An ABR tip could not be converted to a Pluto brush.");
        result.presets.append(std::move(value));
    }
    void legacy(Reader &r,int version,int count) {
        if (count>maxBrushes) fail("Choose an ABR with up to 512 brushes.");
        for (int i=0;i<count;++i) {
            const int type=r.word();
            auto record=r.record(false);
            if (type!=1 && type!=2) {++skipped;continue;}
            Shape s;
            record.take(4);
            s.spacing=record.word();
            if (type==1) {
                s.computed=true;
                s.diameter=record.word();
                s.roundness=record.word();
                s.angle=record.number<qint16>();
                s.hardness=record.word();
                add(s);
            } else {
                if (version==2) s.name=record.text();
                record.take(9); // anti-alias flag and short bounds
                auto tip=sample(record,{});
                add(s,&tip);
            }
        }
    }
    void modern(Reader &r,int minor) {
        if (minor!=1 && minor!=2) fail("This ABR revision is unsupported. Choose revision 1 or 2.");
        QVector<QJsonObject> presets;
        int metadataLimit=150000,patternCount=0;
        int sections=0;
        while (!r.left.isEmpty()) {
            if (++sections>256 || r.take(4)!="8BIM") fail("Invalid ABR section header.");
            const auto key=r.take(4);
            auto data=r.record(true);
            if (key=="samp") {
                while (!data.left.isEmpty()) {
                    if (samples.size()>=maxBrushes) fail("Choose an ABR with up to 512 sampled tips.");
                    auto item=data.record(true);
                    const int n=item.byte();
                    const auto id=QString::fromLatin1(item.take(n));
                    // A Pascal ID (normally a 36-byte UUID), then the
                    // revision-specific mask header and signed long bounds.
                    item.take(minor==1 ? 10 : 264);
                    // Some writers reserve the entire UUID field even
                    // when there is no ID. Accept both empty encodings.
                    if (!n && item.left.size()>=36+19 && item.left.first(16)==QByteArray(16,0)) item.take(36);
                    samples.append(sample(item,id));
                }
            } else if (key=="desc" && !data.left.isEmpty()) {
                try {presets+=Descriptors(data,metadataLimit).read();}
                catch (const Issue &) {metadataLost=true;}
                if (presets.size()>maxBrushes) fail("Choose an ABR with up to 512 brush presets.");
            } else if (key=="patt" || key=="Patt" || key=="Pat2" || key=="Pat3") {
                while (!data.left.isEmpty()) {
                    if (++patternCount>maxBrushes) {++patternErrors;break;}
                    Reader item;
                    try {item=data.record(true);}
                    catch (const Issue &) {++patternErrors;break;}
                    try {patterns.append(pattern(item));}
                    catch (const Issue &) {++patternErrors;}
                }
            }
        }
        // Link by ID only after all sections have been read. A mask may be
        // reused in several primary tips or nested dual brushes.
        for (const auto &preset:std::as_const(presets)) {
            const auto shape=readShape(preset);
            auto *mask=lookup(shape);
            if (shape.computed || mask) add(shape,mask,preset);
            else ++skipped;
        }
        for (auto &v:samples) if (!v.used) add({},&v);
    }
public:
    AbrImport read(Reader r) {
        const auto version=r.word(),second=r.word();
        if (version==1 || version==2) legacy(r,version,second);
        else if (version==6 || version==7 || version==9 || version==10) modern(r,second);
        else fail("Choose a Photoshop ABR file in version 1, 2, 6, 7, 9 or 10.");
        if (result.presets.isEmpty()) {
            if (large) fail("ABR tips must fit within 16,384 px per side and 32 megapixels.");
            fail("No supported sampled or computed tips were found in this ABR file.");
        }
        auto &warnings=result.warnings;
        warnings<<"Photoshop settings are mapped to Pluto’s brush engine. Stroke response and texture blending can differ. Groups are omitted.";
        if (patternErrors) warnings<<QString("Skipped %1 unreadable %2.").arg(patternErrors).arg(patternErrors==1?"pattern":"patterns");
        if (missingGrain) warnings<<QString("No matching texture for %1 brush %2.").arg(missingGrain).arg(missingGrain==1?"tip":"tips");
        if (missingDual) warnings<<QString("Kept %1 primary %2 without a supported second tip.").arg(missingDual).arg(missingDual==1?"brush":"brushes");
        if (unsupportedDualMode) warnings<<"Unsupported dual brush blend modes use Multiply.";
        if (otherControls) warnings<<"Some Photoshop controls are unavailable, including fade, roundness dynamics or tool-specific settings.";
        if (limited) warnings<<"Some brush settings were adjusted to fit Pluto’s supported ranges.";
        if (metadataLost) warnings<<"Some preset settings were unreadable. Available sample images were kept.";
        if (skipped) warnings<<QString("Skipped %1 unsupported or missing %2.").arg(skipped).arg(skipped==1 ? "tip" : "tips");
        if (large) warnings<<QString("Skipped %1 %2 over 16,384 px per side or 32 megapixels.").arg(large).arg(large==1 ? "tip" : "tips");
        if (computed) warnings<<QString("Approximated %1 computed %2 using grayscale coverage.").arg(computed).arg(computed==1 ? "tip" : "tips");
        if (converted) warnings<<QString("Converted %1 %2 from 16-bit to 8-bit coverage.").arg(converted).arg(converted==1 ? "mask" : "masks");
        if (resized) warnings<<QString("Reduced %1 %2 to 512 px on the longest side.").arg(resized).arg(resized==1 ? "mask" : "masks");
        if (clamped) warnings<<QString("Adjusted %1 %2 to fit size (1–%3 px), spacing (1–200%) or roundness (5–100%) limits.")
            .arg(clamped).arg(clamped==1 ? "preset" : "presets").arg(MaxBrushSize);
        return std::move(result);
    }
};
}

std::optional<AbrImport> readAbr(const QByteArray &bytes,QString &error) {
    error.clear();
    if (bytes.size()>maxFile) {error="Choose a Photoshop ABR file up to 64 MiB.";return {};}
    try {return Importer{}.read({bytes});}
    catch (const Issue &issue) {error=issue.reason;return {};}
}
}
