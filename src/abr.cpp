#include "abr.h"
#include <QtEndian>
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
};

// Photoshop descriptors contain lists of presets. Keep only the direct
// Brsh object's tip settings. Nested dual tips and tool options must not
// override a primary tip. Unknown metadata can be dropped as one section
// without losing the corresponding sampled images.
class Descriptors {
    enum class Scope {Root, Preset, Tip, Other};
    Reader r;
    int remaining=100000;
    QVector<Shape> shapes;

    void object(Scope scope,Shape &shape,int depth) {
        r.text();
        const auto kind=r.id();
        if (scope==Scope::Tip) shape.computed=kind=="computedBrush";
        const auto count=r.length();
        for (quint32 i=0;i<count;++i) {
            const auto key=r.id();
            value(scope,shape,key,r.take(4),depth+1);
        }
    }
    void value(Scope scope,Shape &shape,QByteArrayView key,QByteArrayView type,int depth) {
        if (depth>32 || --remaining<0) fail("ABR preset metadata exceeds the reader limits.");
        if (type=="Objc" || type=="GlbO") {
            object(scope==Scope::Preset && key=="Brsh" ? Scope::Tip : Scope::Other,shape,depth);
        } else if (type=="VlLs") {
            const auto count=r.length();
            for (quint32 i=0;i<count;++i) {
                const auto item=r.take(4);
                if (scope==Scope::Root && key=="Brsh" && (item=="Objc" || item=="GlbO")) {
                    Shape preset;
                    object(Scope::Preset,preset,depth);
                    if (shapes.size()>=maxBrushes) fail("Too many ABR preset descriptors.");
                    shapes.append(preset);
                } else value(Scope::Other,shape,{},item,depth+1);
            }
        } else if (type=="TEXT") {
            const auto text=r.text();
            if (key=="Nm  " && (scope==Scope::Preset || (scope==Scope::Tip && shape.name.isEmpty())))
                shape.name=text;
            if (scope==Scope::Tip && key=="sampledData") shape.id=text;
        } else if (type=="bool") {
            const bool on=r.byte()!=0;
            if (scope!=Scope::Tip) return;
            if (key=="flipX") shape.flipX=on;
            if (key=="flipY") shape.flipY=on;
            if (key=="Intr") shape.spacingOn=on;
        } else if (type=="long" || type=="doub" || type=="UntF" || type=="UnFl") {
            if (type=="UntF" || type=="UnFl") r.take(4);
            const double number=type=="long" ? double(r.number<qint32>()) :
                type=="UnFl" ? double(std::bit_cast<float>(r.length())) :
                std::bit_cast<double>(r.number<quint64>());
            if (scope!=Scope::Tip || !std::isfinite(number)) return;
            if (key=="Dmtr") shape.diameter=number;
            if (key=="Spcn") shape.spacing=number;
            if (key=="Angl") shape.angle=number;
            if (key=="Rndn") shape.roundness=number;
            if (key=="Hrdn") shape.hardness=number;
        } else if (type=="enum") {r.id();r.id();}
        else if (type=="comp") r.take(8);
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
    }
public:
    explicit Descriptors(Reader section):r(section) {}
    QVector<Shape> read() {
        if (r.length()!=16) fail("Unknown Photoshop descriptor version.");
        Shape root;
        object(Scope::Root,root,0);
        return std::move(shapes);
    }
};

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

    Sampled sample(Reader r,QString id) {
        const qint64 top=r.number<qint32>(),left=r.number<qint32>();
        const auto h=r.number<qint32>()-top,w=r.number<qint32>()-left;
        if (w<=0 || h<=0) fail("An ABR tip has invalid bounds.");
        if (w>16384 || h>16384 || w*h>32000000) {++large;return {};}
        const auto depth=r.word(),compression=r.byte();
        if ((depth!=1 && depth!=8 && depth!=16) || compression>1) {++skipped;return {};}
        const int stride=(int(w)*depth+7)/8;
        const auto bytes=stride*h;
        budget-=std::max(bytes,w*h);
        if (budget<0) fail("Choose a smaller ABR with up to 128 MiB of decoded tip data.");
        QByteArray packed;
        QByteArrayView pixels;
        if (compression==0) pixels=r.take(bytes);
        else {
            Reader sizes{r.take(2*h)};
            packed.resize(bytes);
            for (int y=0;y<h;++y)
                unpack({r.take(sizes.word())},packed.data()+y*stride,stride);
            pixels=packed;
        }
        QImage mask(int(w),int(h),QImage::Format_Grayscale8);
        if (mask.isNull()) fail("Cannot allocate space for the ABR brush tip.");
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
        const auto diameter=int(std::max(w,h));
        if (diameter>MaxTexture) {
            ++resized;
            const auto size=mask.size().scaled(MaxTexture,MaxTexture,Qt::KeepAspectRatio).expandedTo({1,1});
            mask=mask.scaled(size,Qt::IgnoreAspectRatio,Qt::SmoothTransformation).convertToFormat(QImage::Format_Grayscale8);
            if (mask.isNull()) fail("Could not resize this ABR tip.");
        }
        return {id,mask,diameter};
    }
    void add(const Shape &shape,Sampled *sampled=nullptr) {
        if (result.presets.size()>=maxBrushes) fail("Choose an ABR with up to 512 brushes.");
        if (!shape.computed && (!sampled || sampled->coverage.isNull())) return;
        AbrPreset value;
        auto &brush=value.brush;
        brush.name=shape.name.left(80);
        if (!brush.name.isValidUtf16() || brush.name.trimmed().isEmpty())
            brush.name=QString("ABR brush %1").arg(result.presets.size()+1);
        double diameter=shape.diameter;
        if (shape.computed) {
            ++computed;
            brush.tip=computedTip(shape.hardness);
        } else {
            sampled->used=true;
            brush.tip=sampled->coverage;
            if (diameter<=0) diameter=sampled->diameter;
        }
        const double spacing=shape.spacingOn ? shape.spacing : 0;
        // The exported diameter is independent of the stored mask resolution.
        // Keep fractional sizes inside the integer limits of the new preset.
        value.width=std::clamp(diameter,1.,double(MaxBrushSize));
        brush.maxSize=std::max(brush.maxSize,int(std::ceil(value.width)));
        brush.spacing=std::clamp(spacing,1.,200.);
        brush.dynamics.compression=100-std::clamp(shape.roundness,5.,100.);
        brush.angle=std::remainder(-shape.angle,360.);
        brush.flipTipX=shape.flipX;
        brush.flipTipY=shape.flipY;
        if (value.width!=diameter || spacing!=brush.spacing || shape.roundness<5 || shape.roundness>100) ++clamped;
        if (!validBrush(brush)) fail("An ABR tip could not be converted to a Pluto brush.");
        result.presets.append(value);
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
        QVector<Sampled> samples;
        QVector<Shape> shapes;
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
                try {shapes+=Descriptors(data).read();}
                catch (const Issue &) {metadataLost=true;}
                if (shapes.size()>maxBrushes) fail("Choose an ABR with up to 512 brush presets.");
            }
        }
        // A tip may be reused by different presets, so match by ID rather
        // than position. Unreferenced masks are useful on their own too.
        for (const auto &s:std::as_const(shapes)) {
            if (s.computed) {add(s);continue;}
            auto it=std::find_if(samples.begin(),samples.end(),[&](const auto &v){
                return !s.id.isEmpty() && v.id==s.id;
            });
            if (it!=samples.end()) add(s,&*it);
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
        warnings<<"Photoshop dynamics, texture patterns, dual brushes, tool settings and groups are omitted. Pluto uses its own pressure response.";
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
