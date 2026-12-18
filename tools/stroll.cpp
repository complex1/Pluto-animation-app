// Stroll • A letter for the valley. This generator paints the individual
// cels and authors ordinary keys. Playback uses the same project as the editor.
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
#include <cmath>
#include <iostream>
#include <numbers>
#include <stdexcept>

using namespace cel;
namespace {
using P=QPointF;
using Path=QPainterPath;
using Paint=QPainter;
using Brush=QBrush;
constexpr int fps=24, frames=8*fps;
constexpr double tau=2*std::numbers::pi;
const QSize page{1280,720};

void check(bool ok,QString message) {
    if (!ok) throw std::runtime_error(message.toStdString());
}
QColor c(unsigned rgb,int alpha=255) {
    auto v=QColor::fromRgb(rgb);
    v.setAlpha(alpha);
    return v;
}
const QColor ink=c(0x392238), cream=c(0xfff4cc), sun=c(0xffcd4d), cocoa=c(0x743445),
             teal=c(0x2ea7a5), coral=c(0xfb6140), leather=c(0xa74731), plum=c(0x492943);
Brush grad(double top,double bottom,unsigned a,unsigned b) {
    QLinearGradient g(0,top,0,bottom);
    g.setColorAt(0,c(a));
    g.setColorAt(1,c(b));
    return g;
}
void fill(Paint &p,const Path &shape,Brush color,double width=0,QColor edge=ink) {
    p.fillPath(shape,color);
    if (width>0) p.strokePath(shape,QPen(edge,width,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));
}
void line(Paint &p,P a,P b,Brush color,double width) {
    Path path(a);
    path.lineTo(b);
    p.strokePath(path,QPen(color,width,Qt::SolidLine,Qt::RoundCap));
}
void arc(Paint &p,P a,P ctrl,P b,Brush color,double width) {
    Path path(a);
    path.quadTo(ctrl,b);
    p.strokePath(path,QPen(color,width,Qt::SolidLine,Qt::RoundCap));
}
void poly(Paint &p,std::initializer_list<P> pts,Brush color,double width=0,QColor edge=ink) {
    Path shape;
    shape.addPolygon(QPolygonF(pts));
    shape.closeSubpath();
    fill(p,shape,color,width,edge);
}
void oval(Paint &p,double x,double y,double w,double h,Brush color,double width=0,QColor edge=ink) {
    Path shape;
    shape.addEllipse({x,y},w,h);
    fill(p,shape,color,width,edge);
}
void box(Paint &p,double x,double y,double w,double h,double r,Brush color,double width=0,QColor edge=ink) {
    Path shape;
    shape.addRoundedRect({x,y,w,h},r,r);
    fill(p,shape,color,width,edge);
}
void glow(Paint &p,double x,double y,double radius,QColor color) {
    QRadialGradient g(x,y,radius);
    g.setColorAt(0,color);
    color.setAlpha(color.alpha()/3);
    g.setColorAt(.49,color);
    color.setAlpha(0);
    g.setColorAt(1,color);
    oval(p,x,y,radius,radius,g);
}
void diamond(Paint &p,double x,double y,double r,QColor color) {
    Path k({x,y-r});
    for (int i=1;i<=4;++i) k.quadTo(x,y,x+std::sin(i*tau/4)*r*.76,y-std::cos(i*tau/4)*r);
    fill(p,k,color);
}
void pin(Paint &p,double x,double y,double radius) {
    oval(p,x,y,radius,radius,grad(y-radius,y+radius,0xffed88,0xf08e32),1.6,plum);
    oval(p,x-radius*.22,y-radius*.35,radius*.45,radius*.27,cream);
}

// All positions below are local to the named part. Pose drawings only
// contain eyes or mouth, so a costume change leaves the facial acting intact.
void eyes(Paint &p,int phase) {
    for (double x : {-11.,76.}) {
        p.save();
        p.translate(x,x>0?24:26);
        if (x>0) p.scale(.85,.96);
        arc(p,{-13,-27},{-1,-33},{10,-29},c(0x7a3930),3.1);
        if (phase==2 || phase==3) {
            arc(p,{-14,3},{0,phase==2?12.:-15.},{14,1},ink,5.5);
        } else {
            if (phase==1) p.scale(1,.46);
            oval(p,0,0,13,21,grad(-8,21,0x291d30,0x854132),2.5);
            oval(p,2,-3,8.5,15,c(0x25182a));
            arc(p,{-13,-10},{-7,-27},{10,-17},ink,4);
            line(p,{-10,-14},{-17,-18},ink,3.5);
            oval(p,-3,-9,5.2,6.1,Qt::white);
            oval(p,6,7,2.2,2.6,cream);
            arc(p,{-8,11},{0,19},{6,15},c(0xf9a053),2.5);
        }
        p.restore();
    }
}
void mouth(Paint &p,int phase) {
    if (!phase) {
        arc(p,{-11,-1},{0,10},{11,-3},ink,3.6);
    } else if (phase==2) {
        oval(p,0,0,5.2,6.4,c(0x842b3f),2.7);
        arc(p,{-2,2},{0,1},{2,2},c(0xff9e89),2);
    } else {
        Path a({-16,-4});
        a.quadTo(2,1,16,-7); a.cubicTo(15,17,-10,20,-16,-4);
        fill(p,a,c(0x8a263c),3);
        arc(p,{-8,5},{-1,1},{9,4},c(0xff886e),3.6);
        arc(p,{-10,-2},{2,0},{12,-4},cream,2.6);
    }
}
void face(Paint &p) {
    oval(p,-9,10,111,99,grad(-57,105,0xa74932,0x4b1f32),4.6);
    Path a({-60,-38});
    a.cubicTo(-30,-90,99,-71,103,-5);
    a.quadTo(105,17,110,29); a.cubicTo(127,71,88,92,39,96);
    a.cubicTo(-14,101,-69,75,-68,28); a.closeSubpath();
    fill(p,a,grad(-28,90,0xf48d55,0xffd195),4.3);
    arc(p,{-49,59},{20,123},{92,75},c(0xe47957,115),4.4);
    oval(p,-67,45,21,20,grad(25,62,0xffc18e,0xf6946e),3.5);
    arc(p,{-77,46},{-69,33},{-57,48},c(0xc45642),3);
    pin(p,-69,63,5.2);
    for (double x : {-32.,94.}) {
        p.save(); p.translate(x,51);
        if (x>0) p.scale(.68,.92);
        glow(p,0,0,23,c(0xf76454,166));
        oval(p,0,0,17,8,c(0xff7368,119));
        for (int i=-1;i<2;++i) line(p,{i*5.-1,3},{i*5.+1,-1},c(0xcf4b47),1.7);
        p.restore();
    }
    for (double x : {19.,26.,33.,54.,61.}) oval(p,x,44+std::sin(x)*2,1.3,1.4,c(0xb65f44));
    arc(p,{40,40},{48,44},{43,46},c(0xcd604b),2.3);
}
void fringe(Paint &p) {
    Path a({-108,-21});
    a.quadTo(-5,-91,82,-54); a.quadTo(110,-40,104,-2);
    a.quadTo(89,-5,77,-22); a.quadTo(78,-3,56,8);
    a.quadTo(58,-6,49,-16); a.quadTo(33,3,6,3); a.lineTo(16,-14);
    a.quadTo(-33,6,-35,39); a.quadTo(-42,60,-54,62);
    a.quadTo(-51,44,-64,27); a.quadTo(-71,24,-78,31);
    a.quadTo(-100,34,-104,55); a.quadTo(-117,26,-108,-21);
    fill(p,a,grad(-38,66,0x6a2b33,0xb35337),3.6);
    arc(p,{-74,-8},{-52,7},{-52,38},c(0xea8351),4);
    arc(p,{-41,-16},{-50,-6},{-48,2},c(0xe97643),4);
    arc(p,{24,-24},{29,-9},{22,-6},c(0xf18c4a),3.1);
}
void hair(Paint &p) {
    Path a({-75,-27});
    a.cubicTo(-113,9,-103,36,-146,48); a.quadTo(-136,57,-119,59);
    a.quadTo(-125,75,-156,83); a.quadTo(-139,99,-108,94);
    a.quadTo(-115,104,-129,109); a.quadTo(-81,127,-58,97);
    a.quadTo(-62,108,-78,116); a.cubicTo(-13,129,-11,61,-19,18);
    a.closeSubpath();
    fill(p,a,grad(-10,130,0x73323c,0xb65330),4.7);
    arc(p,{-94,56},{-103,80},{-130,85},c(0xfb9758),3);
    arc(p,{-81,73},{-87,90},{-106,103},c(0xdd663d),4);
    arc(p,{-49,75},{-41,88},{-57,105},c(0x692a39),3.6);
}
void hat(Paint &p) {
    // Wool cap with ear flaps, contrasting brim and the post wing emblem.
    for (int side : {-1,1}) {
        p.save(); p.translate(side==1?59:-87,-80); p.scale(side,.99);
        Path ear({-30,-23});
        ear.quadTo(10,-68,32,-72); ear.quadTo(45,-71,44,-18);
        ear.lineTo(37,19); ear.closeSubpath();
        fill(p,ear,grad(-65,4,0xffd167,0xdd5d31),4.5);
        Path inner({-7,-30}); inner.quadTo(7,-45,27,-53);
        inner.quadTo(36,-29,30,-5); inner.closeSubpath();
        fill(p,inner,grad(-55,-9,0xcf5535,0xffac65),2.4,c(0x953637));
        p.restore();
    }
    Path a({-118,-7});
    a.cubicTo(-141,-74,-92,-130,-10,-130);
    a.cubicTo(72,-130,111,-84,108,-39);
    a.quadTo(49,-31,-9,-29);
    a.lineTo(-118,2);
    fill(p,a,grad(-129,4,0xffde78,0xeb7424),4.5);
    arc(p,{-92,-96},{-40,-146},{52,-111},cream,5);
    arc(p,{-65,-50},{-62,-109},{-8,-126},c(0xcf6135),2.3);
    arc(p,{-59,-51},{-53,-106},{-6,-124},c(0xffefab),2.4);
    arc(p,{86,-69},{78,-108},{17,-124},c(0xd76733),2);
    Path band({-122,-52});band.quadTo(-13,-91,107,-64);
    band.lineTo(108,-39);band.quadTo(-13,-69,-119,-19);band.closeSubpath();
    fill(p,band,c(0x318b8d),3.3);
    arc(p,{-120,-45},{-19,-84},{106,-58},c(0x9fd587),3);
    Path brim({-125,-35});
    brim.cubicTo(-57,-64,58,-70,123,-44);
    brim.quadTo(175,-18,118,-11);
    brim.cubicTo(62,-32,-19,-32,-104,6);
    brim.quadTo(-135,16,-125,-35);
    fill(p,brim,grad(-56,6,0xffc455,0xf28423),4.4);
    arc(p,{-103,-3},{21,-53},{118,-20},c(0xa84033),4.1);
    arc(p,{-38,-48},{69,-69},{127,-36},c(0xfff3ae),4.5);
    p.save();p.translate(-68,-46); p.rotate(-15);
    poly(p,{{0,-11},{-47,-26},{-43,-12},{-31,-8},{-38,-6},{-29,4},{-5,11}},cream,3);
    arc(p,{-9,-5},{-19,-7},{-35,-15},c(0xd59e61),2.4);
    oval(p,0,0,19,19,grad(-19,19,0xffed76,0xee8831),3);
    oval(p,0,0,14,14,coral,1.7,c(0xb74032));
    diamond(p,0,0,12,cream);
    p.restore();
}

void jacket(Paint &p) {
    Path a({-50,14});
    a.cubicTo(-71,52,-57,62,-82,103);a.quadTo(-58,124,-5,123);
    a.quadTo(46,126,71,105);
    a.cubicTo(55,59,75,42,37,3);
    a.closeSubpath();
    fill(p,a,grad(24,120,0x42c9ae,0x127188),4.6);
    arc(p,{-74,100},{-4,133},{65,101},c(0x7ddba6),4);
    arc(p,{31,19},{45,56},{37,112},c(0x12526b),3.9);
    arc(p,{44,27},{49,70},{44,111},c(0x88dfb6),2);
    arc(p,{31,18},{63,61},{62,81},c(0xffdd96),3.7);
    for (double y : {49.,77.,101.}) pin(p,28,y,4.7);
    arc(p,{-45,95},{-3,110},{10,91},ink,4.5);
    box(p,-45,73,47,27,10,grad(70,99,0x65c598,0x2b9992),2.8);
    arc(p,{-41,76},{-22,94},{-2,76},c(0x135368),3);
    pin(p,-22,84,3.9);
    line(p,{-33,18},{-49,78},ink,17);
    line(p,{-33,18},{-49,78},leather,11);
}
void scarf(Paint &p) {
    Path a({-69,0});
    a.quadTo(-33,-24,37,-13);a.quadTo(78,-5,58,19);
    a.quadTo(8,49,-64,28);a.quadTo(-93,16,-69,0);
    fill(p,a,grad(-9,28,0xff8036,0xcf243a),4);
    arc(p,{-54,13},{9,36},{47,5},c(0xffac47),5.7);
    arc(p,{-36,22},{1,36},{42,17},c(0x9a2540),2.8);
    oval(p,-61,14,18,16,coral,3.6);
    arc(p,{-67,3},{-53,10},{-53,19},sun,3.4);
}
void ribbon(Paint &p) {
    Path a({-52,2});
    a.cubicTo(-120,5,-142,-43,-228,-12); a.lineTo(-203,3);
    a.lineTo(-214,24);
    a.cubicTo(-155,-4,-132,53,-57,23); a.closeSubpath();
    fill(p,a,grad(-30,30,0xff722c,0xd62839),4);
    arc(p,{-183,-11},{-130,12},{-106,6},c(0xffbe55),4);
    line(p,{-190,-18},{-181,13},sun,6);
    line(p,{-179,-17},{-172,13},cream,2.7);
}
void pack(Paint &p) {
    p.save(); p.translate(-99,59);p.rotate(7);
    box(p,-35,-54,84,110,21,grad(-57,57,0xd57a37,0x913f31),4.8);
    box(p,-39,-52,58,102,16,grad(-52,61,0xffb74d,0xcf5530),3.4);
    box(p,-33,-16,46,65,9,c(0x864036),3);
    p.save(); p.rotate(-14);
    box(p,-40,-10,45,39,3,cream,2.3);
    poly(p,{{-39,-9},{-17,9},{4,-9}},c(0xf6d4a4),2,c(0xa96045));
    oval(p,-17,10,4,4,coral);
    p.restore();
    box(p,-42,11,60,45,11,grad(11,57,0xe27837,0x9e3827),3.4);
    arc(p,{-39,18},{-14,47},{11,20},c(0x612e32),3.2);
    pin(p,-13,33,5.4);
    box(p,-50,-61,74,33,13,c(0xa04029),3.8);
    box(p,-48,-61,69,21,8,c(0xef9240));
    box(p,-8,-63,14,40,3,c(0x673032),3);
    pin(p,0,-33,3.8);
    p.restore();
}
void mitt(Paint &p,bool near) {
    oval(p,0,83,18,19,near?c(0xffbb80):c(0xd98456),4);
    oval(p,13,75,8,10,near?c(0xffb578):c(0xc26b49),2.8);
    Path a({-20,0});
    a.cubicTo(-17,-23,11,-29,20,-4);
    a.quadTo(31,40,21,64);a.lineTo(-14,65);
    a.quadTo(-32,19,-20,0);
    fill(p,a,near?grad(0,66,0x64c9a2,0x1b8092):grad(0,66,0x218a8a,0x144663),4);
    if (near) {
        arc(p,{5,-14},{19,-5},{18,25},c(0xb6e39c),4);
        arc(p,{-18,38},{-10,49},{6,48},c(0x19607a),3);
        oval(p,-1,7,9,9,cream,2.2,ink);
        diamond(p,-1,7,7,coral);
    }
    box(p,-21,55,48,18,6,near?c(0xf8b348):c(0xc57141),3.5);
    line(p,{-15,62},{21,62},near?cream:c(0xf4a455),3);
}

constexpr double length=62.;
void thigh(Paint &p,bool near) {
    line(p,{0,0},{0,length},ink,44);
    line(p,{0,0},{0,length},near?c(0x574061):c(0x392945),36.5);
    if (near) line(p,{13,3},{13,42},c(0x87607a),3.4);
}
void shin(Paint &p,bool near) {
    line(p,{0,0},{0,length},ink,34);
    line(p,{0,0},{0,length},near?c(0xffedbd):c(0xe6ab73),27);
    line(p,{0,-3},{0,7},near?c(0x574061):c(0x392945),37.2);
    box(p,-21,6,42,14,6,near?c(0x473858):c(0x332740),3.2);
    line(p,{-12,28},{12,28},near?coral:leather,5.5);
    line(p,{-11,35},{11,35},near?teal:c(0x155668),4);
}
void boot(Paint &p,bool near) {
    const QColor edge=near?c(0xd07937):c(0x803332);
    Path a({-20,-19});
    a.lineTo(18,-19);a.quadTo(18,-5,31,-5);a.quadTo(50,-4,46,17);
    a.lineTo(-19,17);a.quadTo(-23,1,-20,-19);
    fill(p,a,near?grad(-10,16,0xc56535,0x913a28):grad(-10,16,0x863a38,0x5a2631),3.9);
    box(p,-24,-23,45,13,5,edge,3.3);
    line(p,{8,-6},{23,-8},near?cream:c(0xd3975e),3.5);
    line(p,{13,1},{25,-2},near?cream:c(0xd3975e),3.4);
    arc(p,{30,0},{39,0},{40,7},near?sun:c(0xe3a655),3);
    box(p,-23,13,72,10,4,near?c(0xfaad46):c(0xa84a2b),3.8);
    pin(p,-10,1,4);
}

using Keys=QMap<int,Key>;
template<class F> Keys cycle(int n,F value) {
    Keys result;
    for (int i=0;i<n;++i) result.insert(i,Key{value(i)});
    result.last().loop=n-1;
    return result;
}
Keys wave(double center,double amplitude,int period=24,double phase=0) {
    return cycle(period,[&](int f){return center+amplitude*std::cos(tau*f/period+phase);});
}
Key soft(double v) {
    Key key{v,Ease::Custom};
    key.curve={.31,.01,.65,1,false};
    return key;
}

struct Sheet {
    Document d;
    P center;
    Sheet(QString name,QSize size,int count=frames)
        :d(Document::create(false,size,fps,name,count)),center(size.width()*.5,size.height()*.5) {
        d.layers.clear();
        d.layers.reserve(MaxLayers);
        d.sceneName=name;
    }
    Layer &row(QString name,int parent=0,P pivot={}) {
        auto &r=d.layers.emplaceBack(Layer{d.nextId++,name,true,false,{}});
        r.parentId=parent;
        r.motion.tracks[PivotX].base=pivot.x();
        r.motion.tracks[PivotY].base=pivot.y();
        return r;
    }
    Layer &use(QString id,QString label,P position={},int parent=0,P pivot={}) {
        auto &r=row(label,parent,pivot);
        r.instance.source=id;
        r.motion.tracks[PositionX].base=position.x();
        r.motion.tracks[PositionY].base=position.y();
        return r;
    }
    template<class F>
    void cel(Layer &r,int start,int stop,F draw,P origin={}) {
        QImage image(d.size,QImage::Format_ARGB32_Premultiplied);
        image.fill(Qt::transparent);
        Paint p(&image);
        p.setRenderHint(Paint::Antialiasing);
        p.setPen(Qt::NoPen);
        p.translate(center+origin);
        draw(p);
        p.end();
        auto drawing=d.blankDrawing(start,stop);
        auto &art=drawing.artwork.first();
        art.name=r.name;
        art.pixels.importImage(image);
        art.pixels.tiles.removeIf([](const auto &it) {
            const auto &tile=it.value();
            const auto *begin=reinterpret_cast<const QRgb *>(tile.constBits());
            return std::none_of(begin,begin+tile.width()*tile.height(),[](QRgb v){return qAlpha(v);});
        });
        r.drawings.append(std::move(drawing));
    }
    template<class F>
    Layer &part(QString name,F draw,P origin={},P pivot={},int parent=0) {
        auto &r=row(name,parent,pivot);
        cel(r,0,d.length,draw,origin);
        return r;
    }
    Symbol clip(QString id,QString folder="June") const {
        return {id,d,d.size,fps,folder};
    }
};

Symbol eyeClip() {
    Sheet s("June · Eyes",{240,128},6);
    auto &r=s.row("Blink");
    const int expression[]={0,1,2,2,1,3};
    for (int i=0;i<6;++i) s.cel(r,i,i+1,[&](Paint &p){eyes(p,expression[i]);});
    s.d.markers={{"Look",0,1},{"Blink",1,5},{"Joy",5,6}};
    return s.clip("eyes");
}
Symbol voiceClip() {
    Sheet s("June · Mouth",{80,60},3);
    auto &r=s.row("Expression");
    for (int i=0;i<3;++i) s.cel(r,i,i+1,[i](Paint &p){mouth(p,i);});
    s.d.markers={{"Smile",0,1},{"Laugh",1,2},{"Whistle",2,3}};
    return s.clip("mouth");
}
Symbol headClip() {
    Sheet s("June · Head",{364,330});
    auto &eye=s.use("eyes","Eyes · Poses");
    auto &lip=s.use("mouth","Mouth · Poses",{39,68});
    auto set=[](Layer &layer,int f,int index,QString name) {
        layer.instance.time.insert(f,TimeKey{index,index+1,1,false,false,name});
    };
    set(eye,0,0,"Look");
    for (int f : {17,69,151}) {
        check(placeTime(eye.instance,{"Blink",1,5},f,fps,fps),"Blink marker");
        set(eye,f+4,0,"Look");
    }
    set(eye,113,5,"Joy"); set(eye,126,0,"Look");
    eye.motion.tracks[PositionY].keys={{0,soft(0)},{27,soft(0)},{35,soft(-6)},{70,soft(-3)},
                                        {95,soft(1)},{127,soft(-3)},{147,soft(0)},{191,{0}}};
    set(lip,0,0,"Smile"); set(lip,32,2,"Whistle"); set(lip,58,0,"Smile");
    set(lip,83,1,"Laugh"); set(lip,129,0,"Smile"); set(lip,157,2,"Whistle"); set(lip,174,0,"Smile");
    s.part("Fox cap",hat,{},P(4,-30)).motion.tracks[Rotation].keys=wave(.2,.99,12,.9);
    s.part("Fringe",fringe,{},P(2,-30)).motion.tracks[Rotation].keys=wave(0,2.1,12,.6);
    s.part("Freckles",face);
    s.part("Loose hair",hair,{},P(-65,10)).motion.tracks[Rotation].keys=wave(3,8,12,1.);
    return s.clip("head");
}

// Foot positions are fixed in trail space for half a cycle. Solve the two
// joint angles at authoring time and keep the resulting keys editable.
struct Stride { double upper,lower,boot; };
Stride stride(int f) {
    const double u=(f-12)/12.,lift=f<=12 ? 0 : std::sin(u*tau/2);
    const double x=f<=12 ? 48-f*8 : -48+96*(6*u*u-4*u*u*u-u);
    const double y=214-lift*31-(99+5*std::cos(f*tau/12));
    const double spread=std::acos(std::clamp(std::hypot(x,y)/(2*length),0.,1.));
    const double tilt=std::atan2(x,y);
    const double upper=-(tilt+spread)*360/tau;
    const double lower=spread*720/tau;
    const double roll=lift*(32-59*u);
    return {upper,lower,roll-upper-lower};
}
void leg(Sheet &s,bool near) {
    const QString label=near?"Right":"Left";
    auto limb=[&](auto fn,QString joint,double y) -> Layer & {
        return s.part(label+" · "+joint,[=](Paint &p){fn(p,near);},P(0,y),P(0,y));
    };
    auto &foot=limb(boot,"Boot",99+2*length);
    auto &calf=limb(shin,"Sock",99+length);
    auto &top=limb(thigh,"Trouser",99);
    foot.parentId=calf.id;
    calf.parentId=top.id;
    top.motion.tracks[PositionY].keys=wave(0,5,12);
    for (int f=0;f<24;++f) {
        const auto a=stride((near?f:f+12)%24);
        top.motion.tracks[Rotation].keys.insert(f,Key{a.upper});
        calf.motion.tracks[Rotation].keys.insert(f,Key{a.lower});
        foot.motion.tracks[Rotation].keys.insert(f,Key{a.boot});
    }
    for (auto *r : {&foot,&calf,&top}) {
        r->stack.depth=1;
        r->drawings.first().end=24;
    }
}
Symbol walkClip() {
    Sheet s("June · Walk",{516,576});
    auto &head=s.use("head","June · Head",{14,-106},0,P(1,88));
    auto &chest=s.row("Body · Rise");
    chest.transformOnly=true;
    chest.motion.tracks[PositionY].keys=wave(0,5,12);
    head.parentId=chest.id;
    head.motion.tracks[Rotation].keys={{0,soft(-1)},{24,soft(3)},{43,soft(-8)},
        {72,soft(-4)},{95,soft(3)},{117,soft(-4.5)},{141,soft(-2)},{171,soft(4)},{191,{-1}}};
    head.motion.tracks[PositionY].keys=wave(-106,2,12,-.7);
    auto arm=[&](bool near) {
        P shoulder(near?-44:38,26);
        auto &r=s.part(near?"Right · Sleeve":"Left · Sleeve",[=](Paint &p){mitt(p,near);},
                       shoulder,shoulder,chest.id);
        r.motion.tracks[Rotation].keys=wave(near?5:-6,near?44:-44,24,-.36);
    };
    s.part("Scarf · Knot",scarf,{},P(-35,0),chest.id);
    arm(true);
    s.part("Coat",jacket,{},{},chest.id);
    arm(false);
    s.part("Post bag",pack,{},P(-73,28),chest.id).motion.tracks[Rotation].keys=wave(0,3.8,12,.4);
    s.part("Scarf · Tail",ribbon,{},P(-57,16),chest.id).motion.tracks[Rotation].keys=wave(3,6,16,.9);
    auto &g=s.row("Steps · 24 frames");
    g.stack.group=true;
    g.playback=GroupPlayback{0,24,0,Playback::Loop};
    leg(s,true);
    leg(s,false);
    auto &shadow=s.part("Shoe shadow",[](Paint &p) {
        oval(p,3,240,106,11,c(0x632e43,50));
        oval(p,4,239,81,8,c(0x601e38,60));
    },{},P(0,240));
    shadow.motion.tracks[ScaleX].keys=wave(83,17,12);
    return s.clip("walk");
}

void cloud(Paint &p,double x,double y,double scale) {
    p.save();p.translate(x,y);p.scale(scale,scale);
    constexpr double puff[][3]={{-114,2,18},{-88,-7,30},{-36,-25,46},{-2,-48,59},{46,-23,39},
                               {77,-23,30},{105,-8,29},{142,-2,18},{166,4,10}};
    for (const auto &a : puff) oval(p,a[0],a[1],a[2]*1.14,a[2],cream);
    for (const auto &a : puff) oval(p,a[0]-2,a[1]+7,a[2]*1.07,a[2]*.94,c(0xffe6bc));
    for (const auto &a : puff) oval(p,a[0]+9,a[1]+18,a[2],a[2]*.75,c(0xf7d2b9));
    oval(p,32,20,222,15,c(0xf9dfbe));
    oval(p,-98,40,70,4,cream);
    oval(p,-170,7,46,5,c(0xffecbe));
    p.restore();
}
void pine(Paint &p,double x,double y,double h,QColor dark,QColor bright) {
    p.save();p.translate(x,y);p.scale(h/100,h/100);
    line(p,{0,0},{0,-88},dark,5);
    for (int i=0;i<4;++i) {
        const double tip=-100+i*16,w=10+i*3.;
        poly(p,{{0,tip},{w,tip+38},{0,tip+34},{-w,tip+39}},dark);
        poly(p,{{0,tip},{w,tip+38},{1,tip+25}},bright);
    }
    p.restore();
}
void peak(Paint &p,double x,double y,double w,double h,QColor shade,QColor lit,QColor ridge) {
    p.save(); p.translate(x,y);p.scale(w/200,h/100);
    poly(p,{{-110,100},{-66,58},{-48,57},{-41,38},{-28,33},{-4,4},{0,0},{28,31},
            {38,31},{65,70},{91,77},{123,100}},shade);
    poly(p,{{0,0},{28,31},{38,31},{65,70},{91,77},{123,100},{65,100},{28,72},
            {31,83},{-2,48},{6,51},{-4,28},{4,33}},lit);
    poly(p,{{0,0},{28,31},{38,31},{47,45},{28,34},{23,38},{10,22},
            {9,36},{-4,17},{-18,33},{-17,24},{-27,32}},ridge);
    poly(p,{{-8,32},{-17,48},{-15,44},{-30,71},{-23,51}},lit);
    p.restore();
}
void home(Paint &p,double x,double y,double scale,int variant) {
    p.save(); p.translate(x,y); p.scale(scale,scale);
    const QColor roof=variant%2?c(0xb75a42):c(0x486573);
    box(p,-29,-51,7,31,1,c(0xb05b44));
    box(p,-33,-30,68,32,0,c(0xffd398));
    box(p,-33,-30,31,32,0,c(0xd8875e));
    poly(p,{{-39,-28},{-22,-49},{22,-49},{40,-28}},roof);
    poly(p,{{-7,-26},{16,-49},{38,-26}},cream);
    line(p,{-7,-28},{16,-49},c(0x934543),3);
    line(p,{16,-49},{39,-28},coral,4);
    for (double dx : {-26.,-14.,4.,24.}) {
        box(p,dx,-22,6,8,1,c(0x483d53));
        box(p,dx,-21,3,4,1,sun);
    }
    box(p,13,-13,8,14,3,c(0x784044));
    box(p,-7,-2,47,3,1,c(0x944737));
    p.restore();
}
void valley(Paint &p) {
    QRandomGenerator rng(887903);
    auto random=[&]{return rng.generateDouble();};
    QLinearGradient sky(0,-30,0,399);
    sky.setColorAt(0,c(0x2389af));sky.setColorAt(.44,c(0x8ed6d0));sky.setColorAt(1,c(0xffdc99));
    p.fillRect(QRect(0,0,1280,720),sky);
    glow(p,902,118,387,c(0xffefa1,195));
    glow(p,905,117,180,c(0xffc954,208));
    oval(p,905,117,67,67,c(0xfff5bc,172));
    oval(p,905,117,61,61,c(0xfff7c9));
    cloud(p,170,152,1.17);
    cloud(p,430,189,.49);
    cloud(p,774,204,.69);
    cloud(p,1177,153,.95);
    for (double x : {154.,315.,813.,1031.,1113.})
        oval(p,x,85+32*std::sin(x),32+std::abs(std::cos(x))*54,3,c(0xffffde,178));
    for (int i=0;i<45;++i) {
        const double x=random()*1280, y=random()*228;
        oval(p,x,y,random()*17+2,1.1,c(0xffffdf,78));
    }
    for (P top : {P(-25,91),P(85,164),P(244,206),P(426,149),P(589,197),P(809,170),P(949,222),P(1210,113)})
        peak(p,top.x(),top.y(),525,374-top.y(),c(0x8b93ad),c(0xe5a09b),cream);
    peak(p,198,153,554,221,c(0x636f96),c(0xc38c97),c(0xffe9ce));
    peak(p,745,248,331,126,c(0x7c89a2),c(0xffc59c),cream);
    peak(p,1290,143,659,231,c(0x716b93),c(0xd48783),c(0xfff5d9));
    for (int i=0;i<64;++i) {
        const double x=random()*1280, y=235+random()*125;
        oval(p,x,y,2+random()*110,1.3+random()*3,c(0xffe3af,50));
    }
    // Scalloped foothills recede into the warm light over the lake.
    for (int i=0;i<3;++i) {
        Path terrain({-40,417});
        for (int x=-40;x<=1321;x+=4) {
            double y=283+30*i+32*std::cos(x*.008+i)+17*std::sin(x*.018-i)+random()*7;
            if (x<220) y-=(220-x)*.34;
            terrain.lineTo(x,y);
        }
        terrain.lineTo(1320,417);
        fill(p,terrain,i==0?grad(224,378,0x557396,0xa4b9b0):
                      i==1?grad(237,387,0x3d697a,0x6f9d96):grad(293,400,0x296572,0x62a58f));
    }
    for (int i=0;i<68;++i) {
        const double x=random()*1280;
        pine(p,x,394,random()*41+21,c(0x407a78),c(0x75a484));
    }
    for (int i=0;i<15;++i) home(p,60+random()*367,377+random()*14,.33+random()*.37,i);
    p.fillRect(QRect(0,394,1280,170),grad(394,564,0xb5ddd0,0x368991));
    for (int i=0;i<315;++i) {
        const double x=random()*1280,y=394+random()*134;
        oval(p,x,y,random()*53+4,random()*1.95,(i%3)?c(0xe5f7ca,144):c(0x338c99,105));
    }
    glow(p,902,280,356,c(0xffdc98,140));
    for (int i=0;i<78;++i) {
        const double x=900+(random()-.5)*228,y=397+random()*110;
        oval(p,x,y,random()*31,random()*2.9,c(0xffefa0,181));
        if (i%21==0) diamond(p,x,y,8,cream);
    }
    // Mill hill, red-tiled hamlet and the cypress-lined switchback.
    Path ridge({728,456});
    ridge.quadTo(826,434,884,387);ridge.quadTo(977,301,1129,330);
    ridge.quadTo(1204,349,1280,257);ridge.lineTo(1280,543);ridge.lineTo(805,543);
    fill(p,ridge,grad(322,491,0xb5bc5b,0x246c66));
    for (int i=0;i<21;++i) {
        const double x=1074+random()*266;
        pine(p,x,384-random()*31,66+random()*75,c(0x295d5e),c(0x669559));
    }
    for (int i=0;i<10;++i)
        home(p,916+i*45,375+19*std::sin(i*1.4),.77+random()*.61,i+1);
    Path glade({824,444});
    glade.quadTo(970,351,1120,384); glade.quadTo(1240,407,1284,359);
    glade.lineTo(1284,534);glade.lineTo(824,534);
    fill(p,glade,grad(390,504,0xa2bb59,0x406d51));
    arc(p,{1030,364},{1012,395},{1112,398},c(0xe6c985),7);
    arc(p,{1112,398},{1213,398},{1090,452},c(0xf2ce77),12);
    for (double x : {814.,879.,915.,1176.,1245.,1262.})
        pine(p,x,445,62+random()*53,c(0x1e5454),c(0x447d58));
    // A cluster of pines on the near shore.
    for (int i=0;i<17;++i) {
        const double x=random()*230;
        pine(p,x,466,62+random()*113,c(0x21555d),c(0x3b8166));
    }
    for (int i=0;i<5700;++i) {
        const double x=random()*1280,y=random()*491;
        oval(p,x,y,1.4,.8,i%2?c(0xffe2a3,16):c(0x24224a,10));
    }
    for (int i=0;i<2;++i) {
        Path turf({-5,541});
        for (int x=0;x<=1282;x+=2)
            turf.lineTo(x,433+31*i+random()*13+28*std::sin(x*.0061-i*.36));
        turf.lineTo(1282,541);
        fill(p,turf,i?grad(436,523,0x52974c,0x9dba58):grad(418,500,0x286457,0x41945b));
    }
}
void mill(Paint &p) {
    poly(p,{{-35,92},{-24,-2},{24,-2},{37,92}},grad(2,87,0xf0ad72,0xffe6b2),2.5,c(0x764453));
    poly(p,{{-35,92},{-24,-2},{-6,0},{-10,92}},c(0xc67e66));
    for (double y : {19.,47.}) {
        box(p,5,y,10,14,3,c(0x693942));
        box(p,6,y+2,6,6,2,c(0xffd460));
    }
    box(p,-11,66,20,26,8,c(0x75424a));
    arc(p,{-38,1},{-4,-72},{36,0},c(0x894042),4.3);
    poly(p,{{-37,0},{-4,-40},{36,0}},grad(-39,2,0xff9663,0x993947),2,c(0x7a3844));
    line(p,{-36,1},{35,1},c(0x513249),4.8);
    line(p,{-19,92},{37,92},c(0x936550),4);
}
void sails(Paint &p) {
    for (int i=0;i<4;++i) {
        p.save();p.rotate(90*i);
        poly(p,{{1,-25},{-10,-29},{-20,-92},{0,-92}},grad(-94,-25,0xffedbc,0xde9b64),2,c(0x754049));
        for (int j=0;j<5;++j) line(p,{0.,-34.-13*j},{-11.-j*2.,-34.-13*j},c(0x9f513d),1.6);
        line(p,{0,0},{0,-101},c(0x583746),4);
        line(p,{1,0},{1,-101},c(0xb57255),1.4);
        p.restore();
    }
    pin(p,0,0,9);
}
void bloom(Paint &p,double x,double y,double h,QColor color) {
    p.save();p.translate(x,y);
    p.scale(h/30.,h/30.);
    arc(p,{-6,31},{6,13},{0,0},c(0x376f4c),2.7);
    for (int i=0;i<5;++i) {
        p.rotate(72);
        oval(p,0,-5.5,3.9,6.2,color);
    }
    oval(p,0,0,4,4,c(0xb64f2d));
    oval(p,1,-1,2,2,sun);
    p.restore();
}
Symbol trail() {
    Sheet s("Marigold road",{1280,288},1);
    s.part("Roadside",[](Paint &p) {
        QRandomGenerator rng(425813);
        auto random=[&]{return rng.generateDouble();};
        p.fillRect(QRect(0,81,1280,209),grad(81,288,0xfccc73,0xd18b4b));
        p.fillRect(QRect(0,60,1280,33),grad(60,95,0x839e48,0xc6ba57));
        for (int i=0;i<1600;++i) {
            const double x=random()*1280,y=49+random()*41;
            line(p,{x,y},{x-6+random()*7,y+10},i%3?c(0x9bb04e):c(0xe5cf51),1+random()*5);
        }
        for (int i=0;i<119;++i) {
            const double x=random()*1280, y=37+random()*29;
            bloom(p,x,y,4+random()*17,i%3?cream:coral);
        }
        for (int i=0;i<550;++i) {
            const double x=random()*1280,y=98+random()*110;
            oval(p,x,y,random()*27+1,random()*2.7,i%3?c(0xffe795,126):c(0xae5e32,110));
        }
        for (int i=0;i<37;++i) {
            const double x=10+random()*1260,y=103+random()*91;
            oval(p,x,y+3,14,2,c(0xaf5239,118));
            oval(p,x,y,8,4,c(0xbf7146));
            arc(p,{x-6,y-2},{x+1,y-6},{x+6,y-2},c(0xffdc84),2.4);
        }
        Path shade({0,289});
        for (int x=0;x<=1281;x+=2)
            shade.lineTo(x,204+11*std::sin(x*tau/320)+random()*10);
        shade.lineTo(1280,289);
        fill(p,shade,grad(201,282,0x74913a,0x103c43));
        for (int i=0;i<2050;++i) {
            const double x=random()*1280,y=213+random()*85+11*std::sin(x*tau/320);
            const double h=random()*25;
            const QColor leaf=i%4==0?c(0xfac94e):i%4==1?c(0x6eac46):i%4==2?c(0x2b714d):c(0x184f4a);
            poly(p,{{x-4,y},{x+4,y},{x+11,y-h}},leaf);
        }
        for (int i=0;i<127;++i) {
            const double x=random()*1280,y=205+random()*85;
            bloom(p,x,y,12+random()*45,i%3==0?c(0xff6730):i%3==1?c(0xffc536):cream);
        }
    },-s.center);
    auto source=s.clip("trail","Valley");
    source.image=true;
    return source;
}

Symbol butterfly() {
    Sheet s("Lemon wings",{112,96},48);
    auto &g=s.row("Wings · Ping-pong");
    g.stack.group=true;
    g.playback=GroupPlayback{0,5,0,Playback::PingPong};
    for (int side : {-1,1}) {
        auto &w=s.part(side==1?"Right wing":"Left wing",[&](Paint &p){
            p.scale(side,1);
            Path shape({0,0});
            shape.cubicTo(45,-69,64,-19,31,-4);
            shape.cubicTo(52,23,7,37,0,6);shape.closeSubpath();
            fill(p,shape,grad(-30,29,0xffef6e,0xf35727),3,c(0x5b2c3f));
            arc(p,{8,-3},{16,-16},{33,-23},cream,3);
            oval(p,34,-16,4,4,cream);
            oval(p,24,9,5.5,5.5,c(0x9c3745));
            oval(p,25,8,2.8,2.8,cream);
        });
        w.stack.depth=1;
        w.drawings.first().end=5;
        w.motion.tracks[ScaleX].keys={{0,{27,Ease::Sine}},{4,{99}}};
        w.motion.tracks[Rotation].keys={{0,{-21.*side,Ease::Sine}},{4,{4.*side}}};
    }
    s.part("Body",[](Paint &p){
        oval(p,0,0,4,16,plum);
        arc(p,{0,-9},{0,-23},{9,-22},plum,2);
        arc(p,{0,-9},{-3,-23},{-11,-21},plum,2);
    });
    return s.clip("wings","Valley");
}

AudioClip score(bool flute);
Document shot() {
    Sheet s("Stroll",page);
    auto &doc=s.d;
    doc.sceneName="A letter for the valley";
    doc.assetFolders={"June","Valley","Music"};
    doc.symbols={walkClip(),headClip(),eyeClip(),voiceClip(),butterfly(),trail()};
    // Stance advances 8 pixels per frame. Three come from June travelling
    // right and five from the road scrolling left under the tracking camera.
    auto &june=s.use("walk","June · Walk");
    june.motion.tracks[PositionX].keys={{0,{-286}},{191,{287}}};
    auto &lemon=s.use("wings","Lemon · Scout");
    lemon.instance.offset=5;
    lemon.motion.tracks[PositionX].keys={{0,soft(109)},{43,soft(-24)},{93,soft(222)},
                                        {148,soft(447)},{191,{494}}};
    lemon.motion.tracks[PositionY].keys={{0,soft(-38)},{43,soft(-191)},{89,soft(-44)},
                                        {128,soft(-165)},{164,soft(-205)},{191,{-98}}};
    lemon.motion.tracks[Rotation].keys=wave(11,18,28);
    lemon.motion.tracks[ScaleX].base=lemon.motion.tracks[ScaleY].base=80;
    auto &moth=s.use("wings","Lemon · Companion");
    moth.instance.offset=3;
    moth.motion.tracks[PositionX].keys={{0,soft(-546)},{50,soft(-381)},{120,soft(-269)},{191,{-104}}};
    moth.motion.tracks[PositionY].keys={{0,soft(50)},{42,soft(-56)},{107,soft(-75)},
                                       {158,soft(-143)},{191,{-92}}};
    moth.motion.tracks[ScaleX].base=moth.motion.tracks[ScaleY].base=47;
    moth.motion.tracks[Rotation].keys=wave(-13,18,38);
    auto &breeze=s.part("Pollen",[](Paint &p){
        QRandomGenerator rng(16499);
        for (int i=0;i<70;++i) {
            const double x=rng.generateDouble()*1280-640,y=rng.generateDouble()*390-216;
            const double radius=rng.generateDouble()*2.3;
            glow(p,x,y,7*radius,c(0xffec88,125));
            oval(p,x,y,radius,radius,c(0xfffdb5,187));
            if (i%13==0) diamond(p,x,y,6,cream);
        }
    });
    breeze.motion.tracks[PositionX].keys={{0,{185}},{191,{-152}}};
    breeze.motion.tracks[PositionY].keys=wave(-8,19,76);
    breeze.motion.tracks[Opacity].keys=wave(72,28,65);
    for (int i=0;i<2;++i) {
        auto &r=s.use("trail",i?"Road · East":"Road · West",P(0,216));
        r.motion.tracks[PositionX].keys={{0,{i*1280.}},{191,{i*1280.-955}}};
    }
    const P axle{385,-92};
    auto &millSails=s.part("Windmill · Sails",sails,axle,axle);
    millSails.motion.tracks[Rotation].keys={{0,{23}},{191,{294}}};
    s.part("Windmill",mill,axle);
    auto &birds=s.part("Swallows",[](Paint &p) {
        for (P bird : {P(-51,40),P(0,0),P(38,15),P(-22,13),P(24,-21)}) {
            p.save(); p.translate(bird);
            const QColor blue=c(0x315072);
            arc(p,{-12,-6},{-4,-5},{0,1},blue,2.3);
            arc(p,{0,1},{2,-5},{10,-7},blue,2.2);
            p.restore();
        }
    });
    birds.motion.tracks[PositionX].keys={{0,{-591}},{191,{-91}}};
    birds.motion.tracks[PositionY].keys={{0,soft(-201)},{98,soft(-290)},{191,{-257}}};
    s.part("Valley",valley,-s.center);
    doc.audio={score(true),score(false)};
    for (int i=0;i<doc.audio.size();++i) {
        const auto &audio=doc.audio[i];
        doc.audioAssets.append(AudioAsset{i?"post":"whistle",audio.name,"Music",audio.pcm});
    }
    check(doc.valid(),"Invalid scene");
    return doc;
}

// Original eight-second tune, four bars at 120 bpm. The two parts remain
// independent PCM assets and can be re-used on another scene.
AudioClip score(bool flute) {
    const int n=frameSample(frames,fps);
    QVector<double> samples(n);
    auto note=[&](int at,int midi,double volume,int duration) {
        const int start=frameSample(at,fps),span=frameSample(duration,fps);
        const double hz=440*std::exp2((midi-69)/12.);
        for (int i=0;i<span && start+i<n;++i) {
            const double t=double(i)/SampleRate;
            const double a=tau*hz*t;
            const double envelope=(1-std::exp(-t*(flute?61:230)))*
                std::min(1.,double(span-i)/(flute?3100:720));
            if (flute) {
                const auto pitch=a+.13*std::sin(tau*5*t)-.8*(1.-std::exp(-t*60));
                samples[start+i]+=volume*envelope*(std::sin(pitch)+.16*std::sin(2*pitch)
                                     +.073*std::sin(3*pitch))*std::exp(-.62*t);
            } else {
                const double harmonics=.43*std::sin(2*a)+.2*std::sin(3.002*a)+.081*std::sin(4.004*a);
                samples[start+i]+=volume*envelope*(std::sin(a)+harmonics*std::exp(-5*t))*std::exp(-7*t);
            }
        }
    };
    if (flute) {
        constexpr int tune[][4]={{71,74,76,0},{74,71,69,67},{69,71,74,76},{79,0,78,0},
                                 {76,74,71,0},{72,71,69,67},{69,74,66,69},{67,0,0,0}};
        for (int i=0;i<8;++i) for (int j=0;j<4;++j) if (const int k=tune[i][j]) {
            const int len=i==7?21:j<3 && !tune[i][j+1]?11:6;
            note(24*i+6*j,k,.133,len);
        }
    } else {
        constexpr int chords[][4]={{43,55,59,62},{40,55,59,64},{45,57,60,64},{38,57,62,66},
                                    {40,55,59,64},{36,55,60,64},{38,57,62,66},{43,55,59,62}};
        for (int i=0;i<8;++i) {
            note(i*24,chords[i][0],.17,22);
            note(i*24+6,chords[i][1],.092,14);
            note(i*24+12,chords[i][2],.084,11);
            note(i*24+12,chords[i][3],.072,11);
            note(i*24+18,chords[i][1],.069,10);
        }
        QRandomGenerator rng(27951);
        for (int at=0;at<frames;at+=12) {
            double low=0;
            const int start=frameSample(at,fps);
            for (int i=0;i<6800;++i) {
                const double t=double(i)/SampleRate;
                low=low*.77+(rng.generateDouble()-.5)*.46;
                const double heel=.081*std::sin(tau*t*(152-580*t))*std::exp(-37*t);
                const double gravel=.19*low*std::exp(-31*t);
                samples[start+i]+=std::min(1.,i/65.)*(heel+gravel);
            }
        }
    }
    QByteArray pcm(2*n,'\0');
    for (int i=0;i<n;++i) {
        constexpr int delay=SampleRate/7;
        const double echo=i>=delay?samples[i-delay]*.12:0;
        const double value=(samples[i]+echo)*std::min(1.,double(n-i)/5700);
        qToLittleEndian<qint16>(qRound(32767*value),pcm.data()+i*2);
    }
    return {flute?"June’s whistle":"Trail strings and footsteps",pcm,0,0,n};
}
} // namespace

int main(int argc,char **argv) {
    QCoreApplication app(argc,argv);
    try {
        check(argc==2,"Pass a fresh output directory");
        QDir out(app.arguments()[1]);
        const auto project=out.filePath("Stroll.celproj"),movie=out.filePath("Stroll.mp4");
        check(!QFileInfo::exists(project) && !QFileInfo::exists(movie),"The sample already exists here");
        Project original{shot(),{},0};
        QString error;
        check(save(project,original,error),error);
        auto opened=load(project,error);
        check(opened && !opened->legacy && !opened->recovered,error);
        const auto &doc=opened->doc;
        check(doc.symbols.size()==6 && doc.audio==original.doc.audio &&
              doc.audioAssets==original.doc.audioAssets && doc.assetFolders==original.doc.assetFolders,
              "Asset mismatch");
        for (const auto &source : original.doc.symbols) {
            const auto *copy=doc.symbol(source.id);
            check(copy && copy->folder==source.folder && copy->scene.layers.size()==source.scene.layers.size(),
                  "Symbol mismatch");
            for (int i=0;i<source.scene.layers.size();++i) {
                const auto &a=source.scene.layers[i],&b=copy->scene.layers[i];
                check(a.instance==b.instance && a.motion==b.motion && a.playback==b.playback,"Timing mismatch");
            }
        }
        QSet<QByteArray> distinct;
        for (int f=0;f<frames;++f) {
            const auto image=doc.image(f);
            check(!image.isNull() && image==original.doc.image(f),QString("Mismatch on frame %1").arg(f+1));
            distinct.insert(QCryptographicHash::hash(QByteArrayView(
              reinterpret_cast<const char *>(image.constBits()),image.sizeInBytes()),QCryptographicHash::Sha256));
        }
        check(distinct.size()==frames,"Repeated frames");
        std::cout<<frames<<" distinct frames matched after reopening with six visual assets, two audio assets, "
                            "three folders, nested placements, group timing and motion keys."<<std::endl;
        auto video=writeMovie(doc,{movie,false,1,frames,page,36,true});
        check(video.status==SequenceStatus::Completed,video.message);
        std::cout<<"Exported eight seconds at 36 fps with audio.\n";
    } catch (const std::exception &error) {
        std::cerr<<error.what()<<'\n';
        return 1;
    }
    return 0;
}
