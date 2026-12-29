#include "media_image.h"
#include <QImageReader>
#include <QFileInfo>
#include <QFile>
#include <QScopeGuard>
#include <QUrl>
#ifdef __APPLE__
#include <ImageIO/ImageIO.h>
#include <CoreGraphics/CoreGraphics.h>
#endif
namespace cel {
QVector<ImportedImage> mediaImage(const QString &path,QString &error,bool animation) {
    error.clear();
    QVector<ImportedImage> frames;
    const auto ext=QFileInfo(path).suffix().toLower();
    // The sequence importer promises that a PNG sequence contains actual
    // PNG files. Platform readers otherwise accept a mislabeled BMP.
    if (ext=="png") {
        QFile source(path);
        if (!source.open(QIODevice::ReadOnly) ||
            source.read(8)!=QByteArray::fromHex("89504e470d0a1a0a")) {
            error="Missing or invalid PNG header.";
            return {};
        }
    }
    animation=animation && (ext=="gif" || ext=="webp");
    auto fits=[&](QSize size,int count) {
        if (count<1 || count>MaxVideoFrames || size.isEmpty() || size.width()>16384 || size.height()>16384 ||
            qint64(size.width())*size.height()*count>64ll*1024*1024) {
            error="The image or animation exceeds the 64 megapixel import budget.";
            return false;
        }
        return true;
    };
    QImageReader reader(path);
    reader.setAutoTransform(true);
    if (reader.canRead()) {
        const int count=animation?qMax(1,reader.imageCount()):1;
        if (!fits(reader.size(),count)) return {};
        for (int i=0;i<count;++i) {
            auto image=reader.read();
            if (image.isNull() || (i && image.size()!=frames.first().image.size())) {
                error="Could not decode the image. "+reader.errorString();
                return {};
            }
            image.setDevicePixelRatio(1);
            frames.append({image,reader.nextImageDelay()});
        }
        return frames;
    }
#ifdef __APPLE__
    // Qt's minimal macOS distribution omits HEIF, TIFF and WebP plugins.
    const auto url=QUrl::fromLocalFile(path).toCFURL();
    const auto source=CGImageSourceCreateWithURL(url,nullptr);
    CFRelease(url);
    if (source) {
        auto release=qScopeGuard([&]{CFRelease(source);});
        const int count=animation?int(CGImageSourceGetCount(source)):1;
        for (int i=0;i<count;++i) {
            auto props=CGImageSourceCopyPropertiesAtIndex(source,i,nullptr);
            if (!props) {error="No image metadata.";return {};}
            auto releaseProps=qScopeGuard([&]{CFRelease(props);});
            auto number=[](CFDictionaryRef dict,CFStringRef key) {
                double n=0;
                auto obj=dict?CFDictionaryGetValue(dict,key):nullptr;
                if (obj && CFGetTypeID(obj)==CFNumberGetTypeID()) CFNumberGetValue((CFNumberRef)obj,kCFNumberDoubleType,&n);
                return qBound(0.,n,1e6);
            };
            const QSize size(int(number(props,kCGImagePropertyPixelWidth)),int(number(props,kCGImagePropertyPixelHeight)));
            if (!fits(size,count)) return {};
            auto web=(CFDictionaryRef)CFDictionaryGetValue(props,kCGImagePropertyWebPDictionary);
            double seconds=number(web,kCGImagePropertyWebPUnclampedDelayTime);
            if (!seconds) seconds=number(web,kCGImagePropertyWebPDelayTime);
            const void *keys[]={kCGImageSourceCreateThumbnailFromImageAlways,kCGImageSourceCreateThumbnailWithTransform};
            const void *values[]={kCFBooleanTrue,kCFBooleanTrue};
            auto options=CFDictionaryCreate(nullptr,keys,values,2,&kCFTypeDictionaryKeyCallBacks,&kCFTypeDictionaryValueCallBacks);
            auto cg=CGImageSourceCreateThumbnailAtIndex(source,i,options);
            CFRelease(options);
            if (!cg) {error="Could not decode the image.";return {};}
            auto releaseImage=qScopeGuard([&]{CGImageRelease(cg);});
            QSize decoded(int(CGImageGetWidth(cg)),int(CGImageGetHeight(cg)));
            if (!fits(decoded,count) || (i && frames.first().image.size()!=decoded)) {
                error="Invalid animation dimensions.";return {};
            }
            QImage image(decoded,QImage::Format_RGBA8888_Premultiplied);
            image.fill(Qt::transparent);
            auto space=CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
            auto context=CGBitmapContextCreate(image.bits(),decoded.width(),decoded.height(),8,image.bytesPerLine(),space,kCGImageAlphaPremultipliedLast);
            CGColorSpaceRelease(space);
            if (!context) {error="Not enough memory to import this image.";return {};}
            CGContextDrawImage(context,CGRectMake(0,0,decoded.width(),decoded.height()),cg);
            CGContextRelease(context);
            frames.append({image,qRound(seconds*1000)});
        }
        if (!frames.isEmpty()) return frames;
    }
#endif
    error="Unsupported or unreadable image. "+reader.errorString();
    return {};
}
} // namespace cel
