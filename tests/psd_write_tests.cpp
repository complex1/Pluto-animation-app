#include "psd.h"
#include <QtEndian>
#include <iostream>
#include <limits>
#include <stdexcept>

using namespace cel;
#define CHECK(expr) do { if (!(expr)) throw std::runtime_error("Line "+std::to_string(__LINE__)+" " #expr); } while(false)

namespace {
QByteArray writeFile(const PsdFile &file) {
    QString error="previous error";
    const auto bytes=encodePsd(file,error);
    CHECK(error.isEmpty() && !bytes.isEmpty());
    return bytes;
}

void roundTrip(const PsdFile &file) {
    QString error;
    const auto result=decodePsd(writeFile(file),error);
    CHECK(result && error.isEmpty() && result->layersError.isEmpty());
    CHECK(result->size==file.size && result->composite==file.composite);
    CHECK(result->layers.size()==file.layers.size());
    for (int i=0;i<file.layers.size();++i) {
        const auto &a=file.layers[i],&b=result->layers[i];
        CHECK(a.name==b.name && a.stack==b.stack);
        CHECK(a.offset==b.offset && a.image==b.image);
        CHECK(a.visible==b.visible && a.locked==b.locked && a.alphaLocked==b.alphaLocked);
        CHECK(qAbs(a.opacity-b.opacity)<=.5/255);
    }
}

PsdFile tiny() {
    PsdFile file;
    file.size={2,1};
    file.composite=QImage(file.size,QImage::Format_ARGB32_Premultiplied);
    file.composite.setPixel(0,0,qRgba(85,42,0,85));
    file.composite.setPixel(1,0,0);
    file.layers.append({"Ink",file.composite,{0,0}});
    return file;
}

qsizetype layerBlock(const QByteArray &bytes) {
    CHECK(bytes.size()>=34);
    const auto at=34+qsizetype(qFromBigEndian<quint32>(bytes.constData()+30));
    CHECK(at+10<=bytes.size());
    return at;
}

void raw() {
    const auto file=tiny();
    const auto bytes=writeFile(file);
    CHECK(bytes.startsWith(QByteArray::fromHex("38425053 0001 000000000000 0004 00000001 00000002 0008 0003 00000000")));
    const auto at=layerBlock(bytes);
    CHECK(qFromBigEndian<qint16>(bytes.constData()+at+8)==-1);
    const auto merged=at+4+qFromBigEndian<quint32>(bytes.constData()+at);
    // Raw layer channels are straight RGBA. The preview RGB is over white
    // and its fourth channel holds coverage, even for transparent pixels.
    CHECK(bytes.mid(merged-20,20)==QByteArray::fromHex("0000 ff00 0000 7e00 0000 0000 0000 5500 00000000"));
    CHECK(bytes.mid(merged)==QByteArray::fromHex("0000 ffff d4ff aaff 5500"));
    roundTrip(file);
}

void oddChannels() {
    auto file=tiny();
    file.size={129,1};
    auto &image=file.composite;
    image=QImage(file.size,QImage::Format_ARGB32_Premultiplied);
    for (int x=0;x<129;++x) image.setPixel(x,0,qRgb(x,128-x,17));
    file.layers[0].image=image;
    const auto bytes=writeFile(file);
    const auto record=layerBlock(bytes)+10;
    CHECK(record+42<=bytes.size());
    // The gradients expand as PackBits, so they fall back to raw. Each
    // constant channel fits in two PackBits packets covering 128+1 pixels.
    for (int c=0;c<4;++c) {
        const auto length=qFromBigEndian<quint32>(bytes.constData()+record+20+6*c);
        CHECK(length==(c<2 ? 132u : 8u));
    }
    roundTrip(file);
}

PsdFile nested() {
    PsdFile file;
    file.size={259,5};
    file.composite=QImage(file.size,QImage::Format_ARGB32_Premultiplied);
    file.composite.fill(Qt::transparent);
    // Cross the 128-sample repeat and literal packet boundaries, including
    // a short tail, multiple channels and odd-sized cropped layers.
    for (int x=0;x<259;++x) {
        file.composite.setPixel(x,0,qRgba(x%256,255-x%256,x<128 ? 0 : 9,255));
        file.composite.setPixel(x,1,qRgba(0,85,170,170));
    }
    PsdLayer outer,inner,clip,base,empty;
    outer.name=QString::fromUtf8("絵 🎨");
    outer.stack.group=true;
    outer.stack.blend=Blend::PassThrough;
    inner.name="Hidden";
    inner.stack={1,true,true,false,Blend::Screen};
    inner.visible=false;
    inner.locked=true;
    clip.name="Shade";
    clip.stack={2,false,false,true,Blend::Multiply};
    clip.offset={-2,1};
    clip.opacity=.5;
    clip.alphaLocked=true;
    clip.image=file.composite.copy(0,0,131,3);
    base.name="Fill";
    base.stack.depth=2;
    base.image=file.composite;
    empty.name="Empty";
    empty.stack.depth=1;
    PsdLayer ink{"Ink",file.composite,{}};
    file.layers={outer,inner,clip,base,empty,ink};
    return file;
}

void groupsAndCompression() {
    auto file=nested();
    const auto bytes=writeFile(file);
    const auto at=layerBlock(bytes);
    CHECK(qFromBigEndian<qint16>(bytes.constData()+at+8)==-8);
    CHECK(bytes.count("8BIMlsct")==4);
    CHECK(bytes.contains("8BIMpass") && bytes.contains("8BIMmul "));
    const auto merged=at+4+qFromBigEndian<quint32>(bytes.constData()+at);
    CHECK(bytes.size()>merged+2 && qFromBigEndian<quint16>(bytes.constData()+merged)==1);
    CHECK(bytes.size()-merged<file.composite.sizeInBytes()/2);
    roundTrip(file);
    file.layers[2].name=QString(350,QChar(0x03a9)); // exceeds Pascal fallback
    roundTrip(file);
}

void blends() {
    auto file=tiny();
    CHECK(psdBlendKey(Blend::Multiply)=="mul ");
    CHECK(psdBlendKey(Blend::Add)=="lddg");
    CHECK(psdBlendKey(Blend::ColorBurn)=="idiv");
    CHECK(psdBlendKey(Blend::ColorDodge)=="div ");
    CHECK(psdBlendKey(Blend::Exclusion)=="smud");
    for (int i=0;i<int(Blend::Count);++i) {
        const auto key=psdBlendKey(Blend(i));
        CHECK(key.size()==4 && psdBlendMode(key)==Blend(i));
        if (Blend(i)==Blend::PassThrough) continue;
        file.layers.first().stack.blend=Blend(i);
        roundTrip(file);
    }
    CHECK(psdBlendKey(Blend::Count).isEmpty());
    CHECK(!psdBlendMode("mul") && !psdBlendMode("diss"));
}

void rejects(PsdFile file) {
    QString error;
    CHECK(encodePsd(file,error).isEmpty() && !error.isEmpty());
}

void limits() {
    auto file=tiny();
    file.size.setWidth(MaxDimension+1);
    rejects(file);
    file=tiny();
    file.composite={};
    rejects(file);
    file=tiny();
    file.layers.clear();
    rejects(file);
    file=tiny();
    file.layers.resize(MaxPsdLayers+1);
    rejects(file);
    file=tiny();
    file.layers.first().stack.depth=1;
    rejects(file);
    file=tiny();
    file.layers.first().stack.group=true; // group cannot contain pixel data
    rejects(file);
    file=tiny();
    file.layers.first().opacity=std::numeric_limits<double>::quiet_NaN();
    rejects(file);
    file=tiny();
    file.layers.first().offset.setX(std::numeric_limits<int>::min());
    rejects(file);
    file=tiny();
    file.layers.first().name=QString(4097,'a');
    rejects(file);
    file=tiny();
    PsdLayer layer;
    layer.image=QImage(1024,1024,QImage::Format_ARGB32_Premultiplied);
    // These images share storage. The combined size after decoding exceeds the budget.
    file.layers=QVector<PsdLayer>(MaxPsdPixels/(1024*1024)+1,layer);
    rejects(file);
}
}

int main() {
    try {
        raw();
        oddChannels();
        groupsAndCompression();
        blends();
        limits();
        std::cout<<"PSD writer tests passed\n";
        return 0;
    } catch (const std::exception &e) {
        std::cerr<<e.what()<<'\n';
        return 1;
    }
}
