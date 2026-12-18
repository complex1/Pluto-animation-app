// QT_QPA_PLATFORM=offscreen build/dynamics_study path/to/new-directory
#include "store.h"
#include <QDir>
#include <QFile>
#include <QFont>
#include <QGuiApplication>
#include <QJsonDocument>
#include <QPainter>
#include <QPainterPath>
#include <QRandomGenerator>
#include <algorithm>
#include <array>
#include <cmath>
#include <iostream>
#include <numbers>
#include <stdexcept>

using namespace cel;
namespace {
const QSize page{1280,720};
struct Example { int index, width; QColor ink; QString hint; };
const std::array<Example,3> examples{{
    {11,48,QColor("#df5140"),"Vary the spread and stamp count."},
    {12,46,QColor("#08756d"),"Turn the tip or change its shape."},
    {13,82,QColor("#5643ba"),"Lower the flow to build color slowly."}
}};
void check(bool ok,const QString &message) {
    if (!ok) throw std::runtime_error(message.toStdString());
}

QImage stationery() {
    QImage sheet(page,QImage::Format_ARGB32_Premultiplied);
    sheet.fill(QColor("#fbf7ed"));
    QPainter p(&sheet);
    p.setRenderHints(QPainter::Antialiasing|QPainter::TextAntialiasing);
    const QColor dark("#182f34"),muted("#536869"),rule("#c7c8bc");
    auto label=[&](int x,int y,QString value,int size,QColor color,bool title=false,double tracking=0.) {
        QFont font(title ? "Georgia" : "Avenir Next");
        font.setPixelSize(size);
        font.setWeight(title || size==19 ? QFont::Normal : QFont::DemiBold);
        font.setLetterSpacing(QFont::AbsoluteSpacing,tracking);
        p.setFont(font);
        p.setPen(color);
        p.drawText(x,y,value);
    };
    label(57,79,"Shaping ink",63,dark,true);
    label(858,67,"BRUSH DYNAMICS",16,muted,false,2.8);
    p.setPen(QPen(rule,1));
    for (int y:{112,439}) p.drawLine(60,y,1220,y);
    for (int x:{440,840}) p.drawLine(x,143,x,407);
    int x=60;
    for (const auto &e:examples) {
        label(x,163,QString("0%1").arg(e.index-10),19,e.ink,false,1.);
        label(x+40,164,defaultBrush(e.index).name,28,dark);
        label(x,407,e.hint,19,muted);
        x+=400;
    }
    label(58,493,"Try it here",36,dark,true);
    label(275,491,"Draw a loop with each brush. Start lightly and press harder as you turn.",19,muted);
    p.setPen(QPen(QColor("#c9cdc6"),2.1,Qt::SolidLine,Qt::RoundCap));
    for (int y=526;y<690;y+=23)
        for (int x=65;x<1220;x+=23) p.drawPoint(x,y);
    p.end();
    QRandomGenerator fibers(1729);
    for (int y=0;y<sheet.height();++y) {
        auto *row=reinterpret_cast<QRgb *>(sheet.scanLine(y));
        for (int x=0;x<sheet.width();++x) {
            const int grain=fibers.bounded(5)-fibers.bounded(5);
            row[x]=qRgb(qRed(row[x])+grain,qGreen(row[x])+grain,qBlue(row[x])+grain);
        }
    }
    return sheet;
}

// Repeat the same pen motion on all three samples. Verify the embedded
// settings and seed produce the same marks after trace serialization.
void stroke(Surface &surface,const Example &e,const QPainterPath &path,bool miniature=false) {
    Stroke pen;
    pen.device="pen";
    pen.color=pen.secondary=e.ink;
    pen.width=miniature ? e.width*.46 : e.width;
    pen.brush=defaultBrush(e.index);
    pen.variant=miniature ? 8 : 24;
    const int count=std::max(10,qRound(path.length()/2));
    for (int i=0;i<=count;++i) {
        const double t=double(i)/count;
        const double wave=std::sin(t*std::numbers::pi);
        const double pressure=miniature ? .92 : .06+.94*std::pow(wave,.82);
        pen.points.append({quint64(i*4),path.pointAtPercent(t),pressure,9*wave,0,{}});
    }
    const auto restored=Stroke::parse(QJsonDocument::fromJson(QJsonDocument(pen.toJson()).toJson()).object());
    check(restored && restored->brush==pen.brush,"Trace round trip failed");
    Surface replay=surface;
    replay.replay(*restored);
    check(replay.tiles!=surface.tiles,"The example stroke did not deposit paint.");
    surface.replay(pen);
    check(surface.tiles==replay.tiles,"The example stroke changed on replay.");
}

Document study() {
    auto doc=Document::create(false,page,12,"Shaping ink",1);
    auto &top=doc.layers.first();
    top.name="Practice · Draw here";
    top.drawings.first().artwork.first().name="Practice";
    int i=0;
    for (const auto &e:examples) {
        auto marks=doc.blankDrawing(0,1);
        auto &surface=marks.artwork.first().pixels;
        const double x=60+i*400;
        QPainterPath path({x+34,324});
        path.cubicTo(x+192,321,x+309,205,x+200,211);
        path.cubicTo(x+83,218,x+92,341,x+199,334);
        path.cubicTo(x+261,329,x+289,267,x+326,225);
        stroke(surface,e,path);
        const double start=1098+48*i;
        QPainterPath swatch({start,42});
        swatch.lineTo(start-15.,78.);
        stroke(surface,e,swatch,true);
        doc.layers.append(Layer{doc.nextId++,defaultBrush(e.index).name,true,true,{marks}});
        ++i;
    }
    auto paper=doc.blankDrawing(0,1);
    paper.artwork.first().pixels.importImage(stationery());
    doc.layers.append(Layer{doc.nextId++,"Paper and labels",true,true,{paper}});
    check(doc.valid(),"Invalid dynamics study");
    return doc;
}

void exportBrush(const QDir &dir,const Example &e) {
    const auto brush=defaultBrush(e.index);
    const QJsonObject value{{"format","celstudio-brush"},{"version",1},
        {"width",e.width},{"strength",100},{"brush",encodeBrush(brush)}};
    const auto data=QJsonDocument(value).toJson(QJsonDocument::Compact);
    QFile file(dir.filePath(brush.name+".celbrush"));
    check(file.open(QIODevice::WriteOnly|QIODevice::NewOnly) && file.write(data)==data.size()
        && file.flush(),"Cannot write "+brush.name);
    file.close();
    check(file.open(QIODevice::ReadOnly),"Cannot reopen "+brush.name);
    const auto saved=QJsonDocument::fromJson(file.readAll()).object();
    check(saved==value && decodeBrush(saved["brush"].toObject())==brush,"Brush changed on reload");
}
}
int main(int argc,char **argv) {
    QGuiApplication app(argc,argv);
    try {
        check(argc==2,"Usage: dynamics_study output-directory");
        const QDir dir(app.arguments().at(1));
        check((!dir.exists() && QDir().mkpath(dir.absolutePath())) || (dir.exists() && dir.isEmpty()),
              "Choose a fresh output folder");
        Project project{study(),{},0};
        const auto frame=project.doc.image(0);
        const auto folder=dir.filePath(project.doc.name+".celproj");
        const auto image=dir.filePath(project.doc.name+".png");
        QString error;
        check(save(folder,project,error),error);
        const auto saved=load(folder,error);
        check(saved && !saved->recovered && !saved->legacy && saved->doc.image(0)==frame,
              "Rendered project changed on reload "+error);
        check(frame.save(image) && QImage(image).convertToFormat(frame.format())==frame,"PNG round trip failed");
        for (const auto &e:examples) exportBrush(dir,e);
        std::cout<<"Verified Shaping ink, 1280 x 720 PNG and three brush presets after reopening. "
                 <<"All six simulated pen strokes replayed pixel for pixel.\n";
    } catch (const std::exception &e) {
        std::cerr<<e.what()<<'\n';
        return 1;
    }
}
