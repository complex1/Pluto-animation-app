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
        malformed();
        qInfo("ABR 1/2/6/7/9/10 samples, PackBits, descriptors, computed tips, size limits and malformed records passed");
        return 0;
    } catch (const std::exception &error) {qCritical("%s",error.what());return 1;}
}
