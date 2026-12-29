#include "brush.h"
#include <QCryptographicHash>
#include <QFileInfo>
#include <QImageReader>
#include <QJsonArray>
#include <cmath>
#include <algorithm>

namespace cel {
namespace {
bool validTexture(const QImage &image) {
    return image.isNull() || (image.format()==QImage::Format_Grayscale8 &&
        image.width()<=MaxTexture && image.height()<=MaxTexture);
}
// Store row data without Qt's alignment padding. Bounded raw bytes keep
// untrusted preset imports independent of image plugins and source paths.
QJsonValue texture(const QImage &image) {
    if (image.isNull()) return QJsonValue::Null;
    QByteArray bytes;
    bytes.reserve(image.width()*image.height());
    for (int y=0;y<image.height();++y)
        bytes.append(reinterpret_cast<const char *>(image.constScanLine(y)),image.width());
    return QJsonObject{{"width",image.width()},{"height",image.height()},
        {"pixels",QString::fromLatin1(bytes.toBase64())},
        {"sha256",QString::fromLatin1(QCryptographicHash::hash(bytes,QCryptographicHash::Sha256).toHex())}};
}
bool readTexture(const QJsonValue &v,QImage &out) {
    if (v.isNull()) return true;
    const auto value=v.toObject();
    const int w=value["width"].toInt(),h=value["height"].toInt();
    const auto pixels=value["pixels"].toString();
    if (w<1 || h<1 || w>MaxTexture || h>MaxTexture || pixels.size()!=(w*h+2)/3*4) return false;
    const auto bytes=QByteArray::fromBase64(pixels.toLatin1(),QByteArray::AbortOnBase64DecodingErrors);
    if (bytes.size()!=w*h || QCryptographicHash::hash(bytes,QCryptographicHash::Sha256).toHex()!=
        value["sha256"].toString().toLatin1()) return false;
    out=QImage(w,h,QImage::Format_Grayscale8);
    if (out.isNull()) return false;
    for (int y=0;y<h;++y) std::copy_n(bytes.constData()+y*w,w,out.scanLine(y));
    return true;
}
template<class T> struct Number {const char *name; double T::*field;double low,high;};
constexpr Number<BrushStamp> stampNumbers[]={
    {"spacing",&BrushStamp::spacing,1,200},{"angle",&BrushStamp::angle,-180,180},
    {"rotationJitter",&BrushStamp::rotationJitter,0,180},{"scale",&BrushStamp::scale,5,500},
    {"depth",&BrushStamp::depth,0,100},{"brightness",&BrushStamp::brightness,-100,100},
    {"contrast",&BrushStamp::contrast,-100,100},{"movement",&BrushStamp::movement,0,100}};
constexpr Number<BrushStamp> grainNumbers[]={
    {"pressure",&BrushStamp::depthPressure,-100,100},{"tilt",&BrushStamp::depthTilt,-100,100},
    {"speed",&BrushStamp::depthSpeed,-100,100},{"jitter",&BrushStamp::depthJitter,0,100}};
constexpr Number<Brush> strokeNumbers[]={
    {"light",&Brush::light,0,100},{"medium",&Brush::medium,0,100},{"firm",&Brush::firm,0,100},
    {"falloff",&Brush::falloff,0,100},{"gap",&Brush::gap,0,500},{"catchUp",&Brush::catchUp,0,100}};
constexpr Number<Brush> colorNumbers[]={
    {"mix",&Brush::mix,0,100},{"mixJitter",&Brush::mixJitter,0,100},
    {"hue",&Brush::hue,0,180},{"saturation",&Brush::saturation,0,100},
    {"brightnessJitter",&Brush::brightnessJitter,0,100}};
constexpr Number<SmudgeSettings> smudgeNumbers[]={
    {"wetness",&SmudgeSettings::wetness,1,100},{"pressure",&SmudgeSettings::pressure,-100,100},
    {"jitter",&SmudgeSettings::jitter,0,100}};
constexpr Number<WetMix> wetNumbers[]={
    {"wetness",&WetMix::wetness,0,100},{"attack",&WetMix::attack,0,100},{"load",&WetMix::load,0,100},
    {"wetnessPressure",&WetMix::wetnessPressure,-100,100},{"wetnessJitter",&WetMix::wetnessJitter,0,100},
    {"attackPressure",&WetMix::attackPressure,-100,100},{"attackTilt",&WetMix::attackTilt,0,100},
    {"attackRotation",&WetMix::attackRotation,0,100},{"attackJitter",&WetMix::attackJitter,0,100}};
constexpr Number<StampDynamics> dynamicsNumbers[]={
    {"countJitter",&StampDynamics::countJitter,0,100},{"scatter",&StampDynamics::scatter,0,300},
    {"scatterAngle",&StampDynamics::scatterAngle,-180,180},{"scatterPressure",&StampDynamics::scatterPressure,-100,100},
    {"scatterTilt",&StampDynamics::scatterTilt,-100,100},{"rotationRoll",&StampDynamics::rotationRoll,-100,100},
    {"compression",&StampDynamics::compression,0,95},{"stretch",&StampDynamics::stretch,0,100},
    {"shift",&StampDynamics::shift,-100,100},{"gradation",&StampDynamics::gradation,0,100},
    {"bleed",&StampDynamics::bleed,0,100}};
constexpr Number<BrushResponse> responseNumbers[]={
    {"base",&BrushResponse::base,0,100},{"minimum",&BrushResponse::minimum,0,100},
    {"maximum",&BrushResponse::maximum,0,100},{"jitter",&BrushResponse::jitter,0,100},
    {"pressure",&BrushResponse::pressure,-100,100},{"tilt",&BrushResponse::tilt,-100,100},
    {"speed",&BrushResponse::speed,-100,100},{"roll",&BrushResponse::roll,-100,100}};
struct ResponseField {const char *name; BrushResponse StampDynamics::*field;};
constexpr ResponseField responses[]={
    {"size",&StampDynamics::size},{"opacity",&StampDynamics::opacity},{"flow",&StampDynamics::flow}};
struct Flag {const char *name;bool BrushStamp::*field;};
constexpr Flag flags[]={
    {"invertTip",&BrushStamp::invertTip},{"flipTipX",&BrushStamp::flipTipX},{"flipTipY",&BrushStamp::flipTipY},
    {"invertGrain",&BrushStamp::invertGrain},{"flipGrainX",&BrushStamp::flipGrainX},{"flipGrainY",&BrushStamp::flipGrainY},
    {"follow",&BrushStamp::follow}};

template<class T,size_t N> bool validNumbers(const T &settings,const Number<T> (&numbers)[N]) {
    for (const auto &[key,field,low,high]:numbers)
        if (!(settings.*field>=low && settings.*field<=high)) return false;
    return true;
}
template<class T,size_t N> void writeNumbers(QJsonObject &o,const T &settings,const Number<T> (&numbers)[N]) {
    for (const auto &[name,field,low,high]:numbers) o[name]=settings.*field;
}
template<class T,size_t N> bool readNumbers(const QJsonObject &o,T &settings,const Number<T> (&numbers)[N]) {
    for (const auto &[name,field,low,high]:numbers) {
        if (!o[name].isDouble()) return false;
        settings.*field=o[name].toDouble();
    }
    return true;
}
bool validStamp(const BrushStamp &b) {
    const auto &d=b.dynamics;
    if (d.count<1 || d.count>8 || d.direction<ScatterMode::Radial || d.direction>ScatterMode::Fixed ||
        !validNumbers(d,dynamicsNumbers)) return false;
    for (const auto &channel:responses) {
        const auto &r=d.*channel.field;
        if (!validNumbers(r,responseNumbers) || r.minimum>r.base || r.base>r.maximum) return false;
    }
    return validTexture(b.tip) && validTexture(b.grain) && b.seed>=0 && b.seed<=999999 &&
        b.mode>=GrainMode::Paper && b.mode<=GrainMode::Stamp && validNumbers(b,stampNumbers) && validNumbers(b,grainNumbers);
}
QJsonObject encodeStamp(const BrushStamp &b,bool dynamic) {
    QJsonObject o{{"seed",b.seed},{"mode",int(b.mode)},{"tip",texture(b.tip)},{"grain",texture(b.grain)}};
    writeNumbers(o,b,stampNumbers);
    if (b.depthPressure || b.depthTilt || b.depthSpeed || b.depthJitter) {
        QJsonObject response;
        writeNumbers(response,b,grainNumbers);
        o["grainResponse"]=response;
    }
    for (const auto &[name,field]:flags) o[name]=b.*field;
    if (dynamic) {
        const auto &d=b.dynamics;
        QJsonObject values{{"count",d.count},{"direction",int(d.direction)}};
        writeNumbers(values,d,dynamicsNumbers);
        for (const auto &[name,field]:responses) {
            QJsonObject response;
            writeNumbers(response,d.*field,responseNumbers);
            values[name]=response;
        }
        o["dynamics"]=values;
    }
    return o;
}
bool readStamp(const QJsonObject &o,BrushStamp &b,bool dynamic) {
    if (o.contains("grainResponse") && !readNumbers(o["grainResponse"].toObject(),b,grainNumbers)) return false;
    b.seed=o["seed"].toInt(-1);
    b.mode=GrainMode(o["mode"].toInt(-1));
    for (const auto &[name,field]:flags) {
        if (!o[name].isBool()) return false;
        b.*field=o[name].toBool();
    }
    if (dynamic) {
        auto &d=b.dynamics;
        const auto values=o["dynamics"].toObject();
        d.count=values["count"].toInt(-1);
        d.direction=ScatterMode(values["direction"].toInt(-1));
        if (!readNumbers(values,d,dynamicsNumbers)) return false;
        for (const auto &[name,field]:responses)
            if (!readNumbers(values[name].toObject(),d.*field,responseNumbers)) return false;
    } else if (o.contains("dynamics")) return false;
    return readNumbers(o,b,stampNumbers) && readTexture(o["tip"],b.tip) && readTexture(o["grain"],b.grain);
}

double noise(int x,int y,int seed) {
    quint32 v=quint32(x)*0x5c84fa55u+quint32(y)*0x9e3779b9u+quint32(seed)*0x7feb352du;
    v=(v^(v>>16))*0x21f0aaadu;
    v=(v^(v>>15))*0x735a2d97u;
    return double(v^(v>>15))/4294967295.;
}
uchar tone(double x){return uchar(qRound(std::clamp(x,0.,1.)*255));}
Brush preset(int id) {
    Brush b;
    b.name=brushNames().at(id);
    if (!id) return b;
    b.seed=13+id;
    if (id==11) {
        b.spacing=17;
        auto &d=b.dynamics;
        d.count=6;d.countJitter=35;d.scatter=62;
        d.size={14,4,24,45,52};
        d.opacity.base=85;d.opacity.jitter=28;
        return b;
    }
    if (id==12) {
        b.spacing=5;b.angle=-33;
        auto &d=b.dynamics;
        d.compression=77;d.stretch=20;d.rotationRoll=75;
        d.size.pressure=75;d.size.tilt=22;
        d.flow.base=78;
        return b;
    }
    if (id==13) {
        b.spacing=8;
        auto &d=b.dynamics;
        d.gradation=100;d.bleed=22;
        d.opacity.base=70;d.opacity.pressure=65;
        d.flow.base=12;
        return b;
    }
    if (id==10) {
        // Cutting the narrower stroke out of the wider one leaves two rails.
        b.spacing=9;
        b.dual.enabled=true;
        b.dual.mode=DualMode::Subtract;
        b.dual.size=54;
        b.dual.secondary.spacing=12;
        return b;
    }
    if (id==9) {
        b.dual.secondary.tip=QImage(128,128,QImage::Format_Grayscale8);
        b.dual.secondary.grain=QImage(128,128,QImage::Format_Grayscale8);
    }
    b.tip=QImage(128,128,QImage::Format_Grayscale8);
    b.grain=QImage(128,128,QImage::Format_Grayscale8);
    for (int y=0;y<128;++y) for (int x=0;x<128;++x) {
        const double u=(x+.5)/64.-1,v=(y+.5)/64.-1;
        const double grain=noise(x,y,id),clumps=noise(x/2,y/2,id+29),fibres=noise(x/16,y,id+7);
        const double irregular=noise(x/5,y/5,id+11);
        const double r=std::hypot(u,v),square=std::pow(std::pow(u,4)+std::pow(v,4),.25);
        double tip=0,g=0;
        switch (id) {
        case 1: // Broken chalk edge, coarse paper
            tip=(.88-.14*irregular-r)*9*(.55+.45*grain);g=grain*.65+clumps*.45;break;
        case 2: // Broad pastel stick with chipped corners
            tip=(.97-.15*irregular-std::pow(std::pow(u,4)+std::pow(v*1.28,4),.25))*7;
            g=.57*grain+.24*clumps+.19*fibres;break;
        case 3:
            tip=(.92-.21*irregular-std::hypot(.98*u,1.7*v))*5;
            g=.56*grain+.28*clumps+.16*irregular;break;
        case 4: // Loaded bristles
            tip=std::min(1.,(.92-.06*irregular-square)*10)*(.6+.4*fibres);
            g=.55*fibres+.45*grain;break;
        case 5:
            tip=(.92-square)*32;g=.8+.2*grain;break;
        case 6:
            tip=(.94-.1*irregular-r)*6;
            g=.78*grain+.22*fibres;break;
        case 7: // Translucent wash with a slightly darker rim
            tip=std::clamp((.96-.05*irregular-r)*7,0.,1.)*(.28+.35*r*r);
            g=.64*grain+.24*clumps+.12*irregular;break;
        case 8: // A soft bell-shaped mask carries paint through the center.
            tip=.65*std::pow(std::max(0.,1-r*r),2);
            g=1.;break;
        case 9: {
            // Streaks in the secondary stamp run along the stroke direction.
            tip=(.96-.08*irregular-square)*8;
            g=.63*grain+.37*clumps;
            auto &secondary=b.dual.secondary;
            const double tuft=noise(1,y/5,id+5),strand=noise(1,y,id+6);
            const double ink=std::clamp(1.5*tuft+.8*strand-.6,0.,1.);
            secondary.tip.scanLine(y)[x]=tone(std::clamp((.91-square)*7,0.,1.)*ink);
            secondary.grain.scanLine(y)[x]=tone(.25*clumps+.75*fibres);
            break;
        }
        }
        b.tip.scanLine(y)[x]=tone(std::min(1.,tip)*(.83+.17*grain));
        b.grain.scanLine(y)[x]=tone(g);
    }
    switch (id) {
    case 1: b.spacing=23;b.depth=95;b.scale=110;b.contrast=45;b.rotationJitter=28;break;
    case 2: b.spacing=19;b.depth=92;b.scale=128;b.contrast=53;b.angle=-22;b.rotationJitter=8;
            b.perDab=true;b.hue=4;b.mix=11;b.mixJitter=9;b.brightnessJitter=5;break;
    case 3: b.spacing=18;b.depth=98;b.angle=-35;b.scale=158;b.brightness=-9;b.contrast=55;break;
    case 4: b.spacing=18;b.depth=75;b.mode=GrainMode::Stroke;b.movement=25;b.scale=120;
            b.follow=true;b.perDab=true;b.mix=8;b.mixJitter=7;break;
    case 5: b.spacing=135;b.depth=22;b.mode=GrainMode::Stamp;b.rotationJitter=180;b.perDab=true;
            b.hue=32;b.saturation=12;b.mix=50;b.mixJitter=50;break;
    case 6: b.spacing=26;b.depth=95;b.contrast=42;b.scale=82;b.brightness=-12;break;
    case 7:
        b.spacing=13;b.depth=36;b.scale=115;
        b.wet.wetness=74;b.wet.attack=28;b.wet.load=86;b.wet.attackPressure=38;
        break;
    case 8:
        b.spacing=10;b.grain={};
        b.wet.wetness=94;b.wet.attack=0;b.wet.load=0;
        break;
    case 9: {
        b.spacing=21;b.depth=75;b.follow=true;
        b.dual.enabled=true;b.dual.size=89;
        auto &secondary=b.dual.secondary;
        secondary.spacing=29;secondary.follow=true;secondary.seed=71;
        secondary.mode=GrainMode::Stamp;secondary.depth=79;secondary.contrast=28;
        break;
    }
    }
    return b;
}
}
QVector<QPointF> Brush::pressurePoints() const {
    if (!pressureCurve.isEmpty()) return pressureCurve;
    return {{0,0},{.25,light*.01},{.5,medium*.01},{.75,firm*.01},{1,1}};
}
double Brush::pressureAt(double p) const {
    if (!std::isfinite(p)) return 0;
    p=std::clamp(p,0.,1.);
    if (!pressureCurve.isEmpty()) {
        const auto it=std::lower_bound(pressureCurve.cbegin(),pressureCurve.cend(),p,
            [](QPointF a,double x){return a.x()<x;});
        if (it==pressureCurve.cbegin()) return it->y();
        if (it==pressureCurve.cend()) return pressureCurve.last().y();
        const auto a=*(it-1);
        return std::lerp(a.y(),it->y(),(p-a.x())/(it->x()-a.x()));
    }
    if (light==25 && medium==50 && firm==75) return p;
    const double curve[]{0,light,medium,firm,100};
    p=std::clamp(p,0.,1.)*4;
    const int i=std::min(3,int(p));
    return std::lerp(curve[i],curve[i+1],p-i)*.01;
}
Brush Brush::smudger() const {
    // A smudge trace contains a complete replayable brush. Keep both stamps,
    // their spacing and dynamics, but never introduce either selected color.
    auto result=*this;
    result.wet={smudge.wetness,0,0,smudge.pressure,smudge.jitter};
    result.wetWithDual=true;
    result.blend=smudge.blend.value_or(blend);
    result.autoFill=false;
    result.behind=false;
    result.mix=result.mixJitter=result.hue=result.saturation=result.brightnessJitter=0;
    result.perDab=false;
    return result;
}
bool Brush::active() const {
    if (behind || !antialias || pixelPerfect || autoFill || falloff || blend!=Blend::Normal ||
        !pressureCurve.isEmpty() || light!=25 || medium!=50 || firm!=75) return true;
    return !tip.isNull() || !grain.isNull() || mix || mixJitter || hue || saturation ||
        brightnessJitter || spacing!=15 || invertTip || dual.enabled || wetActive() || dynamics!=StampDynamics{};
}
QStringList brushNames() {
    return {"Solid","Chalk","Dry pastel","Charcoal","Gouache","Confetti","Graphite",
            "Wet wash","Wet blender","Dual bristle","Dual ribbon","Ink spray","Chisel","Soft mist"};
}
QStringList dualModeNames() {
    return {"Multiply","Darken","Lighten","Screen","Add","Subtract","Difference","Overlay"};
}
Brush defaultBrush(int index) {
    static const auto library=[]{
        QVector<Brush> all;
        for (int i=0;i<brushNames().size();++i) all.append(preset(i));
        return all;
    }();
    return library.value(index);
}
bool validBrush(const Brush &b) {
    if (!b.pressureCurve.isEmpty()) {
        const auto &points=b.pressureCurve;
        if (points.size()<2 || points.size()>Brush::MaxPressurePoints ||
            points.first().x()!=0 || points.last().x()!=1) return false;
        double last=-1;
        for (const auto &pt:points) {
            if (!(pt.x()>last && pt.y()>=0 && pt.y()<=1)) return false;
            last=pt.x();
        }
    }
    return b.target>=InkTarget::Automatic && b.target<=InkTarget::VectorStroke &&
        b.blend>=Blend::Normal && b.blend<Blend::Count && b.blend!=Blend::PassThrough &&
        validNumbers(b,strokeNumbers) && b.minSize>=1 && b.minSize<=b.maxSize && b.maxSize<=MaxBrushSize &&
        !b.name.trimmed().isEmpty() && b.name.size()<=80 && validStamp(b) && validNumbers(b,colorNumbers) &&
        validNumbers(b.smudge,smudgeNumbers) && (!b.smudge.blend ||
            (*b.smudge.blend>=Blend::Normal && *b.smudge.blend<Blend::Count && *b.smudge.blend!=Blend::PassThrough)) &&
        validNumbers(b.wet,wetNumbers) && b.dual.size>=10 && b.dual.size<=200 &&
        b.dual.mode>=DualMode::Multiply && b.dual.mode<DualMode::Count && validStamp(b.dual.secondary);
}
QJsonObject encodeBrush(const Brush &b) {
    if (!validBrush(b)) return {};
    // Retain the earlier formats for unchanged brushes. Version 3 carries
    // both responses even when Dual Brush is temporarily disabled.
    const bool dynamic=b.dynamics!=StampDynamics{} || b.dual.secondary.dynamics!=StampDynamics{};
    const bool extended=dynamic || b.wet!=WetMix{} || b.dual!=DualBrush{};
    auto o=encodeStamp(b,dynamic);
    o["version"]=dynamic ? 3 : extended ? 2 : 1;
    o["name"]=b.name;
    if (!b.pressureCurve.isEmpty()) {
        QJsonArray points;
        for (const auto &p:b.pressureCurve) points.append(QJsonArray{p.x(),p.y()});
        o["pressureCurve"]=points;
    }
    o["perDab"]=b.perDab;
    if (b.minSize!=1 || b.maxSize!=DefaultBrushMaxSize) {
        o["minSize"]=b.minSize;
        o["maxSize"]=b.maxSize;
    }
    if (b.target!=InkTarget::Automatic || b.blend!=Blend::Normal || b.behind || !b.antialias ||
        b.pixelPerfect || b.autoFill || b.light!=25 || b.medium!=50 || b.firm!=75 || b.falloff ||
        b.gap || b.catchUp!=12) {
        QJsonObject stroke{{"target",int(b.target)},{"blend",int(b.blend)},{"behind",b.behind},
                           {"aa",b.antialias},{"perfect",b.pixelPerfect},{"fill",b.autoFill}};
        writeNumbers(stroke,b,strokeNumbers);
        o["stroke"]=stroke;
    }
    writeNumbers(o,b,colorNumbers);
    if (!b.wetWithDual || (b.dual.enabled && b.wet.wetness>0)) o["wetWithDual"]=b.wetWithDual;
    if (b.smudge!=SmudgeSettings{}) {
        QJsonObject smudge;
        writeNumbers(smudge,b.smudge,smudgeNumbers);
        if (b.smudge.blend) smudge["blend"]=int(*b.smudge.blend);
        o["smudge"]=smudge;
    }
    if (extended) {
        QJsonObject wet;
        writeNumbers(wet,b.wet,wetNumbers);
        o["wet"]=wet;
        o["dual"]=QJsonObject{{"enabled",b.dual.enabled},{"mode",int(b.dual.mode)},
                               {"size",b.dual.size},{"secondary",encodeStamp(b.dual.secondary,dynamic)}};
    }
    return o;
}
std::optional<Brush> decodeBrush(const QJsonObject &o) {
    const int version=o["version"].toInt();
    if (version<1 || version>3) return {};
    Brush b;
    b.name=o["name"].toString();
    if (o.contains("pressureCurve")) {
        const auto points=o["pressureCurve"].toArray();
        if (points.size()<2 || points.size()>Brush::MaxPressurePoints) return {};
        for (const auto &entry:points) {
            const auto point=entry.toArray();
            if (point.size()!=2 || !point[0].isDouble() || !point[1].isDouble()) return {};
            b.pressureCurve.append({point[0].toDouble(),point[1].toDouble()});
        }
    }
    if (o.contains("stroke")) {
        const auto stroke=o["stroke"].toObject();
        if (!readNumbers(stroke,b,strokeNumbers)) return {};
        for (auto flag:{"behind","aa","perfect","fill"}) if (!stroke[flag].isBool()) return {};
        b.target=InkTarget(stroke["target"].toInt(-1));
        b.blend=Blend(stroke["blend"].toInt(-1));
        b.behind=stroke["behind"].toBool();
        b.antialias=stroke["aa"].toBool();
        b.pixelPerfect=stroke["perfect"].toBool();
        b.autoFill=stroke["fill"].toBool();
    }
    // Legacy brushes omit both fields. Missing or noninteger endpoints
    // decode as zero, so validBrush rejects incomplete ranges.
    if (o.contains("minSize") || o.contains("maxSize")) {
        b.minSize=o["minSize"].toInt();
        b.maxSize=o["maxSize"].toInt();
    }
    if (!o["perDab"].isBool() || !readNumbers(o,b,colorNumbers) || !readStamp(o,b,version==3)) return {};
    b.perDab=o["perDab"].toBool();
    if (version>=2) {
        const auto dual=o["dual"].toObject();
        const auto secondary=dual["secondary"].toObject();
        if (!dual["enabled"].isBool() || !readNumbers(o["wet"].toObject(),b.wet,wetNumbers) ||
            secondary.contains("dual") || secondary.contains("wet") ||
            !readStamp(secondary,b.dual.secondary,version==3)) return {};
        b.dual.enabled=dual["enabled"].toBool();
        b.dual.mode=DualMode(dual["mode"].toInt(-1));
        b.dual.size=dual["size"].toDouble();
    } else if (o.contains("wet") || o.contains("dual")) return {};
    // Existing presets and replay traces stored wet controls even while
    // Dual Brush paused them. Preserve that look until explicitly enabled.
    if (o.contains("wetWithDual")) {
        if (!o["wetWithDual"].isBool()) return {};
        b.wetWithDual=o["wetWithDual"].toBool();
    } else b.wetWithDual=!(b.dual.enabled && b.wet.wetness>0);
    if (o.contains("smudge")) {
        const auto smudge=o["smudge"].toObject();
        if (!readNumbers(smudge,b.smudge,smudgeNumbers)) return {};
        if (smudge.contains("blend")) b.smudge.blend=Blend(smudge["blend"].toInt(-1));
    }
    if (!validBrush(b)) return {};
    return b;
}
QImage loadTexture(const QString &path,QString &error) {
    error.clear();
    QImageReader reader(path);
    reader.setAutoTransform(true);
    const auto size=reader.size();
    if (size.isEmpty() || size.width()>16384 || size.height()>16384 ||
        qint64(size.width())*size.height()>32000000 || QFileInfo(path).size()>64*1024*1024) {
        error="Choose a readable image up to 32 megapixels and 64 MiB.";
        return {};
    }
    if (std::max(size.width(),size.height())>MaxTexture)
        reader.setScaledSize(size.scaled(MaxTexture,MaxTexture,Qt::KeepAspectRatio).expandedTo({1,1}));
    auto source=reader.read().convertToFormat(QImage::Format_ARGB32_Premultiplied);
    if (source.isNull()) {error="Could not read this texture. "+reader.errorString();return {};}
    if (std::max(source.width(),source.height())>MaxTexture)
        source=source.scaled(MaxTexture,MaxTexture,Qt::KeepAspectRatio,Qt::SmoothTransformation);
    QImage image(source.size(),QImage::Format_Grayscale8);
    for (int y=0;y<image.height();++y) {
        const auto *line=reinterpret_cast<const QRgb *>(source.constScanLine(y));
        for (int x=0;x<image.width();++x) image.scanLine(y)[x]=uchar(qGray(line[x]));
    }
    return image;
}
QImage brushTexture(const BrushStamp &b,bool tip) {
    const auto &source=tip ? b.tip : b.grain;
    if (source.isNull()) return {};
    QImage result(source.size(),QImage::Format_Grayscale8);
    const bool flipX=tip ? b.flipTipX : b.flipGrainX;
    const bool flipY=tip ? b.flipTipY : b.flipGrainY;
    const bool invert=tip ? b.invertTip : b.invertGrain;
    for (int y=0;y<result.height();++y) {
        const auto *src=source.constScanLine(flipY ? result.height()-1-y : y);
        auto *line=result.scanLine(y);
        for (int x=0;x<result.width();++x) {
            double t=src[flipX ? result.width()-1-x : x]/255.;
            if (invert) t=1-t;
            if (!tip) t=(t-.5)*(1+b.contrast/50.*(b.contrast>0 ? 1. : .5))+.5+b.brightness/100.;
            line[x]=tone(t);
        }
    }
    return result;
}
}
