// A two-second transparent loop with a soft lantern and hinged wings.
// QT_QPA_PLATFORM=offscreen build/export_study /path/to/empty-folder
#include "gif.h"
#include "movie.h"
#include "image_sequence.h"
#include "store.h"
#include <QGuiApplication>
#include <QDir>
#include <QPainter>
#include <QPainterPath>
#include <cmath>
#include <iostream>
#include <numbers>
using namespace cel;

namespace {
const QSize size(640,360);
constexpr int frames=24;
constexpr double tau=2*std::numbers::pi;
const QColor ink("#191634"),aqua("#65f8df"),sun("#fff278"),light("#fffdda"),pink("#ff726f");

void check(bool ok,const QString &message) {
    if (!ok) throw std::runtime_error(message.toStdString());
}
QColor alpha(QColor c,int value) {c.setAlpha(value);return c;}
void oval(QPainter &p,double x,double y,double w,double h,QBrush brush,double outline=0) {
    p.setPen(outline>0 ? QPen(ink,outline) : QPen(Qt::NoPen));
    p.setBrush(brush);p.drawEllipse(QPointF(x,y),w,h);
}
void stroke(QPainter &p,const QPainterPath &path,QColor color,double w) {
    p.strokePath(path,QPen(color,w,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));
}
void shape(QPainter &p,const QPainterPath &path,QBrush fill,double w=0) {
    p.fillPath(path,fill);
    if (w>0) stroke(p,path,ink,w);
}
void star(QPainter &p,QPointF pos,double r,QColor color) {
    p.save();p.translate(pos);p.scale(r,r*1.27);
    QPainterPath path({0,-1});
    path.quadTo(.08,-.08,1,0);path.quadTo(.08,.08,0,1);
    path.quadTo(-.08,.08,-1,0);path.quadTo(-.08,-.08,0,-1);
    shape(p,path,color);p.restore();
}
void halo(QPainter &p,QPointF pos,double r,double strength) {
    QRadialGradient g(pos,r);
    g.setColorAt(0,alpha(sun,int(238*strength)));
    g.setColorAt(.38,alpha(QColor("#ffbd31"),int(133*strength)));
    g.setColorAt(1,alpha(QColor("#ffae30"),0));
    oval(p,pos.x(),pos.y(),r,r,g);
}
void wing(QPainter &p,double angle,double scale,bool far) {
    p.save();p.translate(-8,14);p.rotate(angle);p.scale(scale,scale);
    QPainterPath outline({3,0});
    outline.cubicTo(-29,-5,-172,-20,-171,-87);
    outline.cubicTo(-169,-144,-60,-103,3,0);outline.closeSubpath();
    QLinearGradient g(0,0,-140,-80);
    g.setColorAt(0,alpha(QColor("#3179c8"),210));
    g.setColorAt(.57,alpha(far?QColor("#7b8fff"):aqua,181));
    g.setColorAt(1,alpha(QColor("#d2ffff"),218));
    shape(p,outline,g,4);
    QPainterPath vein({-7,-5});
    vein.quadTo(-81,-55,-161,-85);
    vein.moveTo(-77,-47);vein.quadTo(-90,-65,-99,-95);
    vein.moveTo(-115,-65);vein.quadTo(-124,-56,-134,-45);
    stroke(p,vein,alpha(ink,105),2);
    QPainterPath rim({-157,-92});
    rim.quadTo(-139,-116,-82,-80);
    stroke(p,rim,alpha(Qt::white,208),5);
    oval(p,-148,-69,5,5,Qt::white);
    oval(p,-135,-64,2.5,2.5,light);
    p.restore();
}
void wings(QPainter &p,double a) {
    const double beat=std::sin(a*4);
    wing(p,24+beat*12,.82,true);
    wing(p,-10+beat*17,1,false);
}
void antenna(QPainter &p,QPointF root,QPointF tip,double bend) {
    QPainterPath curve(root);
    curve.quadTo((root+tip)*.5+QPointF(bend,-23),tip);
    stroke(p,curve,ink,5);
    oval(p,tip.x(),tip.y(),7,7,sun,3.5);
    oval(p,tip.x()-1,tip.y()-2,2,2,Qt::white);
}
void bug(QPainter &p,double a) {
    antenna(p,{28,-32},{-15+5*std::sin(a),-90},14);
    antenna(p,{71,-32},{105+6*std::cos(a),-99},-14);
    p.save();p.translate(-38,42);p.rotate(-24);
    QRadialGradient lantern(-38,5,80);
    lantern.setColorAt(0,light);lantern.setColorAt(.47,sun);
    lantern.setColorAt(1,QColor("#ff731b"));
    oval(p,-5,0,74,42,lantern,5);
    QPainterPath shine({-65,-12});shine.quadTo(-55,-27,-30,-30);
    stroke(p,shine,Qt::white,6);
    QPainterPath stripe({-16,-40});stripe.cubicTo(-50,-29,-43,36,-12,41);
    stripe.lineTo(6,41);stripe.cubicTo(-18,24,-27,-20,4,-41);stripe.closeSubpath();
    shape(p,stripe,ink);
    QLinearGradient coat(0,-42,0,38);coat.setColorAt(0,QColor("#504697"));coat.setColorAt(1,ink);
    oval(p,26,0,43,42,coat,4);
    p.restore();
    for (int side:{-1,1}) {
        const double shift=side*std::sin(a*2);
        QPainterPath foot({9.+side*17,43});
        QPointF end(16+side*22+shift*8,85-shift*7);
        foot.quadTo(16+side*15,77,end.x(),end.y());
        stroke(p,foot,ink,7);oval(p,end.x(),end.y(),9,6,ink);
    }
    // A scarf trails the body's motion.
    QPainterPath ribbon({21,27});
    ribbon.cubicTo(-29,6,-60,2,-91,20+6*std::sin(a*2));
    ribbon.lineTo(-73,22);ribbon.lineTo(-86,36);
    ribbon.cubicTo(-41,16,-21,42,19,46);ribbon.closeSubpath();
    shape(p,ribbon,pink,4);
    oval(p,34,36,50,16,QColor("#ee395f"),4);
    oval(p,-6,34,15,13,pink,3);
    QRadialGradient face(28,-48,101);
    face.setColorAt(0,QColor("#5d61b6"));face.setColorAt(.65,QColor("#302e69"));face.setColorAt(1,ink);
    oval(p,54,-8,66,58,face,5);
    QPainterPath rim({2,-36});rim.quadTo(22,-64,56,-60);
    stroke(p,rim,alpha(QColor("#82eaff"),154),4);
    for (int side:{-1,1}) {
        double x=side<0?41:94;
        if (std::cos(a+.5)>.956) {
            QPainterPath blink({x-9,-3});blink.quadTo(x,-12,x+9,-3);
            stroke(p,blink,light,4);
        } else {
            oval(p,x,-7,13,18,ink,2);
            oval(p,x,-7,10,15,aqua);
            oval(p,x+1,-10,9,12,ink);
            oval(p,x-2,-14,4.5,5.5,Qt::white);
            oval(p,x+4,-5,2.4,2.4,Qt::white);
        }
        oval(p,x+side*9,13,9,5,pink);
    }
    QPainterPath smile({59,11});smile.quadTo(67,22,75,11);
    stroke(p,smile,light,3.3);
    star(p,{67,-39},8,sun);
    for (double x:{53.,81.}) oval(p,x,-37,2,2,light);
}
void twinkles(QPainter &p,double a) {
    for (int i=0;i<32;++i) {
        double phase=tau*i/32+.07*std::sin(a);
        const double radius=1+.12*std::cos(3*phase);
        QPointF center(316+231*radius*std::cos(phase),181+125*radius*std::sin(phase)-24*std::cos(phase));
        double r=(i%3?3.:11.)*(.68+.32*std::cos(a*2+i*1.4));
        auto color=i%4==0?pink:i%3==0?sun:aqua;
        if (i%3==0) {
            halo(p,center,2.8*r,.45);
            star(p,center,r+2,ink);star(p,center,r,color);
        } else oval(p,center.x(),center.y(),r,r,color,1.5);
    }
}
Document makeStudy() {
    auto doc=Document::create(false,size,12,"Firefly",frames);
    doc.sceneName="Twilight";
    doc.layers.clear();
    // Independently editable cels at different exposure lengths.
    auto add=[&](const QString &name,int hold,auto draw) {
        Layer row{doc.nextId++,name,true,false,{}};
        for (int i=0;i<frames;i+=hold) {
            const double a=tau*i/frames;
            QImage surface(size*2,QImage::Format_ARGB32_Premultiplied);
            surface.fill(Qt::transparent);
            QPainter p(&surface);
            p.setRenderHint(QPainter::Antialiasing);p.scale(2,2);
            if (name!="Stardust") {
                p.translate(326+65*std::sin(a),185+16*std::sin(2*a));
                p.rotate(5*std::sin(a+.8));
            }
            draw(p,a);
            p.end();
            auto d=doc.blankDrawing(i,i+hold);
            d.artwork.first().pixels.importImage(surface.scaled(size,Qt::IgnoreAspectRatio,Qt::SmoothTransformation));
            row.drawings.append(std::move(d));
        }
        doc.layers.append(std::move(row));
    };
    add("Scout",1,bug);
    add("Glass wings",1,wings);
    add("Lantern glow",1,[](QPainter &p,double a){
        halo(p,{-88,63},80+10*std::cos(a*2),.93+.07*std::sin(a*2));
    });
    add("Stardust",2,twinkles);
    return doc;
}
}
int main(int argc,char **argv) {
    QGuiApplication app(argc,argv);
    try {
        check(argc==2,"Supply an empty sample directory.");
        QDir dir(app.arguments()[1]);
        check((dir.exists() || dir.mkpath(".")) && dir.isEmpty(QDir::AllEntries|QDir::Hidden|QDir::NoDotAndDotDot),
              "Choose an empty directory.");
        QString error;
        Project project{makeStudy(),{},0};
        const auto path=dir.absoluteFilePath("Firefly.celproj");
        check(save(path,project,error),error);
        auto saved=load(path,error);
        check(saved && !saved->recovered,error);
        auto &doc=saved->doc;
        for (int f=0;f<frames;++f) {
            const auto frame=doc.image(f);
            check(frame==project.doc.image(f),"Saved frame changed.");
            for (int x=0;x<size.width();++x)
                check(!qAlpha(frame.pixel(x,0)) && !qAlpha(frame.pixel(x,size.height()-1)),"Clipped glow.");
        }
        check(doc.image(0)!=doc.image(10),"Expected animation.");
        std::cout<<"Verified Firefly, 24 frames at 12 fps in four layers.\n";
        ImageOptions images;
        images.directory=dir.absolutePath();images.prefix="Firefly";images.first=1;images.last=frames;
        images.size=size;images.omitBackground=true;
        auto verify=[](const SequenceResult &r) {check(r.status==SequenceStatus::Completed,r.message);};
        verify(writeImageSequence(doc,images));
        GifOptions gif;
        gif.path=dir.absoluteFilePath("Firefly.gif");gif.size=size;
        gif.omitBackground=true;gif.last=frames;gif.fps=doc.fps;
        verify(writeGif(doc,gif));
        MovieOptions mov{dir.absoluteFilePath("Firefly.mov"),false,1,frames,size,doc.fps,false,true,true};
        verify(writeMovie(doc,mov));
        std::cout<<"Exported animated GIF, ProRes 4444 MOV and 24 RGBA PNGs.\n";
    } catch (const std::exception &e) {std::cerr<<e.what()<<'\n';return 1;}
}
