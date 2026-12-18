// Duet. Both singers use the same two clips, independently cued to a score.
#include "movie.h"
#include "store.h"
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QPainterPath>
#include <QRandomGenerator>
#include <QSet>
#include <QtEndian>
#include <algorithm>
#include <array>
#include <cmath>
#include <iostream>
#include <numbers>
#include <stdexcept>

using namespace cel;
namespace {
constexpr int fps=24, frames=8*fps;
constexpr double tau=2*std::numbers::pi;
const QSize page(1280,720), eyeSize(262,112), billSize(108,106);
const QString billId="2378ef65-d4c1-4e0f-973e-01e0bf06e951", eyesId="02dc9843-27cb-4125-a475-b1749727e431";
const QColor ivory("#fff6ce"), amber("#ffcc64"), ink("#272041"), midnight("#131b40");
const QPointF perch[]={{426,546},{850,547}};

void require(bool ok,const QString &message) {
    if (!ok) throw std::runtime_error(message.toStdString());
}

QLinearGradient shade(double y,double bottom,QColor top,QColor base) {
    QLinearGradient g(0,y,0,bottom);
    g.setColorAt(0,top);
    g.setColorAt(1,base);
    return g;
}

void dot(QPainter &p,double x,double y,double rx,double ry,const QBrush &paint) {
    p.setBrush(paint);
    p.drawEllipse(QPointF(x,y),rx,ry);
}

void stroke(QPainter &p,const QPainterPath &line,const QBrush &color,double width) {
    p.strokePath(line,QPen(color,width,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));
}

void glow(QPainter &p,double x,double y,double r,QColor color) {
    QRadialGradient g(x,y,r);
    g.setColorAt(0,color);
    color.setAlpha(color.alpha()/3);
    g.setColorAt(.43,color);
    color.setAlpha(0);
    g.setColorAt(1,color);
    dot(p,x,y,r,r,g);
}

void star(QPainter &p,double x,double y,double r) {
    glow(p,x,y,r*3.4,QColor(255,234,144,161));
    QPainterPath s;
    s.moveTo(x,y-r);
    for (int i=1; i<=4; ++i)
        s.quadTo(x,y,x+.67*r*std::sin(i*tau/4),y-r*std::cos(i*tau/4));
    p.fillPath(s,ivory);
}

void sky(QPainter &p) {
    auto dawn=shade(0,557,QColor("#172358"),QColor("#ffc78e"));
    dawn.setColorAt(.35,QColor("#574990"));
    dawn.setColorAt(.64,QColor("#bc6da0"));
    dawn.setColorAt(.86,QColor("#ff948b"));
    p.fillRect(QRect({},page),dawn);
    glow(p,640,225,462,QColor(255,155,145,135));
    QRandomGenerator rng(514);
    for (int i=0; i<380; ++i) {
        const double x=rng.bounded(1280),y=rng.bounded(391),r=.42+std::pow(rng.generateDouble(),3)*1.8;
        dot(p,x,y,r,r,QColor(255,250,208,rng.bounded(80,242)));
    }
    for (auto pos : {QPoint(286,78),QPoint(133,197),QPoint(476,128),QPoint(905,86),
                     QPoint(1094,138),QPoint(1207,254),QPoint(611,312),QPoint(763,174)})
        star(p,pos.x(),pos.y(),rng.bounded(6,13));
    const int x=640,y=124,r=77;
    glow(p,x,y,269,QColor(255,222,157,216));
    glow(p,x,y,125,QColor(255,219,140,240));
    dot(p,x,y,r+12,r+12,QColor(255,246,166,35));
    dot(p,x,y,r,r,shade(y-r,y+r,QColor("#ffffdd"),QColor("#ffd085")));
    dot(p,x,y-5,r-5,r-5,shade(y-r,y+r,Qt::white,ivory));
    for (auto pos : {QPoint(683,171),QPoint(623,93),QPoint(653,193),QPoint(595,104),
                     QPoint(663,94),QPoint(636,185),QPoint(605,130)})
        dot(p,pos.x(),pos.y(),rng.bounded(4,13),rng.bounded(3,9),QColor(255,200,124,65));

    // Wind-swept cloud banks and three planes of distant pines.
    for (int i=0; i<21; ++i) {
        const double cx=rng.bounded(1430)-75,cy=rng.bounded(236,493);
        p.save();
        p.translate(cx,cy);
        p.scale(.28+rng.generateDouble(),.4+rng.generateDouble());
        QPainterPath cloud;
        cloud.moveTo(-151,4);
        cloud.quadTo(-133,-2,-81,-2);
        cloud.quadTo(-63,-10,-49,-9);
        cloud.cubicTo(-24,-35,26,-28,41,-14);
        cloud.quadTo(66,-17,76,-3);
        cloud.lineTo(179,4);
        p.fillPath(cloud,QColor(255,192,170,94));
        dot(p,73,11,56,1.4,QColor(255,222,163,148));
        p.restore();
    }
    for (int i=0; i<4; ++i) {
        const QColor range[]={QColor("#ad6090"),QColor("#744883"),QColor("#423273"),QColor("#222353")};
        QPainterPath ridge;
        ridge.moveTo(-20,720);
        for (int x=-15; x<=1300; x+=5) {
            const double h=478+67*i-146*std::pow((x-640.)/640.,2)
                +37*std::sin(.008*x+i*2.5)+10*std::cos(.026*x+i);
            ridge.lineTo(x,h);
            if (!i) continue;
            const double tall=rng.bounded(13,42)*i*.81;
            for (int b=0; b<3; ++b) {
                const double y=h-tall*.22*b,w=.23*tall*(1-b*.19);
                p.setBrush(range[i]);
                p.drawPolygon(QPolygonF{{x-w,y+7},{double(x),y-.56*tall},{x+w,y+7}});
            }
        }
        ridge.lineTo(1300,720);
        p.fillPath(ridge,range[i]);
    }
}

void leaf(QPainter &p,double x,double y,double a,double len,QColor color) {
    p.save();
    p.translate(x,y);
    p.rotate(a);
    p.scale(len/100,len/100);
    QPainterPath blade;
    blade.cubicTo(-28,-28,-22,-78,0,-100);
    blade.cubicTo(24,-88,48,-42,0,0);
    p.fillPath(blade,shade(-100,0,color.lighter(128),color));
    QPainterPath vein;
    vein.moveTo(0,0);
    vein.quadTo(7,-49,0,-84);
    stroke(p,vein,QColor(158,226,214,65),2.5);
    p.restore();
}

void sprig(QPainter &p,QPointF root,double angle,double scale,bool shadeSide=false) {
    p.save();
    p.translate(root);
    p.rotate(angle);
    p.scale(scale,scale);
    QPainterPath stem;
    stem.quadTo(35,-90,-9,-187);
    stroke(p,stem,midnight,5);
    for (int i=0; i<4; ++i) {
        QColor dark=shadeSide?QColor("#152047"):QColor("#135076");
        QColor light=shadeSide?QColor("#203269"):QColor("#13798a");
        double x=16-2*i*i, y=-37-39*i;
        leaf(p,x,y,-54-7*i,96-9*i,dark);
        leaf(p,x,y+9,52-4*i,82-8*i,light);
    }
    leaf(p,0,-164,-17,68,shadeSide?QColor("#151d47"):QColor("#15858e"));
    p.restore();
}

void bough(QPainter &p) {
    // A cool rim of leaves frames the warm central stage.
    sprig(p,{-32,302},40,1.4,true);
    sprig(p,{1307,304},-38,1.34,true);
    for (int i=0; i<2; ++i) {
        p.save();
        if (i) { p.translate(1280,0);p.scale(-1,1); }
        QPainterPath branch;
        branch.moveTo(-65,156);
        branch.cubicTo(143,32,144,128,321,-59);
        stroke(p,branch,midnight,24);
        for (int j=0; j<8; ++j)
            leaf(p,42+25*j,88-7*j,116+j*1.5,111-8*j,j%2?midnight:QColor("#193161"));
        sprig(p,{12,5},85,.97);
        sprig(p,{372,-78},-124,.83,true);
        p.restore();
    }
    sprig(p,{158,565},-9,1.07);
    sprig(p,{1121,566},26,1.26);
    sprig(p,{1218,574},8,1.49,true);
    sprig(p,{108,550},-20,1.46,true);
    QPainterPath trunk;
    trunk.moveTo(-22,446);
    trunk.cubicTo(211,556,414,545,598,544);
    trunk.cubicTo(916,539,995,563,1300,440);
    trunk.lineTo(1300,505);
    trunk.cubicTo(1094,585,905,601,729,606);
    trunk.cubicTo(451,614,292,584,49,749);
    trunk.lineTo(-30,749);
    auto wood=shade(486,652,QColor("#944861"),midnight);
    wood.setColorAt(.44,QColor("#4c2951"));
    wood.setColorAt(.58,QColor("#311f4a"));
    p.fillPath(trunk,wood);
    p.save();
    p.setClipPath(trunk);
    stroke(p,trunk,QColor("#df7876"),8);
    QRandomGenerator rng(22);
    for (int j=0; j<63; ++j) {
        double x=rng.bounded(1290), y=rng.bounded(552,625)-73*std::pow((x-640.)/640.,2);
        QPainterPath line;
        line.moveTo(x-35,y);
        line.quadTo(x+31,y+rng.bounded(12),x+rng.bounded(43,120),y+(635-x)*.028);
        stroke(p,line,j%2?QColor(252,122,112,56):QColor(25,16,65,103),rng.bounded(2,8));
    }
    for (auto f : perch) dot(p,f.x(),f.y()+5,102,12,QColor(33,11,45,202));
    p.restore();
    for (auto f : perch) for (int sign : {-1,1}) {
        for (int j=-1;j<=1;++j) {
            const int x=f.x()+sign*59+j*15, y=f.y()+1-std::abs(j)*2;
            dot(p,x,y+3,10,15,QColor("#411839"));
            dot(p,x,y,9,15,shade(y-3,y+13,amber,QColor("#ed5c35")));
            dot(p,x+1,y+4,5,3,QColor(255,231,142,162));
        }
    }
}

void flowers(QPainter &p) {
    const QColor coral("#ff6585");
    QRandomGenerator rng(1234);
    for (int side=0;side<2;++side) {
        p.save();
        if (side) {p.translate(1280,0);p.scale(-1,1);}
        sprig(p,{500,779},-35,.84,true);
        sprig(p,{232,734},47,.89);
        sprig(p,{57,714},43,1.37);
        sprig(p,{-18,691},22,1.73,true);
        for (int i=0;i<14;++i) {
            double x=rng.bounded(403), y=493+.38*x+rng.bounded(81);
            double r=rng.bounded(4,12);
            dot(p,x,y,r,r,shade(y-r,y+r,coral,QColor("#ae2a66")));
            dot(p,x+r*.26,y-r*.39,r*.27,r*.19,ivory);
        }
        for (int i=0;i<14;++i)
            leaf(p,i*40,780,rng.bounded(80)-42,208-8*i,i%2?midnight:QColor("#101534"));
        p.restore();
    }
}

void sparks(QPainter &p) {
    QRandomGenerator rng(117);
    for (int i=0;i<92;++i) {
        double x=rng.bounded(1240)+20,y=rng.bounded(302,700);
        if (y<568 && (std::abs(x-438)<167 || std::abs(x-837)<150)) continue;
        double r=.8+std::pow(rng.generateDouble(),3)*3;
        glow(p,x,y,r*8,QColor(255,205,88,197));
        dot(p,x,y,r,r,ivory);
    }
}

const QColor plumage[]={QColor("#ff7947"),QColor("#21dec4")};
const QColor shadeFeather[]={QColor("#a22553"),QColor("#1563a1")};
const QColor edge[]={QColor("#691b44"),QColor("#313572")};
const QColor light[]={QColor("#ffce65"),QColor("#a9fff0")};

void feather(QPainter &p,double x,double y,double w,double h,QColor color) {
    QPainterPath mark;
    mark.moveTo(x-w,y);
    mark.quadTo(x,y+h*.62,x+w,y);
    mark.quadTo(x,y+h*1.75,x-w,y);
    p.fillPath(mark,color);
}

void wing(QPainter &p,int side) {
    QPainterPath fold;
    fold.moveTo(-11,-27);
    fold.cubicTo(-60,-36,-68,58,-21,86);
    fold.cubicTo(-14,89,-15,78,-14,72);
    fold.quadTo(-3,80,3,78);
    fold.quadTo(9,76,4,64);
    fold.quadTo(26,77,26,52);
    fold.cubicTo(26,10,19,-23,-11,-27);
    stroke(p,fold,edge[side],7);
    auto g=shade(-25,79,plumage[side],edge[side]);
    g.setColorAt(.6,shadeFeather[side]);
    p.fillPath(fold,g);
    QPainterPath glint;
    glint.moveTo(-44,22);
    glint.quadTo(-45,-7,-27,-19);
    stroke(p,glint,light[side],5);
    for (int j=0;j<3;++j) {
        feather(p,-26+15*j,4,6,14,light[side]);
        feather(p,-29+16*j,23,6,12,plumage[side]);
    }
}

// Draw relative to the perch. The body transforms about the mid-point
// between its stationary toes. Both eye and beak layers share that parent.
void body(QPainter &p,int side) {
    p.save();
    p.translate(perch[side]);
    const int facing=side?-1:1;
    QPainterPath silhouette;
    silhouette.moveTo(0,-318);
    silhouette.cubicTo(-51,-320,-104,-300,-151,-348);
    silhouette.cubicTo(-157,-319,-153,-296,-137,-271);
    silhouette.cubicTo(-174,-212,-159,-158,-147,-144);
    silhouette.cubicTo(-159,-50,-97,8,0,2);
    silhouette.cubicTo(97,8,159,-50,147,-144);
    silhouette.cubicTo(159,-158,174,-212,137,-271);
    silhouette.cubicTo(153,-296,157,-319,151,-348);
    silhouette.cubicTo(104,-300,51,-320,0,-318);
    auto g=shade(-329,2,plumage[side],edge[side]);
    g.setColorAt(.39,shadeFeather[side]);
    g.setColorAt(.72,plumage[side]);
    stroke(p,silhouette,edge[side],9);
    p.fillPath(silhouette,g);
    p.save();
    p.setClipPath(silhouette);
    stroke(p,silhouette,shade(-330,0,light[side],edge[side]),9);
    // The breast and its scalloped plumage.
    dot(p,0,-75,106,100,shade(-150,9,ivory,side?QColor("#60c8db"):QColor("#ffab4a")));
    for (int i=0;i<3;++i) for(int j=0;j<5-i;++j)
        feather(p,34*(j-2)+17*i,-96+27*i,12,15,plumage[side].darker(111));
    for (int s : {-1,1}) {
        p.save();
        p.scale(s,1);
        QPainterPath ear;
        ear.moveTo(76,-296);
        ear.quadTo(118,-298,141,-324);
        ear.quadTo(142,-298,125,-268);
        p.fillPath(ear,shade(-320,-266,shadeFeather[side],edge[side]));
        p.restore();
    }
    p.restore();
    // The cap has a single swept tuft on the chestnut singer.
    p.save();
    p.scale(facing,1);
    for (int i=0;i<(side?3:2);++i) {
        p.save();
        p.translate(-4-i*15,-309);
        p.rotate((side?42.:60.)-24*i);
        QPainterPath tuft;
        tuft.moveTo(-17,2);
        tuft.quadTo(-24,-32,5,-43+8*i);
        tuft.quadTo(-1,-17,12,-1);
        p.fillPath(tuft,shade(-40,0,light[side],plumage[side]));
        p.restore();
    }
    p.restore();

    p.translate(facing*9,-218);
    QPainterPath mask;
    mask.moveTo(0,-32);
    mask.cubicTo(-42,-104,-147,-72,-139,12);
    mask.cubicTo(-134,86,-41,76,0,104);
    mask.cubicTo(41,76,134,86,139,12);
    mask.cubicTo(147,-72,42,-104,0,-32);
    stroke(p,mask,shadeFeather[side],15);
    stroke(p,mask,light[side],7);
    auto porcelain=shade(-64,96,QColor("#fffdf0"),side?QColor("#a2f1ea"):QColor("#ffd583"));
    porcelain.setColorAt(.54,side?QColor("#fffdec"):QColor("#fff3c6"));
    p.fillPath(mask,porcelain);
    for (int sign : {-1,1}) {
        p.save();
        p.scale(sign,1);
        dot(p,102,34,23,12,side?QColor("#ff92a3"):QColor("#ff956b"));
        for (int k=-1;k<=1;++k) {
            QPainterPath tick;
            tick.moveTo(100+k*9,37);
            tick.lineTo(104+k*9,31);
            stroke(p,tick,ivory,3);
        }
        const QColor tint=side?QColor("#0a87a0"):QColor("#c34744");
        QPainterPath brow;
        brow.moveTo(17,-50);
        brow.quadTo(43,-80,82,-75);
        stroke(p,brow,tint,10);
        for (int k=0;k<3;++k)
            dot(p,6+k*7,-62-8*k,2.6,4.3,light[side]);
        p.restore();
    }
    feather(p,0,-94,11,17,light[side]);
    feather(p,0,-80,7,10,light[side]);
    p.restore();
}

void eyes(QPainter &p,int pose) {
    p.translate(eyeSize.width()*.5,eyeSize.height()*.5);
    // 0 look ahead, 1 right, 2 left, 3 joyful, 4..8 blink
    for (int sign : {-1,1}) {
        p.save();
        p.translate(sign*64,1);
        if (pose==6 || pose==3) {
            QPainterPath lid;
            lid.moveTo(-35,6);
            lid.quadTo(0,pose==3?-33:34,35,6);
            stroke(p,lid,ink,10);
        } else {
            // Close the lids across the full-sized iris.
            const bool half=pose==5 || pose==7;
            QPainterPath lid;
            p.save();
            if (half) {
                lid.moveTo(-41,0);
                lid.quadTo(0,-21,41,0);
                auto opening=lid;
                opening.quadTo(0,53,-41,0);
                p.setClipPath(opening);
            }
            dot(p,0,-1,42,46,ink);
            dot(p,0,0,38,42,shade(-40,38,QColor("#eb9c57"),QColor("#ffd675")));
            double x=pose==1?5:pose==2?-5:-sign*2;
            dot(p,x,-3,32,35,midnight);
            dot(p,x,0,27,31,shade(-26,32,QColor("#060d2a"),QColor("#4e3776")));
            dot(p,x-11,-18,12,12,Qt::white);
            dot(p,x+9,-9,5,5,QColor("#fffbe4"));
            dot(p,x+8,18,4,3,QColor("#ffa68b"));
            dot(p,x-18,12,2,2,ivory);
            p.restore();
            if (half) stroke(p,lid,ink,7);
            QPainterPath lash;
            const double y=half?0:-17;
            lash.moveTo(sign*37,y);
            lash.quadTo(sign*44,y+2,sign*49,y-6);
            stroke(p,lash,ink,6);
        }
        p.restore();
    }
}

void bill(QPainter &p,int pose) {
    p.translate(billSize.width()*.5,billSize.height()*.5-8);
    // Rest, whistle, wide vowel, grin, then a four-drawing trill.
    if (pose>=4) pose=std::array{2,3,1,3}[pose-4];
    double w=pose==1?21:pose==2?35:pose==3?39:30;
    double h=pose==1?31:pose==2?42:pose==3?19:10;
    const QColor line("#752446");
    p.save();
    p.scale(w/33,1);
    QPainterPath lower;
    lower.moveTo(-29,-4);
    lower.quadTo(-17,h+7,0,h+7);
    lower.quadTo(17,h+7,29,-4);
    lower.closeSubpath();
    stroke(p,lower,line,7);
    p.fillPath(lower,shade(0,h+5,QColor("#ff9736"),QColor("#ef5841")));
    if (pose) {
        QPainterPath open;
        open.moveTo(-27,-5);
        open.quadTo(-17,h,0,h);
        open.quadTo(17,h,27,-5);
        open.closeSubpath();
        p.fillPath(open,ink);
        p.save();
        p.setClipPath(open);
        dot(p,0,h-1,18,.46*h,QColor("#ff5e70"));
        dot(p,-5,.7*h,6,.08*h,QColor("#ffb192"));
        p.restore();
    }
    QPainterPath upper;
    upper.moveTo(-32,-6);
    upper.cubicTo(-20,-34,20,-34,32,-6);
    upper.quadTo(0,pose?5:29,-32,-6);
    stroke(p,upper,line,7);
    p.fillPath(upper,shade(-24,5,QColor("#fff177"),QColor("#ff8d1e")));
    dot(p,-6,-18,7,3,ivory);
    p.restore();
}

void note(QPainter &p,bool pair) {
    p.save();
    p.translate(640,360);
    for(int i=0;i<=int(pair);++i) {
        double x=i?15:-15,y=i?15:24;
        glow(p,x,y-21,56,QColor(255,206,114,164));
        p.save();
        p.translate(x,y);
        p.rotate(-24);
        dot(p,0,0,12,8,ivory);
        p.restore();
        QPainterPath stem;
        stem.moveTo(x+8,y-3);
        stem.lineTo(x+8,y-49);
        if (!i) {
            if (pair) stem.lineTo(23,-34);
            else stem.cubicTo(-1,-14,15,-17,9,-3);
        }
        stroke(p,stem,ivory,6);
    }
    p.restore();
}

template<class Draw>
void raster(Document &doc,Layer &layer,int start,int end,Draw draw) {
    auto cel=doc.blankDrawing(start,end);
    auto &art=cel.artwork.first();
    art.name=layer.name;
    QImage image(doc.size,QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    QPainter paint(&image);
    paint.setRenderHint(QPainter::Antialiasing);
    paint.setPen(Qt::NoPen);
    draw(paint);
    paint.end();
    art.pixels.importImage(image);
    art.pixels.tiles.removeIf([](const auto &it) {
        const auto &tile=it.value();
        const auto *data=reinterpret_cast<const QRgb *>(tile.constBits());
        return std::none_of(data,data+tile.width()*tile.height(),[](QRgb value){return qAlpha(value);});
    });
    layer.drawings.append(std::move(cel));
}

Symbol source(bool mouth) {
    const auto size=mouth?billSize:eyeSize;
    auto clip=Document::create(false,size,mouth?12:24,mouth?"Beak":"Eyes",mouth?8:9);
    clip.sceneName=clip.name;
    auto &layer=clip.layers[0];
    layer.name=mouth?"Vowels":"Expressions";
    layer.drawings.clear();
    for (int i=0;i<clip.length;++i)
        raster(clip,layer,i,i+1,[&](QPainter &p){(mouth?bill:eyes)(p,i);});
    if (mouth) clip.markers={{"Rest",0,1},{"Ooh",1,2},{"Ah",2,3},{"Ee",3,4},{"Trill",4,8,true}};
    else clip.markers={{"Open",0,1},{"Right",1,2},{"Left",2,3},{"Delight",3,4},{"Blink",4,9}};
    return {mouth?billId:eyesId,clip,size,clip.fps};
}

// All times below are zero-based 24 fps frames. The bill animation and
// the two musical lines use the same score, including the held final chord.
struct Call { int start, length, pitch, vowel; };
const QVector<Call> score[]={
    {{4,6,64,2},{12,9,67,1},{24,4,69,3},{30,4,67,1},{36,10,64,2},
     {68,8,60,1},{83,4,64,3},{90,11,67,2},{108,20,69,4},{132,9,64,1},
     {153,7,62,3},{162,4,67,1},{168,17,60,2}},
    {{35,5,76,3},{42,4,79,1},{48,10,81,2},{60,5,79,1},{66,5,76,2},
     {72,7,74,3},{84,4,72,1},{90,11,76,1},{120,6,77,1},{128,6,76,3},
     {135,6,74,2},{144,8,76,1},{154,5,74,2},{162,4,71,3},{168,17,72,2}}
};

AudioClip song(int voice) {
    const int samples=frameSample(frames,fps);
    QVector<double> wave(samples);
    auto tone=[&](int first,int count,int midi,double amplitude,bool pluck) {
        const int start=frameSample(first,fps),stop=frameSample(first+count,fps);
        const double hz=440*std::exp2((midi-69)/12.);
        double phase=0;
        for (int i=start;i<stop && i<samples;++i) {
            const double t=double(i-start)/SampleRate,tail=double(stop-i)/SampleRate;
            const double attack=1-std::exp(-t*(pluck?320:90));
            const double decay=std::min(1.,tail/.054)*std::exp(-t*(pluck?5.4:1.08));
            const double bend=pluck?0.:(-.039*std::exp(-t*65)+.0032*std::sin(5.8*t*tau));
            phase+=tau*hz*(1+bend)/SampleRate;
            const double signal=pluck?
                std::sin(phase)+.35*std::sin(phase*2.002)+.18*std::sin(phase*3.998):
                std::sin(phase)+.15*std::sin(phase*2)+.05*std::sin(phase*3);
            wave[i]+=amplitude*signal*attack*decay;
        }
    };
    if (voice<2) {
        for (auto cue : score[voice]) {
            if (cue.vowel==4) {
                for (int t=0;t<cue.length;t+=4) tone(cue.start+t,4,cue.pitch+(t%8?3:0),.235,false);
            } else tone(cue.start,cue.length,cue.pitch,voice?.193:.229,false);
        }
    } else {
        // Broken chords and a quiet off-beat answer under the two voices.
        constexpr int harmony[][3]={{48,55,64},{45,52,60},{41,48,57},{43,50,59},
                                     {45,52,60},{41,48,57},{43,50,59},{48,55,64}};
        int bar=0;
        for (auto &chord : harmony) {
            tone(bar,24,chord[0],.142,true);
            tone(bar+6,15,chord[1],.087,true);
            tone(bar+12,12,chord[2],.069,true);
            if (bar!=168) tone(bar+18,10,chord[1]+12,.043,true);
            bar+=24;
        }
    }
    QByteArray pcm(2*samples,'\0');
    for (int i=0;i<samples;++i) {
        const int echo=SampleRate/7;
        double s=wave[i]+(i>=echo?.095*wave[i-echo]:0);
        s*=std::min(1.,(samples-i)/1600.);
        qToLittleEndian<qint16>(qRound(s*32767),pcm.data()+i*2);
    }
    const QString names[]={"Pip · flute","Rio · whistle","Moon harp"};
    return {names[voice],pcm,0,0,samples};
}

Layer &row(Document &doc,QString name,int depth=0) {
    auto &layer=doc.layers.emplaceBack(Layer{doc.nextId++,name,true,false,{}});
    layer.stack.depth=depth;
    return layer;
}

void singer(Document &doc,int side) {
    const int facing=side?-1:1;
    const double size=side?91:100;
    const auto foot=perch[side];
    const QString name=side?"Rio":"Pip";
    auto &group=row(doc,name);
    group.stack.group=true;
    auto &sway=group.motion.tracks;
    sway[PivotX].base=foot.x()-640;
    sway[PivotY].base=foot.y()-360;
    for (int i=0;i<=16;++i) {
        const int pos=std::min(frames-1,i*12);
        const double pulse=std::sin((i+side)*tau/6);
        sway[Rotation].keys.insert(pos,{facing*(2.5+2.7*pulse),Ease::Sine});
        sway[ScaleY].keys.insert(pos,{size-2,Ease::Sine});
        sway[ScaleX].keys.insert(pos,{size+1,Ease::Sine});
        if (i==16) break;
        sway[ScaleY].keys.insert(pos+4,{size+2.5,Ease::Sine});
        sway[ScaleX].keys.insert(pos+4,{size-1.7,Ease::Sine});
    }
    auto feature=[&](QString title,QString id,int y) -> Instance & {
        auto &l=row(doc,name+" · "+title,1);
        l.motion.tracks[PositionX].base=foot.x()+9*facing-640;
        l.motion.tracks[PositionY].base=foot.y()+y-360;
        l.instance={id,0,0,Playback::Freeze,false};
        return l.instance;
    };
    auto cue=[&](Instance &inst,int at,int pose) {
        const auto &clip=*doc.symbol(inst.source);
        require(placeTime(inst,clip.scene.markers.at(pose),at,clip.fps,doc.fps),"Cue placement failed");
    };
    auto &beak=feature("Beak",billId,-174);
    cue(beak,0,0);
    for (const auto &call : score[side]) {
        cue(beak,call.start,call.vowel);
        cue(beak,call.start+call.length,0);
    }
    auto &gaze=feature("Eyes",eyesId,-218);
    cue(gaze,0,side?2:1);
    for (int f : side?QList<int>{14,65,102,144}:QList<int>{21,52,76,136}) {
        cue(gaze,f,4);
        cue(gaze,f+6,side?2:1);
    }
    cue(gaze,side?39:110,3);
    cue(gaze,side?52:122,0);
    cue(gaze,side?170:168,3);
    cue(gaze,186,side?2:1);

    for (int sign : {-1,1}) {
        auto &layer=row(doc,name+(sign<0?" · Left wing":" · Right wing"),1);
        auto shoulder=foot+QPointF(sign*130,-94);
        raster(doc,layer,0,frames,[=](QPainter &p){
            p.translate(shoulder);
            p.scale(-sign,1);
            wing(p,side);
        });
        auto &tracks=layer.motion.tracks;
        tracks[PivotX].base=shoulder.x()-640;
        tracks[PivotY].base=shoulder.y()-360;
        auto &turn=tracks[Rotation].keys;
        turn.insert(0,{-9.*sign, Ease::Sine});
        for (const auto &call : score[side]) {
            const double sweep=(sign*facing<0?41.:24.)*(call.length>7?1.:.65);
            turn.insert(call.start,{0,Ease::Sine});
            turn.insert(call.start+call.length/2,{-sign*sweep,Ease::Sine});
            turn.insert(call.start+call.length,{-10.*sign,Ease::Sine});
        }
        turn.insert(frames-1,{-9.*sign,Ease::Sine});
    }
    auto &feathers=row(doc,name+" · Plumage",1);
    raster(doc,feathers,0,frames,[&](QPainter &p){body(p,side);});
}

void music(Document &doc,int side) {
    auto &layer=row(doc,side?"High notes":"Low notes");
    raster(doc,layer,0,frames,[=](QPainter &p){note(p,!side);});
    auto &tracks=layer.motion.tracks;
    int k=0;
    tracks[Opacity].keys.insert(0,{0,Ease::Hold});
    for (int f : side?QList<int>{35,60,85,118,143,167}:QList<int>{4,27,66,89,112,135,161}) {
        double x=(side?1:-1)*(375+k%3*18);
        double y=side?-32:-68;
        tracks[PositionX].keys.insert(f,{x,Ease::Sine});
        tracks[PositionX].keys.insert(f+21,{x*1.14,Ease::Hold});
        tracks[PositionY].keys.insert(f,{y});
        tracks[PositionY].keys.insert(f+21,{y-184,Ease::Hold});
        tracks[Opacity].keys.insert(f,{0,Ease::Sine});
        tracks[Opacity].keys.insert(f+4,{100,Ease::Hold});
        tracks[Opacity].keys.insert(f+14,{100,Ease::Sine});
        tracks[Opacity].keys.insert(f+21,{0,Ease::Hold});
        tracks[Rotation].keys.insert(f,{-16,Ease::Sine});
        tracks[Rotation].keys.insert(f+21,{16,Ease::Hold});
        ++k;
    }
}

Document shot() {
    auto doc=Document::create(false,page,fps,"Duet",frames);
    doc.sceneName="Moonrise";
    doc.symbols={source(true),source(false)};
    doc.layers.clear();
    singer(doc,0);
    singer(doc,1);
    music(doc,0);
    music(doc,1);
    auto &camera=row(doc,"Camera");
    camera.camera=true;
    auto &lens=camera.motion.tracks;
    lens[ScaleX].keys={{0,{100,Ease::Sine}},{90,{91,Ease::Sine}},{frames-1,{100}}};
    lens[ScaleY]=lens[ScaleX];
    lens[PositionX].keys={{0,{0,Ease::Sine}},{41,{-11,Ease::Sine}},{74,{18,Ease::Sine}},
                          {131,{-11,Ease::Sine}},{frames-1,{0}}};
    auto paint=[&](QString title,void (*draw)(QPainter &)) -> Motion & {
        auto &layer=row(doc,title);
        raster(doc,layer,0,frames,draw);
        return layer.motion;
    };
    auto &flies=paint("Fireflies",sparks).tracks;
    flies[PositionY].keys={{0,{16}},{frames-1,{-78}}};
    for (int i=0;i<9;++i) {
        int f=std::min(i*24,frames-1);
        flies[PositionX].keys.insert(f,{i%2?12.:-12.,Ease::Sine});
        flies[Opacity].keys.insert(f,{i%2?96.:50.,Ease::Sine});
    }
    paint("Leaf tips",flowers);
    paint("The old oak",bough);
    paint("Moonlit forest",sky);
    for (int i=0;i<3;++i) doc.audio.append(song(i));
    require(doc.valid(),"Invalid shot");
    return doc;
}
} // namespace

int main(int argc,char **argv) {
    QCoreApplication app(argc,argv);
    try {
        require(argc==2,"Pass a fresh output directory");
        QDir out(app.arguments()[1]);
        const auto path=out.filePath("Duet.celproj"),movie=out.filePath("Duet.mp4");
        require(!QFileInfo::exists(path) && !QFileInfo::exists(movie),"Refusing to replace an existing sample");
        Project original{shot(),{},0};
        QString error;
        require(save(path,original,error),error);
        auto copy=load(path,error);
        require(copy && !copy->legacy && !copy->recovered,error);
        const auto &doc=copy->doc;
        require(doc.audio==original.doc.audio && doc.mix(fps)==original.doc.mix(fps),"Audio mismatch");
        require(doc.layers.size()==original.doc.layers.size() && doc.symbols.size()==2,"Missing layers or sources");
        for (const auto &s : doc.symbols)
            require(original.doc.symbol(s.id) && s.scene.markers==original.doc.symbol(s.id)->scene.markers,"Marker mismatch");
        for (int i=0;i<doc.layers.size();++i) {
            require(doc.layers[i].instance==original.doc.layers[i].instance,"Time key mismatch");
            require(doc.layers[i].motion==original.doc.layers[i].motion,"Transform key mismatch");
        }
        const auto &bill=doc.layers[1].instance;
        require(actionFrame(bill,108)==4 && actionFrame(bill,116)==4 &&
                actionFrame(bill,124)==4 && actionFrame(bill,128)==0,"Trill did not yield to Rest");
        QSet<QByteArray> unique;
        for (int i=0;i<frames;++i) {
            auto image=doc.image(i);
            require(!image.isNull() && original.doc.image(i)==image,QString("Mismatch on frame %1").arg(i+1));
            const QByteArrayView bytes(reinterpret_cast<const char *>(image.constBits()),image.sizeInBytes());
            unique.insert(QCryptographicHash::hash(bytes,QCryptographicHash::Sha256));
        }
        require(unique.size()==frames,"Repeated frames");
        std::cout<<unique.size()<<" distinct frames, markers, timing, transforms and audio matched after reopening.\n";
        auto video=writeMovie(doc,{movie,false,1,frames,page,36,true});
        require(video.status==SequenceStatus::Completed,video.message);
        std::cout<<"Exported eight seconds at 36 fps with audio.\n";
    } catch (const std::exception &e) {
        std::cerr<<e.what()<<'\n';
        return 1;
    }
    return 0;
}
