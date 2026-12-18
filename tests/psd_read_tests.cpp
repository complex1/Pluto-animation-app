#include "psd.h"
#include <QtEndian>
#include <iostream>
#include <stdexcept>

using namespace cel;
#define CHECK(expr) do { if (!(expr)) throw std::runtime_error("Line "+std::to_string(__LINE__)+" " #expr); } while(false)

namespace {
// Hand-built 2x2 documents, independent of the Cel Studio writer.
QByteArray word(quint16 n) {
    n=qToBigEndian(n);
    return {reinterpret_cast<const char *>(&n),2};
}
QByteArray number(quint32 n) {
    n=qToBigEndian(n);
    return {reinterpret_cast<const char *>(&n),4};
}
QByteArray block(QByteArray bytes) { return number(bytes.size())+bytes; }
QByteArray hex(const char *text) { return QByteArray::fromHex(text); }
QByteArray tag(QByteArray key,QByteArray data) { return "8BIM"+key+block(data); }
QByteArray resource(int id,QByteArray bytes) {
    return "8BIM"+word(id)+word(0)+block(bytes)+QByteArray(bytes.size()%2,'\0');
}
QByteArray doc(QByteArray merged,QByteArray layers={},int channels=3,QByteArray resources={}) {
    return "8BPS"+word(1)+QByteArray(6,'\0')+word(channels)+number(2)+number(2)+word(8)+word(3)+
           number(0)+block(resources)+block(layers.isEmpty() ? QByteArray{} : block(layers)+number(0))+merged;
}
QByteArray rect(int top,int left,int bottom,int right) {
    return number(top)+number(left)+number(bottom)+number(right);
}
QByteArray divider(int type) {
    const auto tags=tag("lsct",number(type)+"8BIMpass");
    return rect(0,0,0,0)+word(0)+"8BIMnorm"+hex("ff001800")+block(number(0)+number(0)+hex("03466f6c")+tags);
}
QByteArray art(QByteArray tags={},QByteArray mask={},QByteArray bounds=rect(0,0,2,2)) {
    const auto extra=block(mask)+number(0)+hex("01410000")+tags;
    return bounds+word(mask.isEmpty()?4:5)+word(-1)+number(6)+word(2)+number(6)+word(0)+number(6)+
           word(1)+number(6)+(mask.isEmpty()?QByteArray{}:word(-2)+number(4))+
           "8BIMmul "+hex("7f010b00")+block(extra);
}
const auto color=hex("0000ff80ff00 000001020304 0000ff000102 0000ff000304");
const auto rgb=hex("806060ff 010200ff 001234ff");
const auto raw=word(0)+rgb;

PsdFile accepted(const QByteArray &data) {
    QString error="previous failure";
    auto result=decodePsd(data,error);
    if (!result) throw std::runtime_error(error.toStdString());
    CHECK(error.isEmpty() && result->size==QSize(2,2));
    return *result;
}
void rejected(const QByteArray &data) {
    QString error;
    CHECK(!decodePsd(data,error));
    CHECK(!error.isEmpty());
}

void compression() {
    // Runs, literals, a no-op, and a wraparound prediction delta.
    const auto rle=word(1)+hex("0003 0003 0003 0004 0003 0003")+
                   hex("018060 0160ff 010102 800100ff 010012 0134ff");
    const auto predicted=hex("80e0609f 010100ff 001234cb");
    const auto zip=word(2)+qCompress(rgb).mid(4);
    const auto delta=word(3)+qCompress(predicted).mid(4);
    for (const auto &plane:{raw,rle,zip,delta}) {
        const auto file=accepted(doc(plane));
        CHECK(file.layers.isEmpty() && !file.layersError.isEmpty());
        CHECK(file.composite.format()==QImage::Format_ARGB32_Premultiplied);
        CHECK(file.composite.pixel(0,0)==qRgb(128,1,0));
        CHECK(file.composite.pixel(1,0)==qRgb(96,2,18));
        CHECK(file.composite.pixel(0,1)==qRgb(96,0,52));
        CHECK(file.composite.pixel(1,1)==qRgb(255,255,255));
    }
    const auto run=word(1)+word(2).repeated(6)+hex("ff80 ff01 ff02 ff03 ff04 ff05");
    CHECK(accepted(doc(run)).composite.pixel(1,1)==qRgb(1,3,5));

    // Layer channels have independent compression headers and byte lengths.
    const auto red=hex("ff000102");
    for (const auto &plane:{word(1)+hex("0003 0003 01ff00 010102"),
                           word(2)+qCompress(red).mid(4),word(3)+qCompress(hex("ff010101")).mid(4)}) {
        auto record=art();
        record.replace(32,4,number(plane.size())); // red channel length
        auto data=color;
        data.replace(12,6,plane);
        const auto file=accepted(doc({},word(1)+record+data));
        CHECK(file.layers.first().image.pixel(0,0)==qRgb(255,255,1));
        CHECK(file.layers.first().image.pixel(0,1)==qRgb(1,3,3));
    }
    auto overflow=run;
    overflow[14]=char(254);
    rejected(doc(overflow));
    rejected(doc(rle.chopped(1)));
    rejected(doc(zip.chopped(1)));
    rejected(doc(word(2)+qCompress(rgb+"x").mid(4)));
    rejected(doc(word(9)+rgb));
}

void nested() {
    const auto tags=tag("luni",number(3)+hex("9f8d d83c df31"))+tag("lspf",number(0x80000000));
    const auto layers=word(-5)+divider(3)+divider(3)+art(tags)+divider(1)+divider(2)+color;
    const auto white=word(0)+hex("ff7fff7f 7fff7f7f 7f7fff7f 80808080");
    const auto file=accepted(doc(white,layers,4));
    CHECK(file.layersError.isEmpty() && file.layers.size()==3);
    CHECK(file.warnings.isEmpty());
    CHECK(file.layers[0].stack.collapsed && file.layers[0].stack.blend==Blend::PassThrough);
    CHECK(file.layers[1].stack.depth==1 && file.layers[1].stack.group && !file.layers[1].stack.collapsed);
    const auto &layer=file.layers[2];
    CHECK(layer.name==QString::fromUtf8("龍🌱"));
    CHECK(layer.stack.depth==2 && layer.stack.clipped && layer.stack.blend==Blend::Multiply);
    CHECK(layer.locked && layer.alphaLocked && !layer.visible && layer.opacity==127./255);
    CHECK(layer.image.pixel(0,0)==qRgb(255,255,1));
    CHECK(layer.image.pixel(1,0)==qRgba(0,0,1,128));
    CHECK(layer.image.pixel(1,1)==0);
    CHECK(file.composite.pixel(0,0)==qRgba(128,0,0,128));
    CHECK(file.composite.pixel(1,0)==qRgba(0,128,0,128));
    // A positive layer count makes the fourth merged plane an extra channel.
    const auto spot=accepted(doc(white,word(1)+art()+color,4));
    CHECK(!spot.warnings.isEmpty() && spot.composite.pixel(0,0)==qRgb(255,127,127));
}

void masksAndWarnings() {
    const auto tags=tag("TySh",{})+tag("vmsk",{})+tag("lrFX",{})+tag("SoLd",{});
    const auto mask=rect(1,0,3,1)+hex("00000000");
    const auto layers=word(1)+art(tags,mask,rect(1,-1,3,1))+color+hex("000080ff");
    const auto file=accepted(doc(raw,layers,3,resource(1039,"icc")));
    CHECK(file.layers.size()==1 && file.layersError.isEmpty());
    const auto &layer=file.layers.first();
    CHECK(layer.offset==QPoint(-1,1) && layer.name=="A");
    CHECK(layer.image.pixel(0,0)==0 && qAlpha(layer.image.pixel(1,0))==64);
    const auto report=file.warnings.join(" ");
    for (const auto *term:{"outside","ICC","Text","Vector","effects","Smart","transparency"})
        CHECK(report.contains(term));

    const auto disabled=word(1)+art({},rect(0,0,2,1)+hex("00020000"))+color+hex("00000000");
    CHECK(accepted(doc(raw,disabled)).layers.first().image.pixel(0,0)==qRgb(255,255,1));
    const auto adjusted=accepted(doc(raw,word(1)+art(tag("levl",{}))+color));
    CHECK(adjusted.layers.first().image.isNull() && !adjusted.warnings.isEmpty());
}

void failures() {
    const auto valid=doc(raw);
    for (int i=0;i<valid.size();++i) rejected(valid.first(i));
    rejected(QByteArray(valid).replace(0,4,"xxxx"));
    rejected(QByteArray(valid).replace(4,2,word(2)));
    rejected(QByteArray(valid).replace(14,4,number(MaxDimension+1)));
    rejected(QByteArray(valid).replace(22,2,word(16)));
    rejected(QByteArray(valid).replace(24,2,word(4)));
    rejected(QByteArray(valid).replace(26,4,number(0xffffffff)));
    const auto good=word(1)+art()+color;
    const auto noPreview=accepted(doc(raw,good,3,resource(1057,number(1)+char(0))));
    CHECK(noPreview.composite.isNull() && noPreview.layers.size()==1 && !noPreview.warnings.isEmpty());
    CHECK(accepted(doc({},good)).layers.size()==1);

    for (const auto &bad:{word(-32768),word(1)+divider(3),word(1)+divider(2),
                         word(1)+art(tag("lyid",{}).repeated(4097))+color,
                         word(1)+art({}, {},rect(0,0,30000,30000)),
                         word(1)+art(tag("luni",number(0xffffffff)))+color,
                         word(1)+art()+color.chopped(1),word(2)+art()+art()+color}) {
        const auto fallback=accepted(doc(raw,bad));
        CHECK(!fallback.layersError.isEmpty() && fallback.layers.isEmpty() && !fallback.composite.isNull());
        rejected(doc({},bad));
    }
}
} // namespace

int main() {
    try {
        compression();
        nested();
        masksAndWarnings();
        failures();
        std::cout<<"PSD channels, groups, locks, offsets, masks, warnings and fallback passed\n";
    } catch (const std::exception &e) {
        std::cerr<<e.what()<<'\n';
        return 1;
    }
}
