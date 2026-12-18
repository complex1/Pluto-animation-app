// Assemble the transparent Pluto mark into platform application icons.
// Build with QtGui, run with assets/brand and a scratch Pluto.iconset folder.
// On macOS run iconutil -c icns Pluto.iconset -o assets/brand/Pluto.icns.
#include <QBuffer>
#include <QDataStream>
#include <QDir>
#include <QFile>
#include <QPainter>
#include <QPainterPath>
#include <iostream>

namespace {
QImage tile(const QImage &mark) {
    QImage image(2048,2048,QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    QPainter p(&image);
    p.setRenderHint(QPainter::Antialiasing);
    p.setRenderHint(QPainter::SmoothPixmapTransform);
    p.scale(2,2);
    QPainterPath plate;
    plate.moveTo(512,100);
    for (int i=0;i<4;++i) {
        QTransform t;
        t.translate(512,512).rotate(90*i);
        plate.lineTo(t.map(QPointF(149,-412)));
        plate.cubicTo(t.map(QPointF(246,-412)),t.map(QPointF(300,-409)),t.map(QPointF(351,-358)));
        plate.cubicTo(t.map(QPointF(406,-303)),t.map(QPointF(412,-252)),t.map(QPointF(412,-149)));
        plate.lineTo(t.map(QPointF(412,0)));
    }
    plate.closeSubpath();
    QLinearGradient base(370,100,637,924);
    base.setColorAt(0,QColor("#302D52"));
    base.setColorAt(.42,QColor("#1A1937"));
    base.setColorAt(1,QColor("#110F23"));
    p.fillPath(plate,base);
    QRadialGradient sheen(233,790,580);
    sheen.setColorAt(0,QColor(93,47,209,60));
    sheen.setColorAt(1,QColor(93,47,209,0));
    p.fillPath(plate,sheen);
    QLinearGradient rim(512,100,512,924);
    rim.setColorAt(0,QColor(242,238,255,99));
    rim.setColorAt(.35,QColor(230,224,255,18));
    rim.setColorAt(1,QColor(233,227,255,36));
    p.strokePath(plate,QPen(QBrush(rim),3));
    p.drawImage(QRectF(133,121,760,760),mark);
    p.end();
    return image;
}

bool windowsIcon(const QDir &assets,const QImage &image) {
    const QList<int> sizes{16,20,24,32,40,48,64,128,256};
    QFile output(assets.filePath("Pluto.ico"));
    if (!output.open(QIODevice::WriteOnly)) return false;
    QDataStream data(&output);
    data.setByteOrder(QDataStream::LittleEndian);
    data << quint16(0) << quint16(1) << quint16(sizes.size());
    quint32 offset=6+16*sizes.size();
    QByteArray payload;
    for (int size:sizes) {
        QBuffer buffer;
        buffer.open(QIODevice::WriteOnly);
        if (!image.scaled(size,size,Qt::IgnoreAspectRatio,Qt::SmoothTransformation).save(&buffer,"PNG")) return false;
        data << quint8(size) << quint8(size) << quint16(0) << quint16(1) << quint16(32)
             << quint32(buffer.size()) << offset;
        offset+=buffer.size();
        payload.append(buffer.data());
    }
    return data.status()==QDataStream::Ok && output.write(payload)==payload.size();
}
}

int main(int argc,char **argv) {
    if (argc!=3) {std::cerr<<"Pass the brand assets and a scratch .iconset path.\n";return 1;}
    const QDir assets(QString::fromLocal8Bit(argv[1])),icons(QString::fromLocal8Bit(argv[2]));
    const QImage mark(assets.filePath("pluto-mark.png"));
    if (mark.isNull() || !mark.hasAlphaChannel() || !icons.mkpath(".")) return 1;
    const auto icon=tile(mark);
    for (int side:{16,32,128,256,512}) for (int scale:{1,2}) {
        const auto name=QString("icon_%1x%1%2.png").arg(side).arg(scale==1?"":"@2x");
        const auto img=icon.scaled(side*scale,side*scale,Qt::IgnoreAspectRatio,Qt::SmoothTransformation);
        if (!img.save(icons.filePath(name))) return 1;
        if (side*scale==1024 && !img.save(assets.filePath("pluto-icon.png"))) return 1;
    }
    return windowsIcon(assets,icon)?0:1;
}
