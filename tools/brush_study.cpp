// QT_QPA_PLATFORM=offscreen build/brush_study path/to/new-directory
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
const QColor ink("#1b3640"),muted("#56706d"),cream("#faf4e5"),teal("#007f80"),
             violet("#6145ae"),coral("#e65146"),ochre("#eda828");
const std::array<QColor,4> colors{teal,violet,ochre,coral};
const std::array<int,4> widths{84,98,83,62};
void check(bool ok,const QString &message) {
    if (!ok) throw std::runtime_error(message.toStdString());
}

QImage backing() {
    QImage paper(page,QImage::Format_ARGB32_Premultiplied);
    paper.fill(cream);
    QPainter p(&paper);
    p.setRenderHints(QPainter::Antialiasing|QPainter::TextAntialiasing);
    auto text=[&](int x,int y,QString title,int size,QColor color,bool serif=false,double tracking=0.,bool right=false) {
        QFont font(serif ? "Georgia" : "Avenir Next");
        font.setPixelSize(size);
        font.setWeight(serif ? QFont::Normal : QFont::DemiBold);
        font.setLetterSpacing(QFont::AbsoluteSpacing,tracking);
        p.setFont(font);
        p.setPen(color);
        if (right) x-=p.fontMetrics().horizontalAdvance(title);
        p.drawText(x,y,title);
    };
    auto rule=[&](int x,int end,int y) {
        p.setPen(QPen(QColor("#c8c8b4"),1));
        p.drawLine(x,y,end,y);
    };
    text(57,76,"Ink and water",60,ink,true);
    text(818,61,"BRUSH STUDY",16,muted,false,3);
    rule(60,1220,107);
    const std::array<QString,4> notes{"WET MIX","PICKUP","MULTIPLY","SUBTRACT"};
    for (int i=0;i<4;++i) {
        const int x=60+(i%2)*608,y=150+(i/2)*200;
        text(x,y-1,QString("0%1").arg(i+1),18,muted);
        text(x+40,y,defaultBrush(i+7).name,26,ink);
        const int right=x+552;
        text(right,y-2,notes[i],14,muted,false,1.5,true);
        if (i>=2) rule(x,right,y-43);
    }
    rule(60,1220,510);
    text(60,561,"Try it here",35,ink,true);
    text(283,559,"Drag a wet brush across the colors.",21,muted);
    p.setPen(QPen(QColor("#d4d5c6"),2,Qt::SolidLine,Qt::RoundCap));
    for (int x=68;x<1220;x+=22) for (int y=592;y<700;y+=22) p.drawPoint(x,y);
    p.end();
    QRandomGenerator fibers(5273);
    for (int y=0;y<page.height();++y) {
        auto *row=reinterpret_cast<QRgb *>(paper.scanLine(y));
        for (int x=0;x<page.width();++x) {
            const int grain=fibers.bounded(5)-fibers.bounded(5);
            auto adjust=[&](int channel){return std::clamp(channel+grain,0,255);};
            row[x]=qRgb(adjust(qRed(row[x])),adjust(qGreen(row[x])),adjust(qBlue(row[x])));
        }
    }
    return paper;
}

// All marks are real pen strokes. Existing paint is left on the receiving
// surface so the blender can only use pigment already present in the swipe.
void mark(Surface &paper,int preset,QColor color,int width,const QPainterPath &path,
          double start=.22,double end=.08) {
    Stroke stroke;
    stroke.device="pen";
    stroke.color=stroke.secondary=color;
    stroke.width=width;
    stroke.brush=defaultBrush(preset);
    const int samples=std::max(12,qRound(path.length()/3));
    for (int i=0;i<=samples;++i) {
        const double t=double(i)/samples;
        const double wave=std::pow(std::max(0.,std::sin(t*std::numbers::pi)),.73);
        const double pressure=std::lerp(std::lerp(start,end,t),1.,wave);
        stroke.points.append({quint64(i*5),path.pointAtPercent(t),pressure,0,0,{}});
    }
    paper.replay(stroke);
}
void stripe(Surface &paper,QColor color,int width,QPointF from,QPointF to) {
    QPainterPath path(from);
    path.lineTo(to);
    mark(paper,4,color,width,path,.88,.7);
}
void examples(Surface &paper) {
    for (int i=0;i<4;++i)
        stripe(paper,colors[i],42,{1063.+i*43,35},{1048.+i*43,69});

    stripe(paper,ochre,58,{292,187},{266,275});
    stripe(paper,QColor("#ffbc33"),55,{340,197},{320,272});
    QPainterPath wash({74,267});
    wash.cubicTo(282,75,317,388,596,184);
    mark(paper,7,teal,widths[0],wash);

    stripe(paper,violet,58,{749,191},{718,267});
    stripe(paper,coral,61,{948,192},{921,267});
    QPainterPath carry({733,226});
    carry.cubicTo(892,124,937,357,1201,203);
    mark(paper,8,ink,widths[1],carry,.77,.16);

    QPainterPath bristles({75,455});
    bristles.cubicTo(256,296,293,559,596,378);
    mark(paper,9,violet,widths[2],bristles);

    QPainterPath ribbon({680,451});
    ribbon.cubicTo(802,425,846,348,920,427);
    ribbon.cubicTo(993,506,1052,381,1204,405);
    mark(paper,10,coral,widths[3],ribbon);
}
void practice(Surface &paper) {
    for (int i=0;i<4;++i) {
        const int x=128+294*i;
        stripe(paper,colors[i],57,{x+20.,609},{x-7.,670});
        stripe(paper,colors[i].lighter(118),43,{x+65.,603},{x+35.,673});
    }
}
Document study() {
    auto doc=Document::create(false,page,12,"Ink and water",1);
    auto &top=doc.layers.first();
    top.name="Practice · Draw here";
    auto &paint=top.drawings.first().artwork.first();
    paint.name="Wet paint";
    practice(paint.pixels);
    auto marks=doc.blankDrawing(0,1);
    examples(marks.artwork.first().pixels);
    doc.layers.append(Layer{doc.nextId++,"Brush samples",true,true,{marks}});
    auto paper=doc.blankDrawing(0,1);
    paper.artwork.first().pixels.importImage(backing());
    doc.layers.append(Layer{doc.nextId++,"Paper and labels",true,true,{paper}});
    check(doc.valid(),"Invalid brush study");
    return doc;
}

void preset(const QDir &dir,int index) {
    const auto brush=defaultBrush(7+index);
    const QJsonObject value{{"format","celstudio-brush"},{"version",1},
        {"width",widths[index]},{"strength",100},{"brush",encodeBrush(brush)}};
    const auto data=QJsonDocument(value).toJson(QJsonDocument::Compact);
    QFile file(dir.filePath(brush.name+".celbrush"));
    check(file.open(QIODevice::WriteOnly|QIODevice::NewOnly) && file.write(data)==data.size()
        && file.flush(),"Cannot write "+brush.name);
    file.close();
    check(file.open(QIODevice::ReadOnly) &&
        decodeBrush(QJsonDocument::fromJson(file.readAll()).object()["brush"].toObject())==brush,
        "Brush changed on reload");
}
}
int main(int argc,char **argv) {
    QGuiApplication app(argc,argv);
    try {
        check(argc==2,"Usage: brush_study output-directory");
        const QDir dir(app.arguments().at(1));
        check((!dir.exists() && QDir().mkpath(dir.absolutePath())) || (dir.exists() && dir.isEmpty()),
              "Choose a fresh output folder");
        Project project{study(),{},0};
        const auto frame=project.doc.image(0);
        const auto folder=dir.filePath(project.doc.name+".celproj");
        const auto image=dir.filePath(project.doc.name+".png");
        QString error;
        check(save(folder,project,error),error);
        auto saved=load(folder,error);
        check(saved && !saved->recovered && !saved->legacy && saved->doc.image(0)==frame,
              "Rendered project changed on reload "+error);
        check(frame.save(image) && QImage(image).convertToFormat(frame.format())==frame,"PNG round trip failed");
        for (int i=0;i<4;++i) preset(dir,i);
        std::cout<<"Verified Ink and water, 1280 x 720 PNG and four brush presets after reopening.\n";
    } catch (const std::exception &e) {
        std::cerr<<e.what()<<'\n';
        return 1;
    }
}
