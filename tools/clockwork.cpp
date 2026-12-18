// Clockwork. Each part is a paintable cel, driven independently of its z-order.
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
constexpr double tau=std::numbers::pi*2;
const QSize page{1280,720};
using P=QPointF;
using Path=QPainterPath;
using Paint=QPainter;
using Brush=QBrush;

void check(bool valid, const QString &why) {
    if (!valid) throw std::runtime_error(why.toStdString());
}

QColor c(unsigned rgb,int alpha=255) {
    auto color=QColor::fromRgb(rgb);
    color.setAlpha(alpha);
    return color;
}
const QColor ink=c(0x342337), night=c(0x162a3e), white=c(0xfffce2), gold=c(0xffc155);
Brush grad(double first, double last, QColor a, QColor b) {
    QLinearGradient g(0,first,0,last);
    g.setColorAt(0,a);
    g.setColorAt(1,b);
    return g;
}
Brush metal(double x,double w,QColor light,QColor mid,QColor dark) {
    QLinearGradient g(x,0,x+w,0);
    g.setColorAt(0,dark);
    g.setColorAt(.11,mid);
    g.setColorAt(.26,light);
    g.setColorAt(.5,mid);
    g.setColorAt(.83,dark);
    g.setColorAt(1,mid);
    return g;
}
Brush brass(double x,double w) { return metal(x,w,c(0xffffa3),c(0xffb53b),c(0xad421b)); }
Brush steel(double x,double w) { return metal(x,w,c(0x8aafbc),c(0x375b74),c(0x272638)); }
void fill(Paint &p,const Path &path,Brush b,double edge=0,QColor outline=ink) {
    p.fillPath(path,b);
    if (edge>0) p.strokePath(path,QPen(outline,edge,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));
}
void line(Paint &p,P a,P b,Brush color,double width) {
    Path shape(a);
    shape.lineTo(b);
    p.strokePath(shape,QPen(color,width,Qt::SolidLine,Qt::RoundCap));
}
void arc(Paint &p, P a,P control,P b,Brush color,double width) {
    Path shape(a);
    shape.quadTo(control,b);
    p.strokePath(shape,QPen(color,width,Qt::SolidLine,Qt::RoundCap));
}
void box(Paint &p,double x,double y,double w,double h,double r,Brush b,double edge=0,QColor stroke=ink) {
    Path shape;
    shape.addRoundedRect({x,y,w,h},r,r);
    fill(p,shape,b,edge,stroke);
}
void oval(Paint &p,double x,double y,double w,double h,Brush b,double edge=0,QColor stroke=ink) {
    Path shape;
    shape.addEllipse({x,y},w,h);
    fill(p,shape,b,edge,stroke);
}
void halo(Paint &p,double x,double y,double r,QColor color) {
    QRadialGradient g(x,y,r);
    g.setColorAt(0,color);
    color.setAlpha(color.alpha()/3);
    g.setColorAt(.45,color);
    color.setAlpha(0);
    g.setColorAt(1,color);
    oval(p,x,y,r,r,g);
}
void twinkle(Paint &p,double x,double y,double size,QColor color) {
    Path k({x,y-size});
    for (int i=1;i<=4;++i)
        k.quadTo(x,y,x+std::sin(i*tau/4)*size*.71,y-std::cos(i*tau/4)*size);
    fill(p,k,color);
}
void rivet(Paint &p,double x,double y,double r=5) {
    oval(p,x,y+1,r+1.5,r+1.5,c(0x5f2436,122));
    oval(p,x,y,r,r,grad(y-r,y+r,white,c(0xc26533)),1.6,c(0x6e3f3e));
    line(p,{x-r*.45,y+r*.46},{x+r*.45,y-r*.46},c(0x794040),r*.37);
}

void cog(Paint &p,int teeth,double radius,QColor a,QColor b,QColor edge,bool hollow=true) {
    auto pt=[&](double t,double f) { return P(std::cos(t)*radius*f,std::sin(t)*radius*f); };
    Path shape(pt(-.5*tau/teeth,.87));
    for (int i=0;i<teeth;++i) {
        for (double j : {-.27,-.2,.2,.27})
            shape.lineTo(pt((i+j)*tau/teeth,std::abs(j)>.21?.87:1));
    }
    shape.closeSubpath();
    if (hollow) {
        p.save();
        Path wedge;
        wedge.moveTo(pt(.13,.32));
        wedge.lineTo(pt(.058,.729));
        wedge.arcTo(-.729*radius,-.729*radius,1.458*radius,1.458*radius,-3.32,-53.36);
        wedge.lineTo(pt(tau/6-.13,.32));
        wedge.closeSubpath();
        for (int i=0;i<6;++i) shape.addPath(QTransform().rotate(i*60).map(wedge));
        p.restore();
    }
    fill(p,shape,grad(-radius,radius,a,b),std::max(1.,radius*.022),edge);
    oval(p,0,0,radius*.802,radius*.802,Qt::NoBrush,std::max(1.,radius*.014),c(0xffffb9,136));
    oval(p,0,0,radius*.245,radius*.245,grad(-radius*.2,radius*.2,b,a),radius*.025,edge);
    oval(p,0,0,radius*.144,radius*.144,edge);
}

void head(Paint &p) {
    for (int sign : {-1,1}) {
        const auto x=sign*142.;
        box(p,x-24,213,48,109,21,brass(x-24,48),4);
        box(p,x-16,224,32,87,12,grad(223,308,c(0x48c3c1),c(0x13516a)),3);
        for (int i=0;i<4;++i)
            box(p,x-12,242+i*14,24,7,3,c(0x18374e));
        box(p,x-10,232,20,4,2,c(0xe1fff2));
    }
    auto shell=grad(160,372,c(0xffffde),c(0xe27937));
    box(p,-146,158,292,207,81,shell,5);
    box(p,-141,162,282,187,76,grad(169,337,c(0xfffdeb),c(0xffd987)));
    box(p,-69,161,134,6,3,white);
    arc(p,{-119,195},{-98,169},{-67,168},Qt::white,5);
    // Turquoise side plate and two brass retaining rings.
    box(p,-157,220,46,94,20,steel(-157,46),3);
    oval(p,-139,266,31,41,grad(225,307,c(0xfda73d),c(0xcc4b32)),4);
    oval(p,-142,266,24,33,grad(234,296,c(0xffef86),c(0xd16a19)),2,c(0xab572b));
    oval(p,-145,266,18,26,grad(244,284,c(0x42cecb),c(0x11617b)),3);
    oval(p,-145,266,8,13,c(0xfdfca8),2);
    arc(p,{-162,253},{-154,233},{-141,233},white,3.5);
    // Recessed glass face and crisp enamel rim.
    box(p,-108,202,238,142,61,c(0xfef9c4));
    box(p,-108,196,238,144,62,grad(193,337,c(0xd06c27),c(0xffb84b)),3,c(0x883934));
    box(p,-101,203,224,130,56,grad(207,335,c(0x0f1831),c(0x204355)),5,c(0x382334));
    Path glass({-93,250});
    glass.cubicTo(-86,210,-56,209,-26,209);
    glass.lineTo(65,209);
    glass.quadTo(105,209,115,239);
    glass.quadTo(49,218,-93,268);
    fill(p,glass,grad(205,266,c(0x7bcddb,102),c(0x6bd7f9,0)));
    arc(p,{-84,234},{-77,223},{-63,218},c(0xb3f5ed,155),4);
    arc(p,{47,328},{85,328},{103,310},c(0x6bf4ed,119),2);
    for (int side : {-1,1}) {
        rivet(p,side*91,183,4);
        const double x=side*77+12;
        halo(p,x,296,26,c(0xff6375,129));
        oval(p,x,296,14,6,c(0xff8787));
        for (int i=-1;i<=1;++i) line(p,{x+i*6-1,298},{x+i*6+1,294},c(0xffc0a4),1.9);
    }
    for (int i=-1;i<=1;++i) box(p,-1+i*13,174,6,14,3,c(0xb65a32));
}
void face(Paint &p,int blink) {
    const auto mint=c(0x8affed);
    for (int side : {-1,1}) {
        const double x=side*57+13;
        halo(p,x,266,44,c(0x34ffe9,145));
        if (blink==2) arc(p,{x-13,271},{x,281},{x+13,271},mint,5);
        else if (blink==3) arc(p,{x-16,275},{x,244},{x+16,275},mint,8);
        else {
            double h=blink==1?11:23;
            oval(p,x,266,13,h,grad(255,283,white,c(0x38ffed)));
            oval(p,x-3,266-.46*h,5,h*.31,Qt::white);
        }
    }
    if (blink==3) {
        Path path({-6,287});
        path.quadTo(14,290,34,287);
        path.quadTo(15,321,-6,287);
        fill(p,path,c(0xff8594),3,mint);
    } else arc(p,{-1,288},{14,308},{30,288},mint,5);
}
void lamp(Paint &p) {
    line(p,{-20,165},{-28,117},ink,12);
    line(p,{-23,158},{-30,117},gold,4);
    box(p,-53,142,67,28,13,brass(-53,67),4);
    box(p,-46,138,49,15,7,steel(-46,49),3);
    halo(p,-28,102,77,c(0xffca3b,200));
    oval(p,-28,104,24,24,grad(80,128,c(0xffffca),c(0xff782f)),4,c(0x9d3e29));
    oval(p,-28,101,18,18,grad(83,120,c(0xfffff1),c(0xffce40)));
    oval(p,-36,93,6,5,Qt::white);
    twinkle(p,-24,106,12,white);
}
void trunk(Paint &p) {
    box(p,-55,320,110,112,18,steel(-55,110),5);
    for (int j=0;j<4;++j) box(p,-51,349+j*16,102,7,2,c(0x231f32));
    box(p,-87,376,175,120,39,brass(-87,175),5);
    box(p,-91,405,186,96,32,grad(407,505,c(0x75e7cb),c(0x116682)),4);
    box(p,-75,409,169,79,28,grad(408,480,c(0x4ccab5),c(0x228995)));
    box(p,-75,465,159,20,10,c(0x0d5772,168));
    box(p,-42,409,105,74,30,c(0xffdf7d),3);
    box(p,-34,416,89,60,24,grad(420,480,night,c(0x236070)),3);
    for (int s : {-1,1}) {
        rivet(p,11+s*63,434);
        rivet(p,11+s*63,463);
    }
}
void collar(Paint &p) {
    Path knot({-93,355});
    knot.cubicTo(-53,368,48,378,85,354);
    knot.quadTo(105,368,97,386);
    knot.quadTo(111,398,84,410);
    knot.quadTo(-9,430,-93,400);
    knot.quadTo(-103,380,-93,355);
    fill(p,knot,grad(353,415,c(0xff7644),c(0xb01f36)),4);
    arc(p,{-74,374},{-13,404},{88,374},c(0xfca04b),5);
    arc(p,{-74,385},{1,415},{89,388},c(0x9d2638),4);
    arc(p,{26,408},{58,407},{79,400},c(0xff7140),3);
    oval(p,-81,380,26,25,grad(356,404,c(0xff7942),c(0xb31838)),4);
    arc(p,{-95,375},{-90,366},{-84,366},c(0xffd77b),4);
}
void scarf(Paint &p) {
    Path fabric({-80,381});
    fabric.cubicTo(-159,297,-188,402,-248,357);
    fabric.lineTo(-235,388);
    fabric.lineTo(-262,411);
    fabric.cubicTo(-197,439,-158,341,-82,394);
    fill(p,fabric,grad(355,418,c(0xff8446),c(0xbc1635)),4);
    arc(p,{-230,403},{-214,400},{-218,371},c(0xffb040),7);
    Path fold({-82,391});
    fold.cubicTo(-149,356,-162,452,-214,432);
    fold.quadTo(-198,472,-145,437);
    fold.lineTo(-82,392);
    fill(p,fold,c(0xc42835),4);
}
void arm(Paint &p) {
    box(p,-24,-2,48,100,20,steel(-24,48),4);
    for (int i=0;i<4;++i) box(p,-26,25+i*12,52,8,4,steel(-26,52),2.4);
    oval(p,0,0,32,32,grad(-32,32,c(0xffd165),c(0xe26425)),4);
    oval(p,0,0,21,21,grad(-21,20,c(0xfff0a3),c(0xc15c2e)),3);
    rivet(p,0,0,11);
}
void hand(Paint &p) {
    line(p,{0,0},{0,47},ink,31);
    line(p,{0,0},{0,47},gold,22);
    box(p,-24,-9,48,59,20,metal(-24,48,c(0xffffef),c(0xffdfa0),c(0xe88333)),4);
    box(p,-27,33,54,15,7,brass(-27,54),3);
    line(p,{-13,4},{-13,22},Qt::white,5);
    // A small three-pad claw.
    for (int s : {-1,1}) {
        Path pad({s*9.,57});
        pad.quadTo(s*37.,66,s*22.,89);
        p.strokePath(pad,QPen(ink,16,Qt::SolidLine,Qt::RoundCap));
        p.strokePath(pad,QPen(c(0xff982f),9,Qt::SolidLine,Qt::RoundCap));
    }
    oval(p,0,58,19,16,grad(43,76,c(0x61e5d0),c(0x18708b)),4);
    oval(p,0,57,8,7,night,2);
    oval(p,0,0,22,22,steel(-24,48),3);
    rivet(p,0,0,11);
}
void wheel(Paint &p) {
    oval(p,0,0,45,45,grad(-45,45,c(0x43445c),c(0x1e1326)),4);
    for (int i=0;i<18;++i) {
        line(p,{0,-38},{0,-43},c(0x150f26),4);
        p.rotate(20);
    }
    oval(p,0,0,34,34,c(0xf37b27),3);
    oval(p,0,0,28,28,c(0xffdf7e),2,c(0xcc4725));
    oval(p,0,0,23,23,c(0x2d4658),2);
    for (int i=0;i<5;++i) {
        line(p,{0,0},{0,-20},gold,6);
        p.rotate(72);
    }
    rivet(p,0,0,9);
}
void undercarriage(Paint &p) {
    box(p,-64,470,128,55,17,steel(-64,128),5);
    box(p,-118,490,236,57,28,grad(490,543,c(0x85dfca),c(0x0f6778)),4);
    box(p,-119,497,237,23,11,grad(491,514,white,gold),3);
    box(p,-37,519,74,21,6,night,2);
    for (int i=-2;i<=2;++i) box(p,-3+i*12,522,6,15,3,c(0x53879a));
}

// The workshop is built from deep shelves, a clock-face skylight and
// foreground silhouettes. The machinery and flecks of light move separately.
void book(Paint &p,double x,double y,double width,double height,QColor cover) {
    box(p,x,y,width,height,6,c(0x281633));
    box(p,x+3,y+3,width-6,height-7,4,grad(y,y+height,cover,cover.darker(142)));
    box(p,x+27,y+6,width-29,height-13,4,grad(y+3,y+height,c(0x8a3f37),c(0xf5a962)));
    line(p,{x+10,y+4},{x+10,y+height-6},c(0xe0994f),3);
    line(p,{x+17,y+4},{x+17,y+height-6},c(0xe0994f),2);
    if (height>24)
        line(p,{x+32,y+height*.54},{x+width-4,y+height*.54},c(0x74323c,128),1.4);
}
void jar(Paint &p,double x,double y,double size,QColor liquid) {
    p.save();
    p.translate(x,y);
    p.scale(size,size);
    box(p,-16,-83,32,28,7,c(0x9f5e48),3,ink);
    box(p,-22,-72,44,31,8,c(0x5e6b7f),3);
    box(p,-33,-57,66,58,17,grad(-57,0,c(0xcfa984),c(0x473654)),3);
    box(p,-27,-39,54,32,13,liquid);
    line(p,{-18,-66},{16,-66},c(0xffb75a),3.5);
    arc(p,{-26,-36},{-25,-47},{-17,-48},white,3);
    for (int i : {-10,0,11}) oval(p,i,-22+i*.64,3.2,3,c(0xffdf77,139));
    p.restore();
}
void background(Paint &p) {
    p.fillRect(QRect({},page),grad(0,520,c(0x241630),c(0x69374a)));
    const QColor cedar=c(0x773741),edge=c(0x3b1e39);
    QRandomGenerator rng(1872);
    for (int i=0;i<20;++i)
        box(p,i*71,-60,67,600,4,c(0xd27355,rng.bounded(21,49)));
    for (int i : {0,1,2,3}) {
        const double y=67+128*i;
        box(p,0,y-6,1280,24,1,grad(y,y+17,cedar,edge),3,edge);
        line(p,{0,y},{1280,y},c(0xd7754c),3);
        for (int j : {0,1}) {
            double x=j?942:-23;
            while (x< (j?1270:335)) {
                if (rng.bounded(3)==1) {
                    auto s=.65+rng.generateDouble()*.56;
                    jar(p,x+38*s,y-6,s,rng.bounded(2)?c(0xbb493f):c(0x2cc0ad));
                    x+=s*76;
                } else {
                    const double w=rng.bounded(20,53),h=rng.bounded(58,109);
                    box(p,x,y-h,w,h-6,5,rng.bounded(2)?c(0x7e3a4a):c(0x355066),2);
                    for (double k : {y-h+8,y-h+12,y-16})
                        line(p,{x+2,k},{x+w-2,k},c(0xd88046),2.8);
                    x+=w+3;
                }
            }
        }
    }
    // A pair of beams and a shaded cabinet behind the gears.
    for (double x : {203.,1021.}) {
        box(p,x-18,-40,66,542,8,grad(0,491,c(0xb05543),edge),5,edge);
        line(p,{x-10,0},{x-10,482},c(0xfba051),3);
        for (int i=0;i<4;++i) rivet(p,x+13,72+i*128,9);
    }
    // Clock window with a miniature skyline.
    p.save();
    p.translate(640,260);
    oval(p,0,0,374,374,grad(-240,250,c(0x4b2634),c(0xff9342)),15,edge);
    oval(p,0,0,352,352,grad(-240,250,c(0xffd771),c(0xb94c36)),6,edge);
    auto sky=QLinearGradient(0,-260,0,252);
    sky.setColorAt(0,c(0x142456));
    sky.setColorAt(.52,c(0x3870a0));
    sky.setColorAt(.78,c(0xc6798c));
    sky.setColorAt(1,c(0xffb761));
    oval(p,0,0,331,331,sky,10,c(0x5a2c3d));
    Path frame;
    frame.addEllipse({0,0},327,327);
    p.setClipPath(frame);
    for (int i=0; i<245; ++i) {
        const double x=rng.bounded(-330,331),y=rng.bounded(-285,145);
        const double r=.5+1.6*std::pow(rng.generateDouble(),4);
        oval(p,x,y,r,r,c(0xfff7d8,rng.bounded(62,216)));
    }
    for (auto pos : {P(-209,-97),P(-116,-145),P(43,-209),P(210,-122),P(99,-103),P(36,-34),P(-150,3)}) {
        halo(p,pos.x(),pos.y(),27,c(0xffd673,138));
        twinkle(p,pos.x(),pos.y(),rng.bounded(6,11),white);
    }
    for (int side : {-1,1}) {
        p.save();
        p.scale(side,1);
        for (int j=0;j<3;++j) {
            Path cloud({105.+j*58,-59.+j*57});
            cloud.cubicTo(166,-56+j*57,187,-81+j*57,205,-81+j*57);
            cloud.quadTo(245,-84+j*57,273,-111+j*57);
            cloud.lineTo(353,-119+j*57);
            cloud.lineTo(346,-65+j*57);
            cloud.quadTo(236,-48+j*57,105+j*58,-59+j*57);
            fill(p,cloud,c(0xc6d0ff,27));
        }
        p.restore();
    }
    for (int l=0;l<2;++l) {
        double x=-350;
        while (x<330) {
            const double w=rng.bounded(19,48),y=rng.bounded(67,169)+l*65;
            const auto color=l?c(0x403252):c(0x594e76);
            box(p,x,y,w+1,288,0,color);
            if (rng.bounded(2)) {
                Path roof({x-4,y+3});
                roof.lineTo(x+w*.5,y-rng.bounded(11,59));
                roof.lineTo(x+w+4,y+3);
                fill(p,roof,color);
            }
            for (int i=0;i<4;++i)
                if (rng.bounded(2)) box(p,x+6,y+7+17*i,5,8,1,c(0xffd370,rng.bounded(93,216)));
            x+=w;
        }
    }
    for (int i=0;i<60;++i) {
        if (i%15==0) line(p,{0,0},{0,-340},c(0x241b32,186),11);
        line(p,{0,-319},{0,i%5?-306.:-286.},i%5?c(0xffd373,170):gold,i%5?3:8);
        if (i%5==0) oval(p,0,-275,4,4,white);
        p.rotate(6);
    }
    oval(p,0,0,298,298,Qt::NoBrush,1.3,c(0xe8c76b,142));
    p.restore();
    // Separate the back wall from crisp foreground details.
    p.fillRect(QRect({},page),c(0x201029,68));
    halo(p,620,360,514,c(0x119593,94));
    for (int s : {-1,1}) {
        p.save();
        p.translate(s<0?0:1280,0);
        p.scale(-s,1);
        double h=479;
        for (int j=0;j<7;++j) {
            const double height=rng.bounded(22,42);
            h-=height;
            book(p,-18-rng.bounded(22,78),h,rng.bounded(213,272),height,j%2?cedar:c(0x245368));
        }
        jar(p,44,h,1.27,c(0x269a9b));
        jar(p,125,h,.83,c(0xb03642));
        p.restore();
    }
    // Teal enamel pendant lamp.
    p.save();
    p.translate(1052,45);
    line(p,{0,-120},{0,10},ink,10);
    box(p,-34,-22,68,76,20,brass(-34,68),4);
    box(p,-51,0,102,77,20,metal(-49,98,c(0x85ede0),c(0x218898),c(0x153d51)),4);
    Path shade({-126,116});
    shade.quadTo(-112,34,-41,31);
    shade.quadTo(98,2,126,116);
    fill(p,shade,grad(25,121,c(0x4ec6bd),c(0x064560)),5);
    box(p,-130,106,260,26,13,brass(-130,260),4);
    arc(p,{-88,76},{-72,56},{-47,53},c(0xc7fbe5),6);
    arc(p,{-96,92},{-95,90},{-93,85},c(0xc7fbe5),5);
    oval(p,0,131,127,17,c(0xffb74a),3,c(0x773331));
    oval(p,0,131,107,12,white);
    Path cone({-110,131});
    cone.lineTo(110,131);
    cone.lineTo(320,477);
    cone.lineTo(-355,477);
    fill(p,cone,grad(123,476,c(0xffef9d,151),c(0xff993a,17)));
    halo(p,0,128,218,c(0xffc749,246));
    halo(p,0,131,115,c(0xfffbce,241));
    p.restore();
    halo(p,229,410,350,c(0xff682b,125));
}

void desk(Paint &p) {
    const QColor edge=c(0x5c2730);
    QRandomGenerator rnd(727);
    box(p,-12,470,1304,240,4,grad(470,706,c(0xffcd71),c(0x863037)),4,edge);
    for (int i=0; i<3; ++i) {
        const double y=470+(i*i*17+20*i),h=(i*2+1)*17+20;
        box(p,-15,y,1316,h,2,grad(y,y+h,c(0xffce7e),c(i==2?0xbc5535:0xc06240)),2.5,edge);
        line(p,{0,y+4},{1280,y+4},c(0xffe477),2);
    }
    for (int i=0;i<344;++i) {
        const double x=rnd.bounded(1280),y=rnd.bounded(474,683);
        arc(p,{x,y},{x+47,y+rnd.bounded(-5,6)},{x+rnd.bounded(8,143),y},
            rnd.bounded(2)?c(0xffefad,66):c(0x742236,45),rnd.bounded(1,3));
    }
    p.save();
    p.translate(632,543);
    p.scale(1,.21);
    halo(p,0,0,587,c(0xffefac,218));
    p.restore();
    box(p,-16,669,1312,76,3,grad(668,720,c(0x9d4739),ink),3,edge);
    line(p,{0,677},{1280,677},gold,3);
    for (int i=0;i<8;++i) rivet(p,68+i*167,698,8);
    auto g=QLinearGradient(0,0,1280,0);
    g.setColorAt(0,c(0x391b37,190));
    g.setColorAt(.4,c(0x7a3027,0));
    g.setColorAt(.7,c(0x63232b,0));
    g.setColorAt(1,c(0x2b162e,143));
    p.fillRect(0,470,1280,250,g);
    p.save();
    p.translate(1070,623);
    p.rotate(-8);
    box(p,-58,10,340,175,2,c(0xffdd97),2,edge);
    box(p,-48,19,320,155,2,c(0x226483),2,edge);
    for (int i=0;i<8;++i) line(p,{-48,29.+15*i},{236,29.+15*i},c(0x9ed7cc,99),.9);
    for (int i=0;i<16;++i) line(p,{-39.+15*i,19},{-39.+15*i,143},c(0x9ed7cc,99),.9);
    for (auto pos : {P(49,80),P(146,80)}) {
        p.save();
        p.translate(pos);
        for (int r : {12,21,38,51}) oval(p,0,0,r,r,Qt::NoBrush,1.5,c(0xfbe8aa));
        for (int j=0;j<8;++j) {
            line(p,{0,21},{0,38},white,2);
            p.rotate(45);
        }
        p.restore();
    }
    p.restore();
    for (int i=0;i<7;++i) {
        p.save();
        p.translate(rnd.bounded(215,920),rnd.bounded(629,668));
        p.scale(1,.51);
        p.rotate(rnd.bounded(90));
        cog(p,10,rnd.bounded(10,23),gold,c(0xe6732b),c(0x752534));
        p.restore();
    }
    book(p,-78,517,249,42,c(0x236983));
    book(p,-34,488,196,29,c(0x9b3844));
    jar(p,51,488,1.66,c(0x177c92));
    jar(p,1183,523,1.11,c(0x2faca6));
    jar(p,1257,548,1.68,c(0xb04746));
    for (auto center : {P(112,728),P(1286,698),P(-12,626)}) {
        p.save();
        p.translate(center);
        p.scale(1,.77);
        cog(p,18,center.x()<0?92:129,c(0x97513b),ink,c(0x261629));
        p.restore();
    }
}
void light(Paint &p) {
    halo(p,0,0,96,c(0xff9236,182));
    halo(p,0,0,61,c(0xffe058,236));
    Path star;
    for (int i=0;i<=10;++i) {
        const auto r=i%2?19.:33.;
        const auto pos=P(std::sin(i*tau/10),-std::cos(i*tau/10))*r;
        if (!i) star.moveTo(pos);
        else star.lineTo(pos);
    }
    fill(p,star,grad(-29,26,white,c(0xffac20)),4,c(0xed7028));
    for (double x : {-8.,8.}) oval(p,x,0,2.6,4,c(0x732a2c));
    arc(p,{-4,6},{0,10},{4,6},c(0xaa4928),2);
}

void shadows(Paint &p) {
    p.save();
    p.scale(1,.105);
    halo(p,-21,577/.105,216,c(0x692035,210));
    halo(p,5,584/.105,169,c(0x381b2e,187));
    for (int x : {-72,72}) halo(p,x,584/.105,82,c(0x321a2a,250));
    p.restore();
}
void wing(Paint &p) {
    Path plume({0,0});
    plume.cubicTo(22,-31,72,-55,60,-28);
    plume.quadTo(51,-9,0,0);
    plume.cubicTo(74,-27,52,28,0,0);
    fill(p,plume,grad(-38,11,c(0xfffff9),c(0x91fdef)),2,c(0x429eaf));
    arc(p,{8,-6},{33,-16},{49,-26},c(0x87c6d1),2.5);
}
void dust(Paint &p) {
    QRandomGenerator r(524);
    for (int j=0;j<107;++j) {
        int x=r.bounded(1280),y=r.bounded(704);
        double size=r.generateDouble()*2.3+.75;
        halo(p,x,y,size*5,c(0xffbe2f,129));
        oval(p,x,y,size,size,c(0xffeda0,193));
        if (j%10==0) twinkle(p,x,y,size*4,white);
    }
}

template<class Drawing>
void image(Document &doc, Layer &layer, Drawing draw, P origin, int begin=0,int end=frames) {
    QImage pixels(page,QImage::Format_ARGB32_Premultiplied);
    pixels.fill(Qt::transparent);
    Paint painter(&pixels);
    painter.setRenderHint(Paint::Antialiasing);
    painter.setPen(Qt::NoPen);
    painter.translate(origin);
    draw(painter);
    painter.end();
    auto cel=doc.blankDrawing(begin,end);
    auto &art=cel.artwork.first();
    art.name=layer.name;
    art.pixels.importImage(pixels);
    art.pixels.tiles.removeIf([](const auto &it) {
        const auto &tile=it.value();
        const auto *start=reinterpret_cast<const QRgb *>(tile.constBits());
        return std::none_of(start,start+tile.width()*tile.height(),[](QRgb v){return qAlpha(v);});
    });
    layer.drawings.append(std::move(cel));
}

Key ease(double value,double x1=.4,double y1=0,double x2=.5,double y2=1) {
    Key k{value,Ease::Custom};
    k.curve={x1,y1,x2,y2,y1<0 || y2>1};
    return k;
}
Key repeat(double value,int count) {
    Key key{value};
    key.loop=count;
    return key;
}
using Map=QMap<int,Key>;
Map rock(double a,double b,int half=12) {
    return {{0,{a,Ease::Sine}},{half,{b,Ease::Sine}},{2*half-1,repeat(a,2)}};
}

// A tiny celesta and bass ostinato, with the winding wheel marking the beat.
AudioClip score(bool percussion) {
    const int n=frameSample(frames,fps);
    QVector<double> samples(n);
    auto ring=[&](int frame,int midi,double volume,double damping) {
        const double frequency=440*std::exp2((midi-69)/12.);
        const int start=frameSample(frame,fps);
        for (int i=start; i<n && i<start+SampleRate*2; ++i) {
            const double t=double(i-start)/SampleRate,angle=t*frequency*tau;
            const double env=(1.-std::exp(-380*t))*std::exp(-damping*t);
            const double tone=std::sin(angle)+std::sin(angle*2.003)*.29+
                std::sin(angle*3.997)*.24*std::exp(-13*t)+.063*std::sin(angle*6.26);
            samples[i]+=volume*env*tone;
        }
    };
    if (percussion) {
        for (int i=0;i<16;++i) {
            ring(i*12,i%2?96:86,.061,69);
            ring(i*12+1,i%2?90:88,.025,78);
        }
        constexpr int bass[][3]={{50,57,62},{47,54,62},{43,50,59},{45,52,61},
                                 {43,50,59},{47,54,62},{45,52,61},{50,57,62}};
        for (int i=0;i<8;++i) for (int j=0;j<3;++j)
            ring(i*24+6*j,bass[i][j],j?.061:.125,4.9);
    } else {
        constexpr int air[][4]={{74,78,81,0},{83,81,78,0},{79,83,86,85},{81,0,76,0},
                                {74,79,83,86},{90,0,86,83},{81,85,76,73},{74,0,0,0}};
        for (int i=0;i<8;++i) for (int j=0;j<4;++j) if (const int key=air[i][j])
            ring(i*24+6*j,key,.153,key>85?6.9:5.4);
        ring(168,81,.092,4.5);
        ring(170,86,.088,4.8);
    }
    QByteArray pcm(2*n,'\0');
    for (int i=0; i<n; ++i) {
        constexpr int delay=SampleRate/6;
        double out=samples[i]+(i>=delay?.134*samples[i-delay]:0);
        out*=std::min(1.,double(n-i)/3800);
        qToLittleEndian<qint16>(qRound(out*32767),pcm.data()+i*2);
    }
    return {percussion?"Gear ticks & bass":"Music box",pcm,0,0,n};
}

Document shot() {
    auto doc=Document::create(false,page,fps,"Clockwork",frames);
    doc.sceneName="The night shift";
    doc.layers.clear();
    doc.layers.reserve(MaxLayers);
    auto row=[&](QString name,int parent=0,P pivot={640,360}) -> Layer& {
        auto &l=doc.layers.emplaceBack(Layer{doc.nextId++,name,true,false,{}});
        l.parentId=parent;
        l.motion.tracks[PivotX].base=pivot.x()-640;
        l.motion.tracks[PivotY].base=pivot.y()-360;
        return l;
    };
    auto part=[&](QString name,int parent,P pivot,auto draw,P origin={640,0}) -> Layer& {
        auto &l=row(name,parent,pivot+P(640,0));
        image(doc,l,draw,origin);
        return l;
    };
    auto &root=row("Milo · Travel",0,{640,538});
    root.transformOnly=true;
    const int carrier=root.id;
    auto &travel=root.motion.tracks[PositionX].keys;
    travel={{0,ease(-290,.52,0,.43,1.08)},{64,ease(-63,.22,.02,.77,1)},
            {123,ease(45,.53,-.12,.36,1.13)},{177,ease(173)},{191,{171}}};
    root.motion.tracks[Rotation].keys=rock(-.48,.48);
    auto &cab=row("Suspension",carrier,{640,495});
    cab.transformOnly=true;
    const int body=cab.id;
    cab.motion.tracks[PositionY].keys=rock(-6,1,6);
    cab.motion.tracks[Rotation].keys=rock(-1.7,1.7);
    auto &camera=row("Camera");
    camera.camera=true;
    auto &lens=camera.motion.tracks;
    lens[ScaleX].keys={{0,{100,Ease::Sine}},{92,{93,Ease::Sine}},{191,{100}}};
    lens[ScaleY]=lens[ScaleX];
    lens[PositionX].keys={{0,{0,Ease::Sine}},{69,{-14,Ease::Sine}},{109,{23,Ease::Sine}},{191,{0}}};

    // Face, beacon and hands are in front of their respective parents.
    auto &eyes=row("Milo · Eyes");
    const int pose[][2]={{0,0},{26,1},{27,2},{29,1},{30,0},{62,1},{63,2},{65,1},{66,0},
                         {93,1},{94,3},{124,1},{125,0},{153,1},{154,2},{156,1},{157,0},{177,3},{192,-1}};
    for (int i=0;pose[i][1]>=0;++i)
        image(doc,eyes,[&](Paint &p){face(p,pose[i][1]);},{640,0},pose[i][0],pose[i+1][0]);
    eyes.motion.tracks[PositionX].keys={{0,{1,Ease::Sine}},{31,{7,Ease::Sine}},{93,{2,Ease::Sine}},{166,{7}}};
    auto &dome=part("Helmet",body,{0,354},head);
    eyes.parentId=dome.id;
    dome.motion.tracks[Rotation].keys={{0,ease(3)},{29,ease(-5)},{63,ease(6,.3,0,.26,1.35)},
        {89,ease(-8)},{123,ease(5)},{149,ease(-4)},{176,ease(6)},{191,{2}}};
    auto &bulb=part("Beacon",dome.id,{-18,152},lamp);
    bulb.motion.tracks[Rotation].keys=rock(-9,18,8);
    part("Silk knot",body,{-78,385},collar);
    auto pair=[&](bool front) {
        const P pivot(front?-85:86,402),elbow=pivot+P(0,91);
        auto &fore=part(front?"Left claw":"Wave · Claw",0,elbow,hand,elbow+P(640,0));
        auto &upper=part(front?"Left shoulder":"Wave · Shoulder",body,pivot,arm,pivot+P(640,0));
        fore.parentId=upper.id;
        auto &a=upper.motion.tracks[Rotation].keys;
        auto &b=fore.motion.tracks[Rotation].keys;
        if (front) {
            a=rock(28,48);
            b=rock(-12,-36);
        } else {
            a={{0,ease(-35)},{37,ease(-64)},{60,ease(-94,.3,0,.29,1.2)},
               {96,ease(-103)},{127,ease(-90)},{165,ease(-34)},{191,{-45}}};
            b={{0,ease(11)},{29,ease(-16)},{55,{-48,Ease::Sine}},{62,{-8,Ease::Sine}},
               {68,repeat(-48,2)},{125,ease(-34)},{157,ease(9)},{191,{0}}};
        }
    };
    pair(true);
    auto &spring=part("Escapement",body,{11,446},[](Paint &p){
        cog(p,12,26,white,gold,ink);
    },{651,446});
    spring.motion.tracks[Rotation].keys={{0,{0}},{143,repeat(357.5,1)}};
    part("Jacket",body,{0,441},trunk);
    pair(false);
    auto &ribbon=part("Scarf",body,{-84,381},scarf);
    ribbon.motion.tracks[Rotation].keys=rock(-3,12,9);
    ribbon.motion.tracks[ScaleY].keys=rock(83,112,9);
    for (int x : {-72,72}) {
        auto &tire=part(x<0?"Rear roller":"Front roller",carrier,{double(x),538},wheel,{640.+x,538});
        auto &spin=tire.motion.tracks[Rotation].keys;
        spin=travel;
        for (auto &k : spin) k.value=(k.value+290.)/46.*360./tau;
    }
    part("Chassis",carrier,{0,522},undercarriage);
    part("Contact shadow",carrier,{0,584},shadows);

    // The star docks over the claw for a moment, then lifts toward the lamp.
    auto &friendRow=part("Glow · Star",0,{260,248},light,{900,248});
    auto &spark=friendRow.motion.tracks;
    spark[PositionX].keys={{0,ease(52)},{43,ease(-104)},{69,ease(-74)},{100,ease(-19)},
                          {128,ease(64)},{162,ease(166)},{191,{139}}};
    spark[PositionY].keys={{0,ease(23)},{29,ease(-109)},{64,ease(-47)},
                          {92,ease(5)},{125,ease(23)},{165,ease(30)},{191,{47}}};
    spark[Rotation].keys=rock(-13,12,14);
    for (int s : {-1,1}) {
        const P base(900+s*15,245);
        auto &feather=part(s<0?"Glow · Left":"Glow · Right",friendRow.id,base-P(640,0),
                           [=](Paint &p){p.scale(s,1);wing(p);},base);
        feather.motion.tracks[Rotation].keys=rock(s*31.,s*-19.,3);
    }
    auto &motes=row("Gold dust");
    image(doc,motes,dust,{});
    motes.motion.tracks[PositionY].keys={{0,{13}},{191,{-81}}};
    motes.motion.tracks[PositionX].keys=rock(-16,22,46);
    motes.motion.tracks[Opacity].keys=rock(54,100,22);
    auto &table=row("Watchmaker’s bench");
    image(doc,table,desk,{});
    // Gears sit behind the desk but in front of the shelves.
    for (int i : {0,1}) {
        const P axle=i?P(201,126):P(66,30);
        auto &gear=row(i?"Idler":"Drive gear",0,axle);
        image(doc,gear,[&](Paint &p) {
            cog(p,i?12:18,i?69:104,c(0xffc06b),c(0x84303a),c(0x3f2437));
            rivet(p,0,0,9);
        },axle);
        gear.motion.tracks[Rotation].keys={{0,{i?0.:10.}},{191,{i?-337.5:235.}}};
    }
    auto &back=row("Clock window");
    image(doc,back,background,{});
    doc.audio.append(score(false));
    doc.audio.append(score(true));
    check(doc.valid(),"Invalid animated scene");
    return doc;
}
} // namespace

int main(int argc,char **argv) {
    QCoreApplication app(argc,argv);
    try {
        check(argc==2,"Pass a fresh output directory");
        QDir out(app.arguments()[1]);
        const auto project=out.filePath("Clockwork.celproj"),movie=out.filePath("Clockwork.mp4");
        check(!QFileInfo::exists(project) && !QFileInfo::exists(movie),"Refusing to replace the existing sample");
        Project original{shot(),{},0};
        QString error;
        check(save(project,original,error),error);
        auto reopened=load(project,error);
        check(reopened && !reopened->legacy && !reopened->recovered,error);
        const auto &doc=reopened->doc;
        check(doc.layers.size()==original.doc.layers.size() && doc.audio==original.doc.audio,"Layer or sound mismatch");
        for (int i=0;i<doc.layers.size();++i) {
            const auto &a=doc.layers[i],&b=original.doc.layers[i];
            check(a.parentId==b.parentId && a.parentOffset==b.parentOffset && a.transformOnly==b.transformOnly &&
                  a.motion==b.motion,"Parent link, easing or loop mismatch");
        }
        const auto &root=doc.layers.first().motion;
        check(root.tracks[Rotation].sampleFrame(24)==0 && root.tracks[Rotation].sampleFrame(191)==23 &&
              root.tracks[PositionX].keys.value(64).ease==Ease::Custom,"Unexpected controller timing");
        QSet<QByteArray> distinct;
        for (int f=0;f<frames;++f) {
            auto frame=doc.image(f);
            check(!frame.isNull() && frame==original.doc.image(f),QString("Mismatch on frame %1").arg(f+1));
            distinct.insert(QCryptographicHash::hash(QByteArrayView(
                reinterpret_cast<const char *>(frame.constBits()),frame.sizeInBytes()),QCryptographicHash::Sha256));
        }
        check(distinct.size()==frames,"Repeated frames");
        std::cout<<frames<<" distinct renders, parent links, curves, loops and audio matched after reopening."<<std::endl;
        auto video=writeMovie(doc,{movie,false,1,frames,page,36,true});
        check(video.status==SequenceStatus::Completed,video.message);
        std::cout<<"Exported eight seconds at 36 fps with audio.\n";
    } catch (const std::exception &e) {
        std::cerr<<e.what()<<'\n';
        return 1;
    }
    return 0;
}
