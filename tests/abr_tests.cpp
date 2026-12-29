#include "abr.h"
#include <QCoreApplication>
#include <QtEndian>
#include <bit>
#include <stdexcept>

using namespace cel;
#define CHECK(expr) do {if (!(expr)) throw std::runtime_error("Line "+std::to_string(__LINE__)+" " #expr);} while (false)
namespace {
// All brush data in these tests is generated here. No third-party brush
// files or settings are required.
template<class T> QByteArray be(T n) {
    QByteArray bytes(sizeof(n),Qt::Uninitialized);
    qToBigEndian(n,bytes.data());
    return bytes;
}
QByteArray word(int n) {return be(quint16(n));}
QByteArray size32(qint64 n) {return be(quint32(n));}
QByteArray text(QString s) {
    auto result=size32(s.size()+1);
    for (auto ch:s) result+=word(ch.unicode());
    return result+word(0);
}
QByteArray block(const QByteArray &data,bool aligned=false) {
    auto record=size32(data.size())+data;
    if (aligned) while (record.size()%4) record.append(char(0));
    return record;
}
QByteArray bitmap(int w,int h,const QByteArray &data,int compression=0,int depth=8) {
    return size32(-27)+size32(11)+size32(h-27)+size32(w+11)+word(depth)+char(compression)+data;
}
QByteArray legacy(const QByteArray &image,int version=2) {
    const auto name=version==2 ? text(QStringLiteral("紙 · Dabs")) : QByteArray();
    return word(2)+block(size32(0)+word(47)+name+QByteArray(9,0)+image);
}
QByteArray section(QByteArray key,const QByteArray &data) {return "8BIM"+key+block(data,true);}
QByteArray sample(const QByteArray &image,const QByteArray &id,int minor=2) {
    return block(char(id.size())+id+QByteArray(minor==1 ? 10 : 264,0)+image,true);
}
QByteArray id(const QByteArray &key) {
    return key.size()==4 ? size32(0)+key : block(key);
}
QByteArray unit(double value,QByteArray units="#Prc") {
    return "UntF"+units+be(std::bit_cast<quint64>(value));
}
QByteArray object(QByteArray kind,const QList<QByteArray> &fields) {
    auto bytes=text("")+id(kind)+size32(fields.size());
    for (const auto &field:fields) bytes+=field;
    return bytes;
}
QByteArray preset(QString name,const QByteArray &shape) {
    return "Objc"+object("brushPreset",{
        id("Nm  ")+"TEXT"+text(name),id("Brsh")+"Objc"+shape,
        id("dualBrush")+"Objc"+object("dualBrush",{id("Brsh")+"Objc"+
            object("computedBrush",{id("Dmtr")+unit(16,"#Pxl")})})
    });
}
AbrImport accept(const QByteArray &data,int count=1) {
    QString error="old error";
    const auto result=readAbr(data,error);
    if (!result) throw std::runtime_error(error.toStdString());
    CHECK(error.isEmpty() && result->presets.size()==count && !result->warnings.isEmpty());
    for (const auto &entry:result->presets) {
        CHECK(validBrush(entry.brush) && !entry.brush.tip.isNull());
        CHECK(entry.brush.allowsSize(entry.width));
        CHECK(decodeBrush(encodeBrush(entry.brush))==entry.brush);
    }
    return *result;
}
void reject(const QByteArray &data) {
    QString error;
    CHECK(!readAbr(data,error) && !error.isEmpty());
}

void oldFormats() {
    const auto raw=bitmap(3,2,QByteArray::fromHex("00ff7f804001"));
    const auto old=accept(word(1)+word(1)+legacy(raw,1)).presets.first();
    CHECK(old.width==3 && old.brush.spacing==47);
    CHECK(old.brush.tip.size()==QSize(3,2));
    CHECK(old.brush.tip.constScanLine(0)[0]==0 && old.brush.tip.constScanLine(0)[1]==255);
    CHECK(old.brush.tip.constScanLine(1)[1]==64);

    // A literal row, then a no-op, repeated byte run and a literal.
    const auto rle=bitmap(4,2,word(5)+word(5)+QByteArray::fromHex("03003f80ff80fe600012"),1);
    const auto computed=word(1)+block(size32(0)+word(250)+word(48)+word(58)+word(-17)+word(40));
    const auto two=accept(word(2)+word(3)+legacy(rle)+word(99)+block("unknown")+computed,2);
    const auto &brush=two.presets.first().brush;
    CHECK(brush.name==QStringLiteral("紙 · Dabs"));
    CHECK(brush.tip.constScanLine(0)[2]==128 && brush.tip.constScanLine(0)[3]==255);
    CHECK(brush.tip.constScanLine(1)[2]==96 && brush.tip.constScanLine(1)[3]==18);
    const auto &round=two.presets.last();
    CHECK(round.width==48 && round.brush.dynamics.compression==42);
    CHECK(round.brush.angle==17 && round.brush.spacing==200);
    CHECK(round.brush.tip.constScanLine(64)[64]==255 && round.brush.tip.constScanLine(0)[0]==0);
    CHECK(two.warnings.join(" ").contains("Skipped 1"));
    const auto half=accept(word(1)+word(1)+legacy(bitmap(3,1,QByteArray::fromHex("000040008000"),0,16),1));
    CHECK(half.presets.first().brush.tip.constScanLine(0)[1]==128);
    CHECK(half.presets.first().brush.tip.constScanLine(0)[2]==255);
    const auto bits=accept(word(2)+word(1)+legacy(bitmap(9,2,QByteArray::fromHex("80804000"),0,1)));
    const auto &binary=bits.presets.first().brush.tip;
    CHECK(binary.constScanLine(0)[0]==255 && binary.constScanLine(0)[8]==255);
    CHECK(binary.constScanLine(1)[0]==0 && binary.constScanLine(1)[1]==255);

    auto scaled=accept(word(2)+word(1)+legacy(bitmap(1024,4,QByteArray(4096,char(127)))));
    CHECK(scaled.presets.first().brush.tip.size()==QSize(512,2));
    CHECK(scaled.presets.first().width==1024 && scaled.warnings.join(" ").contains("512"));
    CHECK(!scaled.warnings.join(" ").contains("Adjusted"));
}

void largeDiameters() {
    const auto computed=[](double width) {
        const auto tip=object("computedBrush",{id("Dmtr")+unit(width,"#Pxl")});
        const auto desc=size32(16)+object("null",{id("Brsh")+"VlLs"+size32(1)+preset("Wash",tip)});
        return accept(word(10)+word(2)+section("desc",desc));
    };
    const auto wide=computed(768.25);
    CHECK(wide.presets.first().width==768.25 && wide.presets.first().brush.maxSize>=769);
    CHECK(!wide.warnings.join(" ").contains("Adjusted"));
    const auto limit=computed(MaxBrushSize);
    CHECK(limit.presets.first().width==MaxBrushSize && !limit.warnings.join(" ").contains("Adjusted"));
    const auto oversized=computed(MaxBrushSize+1.);
    CHECK(oversized.presets.first().width==MaxBrushSize);
    CHECK(oversized.warnings.join(" ").contains(QString("size (1–%1 px)").arg(MaxBrushSize)));
}

void sections() {
    const QByteArray uuid="41eb5cde-b48f-457c-b5a7-34567890abcd";
    const auto mask=bitmap(2,1,QByteArray::fromHex("35ff"));
    accept(word(6)+word(2)+section("samp",sample(mask,{})));
    accept(word(6)+word(1)+section("samp",block(QByteArray(47,0)+mask,true)));
    for (auto version:{6,7,9,10}) for (auto minor:{1,2}) {
        auto data=word(version)+word(minor)+section("patt","unused")+
            section("samp",sample(mask,uuid,minor))+section("phry","abc");
        auto value=accept(data);
        CHECK(value.presets.first().brush.tip.constScanLine(0)[0]==53);
    }
    const auto shape=object("sampledBrush",{
        id("sampledData")+"TEXT"+text(uuid), id("Nm  ")+"TEXT"+text("Internal mask name"),
        id("Dmtr")+unit(93,"#Pxl"), id("Spcn")+unit(38), id("Rndn")+unit(80),
        id("Angl")+unit(14,"#Ang"), id("flipX")+"bool"+char(1)
    });
    const auto round=object("computedBrush",{id("Dmtr")+unit(19,"#Pxl"),id("Hrdn")+unit(72)});
    const auto desc=size32(16)+object("null",{id("Brsh")+"VlLs"+size32(3)+
        preset("Ink",shape)+preset("Soft",round)+preset("Ink copy",shape)});
    const auto samples=sample(bitmap(1,1,QByteArray(1,char(255))),"short-id")+sample(mask,uuid);
    const auto data=word(10)+word(2)+section("desc",desc)+section("samp",samples);
    const auto value=accept(data,4);
    const auto &ink=value.presets[0];
    CHECK(ink.brush.name=="Ink" && ink.brush.flipTipX && ink.brush.angle==-14);
    CHECK(ink.width==93 && ink.brush.dynamics.compression==20 && ink.brush.spacing==38);
    CHECK(ink.brush.tip.size()==QSize(2,1));
    CHECK(value.presets[1].brush.name=="Soft" && value.presets[1].width==19);
    CHECK(value.presets[2].brush.name=="Ink copy" && value.presets[2].brush.tip==ink.brush.tip);
    CHECK(value.presets[3].brush.tip.size()==QSize(1,1));

    const auto fallback=accept(word(6)+word(2)+section("samp",samples)+section("desc","bad"),2);
    CHECK(fallback.warnings.join(" ").contains("unreadable"));
    const auto expanded=accept(word(6)+word(2)+section("samp",sample(
        bitmap(2,1,word(5)+QByteArray::fromHex("037fffffff"),1,16),uuid)));
    CHECK(expanded.presets.first().brush.tip.constScanLine(0)[0]==127);
}
QByteArray flag(const QByteArray &key,bool on=true) {return id(key)+"bool"+char(on);}
QByteArray variation(const QByteArray &key,int control,double jitter,double minimum=0) {
    return id(key)+"Objc"+object("variation",{id("bVTy")+"long"+size32(control),
        id("jitter")+unit(jitter),id("Mnm ")+unit(minimum)});
}
QByteArray modernBrush(QList<QByteArray> fields,QByteArray resources={}) {
    const auto primary=object("computedBrush",{id("Dmtr")+unit(80,"#Pxl"),id("Spcn")+unit(33)});
    fields.append(id("Brsh")+"Objc"+primary);
    fields.append(id("Nm  ")+"TEXT"+text("Studio"));
    const auto preset="Objc"+object("brushPreset",fields);
    const auto desc=size32(16)+object("null",{id("Brsh")+"VlLs"+size32(1)+preset});
    return word(10)+word(2)+section("desc",desc)+resources;
}

QByteArray pattern(QByteArray patternId,const QList<QByteArray> &planes,int mode=1,int compression=0) {
    const auto rect=size32(0)+size32(0)+size32(1)+size32(3);
    auto arrays=rect+size32(planes.size());
    for (const auto &bytes:planes)
        arrays+=size32(1)+block(size32(8)+rect+word(8)+char(compression)+bytes);
    arrays+=size32(0)+size32(0);
    return block(size32(1)+size32(mode)+word(1)+word(3)+text("Linen")+char(patternId.size())+
                 patternId+size32(3)+block(arrays),true);
}

void dynamicPresets() {
    const auto data=modernBrush({
        flag("useTipDynamics"),variation("szVr",2,11),id("minimumDiameter")+unit(17),
        variation("angleDynamics",6,40),flag("usePaintDynamics"),
        variation("opVr",3,8,5),variation("prVr",2,4,40),
        flag("useScatter"),flag("bothAxes"),id("Cnt ")+"long"+size32(4),
        variation("scatterDynamics",0,162),variation("countDynamics",0,30),
        flag("useColorDynamics"),flag("colorDynamicsPerTip"),id("H   ")+unit(25),
        id("Strt")+unit(13),id("Brgh")+unit(9),
        id("toolOptions")+"Objc"+object("paintbrushTool",{id("flow")+"long"+size32(75),
            id("Opct")+"long"+size32(63),id("Brsh")+"Objc"+object("computedBrush",{id("Dmtr")+unit(1)})})
    });
    const auto preset=accept(data).presets.first();
    const auto &b=preset.brush;
    const auto &d=b.dynamics;
    CHECK(preset.width==80 && preset.strength==63 && b.spacing==33);
    CHECK(d.size.pressure==100 && d.size.jitter==11 && d.size.minimum==17);
    CHECK(b.follow && b.rotationJitter==72 && d.opacity.tilt==-100 && d.opacity.jitter==8);
    CHECK(d.flow.base==75 && d.flow.minimum==30 && d.flow.pressure==100);
    CHECK(d.count==4 && d.direction==ScatterMode::Radial && d.scatter==162 && d.countJitter==30);
    CHECK(b.perDab && b.hue==45 && b.saturation==13 && b.brightnessJitter==9);

    const auto disabled=accept(modernBrush({flag("useTipDynamics",false),variation("szVr",2,33),
        flag("usePaintDynamics",false),variation("opVr",2,40),flag("useScatter",false),
        id("Cnt ")+"long"+size32(8),flag("useColorDynamics",false),id("Brgh")+unit(7)})).presets.first().brush;
    CHECK(disabled.dynamics.size.pressure==0 && !disabled.dynamics.size.jitter);
    CHECK(!disabled.dynamics.opacity.pressure && disabled.dynamics.count==1 && !disabled.brightnessJitter);
    const auto limited=accept(modernBrush({flag("useTipDynamics"),variation("angleDynamics",1,0),
        flag("useScatter"),variation("scatterDynamics",0,850),id("Cnt ")+"long"+size32(14)}));
    CHECK(limited.presets.first().brush.dynamics.count==8);
    CHECK(limited.presets.first().brush.dynamics.scatter==300);
    CHECK(limited.warnings.join(" ").contains("unavailable") && limited.warnings.join(" ").contains("ranges"));
}

void texturesAndDual() {
    const auto dual=[](const QByteArray &shape,QByteArray mode="Ovrl") {
        return id("dualBrush")+"Objc"+object("dualBrush",{
            flag("useDualBrush"),flag("Flip"),id("Brsh")+"Objc"+shape,id("BlnM")+"enum"+id("BlnM")+id(mode),
            flag("useScatter"),id("Cnt ")+"long"+size32(2),variation("scatterDynamics",0,83)});
    };
    const auto tip=object("sampledBrush",{id("sampledData")+"TEXT"+text("speck"),
        id("Dmtr")+unit(40,"#Pxl"),id("Angl")+unit(38,"#Ang"),id("Spcn")+unit(67)});
    const auto mask=section("samp",sample(bitmap(2,1,QByteArray::fromHex("8040")),"speck"));
    const auto texture=id("Txtr")+"Objc"+object("Ptrn",{id("Idnt")+"TEXT"+text("linen")});
    const auto raw=QByteArray::fromHex("1070c8");
    const auto patt=section("patt",pattern("other",{"abc"})+pattern("linen",{raw}));
    const auto result=accept(modernBrush({dual(tip),flag("useTexture"),texture,id("textureScale")+unit(76),
        flag("InvT"),flag("TxtC"),id("textureDepth")+unit(60),id("minimumDepth")+unit(25),
        variation("textureDepthDynamics",2,7),id("textureBrightness")+"long"+size32(-15),
        id("textureContrast")+"long"+size32(21)},patt+mask));
    const auto &b=result.presets.first().brush;
    CHECK(b.grain.size()==QSize(3,1) && b.grain.constScanLine(0)[1]==112);
    CHECK(b.mode==GrainMode::Stamp && b.invertGrain && b.depth==60 && b.scale==76);
    CHECK(b.brightness==-15 && b.contrast==21 && b.depthPressure==45 && b.depthJitter==7);
    CHECK(b.dual.enabled && b.dual.mode==DualMode::Overlay && b.dual.size==50 && b.spacing==33);
    const auto &tip2=b.dual.secondary;
    CHECK(tip2.tip.size()==QSize(2,1) && tip2.tip.constScanLine(0)[0]==128);
    CHECK(tip2.spacing==67 && tip2.angle==-38 && tip2.flipTipX && tip2.dynamics.count==2);
    CHECK(tip2.dynamics.direction==ScatterMode::Across && tip2.dynamics.scatter==83);
    const auto computed=object("computedBrush",{id("Dmtr")+unit(88,"#Pxl"),id("Hrdn")+unit(30)});
    const auto soft=accept(modernBrush({dual(computed,"unknown")}));
    CHECK(soft.presets.first().brush.dual.size==110 && soft.presets.first().brush.dual.mode==DualMode::Multiply);
    CHECK(soft.warnings.join(" ").contains("Multiply"));
    const auto missing=accept(modernBrush({dual(tip),flag("useTexture"),texture},section("patt","bad")));
    CHECK(!missing.presets.first().brush.dual.enabled && missing.presets.first().brush.grain.isNull());
    CHECK(missing.warnings.join(" ").contains("second tip") && missing.warnings.join(" ").contains("matching texture"));
    const auto notes=missing.presets.first().warnings.join(" ");
    CHECK(notes.contains("second tip") && notes.contains("texture"));
    const auto textureBrush=[&](QByteArray data) {
        return accept(modernBrush({flag("useTexture"),texture},section("patt",data))).presets.first().brush;
    };
    const auto colors=textureBrush(pattern("linen",{raw,QByteArray(3,0),QByteArray(3,0)},3));
    CHECK(colors.grain.constScanLine(0)[1]==qGray(112,0,0));
    CHECK(textureBrush(pattern("linen",{word(4)+char(2)+raw},1,1)).grain==b.grain);
    CHECK(textureBrush(pattern("linen",{qCompress(raw).mid(4)},1,2)).grain==b.grain);
    CHECK(textureBrush(pattern("linen",{qCompress(QByteArray::fromHex("106058")).mid(4)},1,3)).grain==b.grain);
    CHECK(textureBrush(pattern("linen",{word(1)+char(30)},1,1)).grain.isNull());
    CHECK(textureBrush(pattern("linen",{"bad"},1,2)).grain.isNull());
    CHECK(textureBrush(block("truncated",true)+pattern("linen",{raw})).grain==b.grain);
}

void malformed() {
    reject({});
    reject(word(5)+word(1));
    reject(word(10)+word(4));
    reject(word(10)+word(1)+"8BIMsamp"+size32(0xffffffff));
    reject(word(6)+word(1)+section("samp",size32(500)));
    const auto list=word(2)+word(1);
    reject(list+word(2)+block(size32(0)+word(23)+size32(0xffffffff)));
    reject(list+legacy(bitmap(1,1,"",2)));
    reject(list+legacy(bitmap(2,2,"abc")));
    reject(list+legacy(bitmap(1,1,word(2)+QByteArray::fromHex("fd00"),1)));
    reject(list+legacy(bitmap(2,2,word(1)+word(3)+QByteArray::fromHex("ff01ff00"),1)));
    reject(list+legacy(bitmap(32000,32000,"")));
    reject(word(1)+word(513));
    const auto one=sample(bitmap(1,1,"X"),"a");
    QString importError;
    const auto many=readAbr(word(6)+word(2)+section("samp",one.repeated(148)),importError);
    CHECK(many && many->presets.size()==148);
    reject(word(6)+word(2)+section("samp",one.repeated(513)));
    const auto file=list+legacy(bitmap(4,1,"abcd"));
    for (int n=0;n<file.size();++n) reject(file.left(n));
}
}
int main(int argc,char **argv) {
    QCoreApplication app(argc,argv);
    try {
        oldFormats();
        largeDiameters();
        sections();
        dynamicPresets();
        texturesAndDual();
        malformed();
        qInfo("ABR 1/2/6/7/9/10 samples, patterns, dynamics, dual tips, size limits and malformed records passed");
        return 0;
    } catch (const std::exception &error) {qCritical("%s",error.what());return 1;}
}
