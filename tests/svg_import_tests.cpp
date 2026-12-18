#include "svg_import.h"
#include <QCoreApplication>
#include <QFile>
#include <QTemporaryDir>
#include <iostream>
#include <stdexcept>

using namespace cel;

namespace {
#define CHECK(expr) do { if (!(expr)) throw std::runtime_error("Line "+std::to_string(__LINE__)+" " #expr); } while (false)
QString fileName;
void write(const QByteArray &bytes) {
    QFile file(fileName);
    CHECK(file.open(QIODevice::WriteOnly) && file.write(bytes)==bytes.size());
}
SvgImport read(const QByteArray &bytes,QSize size={100,100}) {
    write(bytes);
    QString error="An old error";
    auto result=importSvg(fileName,size,error);
    if (!result) throw std::runtime_error(error.toStdString());
    CHECK(error.isEmpty() && validVector(result->art));
    CHECK(decodeVector(encodeVector(result->art))==result->art);
    return *result;
}
QImage render(const VectorArt &art,QSize size={100,100}) {
    QImage image(size,QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    QPainter painter(&image);
    drawVector(painter,art);
    painter.end();
    return image;
}
void reject(const QByteArray &bytes) {
    write(bytes);
    QString error;
    CHECK(!importSvg(fileName,{100,100},error) && !error.isEmpty());
}
void layout() {
    const auto result=read(R"svg(<?xml version="1.0"?>
        <svg xmlns="http://www.w3.org/2000/svg" viewBox="10 -20 50 50">
          <title>Étude</title>
          <g transform="translate(10,-20)" fill="#d84" stroke="blue" stroke-width=".5">
            <g transform="translate(5 5) scale(2)">
              <path fill-rule="evenodd" d="M0,0H20v20H0z m5,5 h10v10 h-10z"/>
            </g>
            <path d="M0 0 2 0 2 2Z" transform="matrix(1 0 0 1 23 23)" fill="red"
                  style="stroke: none; fill: rgba(1, 2, 3, .5)"/>
          </g>
          <rect width="2" height="2" display="none"/>
        </svg>)svg",{200,100});
    const auto &shapes=result.art.shapes;
    CHECK(shapes.size()==2 && result.warnings.isEmpty());
    CHECK(shapes[0].path.boundingRect()==QRectF(60,10,80,80));
    CHECK(shapes[0].width==2 && shapes[0].cap==Qt::FlatCap && shapes[0].join==Qt::MiterJoin);
    CHECK(shapes[1].path.boundingRect()==QRectF(96,46,4,4));
    CHECK(shapes[1].fill==QColor(1,2,3,128) && shapes[1].stroke.alpha()==0);
    const auto image=render(result.art,{200,100});
    CHECK(image.pixelColor(70,20)==QColor("#dd8844"));
    CHECK(image.pixelColor(100,65).alpha()==0);
    CHECK(image.pixelColor(100,10).blue()==255);
    CHECK(image.pixelColor(20,50).alpha()==0);
}
void primitives() {
    const auto result=read(R"svg(<svg width="100px" height="100">
      <defs><rect id="invisible" width="100" height="100"/></defs>
      <g color="#1234">
        <rect x="10%" y="20%" width="30%" height="10%" rx="3" fill="currentColor"/>
        <line x1="10" y1="20" x2="60" y2="20" transform="rotate(90 10 20)"
            stroke="rgb(100% 20% 0%)" stroke-linecap="square" stroke-linejoin="bevel"/>
        <ellipse cx="20" cy="5" rx="8" ry="3" fill="#01020340"/>
        <circle cx="65" cy="35" r="10" fill-opacity=".4"/>
        <polygon points="2 4 6 2 4,6"/>
        <polyline points="3,4 5,6 7,8" fill="none" stroke="teal"/>
        <path d="M5.5 8.9l.5-.9 2.e1,2e-1" transform="skewX(45)"/>
      </g></svg>)svg");
    const auto &shapes=result.art.shapes;
    CHECK(shapes.size()==7);
    CHECK(shapes[0].fill==QColor(17,34,51,68) && shapes[0].path.elementCount()>5);
    CHECK(shapes[0].path.boundingRect()==QRectF(10,20,30,10));
    CHECK(shapes[1].path.currentPosition()==QPointF(10,70));
    CHECK(shapes[1].cap==Qt::SquareCap && shapes[1].join==Qt::BevelJoin);
    CHECK(shapes[1].stroke==QColor(255,51,0));
    CHECK(shapes[2].path.boundingRect()==QRectF(12,2,16,6) && shapes[2].fill==QColor(1,2,3,64));
    CHECK(shapes[3].fill.alpha()==102 && shapes[3].path.boundingRect()==QRectF(55,25,20,20));
    CHECK(shapes[4].path.currentPosition()==QPointF(2,4));
    CHECK(shapes[5].path.currentPosition()==QPointF(7,8));
    CHECK(QLineF(shapes[6].path.currentPosition(),QPointF(34.2,8.2)).length()<1e-6);
}
void curves() {
    const auto result=read(R"svg(<svg viewBox="0 0 100 100">
        <path d="m10 10c1-1 2-2 3-1s5 1 6 0 Q23 7 25 10t7 1"/>
        <path d="M20 40a10 10 0 0120 0A10,10,0,1,1,20,40z"/>
        <path d="M5 5a3 6 60 1 0 20 6A0 0 0 0 1 25 20"/>
        <path d="M10 10L90 10V90H10z M30 30L70 30V70H30z"/>
    </svg>)svg");
    const auto &shapes=result.art.shapes;
    CHECK(shapes.size()==4 && result.warnings.isEmpty());
    const auto &curve=shapes[0].path;
    CHECK(curve.elementCount()==13 && curve.currentPosition()==QPointF(32,11));
    CHECK(QPointF(curve.elementAt(4))==QPointF(14,10));
    CHECK(shapes[1].path.boundingRect()==QRectF(20,30,20,20));
    CHECK(shapes[1].path.contains({30,40}));
    CHECK(shapes[2].path.currentPosition()==QPointF(25,20));
    CHECK(shapes[3].path.fillRule()==Qt::WindingFill && shapes[3].path.contains({50,50}));
}
void gradients() {
    const auto result=read(R"svg(<svg viewBox="0 0 100 100">
       <rect transform="translate(10,20)" width="80" height="40" fill="url(#ramp)"/>
       <circle cx="50" cy="80" r="20" fill="url(#halo)"/>
       <defs>
         <linearGradient id="ramp">
           <stop offset="10%" stop-color="red"/><stop offset="90%" style="stop-color:blue;stop-opacity:0.5"/>
         </linearGradient>
         <radialGradient id="halo" gradientUnits="userSpaceOnUse" cx="50" cy="80" r="20">
           <stop offset="0" stop-color="#ffffff"/><stop offset="1" stop-color="#000"/>
         </radialGradient>
       </defs>
    </svg>)svg");
    CHECK(result.warnings.isEmpty());
    const auto &linear=result.art.shapes[0].gradient, &radial=result.art.shapes[1].gradient;
    CHECK(linear && linear->start==QPointF(18,20) && linear->end==QPointF(82,20));
    CHECK(linear->first==Qt::red && linear->last==QColor(0,0,255,128));
    CHECK(radial && radial->radial && radial->start==QPointF(50,80) && radial->end==QPointF(70,80));
    const auto image=render(result.art);
    CHECK(image.pixelColor(11,22)==Qt::red && image.pixelColor(86,22)==QColor(0,0,255,128));
    CHECK(image.pixelColor(50,80).red()>230 && image.pixelColor(67,80).red()<60);
}
void advancedGradients() {
    const auto result=read(R"svg(<svg viewBox="0 0 100 100">
        <linearGradient id="sky" spreadMethod="reflect" x2="50%">
          <stop offset="0" stop-color="red"/>
          <stop offset="50%" stop-color="#00ff00" stop-opacity="0.5"/>
          <stop offset="1" stop-color="blue"/>
        </linearGradient>
        <radialGradient id="glow" spreadMethod="repeat">
          <stop offset="25%" stop-color="white"/>
          <stop offset="50%" stop-color="white"/>
          <stop offset="50%" stop-color="black"/>
          <stop offset="75%" stop-color="black"/>
        </radialGradient>
        <rect width="100" height="50" fill="url(#sky)" fill-opacity=".5"/>
        <circle cx="50" cy="75" r="24" fill="url(#glow)"/>
    </svg>)svg");
    CHECK(result.warnings.isEmpty());
    const auto &sky=result.art.shapes[0].gradient, &glow=result.art.shapes[1].gradient;
    CHECK(sky && sky->spread==QGradient::ReflectSpread && sky->stops.size()==1);
    CHECK(sky->stops[0].first==.5 && sky->stops[0].second==QColor(0,255,0,64));
    CHECK(glow && glow->spread==QGradient::RepeatSpread && glow->stops.size()==4);
    CHECK(glow->stops[0].first==.25 && glow->stops[3].first==.75);
    const auto image=render(result.art);
    CHECK(image.pixelColor(75,20).green()>235);
    CHECK(image.pixelColor(60,75)==Qt::white && image.pixelColor(63,75)==Qt::black);
    QByteArray crowded="<svg><linearGradient id='crowded'>";
    for (int i=0;i<=40;++i)
        crowded+="<stop offset='"+QByteArray::number(i/40.)+"' stop-color='red'/>";
    crowded+="</linearGradient><rect width='100' height='50' fill='url(#crowded)'/></svg>";
    const auto limited=read(crowded);
    CHECK(!limited.warnings.isEmpty() && validVector(limited.art));
    CHECK(limited.art.shapes[0].gradient->stops.size()==MaxGradientStops-2);
}
void unsupported() {
    const auto result=read(R"svg(<svg viewBox="0 0 100 100" xmlns:xlink="http://www.w3.org/1999/xlink">
      <g clip-path="url(#frame)">
        <path stroke="red" stroke-dasharray="5 5" d="M1,2L8,8">
          <animate attributeName="stroke" values="red;blue"/>
        </path>
        <text>Hello</text><text>World</text><image xlink:href="missing.png"/>
        <use xlink:href="missing.svg#foo"/><script>ignored()</script>
      </g></svg>)svg");
    CHECK(result.art.shapes.size()==1);
    const auto report=result.warnings.join(' ').toLower();
    for (const auto &item : {"text","images","clip","solid","animation","linked shapes","scripts"})
        CHECK(report.contains(item));
    CHECK(report.count("text")==1);
    const auto embedded=read("<svg><image href='data:image/png;base64,"+QByteArray(32768,'A')+
                             "'/><rect width='2' height='2'/></svg>");
    CHECK(embedded.art.shapes.size()==1 && embedded.warnings.size()==1);
}
void invalid() {
    reject("");
    reject("<notSvg/>");
    reject("<svg/><svg/>");
    reject("<svg><g></svg>");
    reject("<svg viewBox='0 0 0 1'><rect width='2' height='2'/></svg>");
    reject("<svg><text>Only lettering</text></svg>");
    reject("<!DOCTYPE svg [<!ENTITY item 'text'>]><svg><rect width='1' height='1'/></svg>");
    for (const QByteArray path : {"M0 0 C1 2", "L0 0", "M0 0A10 5 30 2 0 4 5", "M0 0H1z1",
                                  "M0 0L1e400 -1", "M0 0H1,", "M0 0L0 0", "M0 0H1e8", "M0,,0V8"})
        reject("<svg><path d='"+path+"'/></svg>");
    reject("<svg>"+QByteArray("<g>").repeated(65)+"<rect width='1' height='1'/>"+QByteArray("</g>").repeated(65)+"</svg>");
    reject("<svg>"+QByteArray("<rect width='1' height='1'/>").repeated(MaxVectorShapes+1)+"</svg>");
    reject("<svg><path d='M0 0"+QByteArray("h1").repeated(MaxVectorElements)+"'/></svg>");
    reject(QByteArray(4*1024*1024+1,' '));
}
} // namespace

int main(int argc,char **argv) {
    QCoreApplication app(argc,argv);
    try {
        QTemporaryDir dir;
        CHECK(dir.isValid());
        fileName=dir.filePath("Blue hour · रात.svg");
        QString error;
        CHECK(!importSvg(fileName,{64,64},error));
        layout();
        primitives();
        curves();
        gradients();
        advancedGradients();
        unsupported();
        invalid();
        std::cout<<"SVG geometry, transforms, styles, gradients, unsupported features and limits passed.\n";
    } catch (const std::exception &e) {
        std::cerr<<e.what()<<'\n';
        return 1;
    }
}
