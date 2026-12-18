#include "image_sequence.h"
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QtEndian>
#include <cstring>
#include <iostream>
#include <stdexcept>

using namespace cel;
#define CHECK(expr) do { if (!(expr)) throw std::runtime_error("Line "+std::to_string(__LINE__)+" " #expr); } while (false)
namespace {
ImageOptions settings(const Document &doc,const QDir &root,QString prefix) {
    ImageOptions opt;
    opt.prefix=prefix;
    opt.directory=root.path();
    opt.size=doc.size;
    opt.last=doc.length;
    return opt;
}
Drawing drawing(Document &doc,int begin,int end,QColor color) {
    auto cel=doc.blankDrawing(begin,end);
    QImage image(doc.size,QImage::Format_ARGB32_Premultiplied);
    image.fill(color);
    cel.artwork.first().pixels.importImage(image);
    return cel;
}
void exportFiles(const Document &doc,const ImageOptions &opt) {
    const auto plan=imagePlan(doc,opt);
    CHECK(plan.error.isEmpty() && plan.count>0);
    int next=0;
    const auto result=writeImageSequence(doc,opt,[&](int n){
        CHECK(!QDir(opt.directory).exists(opt.prefix) && n==next++);
        return true;
    });
    if (result.status!=SequenceStatus::Completed) throw std::runtime_error(result.message.toStdString());
    CHECK(next==plan.count+1);
    const QDir dir(result.message);
    CHECK(dir.entryList(QDir::Files).size()==plan.count);
    CHECK(dir.exists(plan.firstName) && dir.exists(plan.lastName));
}

// Reopen the two uncompressed formats without optional Qt image plugins.
QImage readPixels(const QString &path,ImageFormat format) {
    if (format!=ImageFormat::Tiff && format!=ImageFormat::Tga) return QImage(path);
    QFile file(path);
    CHECK(file.open(QIODevice::ReadOnly));
    auto bytes=file.readAll();
    auto word=[&](int i){CHECK(i>=0 && i+2<=bytes.size());return qFromLittleEndian<quint16>(bytes.constData()+i);};
    auto number=[&](int i){CHECK(i>=0 && i+4<=bytes.size());return int(qFromLittleEndian<quint32>(bytes.constData()+i));};
    auto pixels=[&](int offset,int w,int h) {
        QImage decoded(w,h,QImage::Format_RGBA8888);
        CHECK(!decoded.isNull() && offset>=0 && offset+decoded.sizeInBytes()<=bytes.size());
        std::memcpy(decoded.bits(),bytes.constData()+offset,decoded.sizeInBytes());
        return decoded;
    };
    if (format==ImageFormat::Tga) {
        CHECK(bytes.size()>=18 && bytes[2]==2 && bytes[16]==32 && bytes[17]==0x28);
        const int w=word(12),h=word(14);
        CHECK(bytes.size()>=18+w*h*4 && bytes.endsWith(QByteArray("TRUEVISION-XFILE.\0",18)));
        return pixels(18,w,h).rgbSwapped();
    }
    CHECK(bytes.startsWith("II") && word(2)==42);
    const int entries=number(4);
    QMap<int,int> tags;
    for (int k=0;k<word(entries);++k) {
        const auto pos=entries+2+12*k;
        tags.insert(word(pos),number(pos+8));
    }
    CHECK(tags[259]==1 && tags[262]==2 && tags[277]==4 && tags[284]==1 && tags[338]==2);
    for (int c=0;c<4;++c) CHECK(word(tags[258]+2*c)==8);
    CHECK(tags[278]==tags[257] && tags[279]==tags[256]*tags[257]*4);
    return pixels(tags[273],tags[256],tags[257]);
}

void formats(QDir root) {
    auto doc=Document::create(false,{41,35},24,"Formats",1);
    doc.background=Qt::yellow;
    QImage image(doc.size,QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    {QPainter p(&image);p.fillRect(0,0,16,16,QColor(11,180,145,129));p.fillRect(0,18,41,17,Qt::red);}
    doc.layers.first().drawings.first().artwork.first().pixels.importImage(image);
    for (auto format:{ImageFormat::Png,ImageFormat::Jpeg,ImageFormat::Tiff,ImageFormat::Bmp,ImageFormat::Tga}) {
        const auto extension=imageExtension(format);
        auto opt=settings(doc,root,extension);
        opt.format=format;
        opt.matte=QColor(25,52,101);
        opt.omitBackground=true;
        opt.quality=98;
        const auto plan=imagePlan(doc,opt);
        CHECK(plan.firstName==extension+"-0001."+extension);
        const auto preview=sequencePreview(doc,opt,0,doc.size);
        exportFiles(doc,opt);
        const auto actual=readPixels(root.filePath(extension+"/"+plan.firstName),format);
        CHECK(actual.size()==image.size());
        if (format==ImageFormat::Jpeg || format==ImageFormat::Bmp) {
            CHECK(!actual.hasAlphaChannel() && preview.pixelColor(35,5)==opt.matte);
            for (QPoint pt:{QPoint(8,8),QPoint(35,5),QPoint(24,27)}) {
                const auto a=actual.pixelColor(pt),b=preview.pixelColor(pt);
                const int delta=std::max({std::abs(a.red()-b.red()),std::abs(a.green()-b.green()),std::abs(a.blue()-b.blue())});
                CHECK(delta<=(format==ImageFormat::Jpeg ? 5 : 0));
            }
        } else {
            CHECK(preview.pixelColor(35,5).alpha()==0 && preview.pixelColor(8,8).alpha()==129);
            const auto decoded=actual.convertToFormat(QImage::Format_ARGB32_Premultiplied);
            for (int y=0;y<image.height();++y)
                for (int x=0;x<image.width();++x) CHECK(decoded.pixel(x,y)==image.pixel(x,y));
        }
    }
    CHECK(doc.background==Qt::yellow);
}

void sampling(QDir root) {
    auto doc=Document::create(false,{32,18},24,"Timeline",3);
    doc.background=Qt::red;
    CHECK(doc.addScene("Second"));
    doc.length=7;
    doc.background=Qt::blue;
    auto opt=settings(doc,root,"跨景");
    opt.allScenes=true;
    opt.first=2;
    opt.last=10;
    opt.step=2;
    opt.padding=1;
    auto plan=imagePlan(doc,opt);
    CHECK(plan.count==5 && plan.firstName=="跨景-02.png" && plan.lastName=="跨景-10.png");
    CHECK(sequencePreview(doc,opt,0,doc.size).pixelColor(0,0)==Qt::red);
    CHECK(sequencePreview(doc,opt,1,doc.size).pixelColor(0,0)==Qt::blue);
    CHECK(sequencePreview(doc,opt,4,{8,8}).size()==QSize(8,8));
    CHECK(sequencePreview(doc,opt,5,doc.size).isNull() && sequencePreview(doc,opt,-1,doc.size).isNull());
    opt.start=0;
    opt.padding=3;
    plan=imagePlan(doc,opt);
    CHECK(plan.firstName=="跨景-000.png" && plan.lastName=="跨景-004.png");
    exportFiles(doc,opt);
    CHECK(QImage(root.filePath("跨景/跨景-001.png")).pixelColor(3,3)==Qt::blue);
    CHECK(doc.activeScene==1 && doc.background==Qt::blue);
    auto longDoc=Document::create(false,{1,1},24,"Many",MaxFrames);
    for (int i=1;i<MaxScenes;++i) CHECK(longDoc.addScene("Long",true));
    opt=settings(longDoc,root,"many");
    opt.allScenes=true;
    opt.last=MaxScenes*MaxFrames;
    opt.start=2147483647;
    plan=imagePlan(longDoc,opt);
    CHECK(plan.count==3200000 && plan.lastName=="many-2150683646.png");
}

void drawings(QDir root) {
    auto doc=Document::create(false,{32,26},24,"Holds",10);
    doc.background=Qt::green;
    Layer top{doc.nextId++,"Ink/A",true,false,{drawing(doc,0,10,Qt::red)}};
    Layer bottom{doc.nextId++,"Ink:A",true,false,{drawing(doc,0,10,Qt::blue)}};
    Layer hidden{doc.nextId++,"Hidden",false,false,{drawing(doc,0,10,Qt::black)}};
    doc.layers={top,bottom,hidden};
    auto opt=settings(doc,root,"poses");
    opt.drawingsOnly=true;
    opt.step=9;
    auto plan=imagePlan(doc,opt);
    CHECK(plan.count==2);
    CHECK(plan.firstName=="poses-0001-L01-Ink_A.png" && plan.lastName=="poses-0001-L02-Ink_A.png");
    exportFiles(doc,opt);
    CHECK(QImage(root.filePath("poses/"+plan.firstName)).pixelColor(1,1)==Qt::red);
    CHECK(QImage(root.filePath("poses/"+plan.lastName)).pixelColor(1,1)==Qt::blue);

    Layer group{doc.nextId++,"Repeat",true,false,{}};
    group.stack.group=true;
    group.playback=GroupPlayback{1,4,0,Playback::PingPong};
    top.stack.depth=1;
    top.drawings={drawing(doc,0,2,Qt::red),drawing(doc,2,3,Qt::blue),drawing(doc,3,4,Qt::transparent)};
    doc.layers={group,top};
    opt.first=5;
    opt.prefix="trim";
    plan=imagePlan(doc,opt);
    CHECK(plan.count==3 && plan.firstName.startsWith("trim-0005") && plan.lastName.startsWith("trim-0008"));
    CHECK(sequencePreview(doc,opt,0,doc.size).pixelColor(4,4)==Qt::blue);
    CHECK(sequencePreview(doc,opt,1,doc.size).pixelColor(4,4)==Qt::red);
    CHECK(!sequencePreview(doc,opt,2,doc.size).pixelColor(4,4).alpha());
    exportFiles(doc,opt);
    doc.layers.first().visible=false;
    CHECK(imagePlan(doc,opt).count==0 && !imagePlan(doc,opt).error.isEmpty());
}

void guards(QDir root) {
    auto doc=Document::create(false,{2,1},24,"Nearest",3);
    QImage image(2,1,QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::red);
    image.setPixelColor(1,0,Qt::blue);
    doc.layers.first().drawings.first().artwork.first().pixels.importImage(image);
    auto opt=settings(doc,root,"near");
    opt.size={8,4};
    const auto smooth=sequencePreview(doc,opt,0,opt.size);
    opt.nearest=true;
    const auto sharp=sequencePreview(doc,opt,0,opt.size);
    CHECK(sharp!=smooth && sharp.pixelColor(3,2)==Qt::red && sharp.pixelColor(4,2)==Qt::blue);
    auto entries=[&]{return root.entryList(QDir::AllEntries|QDir::Hidden|QDir::NoDotAndDotDot);};
    const auto before=entries();
    for (int n:{0,1,3}) {
        const auto result=writeImageSequence(doc,opt,[&](int count){return count<n;});
        CHECK(result.status==SequenceStatus::Cancelled && entries()==before);
    }
    for (auto prefix:{"","../file","con","LPT3.foo","abc\\123","tail."," name","a\nb"}) {
        auto bad=opt;
        bad.prefix=prefix;
        CHECK(!imagePlan(doc,bad).error.isEmpty());
    }
    for (auto member:{&ImageOptions::padding,&ImageOptions::step}) {
        auto bad=opt;
        bad.*member=0;
        CHECK(writeImageSequence(doc,bad).status==SequenceStatus::Failed);
    }
    auto bad=opt;
    bad.format=ImageFormat::Bmp;
    bad.matte=Qt::transparent;
    CHECK(!imagePlan(doc,bad).error.isEmpty());
    bad.format=ImageFormat::Png;
    bad.last=4;
    CHECK(!imagePlan(doc,bad).error.isEmpty());
    CHECK(writeImageSequence(doc,opt,[&](int n){if (n==2) CHECK(root.mkdir(opt.prefix));return true;}).status==SequenceStatus::Failed);
    CHECK(QDir(root.filePath(opt.prefix)).isEmpty() && entries().size()==before.size()+1);
    CHECK(writeImageSequence(doc,opt).status==SequenceStatus::Failed);
}
}

int main(int argc,char **argv) {
    QCoreApplication app(argc,argv);
    try {
        QTemporaryDir folder;
        CHECK(folder.isValid());
        QDir root(folder.path());
        formats(root);
        sampling(root);
        drawings(root);
        guards(root);
        std::cout<<"Image sequences passed for five formats, matte, alpha, scenes, drawings, numbering, scaling and cancellation\n";
    } catch (const std::exception &e) {std::cerr<<e.what()<<'\n';return 1;}
}
