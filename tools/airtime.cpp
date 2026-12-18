// Airtime • Moonbeam Radio. Original art, dialogue and music. The Mac-only
// sample authoring tool runs say into temporary audio files, without playback.
// Run "airtime <new folder>" to build the portable Pluto sample and film.
#include "movie.h"
#include "session.h"
#include "sound.h"
#include "video.h"
#include <QGuiApplication>
#include <QProcess>
#include <QTemporaryDir>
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
const QColor ink=c(0x2b1939), cream=c(0xfff6d0), sun=c(0xffce5f), aqua=c(0x58e0cd), coral=c(0xff5d56), white=c(0xfffcf5);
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
    Symbol clip(QString id,QString folder="Pip") const {
        return {id,d,d.size,fps,folder};
    }
};

void label(Paint &p,QString text,P center,int pixels,QColor color) {
    QFont font("Avenir Next");
    font.setPixelSize(pixels);
    font.setWeight(QFont::Black);
    font.setLetterSpacing(QFont::AbsoluteSpacing,pixels*.045);
    Path glyphs;
    glyphs.addText(0,0,font,text);
    glyphs.translate(center-glyphs.boundingRect().center());
    fill(p,glyphs,color);
}
void star(Paint &p,P center,double r,QColor color,double edge=0) {
    Path shape;
    for (int i=0;i<10;++i) {
        const double a=tau*i/10;
        P pos=center+P(std::sin(a),-std::cos(a))*r*(i%2?.54:1.);
        if (i) shape.lineTo(pos);
        else shape.moveTo(pos);
    }
    shape.closeSubpath();
    fill(p,shape,color,edge);
}
void crescent(Paint &p,P center,double r,QColor color) {
    Path disk,hole;
    disk.addEllipse(center,r,r);
    hole.addEllipse(center+P(.41,-.32)*r,r*.9,r*.9);
    fill(p,disk-hole,color);
}

// Pip's portrait. Both ears travel independently beneath the headset.
void ear(Paint &p) {
    Path shape({-29,46});
    shape.cubicTo(-70,8,-54,-107,-23,-94);
    shape.quadTo(29,-85,58,-12);
    shape.closeSubpath();
    fill(p,shape,grad(-85,12,0xfff6d1,0xfeb578),6);
    Path inside({-24,18});
    inside.cubicTo(-40,-12,-39,-83,-16,-68);
    inside.quadTo(24,-44,31,-14);
    fill(p,inside,grad(-69,0,0x48233c,0xac424a));
    arc(p,{-17,-44},{-9,-42},{-4,-29},c(0xff9579),6);
    arc(p,{-20,-83},{-35,-92},{-39,-63},white,5);
}
void phones(Paint &p) {
    p.rotate(-8);
    box(p,-32,-70,64,138,29,grad(-59,68,0x69445a,0x31233c),6);
    box(p,-43,-63,51,119,25,grad(-59,58,0x99ffe2,0x22758b),5);
    box(p,-40,-45,37,85,17,grad(-42,37,0x35526e,0x243253),4);
    line(p,{-30,-28},{-30,10},aqua,5);
    oval(p,-19,0,20,23,c(0x874847),4);
    oval(p,-16,-2,16,18,sun,3);
    diamond(p,-16,-2,14,cream);
    arc(p,{-34,-44},{-24,-60},{-11,-54},white,4);
    box(p,-23,-89,33,33,10,sun,5);
    line(p,{-18,-78},{5,-78},cream,3);
}
void face(Paint &p) {
    Path head({-171,-4});
    head.cubicTo(-171,-200,159,-211,171,-4);
    head.quadTo(192,6,196,37);head.lineTo(174,29);
    head.quadTo(194,48,189,77);head.lineTo(170,65);
    head.cubicTo(149,160,-149,160,-170,65);
    head.lineTo(-189,77);head.quadTo(-194,48,-174,29);
    head.lineTo(-196,37);head.quadTo(-192,6,-171,-4);
    head.closeSubpath();
    fill(p,head,grad(-148,140,0xffc34a,0xcd3637),6);
    p.save();
    p.setClipPath(head);
    oval(p,0,-61,164,139,grad(-137,50,0xff9236,0xec4434));
    Path bib({-218,15});
    bib.cubicTo(-113,-45,-108,107,-45,50);
    bib.quadTo(0,8,45,50);
    bib.cubicTo(108,107,113,-45,218,15);
    bib.lineTo(203,164); bib.lineTo(-210,171);
    fill(p,bib,grad(36,133,0xfffee0,0xffcd94));
    for (int side:{-1,1}) {
        p.save();p.scale(side,1);
        Path patch({39,2});
        patch.cubicTo(36,-44,96,-67,118,-22);
        patch.quadTo(127,16,166,37); patch.lineTo(143,38);
        patch.quadTo(92,41,76,74); patch.quadTo(46,59,39,2);
        fill(p,patch,grad(-38,66,0x512036,0x9b3740));
        arc(p,{50,-56},{63,-78},{89,-65},c(0xffbd66),19);
        arc(p,{50,-59},{63,-82},{89,-68},cream,17);
        glow(p,124,59,39,c(0xff6858,182));
        oval(p,124,58,25,12,c(0xff7966,139));
        for (int i=0;i<3;++i) line(p,{108.+10*i,62},{113.+10*i,54},c(0xe75352),3);
        for (P pt : {P(135,-34),P(141,-22),P(129,-22)}) oval(p,pt.x(),pt.y(),3,3,sun);
        p.restore();
    }
    arc(p,{-164,79},{-16,197},{165,79},c(0xffac71,110),11);
    p.restore();
    p.strokePath(head,QPen(ink,5,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));
    oval(p,0,55,55,36,cream);
    for (int i : {-1,1})
        for (P pt : {P(32,47),P(42,51),P(38,59)}) oval(p,pt.x()*i,pt.y(),2.1,2.1,c(0xc17d54));
    Path nose({-20,36});
    nose.cubicTo(-27,18,25,18,20,36);
    nose.quadTo(1,63,-20,36);
    fill(p,nose,grad(28,47,0x603044,0x341d35),3);
    oval(p,-6,30,7,3,c(0xffbbc5));
    Path tuft({-56,-110});
    tuft.quadTo(-62,-155,-33,-173);tuft.quadTo(-29,-150,-17,-148);
    tuft.quadTo(2,-191,55,-170);tuft.quadTo(30,-157,27,-139);
    tuft.quadTo(57,-152,73,-118);
    fill(p,tuft,grad(-166,-108,0xffac41,0xff9236),5);
    arc(p,{-5,-154},{8,-171},{29,-169},sun,6);
    arc(p,{-39,-135},{-30,-118},{-7,-114},c(0xffcc6a),6);
}
const QStringList looks{"Studio","Half","Closed","Beam","Stars","Wink"};
Symbol eyes() {
    Sheet s("Pip · Looks",{252,116},looks.size());
    auto &r=s.row("Lids and pupils");
    for (int i=0;i<looks.size();++i) {
        s.cel(r,i,i+1,[&](Paint &p){
            for (int side:{-1,1}) {
                p.save();
                p.translate(side*80,0);
                if (i==3 || i==2 || (i==5 && side<0)) {
                    const double y=i==2?21:-23;
                    arc(p,{-24,5},{0,5+y},{24,5},ink,9);
                    arc(p,{-23,3},{0,3+y},{23,3},cream,4);
                } else {
                    if (i==1) p.scale(1,.41);
                    oval(p,0,0,29,34,white,4);
                    const double x=i==4?6:2,y=i==4?-6:3;
                    oval(p,x,y,23,27,grad(-11,26,0x201731,0xb75840),3);
                    oval(p,x,y-5,18,20,c(0x22162f));
                    arc(p,{x-13,y+15},{x-3,y+24},{x+12,y+16},sun,3.4);
                    oval(p,x-7,y-13,8,9,white);
                    oval(p,x+11,y+5,4,4,cream);
                    arc(p,{-27,-15},{0,-50},{28,-13},ink,5);
                    if (i==4) diamond(p,x+6,y-6,9,cream);
                }
                p.restore();
            }
        });
        s.d.markers.append({looks[i],i,i+1});
    }
    return s.clip("eyes");
}

enum Lip { Smile, Press, EE, Ah, Oh, Oo, SH };
const QStringList shapes{"Smile","M B P","EE","Ah","Oh","Oo","S SH"};
Symbol lips() {
    Sheet s("Pip · Speech",{110,84},shapes.size());
    auto &r=s.row("Mouth poses");
    for (int i=0;i<shapes.size();++i) {
        s.cel(r,i,i+1,[&](Paint &p){
            if (i==Smile) {
                arc(p,{-29,-9},{-17,4},{0,-8},ink,5);
                arc(p,{0,-8},{17,4},{29,-9},ink,5);
            } else if (i==Press) {
                arc(p,{-16,-8},{0,-10},{16,-8},ink,5);
            } else {
                Path open;
                if (i==Oh || i==Oo) {
                    const double size=i==Oh?18:11;
                    open.addEllipse(P(0,3),size,size*1.24);
                } else {
                    const double w=i==SH?19:33,h=i==Ah?47:i==EE?24:11;
                    open.moveTo(-w,-12);
                    open.quadTo(0,-6,w,-12);
                    open.cubicTo(w-6,h,-w+7,h,-w,-12);
                }
                fill(p,open,c(0x752641),4);
                p.save();
                p.setClipPath(open);
                if (i!=Oo) oval(p,-3,i==EE?15:26,28,15,c(0xff807e));
                if (i!=Oh && i!=Oo) arc(p,{-25,-12},{0,-3},{26,-12},white,11);
                p.restore();
                p.strokePath(open,QPen(ink,4,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));
            }
        });
        s.d.markers.append({shapes[i],i,i+1});
    }
    return s.clip("lips");
}
void jacket(Paint &p) {
    Path sweater({-179,239});
    sweater.cubicTo(-189,32,-82,9,-1,11);
    sweater.cubicTo(117,6,189,81,173,238);
    fill(p,sweater,grad(45,214,0x63edd1,0x14718a),6);
    for (int side:{-1,1}) {
        p.save();p.scale(side,1);
        Path collar({2,147});
        collar.cubicTo(76,153,192,115,169,40);
        collar.quadTo(151,11,92,38);
        collar.quadTo(72,113,2,136);
        fill(p,collar,grad(49,150,0x328394,0x56efce),5);
        arc(p,{19,134},{116,113},{147,66},c(0x236685),7);
        arc(p,{95,194},{90,162},{130,139},c(0x1c5c75),5);
        oval(p,42,139,9,9,c(0xf69245),3);
        arc(p,{42,139},{39,158},{46,193},ink,10);
        arc(p,{42,139},{39,158},{46,193},cream,5);
        box(p,40,188,12,19,5,sun,3);
        p.restore();
    }
    line(p,{0,157},{0,227},ink,8);
    box(p,-10,156,20,32,8,sun,4);
    box(p,-4,169,8,12,4,ink);
    Path scarf({-119,36});
    scarf.quadTo(28,104,117,33);
    scarf.quadTo(126,91,54,104);scarf.quadTo(-44,139,-115,79);scarf.closeSubpath();
    fill(p,scarf,grad(41,111,0xbd3241,0xff7851),5);
    arc(p,{-78,86},{-24,115},{69,91},c(0xc03746),4);
    star(p,{64,95},21,sun,4);
}
void wavePaw(Paint &p) {
    // Elbow at the origin. Rounded pads on the paw face the camera.
    const auto fur=grad(-184,-43,0x6a3d50,0x382338);
    line(p,{0,0},{-44,-123},ink,80);
    line(p,{0,0},{-44,-123},fur,70);
    p.save(); p.translate(-48,-130); p.rotate(-14);
    Path hand({-32,22});
    hand.cubicTo(-65,-4,-62,-62,-30,-45);
    hand.cubicTo(-30,-74,4,-74,4,-51);
    hand.cubicTo(26,-74,51,-53,37,-19);
    hand.cubicTo(66,-43,73,-2,43,20);
    hand.cubicTo(26,42,-12,39,-32,22);
    fill(p,hand,grad(-54,37,0x80515f,0x46253d),5);
    for (P pad:{P(-37,-22),P(-13,-40),P(20,-34),P(46,-7)})
        oval(p,pad.x(),pad.y(),8,11,c(0xff9b92),3);
    oval(p,-4,3,23,18,grad(-15,21,0xffb299,0xfb616e),3);
    oval(p,-11,-3,8,4,cream);
    p.restore();
    line(p,{3,1},{-16,-47},ink,99);
    line(p,{3,1},{-16,-47},grad(-73,24,0x4ec6bb,0x1d6485),88);
    p.save();p.translate(-26,-73);p.rotate(-19);
    box(p,-50,-16,100,42,13,grad(-15,21,0xffe584,0xff9a3e),5);
    for (int x=-38;x<=38;x+=12) line(p,{double(x),-5},{double(x),14},c(0xc96239),3);
    p.restore();
}
void deskPaw(Paint &p) {
    line(p,{-10,-69},{17,-27},ink,104);
    line(p,{-10,-69},{17,-27},grad(-85,-3,0x54dbc1,0x22648a),93);
    box(p,-42,-52,111,53,20,sun,5);
    oval(p,1,6,61,37,grad(-29,33,0x794053,0x361f38),5);
    for (int x:{-28,7,40}) arc(p,{x-8.,27},{x-13.,14},{x*1.,8},ink,4);
    arc(p,{-29,-15},{-9,-26},{21,-17},c(0xa56b6e),4);
}

// Poses are hand-timed to Samantha's three readings at 165 words/minute.
// Time each phrase independently so small voice revisions don't move later cues.
struct Line {
    QString text;
    int first, span;
    QMap<int,Lip> mouth;
};
const QVector<Line> script{
    {"Good evening, night owls!",14,39,
        {{0,Oo},{3,EE},{7,SH},{9,EE},{13,Smile},{19,Ah},{24,SH},{26,Ah},{30,Oh},{34,SH},{38,Smile}}},
    {"You're listening to Moonbeam Radio.",66,42,
        {{0,Oo},{3,EE},{7,SH},{9,EE},{13,Oo},{15,Press},{17,Oo},{22,Press},{24,EE},{28,Press},
         {29,Ah},{32,EE},{36,Oh},{39,Oo},{41,Smile}}},
    {"Look up, and make a wish!",126,37,
        {{0,Oo},{4,SH},{5,Ah},{9,Press},{11,Smile},{16,Ah},{19,Press},{20,EE},{24,SH},
         {25,Ah},{27,Oo},{29,EE},{32,SH},{36,Smile}}}
};
QVector<AudioClip> dialogue() {
    QTemporaryDir temp;
    check(temp.isValid(),"Could not stage speech");
    QVector<AudioClip> takes;
    for (const auto &phrase:script) {
        QProcess synth;
        const auto file=temp.filePath(QString::number(phrase.first)+".aiff");
        synth.start("/usr/bin/say",{"-v","Samantha","-r","165","-o",file,phrase.text});
        check(synth.waitForFinished(30000) && synth.exitStatus()==QProcess::NormalExit && !synth.exitCode(),
              "Could not synthesize Samantha on macOS. "+QString::fromUtf8(synth.readAllStandardError()));
        QString error;
        auto clip=decodeSound(file,frameSample(phrase.first,fps),error);
        check(clip.has_value(),error);
        check(std::abs(double(clip->count)*fps/SampleRate-phrase.span)<6,
              "Unexpected speech duration for "+phrase.text);
        clip->name=phrase.text;
        clip->gainDb=-2;
        takes.append(*clip);
    }
    return takes;
}
const P hostOrigin(-32,0), headOrigin(0,-60), elbow(-253,154);
Symbol host(const QVector<AudioClip> &takes) {
    Sheet s("Pip · Night shift",{900,720});
    s.d.audio=takes;
    auto &neck=s.row("Head tilt",0,headOrigin+P(0,105));
    neck.transformOnly=true;
    neck.motion.tracks[Rotation].keys={{0,soft(2)},{12,soft(-4)},{29,soft(1)},{41,soft(-6)},{55,soft(2)},
        {78,soft(4)},{91,soft(-3)},{110,soft(2)},{128,soft(-7)},{146,soft(1)},{158,soft(5)},
        {170,soft(-6)},{191,soft(2)}};
    neck.motion.tracks[PositionY].keys={{0,soft(3)},{9,soft(9)},{16,soft(-8)},{28,soft(4)},{37,soft(-4)},
        {54,soft(6)},{66,soft(-2)},{77,soft(3)},{87,soft(-7)},{96,soft(4)},{104,soft(-4)},
        {118,soft(6)},{131,soft(-12)},{142,soft(-4)},{155,soft(-9)},{162,soft(6)},
        {170,soft(-7)},{183,soft(7)},{191,soft(3)}};
    auto &gaze=s.use("eyes","Eyes · Reactions",headOrigin+P(0,6),neck.id);
    auto &lip=s.use("lips","Lips · Dialogue",headOrigin+P(0,76),neck.id);
    auto cue=[](Layer &r,int f,int i,const QStringList &names){
        r.instance.time[f]=TimeKey{i,i+1,1,false,false,names[i]};
    };
    for (const auto &[f,i]:QMap<int,int>{{0,0},{16,3},{26,0},{93,3},{104,0},{122,4},{145,0},
                                         {164,5},{176,3},{185,0}}.asKeyValueRange()) cue(gaze,f,i,looks);
    for (int f:{8,53,112,141,181}) {
        cue(gaze,f,1,looks); cue(gaze,f+1,2,looks); cue(gaze,f+3,1,looks); cue(gaze,f+4,0,looks);
    }
    cue(lip,0,Smile,shapes);
    for (int j=0;j<takes.size();++j) {
        const auto &phrase=script[j];
        const double scale=double(takes[j].count)*fps/(SampleRate*phrase.span);
        for (const auto &[f,i]:phrase.mouth.asKeyValueRange())
            cue(lip,phrase.first+qRound(f*scale),i,shapes);
    }
    for (int side:{-1,1}) {
        s.part(side<0?"Studio left":"Studio right",[&](Paint &p){
            p.scale(-side,1);
            phones(p);
        },headOrigin+P(side*179,3),{},neck.id);
    }
    s.part("Apricot",face,headOrigin,{},neck.id);
    s.part("Headband",[](Paint &p){
        for (const auto &[width,color] : QList<QPair<int,QColor>>{{40,ink},{30,aqua},{17,c(0x297891)}}) {
            Path band({-183,-67});
            band.cubicTo(-165,-233,165,-233,183,-67);
            p.strokePath(band,QPen(color,width));
        }
    },headOrigin,{},neck.id);
    for (int side:{-1,1}) {
        const auto origin=headOrigin+P(134*side,-118);
        auto &r=s.part(side<0?"Ear left":"Ear right",[&](Paint &p){p.scale(-1.19*side,1.15);ear(p);},
                       origin,origin,neck.id);
        r.motion.tracks[Rotation].keys={{0,soft(-3.*side)},{9,soft(7.*side)},{16,soft(-4.*side)},
            {81,soft(1.*side)},{92,soft(9.*side)},{96,soft(-5.*side)},{115,soft(4.*side)},
            {129,soft(-7.*side)},{161,soft(3.*side)},{167,soft(8.*side)},{173,soft(-5.*side)},
            {191,soft(-3.*side)}};
    }
    auto &wave=s.part("Hello · Paw",wavePaw,elbow,elbow);
    wave.motion.tracks[Rotation].keys={{0,soft(-63)},{7,soft(-42)},{13,soft(3)},{19,soft(-31)},
        {25,soft(4)},{31,soft(-28)},{37,soft(4)},{43,soft(-26)},{49,soft(0)},{61,soft(-63)},
        {114,soft(-63)},{129,soft(-25)},{141,soft(2)},{151,soft(-19)},{163,soft(4)},
        {170,soft(-31)},{176,soft(1)},{191,soft(-63)}};
    s.part("Sleeve",[](Paint &p){
        line(p,{-115,126},elbow,ink,108);
        line(p,{-115,126},elbow,grad(75,198,0x52d7bf,0x176484),97);
    });
    s.part("Zip and scarf",jacket);
    return s.clip("pip");
}
// Across the valley, every window has its own night shift.
void twilight(Paint &p) {
    QRandomGenerator rng(53108);
    const auto random=[&] { return rng.generateDouble(); };
    QLinearGradient sky(0,0,0,498);
    sky.setColorAt(0,c(0x131743)); sky.setColorAt(.5,c(0x574295));
    sky.setColorAt(.78,c(0xe06e97)); sky.setColorAt(1,c(0xffbc75));
    p.fillRect(QRect(0,0,1280,560),sky);
    for (int i=0;i<450;++i) {
        const double x=random()*1280,y=random()*362,r=.35+std::pow(random(),4)*2.1;
        oval(p,x,y,r,r,c(0xfff4d5,110+random()*135));
        if (i%28==0) diamond(p,x,y,5+r,cream);
    }
    glow(p,1018,145,247,c(0x85d8ff,153));
    glow(p,1018,145,110,c(0xffec99,120));
    crescent(p,{1018,145},74,c(0xfffbd0));
    star(p,{1044,129},17,sun);
    diamond(p,1072,88,12,cream);
    diamond(p,1090,157,7,cream);
    for (int i=0;i<11;++i) {
        const double x=random()*1300,y=random()*99+253;
        Path wisp({x-114,y});
        wisp.quadTo(x-71,y-5,x-46,y-6);wisp.quadTo(x-31,y-23,x-9,y-12);
        wisp.quadTo(x+23,y-47,x+52,y-12); wisp.quadTo(x+115,y-7,x+158,y);
        fill(p,wisp,c(0xffb1bd,86));
    }
    for (int level=0;level<3;++level) {
        Path ridge({0,514});
        for (int x=0;x<=1280;x+=4) {
            const double y=326+level*49+24*std::sin(.023*x+level)+18*std::sin(.042*x+level*3)+random()*5;
            ridge.lineTo(x,y);
        }
        ridge.lineTo(1280,514);
        fill(p,ridge,level==0?c(0x814e8c):level==1?c(0x4a3b80):c(0x222959));
    }
    for (int i=0;i<96;++i) {
        const double x=random()*1280,w=14+random()*28,h=32+random()*91;
        const double y=480-h;
        const QColor wall=i%3?c(0x363463):c(0x222246);
        box(p,x,y,w,h,1,wall);
        if (i%3==0) box(p,x+4,y-8,w/2,11,2,wall);
        for (int k=5;k<w-4;k+=7)
            for (int j=5;j<h-7;j+=10)
                if (random()>.56) box(p,x+k,y+j,3,5,1,random()<.4?c(0xffde8d):c(0xf78181));
    }
    Path hill({0,383});
    hill.quadTo(151,313,274,371);hill.quadTo(349,412,466,472); hill.lineTo(0,494);
    fill(p,hill,grad(346,440,0x2d2551,0x151e46));
    for (int i=0;i<54;++i) {
        const double x=i<33?random()*260:random()*171+1120,h=random()*66+42;
        const double y=x<300?383:444;
        for (int j=0;j<3;++j) {
            const double w=(.12+j*.04)*h;
            poly(p,{{x-w,y-h*(.56-.21*j)},{x,y-h*(1.-.21*j)},{x+w,y-h*(.56-.21*j)}},c(0x192044));
        }
    }
    const auto girder=c(0x281f52);
    for (int i=0;i<6;++i) {
        const double w=5+3*i,y=227+i*21;
        line(p,{153-w,y},{156+w,y+21},girder,3);
        line(p,{153+w,y},{150-w,y+21},girder,3);
        line(p,{153+w,y},{153-w,y},girder,3);
    }
    for (int side:{-1,1}) line(p,{153.+side*5,227},{153.+side*23,355},girder,5);
    line(p,{153,202},{153,230},girder,5);
    line(p,{137,253},{169,253},sun,3);
    box(p,133,244,40,8,1,girder);
    oval(p,153,202,5,5,coral);
    // Mahogany window frame, bevels and sill.
    for (int side:{0,1}) {
        p.save(); p.translate(side*1280,0); if (side) p.scale(-1,1);
        box(p,-17,-42,63,560,14,grad(0,433,0x251b3f,0x5f334a),7);
        line(p,{36,33},{36,470},c(0x965552),4);
        line(p,{17,33},{17,470},c(0x301d39),7);
        p.restore();
    }
    box(p,-24,-41,1328,70,15,grad(-8,29,0x854052,0x341e39),6);
    box(p,-27,458,1334,121,16,grad(470,552,0x854052,0x331e3e),6);
    box(p,-27,457,1334,17,4,c(0xad5a53),4);
    line(p,{0,459},{1280,459},c(0xff9d64),3);
    for (int x=0;x<1280;x+=52) line(p,{double(x),488},{double(x),554},c(0x311836),5);
    // Incandescent bulbs on a slack cable.
    for (int side:{0,1}) {
        p.save();p.translate(1280*side,0);if (side) p.scale(-1,1);
        arc(p,{0,14},{222,110},{477,10},ink,4);
        for (int i=0;i<6;++i) {
            const double t=.07+.15*i,x=444*t+33*t*t,y=14+192*t-196*t*t;
            line(p,{x,y},{x,y+11},ink,8); glow(p,x,y+14,33,c(0xffbe56,180));
            oval(p,x,y+16,7,9,sun);
            oval(p,x,y+16,5,7,cream);
        }
        p.restore();
    }
    for (int i=0;i<19000;++i) {
        const double x=random()*1280,y=random()*490;
        oval(p,x,y,.7,.7,i%2?c(0xbdb5fc,31):c(0x080e38,27));
    }
}
void sign(Paint &p) {
    for (int x:{-91,91}) line(p,{double(x),-42},{double(x),-132},ink,6);
    box(p,-134,-45,268,95,19,grad(-45,50,0x6b4462,0x221938),6);
    box(p,-122,-34,244,68,12,c(0x5d203f),8,c(0x992d4c));
    box(p,-122,-34,244,68,12,c(0x651f40),4,c(0xff7062));
    glow(p,-87,0,49,c(0xff5353,194));
    oval(p,-87,0,15,15,coral);
    oval(p,-87,0,10,10,cream);
    label(p,"ON AIR",{21,2},44,coral);
    label(p,"ON AIR",{21,-1},44,c(0xffe5bf));
}
void fallingStar(Paint &p) {
    QLinearGradient trail(0,0,241,-71);
    trail.setColorAt(0,cream);trail.setColorAt(1,c(0x97faff,0));
    poly(p,{{0,0},{244,-85},{7,5}},trail);
    line(p,{20,10},{227,-63},trail,2);
    glow(p,0,2,56,c(0xffeda9,209));
    diamond(p,0,0,18,white);
    diamond(p,47,-3,6,sun);
    diamond(p,89,-44,9,cream);
}
void workstation(Paint &p) {
    box(p,-16,559,1312,181,11,grad(561,720,0xffb355,0x9d4140),6);
    QRandomGenerator rng(731);
    for (int i=0;i<185;++i) {
        const double x=1280*rng.generateDouble(),y=563+156*rng.generateDouble();
        line(p,{x,y},{x+rng.generateDouble()*151,y},i%2?c(0xffdb82,112):c(0xb8543c,86),1+rng.generateDouble()*2);
    }
    oval(p,580,592,334,29,c(0x611e42,100));
    oval(p,779,580,102,16,c(0x581936,135));
    // Potted succulent and two dog-eared field guides.
    oval(p,116,594,113,14,c(0x5f253b,123));
    for (int j=0;j<2;++j) {
        p.save();p.translate(j*9,566-j*30);
        box(p,-19,0,211,30,6,j?c(0x21888a):coral,4);
        box(p,-11,6,195,18,2,cream,2);
        line(p,{68,12},{176,12},c(0xffae6b),2); p.restore();
    }
    for (int i=-3;i<=3;++i) {
        p.save(); p.translate(98,462);p.rotate(22*i);
        Path shape({0,0});
        const double h=i%2==0?103:74;
        shape.cubicTo(-44,-47,-8,-h-1,0,-h);
        shape.cubicTo(9,-h,39,-39,0,0);
        fill(p,shape,grad(-h,0,i%2?0x6db77c:0x79edd0,0x0d536b),4);
        line(p,{0,-63},{0,-11},c(0xcafc94),2);
        p.restore();
    }
    box(p,43,451,113,83,31,grad(456,535,0xff9858,0xba3948),5);
    box(p,34,442,131,26,12,c(0xffbd63),5);
    for (int i:{0,1,2}) diamond(p,68+30*i,497,11,cream);
    // Ceramic moon mug.
    p.translate(19,0);
    oval(p,1124,651,140,25,c(0x672441,150));
    oval(p,1186,579,48,42,c(0xffa656),26);
    oval(p,1186,579,48,42,c(0xffc771),17,c(0x683450));
    box(p,1032,514,161,136,39,grad(539,650,0x7ef3d8,0x167888),6);
    oval(p,1112,518,80,18,cream,6);
    oval(p,1112,521,69,11,c(0x662d34));
    arc(p,{1059,521},{1073,516},{1087,517},c(0xdd8352),3);
    line(p,{1050,552},{1050,578},c(0xd2ffd8),5);
    crescent(p,{1107,592},33,cream);
    star(p,{1119,587},14,sun);
    diamond(p,1150,611,10,cream);
    diamond(p,1145,564,7,cream);
}
void console(Paint &p) {
    poly(p,{{97,749},{209,599},{903,599},{1013,749}},c(0x623043),6);
    poly(p,{{135,729},{224,592},{887,592},{973,729}},grad(598,712,0x786082,0x332440),6);
    line(p,{227,599},{884,599},c(0xb9939a),3);
    // Faders, outputs and the station identity.
    for (int i=0;i<6;++i) {
        const double x=249+i*49,y=644+std::sin(i*2.)*21;
        line(p,{x,615},{x-34,715},ink,11);
        line(p,{x+3,615},{x-32,702},c(0xac7179),2);
        for (int k=0;k<6;++k) line(p,{x+12-k*6,621.+k*17},{x+18-k*6,621.+k*17},cream,2);
        const double thumb=x-(y-615)*.34;
        box(p,thumb-17,y,34,26,5,i%2?coral:aqua,4);
        line(p,{thumb-12,y+11},{thumb+12,y+11},white,3);
    }
    box(p,527,613,205,80,13,c(0x191a38),4);
    box(p,532,619,195,68,10,c(0x192644),2,c(0xc38e81));
    label(p,"MOONBEAM",{630,643},27,cream);
    label(p,"F M   8 8 . 8",{630,670},18,aqua);
    box(p,751,614,128,54,8,c(0x171833),4);
    for (int i=0;i<4;++i) {
        box(p,761+i*43,686,34,25,6,i<2?sun:i==2?aqua:coral,4);
        line(p,{768.+i*43,693},{788.+i*43,693},cream,3);
    }
}
void microphone(Paint &p) {
    // Two-link boom with a coiled lead.
    Path cable({912,473});
    cable.cubicTo(920,588,1114,201,1242,363);
    cable.quadTo(1251,402,1311,409);
    p.strokePath(cable,QPen(ink,9));
    for (int i=0;i<2;++i) {
        const double y=26*i;
        for (auto joint:{QLineF(965,403+y,1150,275+y),QLineF(1150,275+y,1295,350+y)}) {
            line(p,joint.p1(),joint.p2(),ink,18);
            line(p,joint.p1(),joint.p2(),c(0x665170),8);
            line(p,joint.p1()-P(0,3),joint.p2()-P(0,3),c(0xa97d8a),2);
        }
    }
    for (P pt:{P(1150,288),P(965,416)}) {
        oval(p,pt.x(),pt.y(),26,26,c(0x604860),5);
        oval(p,pt.x(),pt.y(),14,14,sun,4);
        line(p,pt-P(5,5),pt+P(5,5),ink,4);
    }
    p.save();p.translate(908,406);p.rotate(-15);
    box(p,-26,84,52,51,9,c(0x6b475c),6);
    for (int i=0;i<3;++i) line(p,{-18,104.+i*10},{17,104.+i*10},sun,4);
    Path brace({-71,14});brace.lineTo(-71,49);
    brace.cubicTo(-71,119,71,119,71,49);brace.lineTo(71,14);
    p.strokePath(brace,QPen(ink,24));
    p.strokePath(brace,QPen(c(0xd67c4b),13));
    box(p,-60,-92,120,170,54,grad(-91,80,0xfff097,0xc15d34),6);
    box(p,-44,-76,88,105,39,grad(-72,24,0x2a1c37,0x5b3354),5);
    for (int i=0;i<5;++i) {
        line(p,{-41.,-61.+i*18},{41.,-61.+i*18},ink,12);
        line(p,{-43.,-63.+i*18},{43.,-63.+i*18},sun,8);
    }
    box(p,-10,-81,20,119,8,c(0xffdb6f),3,c(0x9f563d));
    line(p,{-4,-72},{-4,21},cream,4);
    for (int side:{-1,1}) {
        oval(p,68*side,14,16,16,sun,4);
        oval(p,68*side,14,7,7,c(0x9a5056),2);
    }
    oval(p,0,44,22,22,c(0x603447),4);
    star(p,{0,44},17,cream);
    arc(p,{-41,-72},{-29,-85},{-11,-83},white,4);
    p.restore();
}
Symbol levels(const QVector<AudioClip> &takes) {
    // The LED display follows the actual dialogue RMS on twos.
    Sheet s("Monitor",{128,50});
    auto &r=s.row("Speech meter");
    double decay=0;
    for (int f=0;f<frames;f+=2) {
        double energy=0;
        const auto from=frameSample(f,fps),to=frameSample(f+2,fps);
        for (const auto &clip:takes) {
            for (auto i=std::max(clip.start,from);i<std::min(clip.start+clip.count,to);++i) {
                const double v=qFromLittleEndian<qint16>(clip.pcm.constData()+2*(i-clip.start));
                energy+=v*v;
            }
        }
        decay=std::max(.61*decay,std::sqrt(energy/(to-from))/7700.);
        s.cel(r,f,f+2,[&](Paint &p){
            for (int i=0;i<12;++i) {
                const double level=1+(3.6+.9*std::sin(f*.25+i*1.4))*decay;
                for (int j=0;j<6;++j) {
                    const auto on=j<3?aqua:j<5?sun:coral;
                    box(p,i*9-53,13-j*6,7,4,1,j<level?on:c(0x353355));
                }
            }
        });
    }
    return s.clip("levels","Studio");
}
Document studio(const QVector<AudioClip> &takes) {
    Sheet s("Airtime",page);
    auto &doc=s.d;
    doc.sceneName="Moonbeam Radio";
    doc.assetFolders={"Pip","Studio","Sound"};
    doc.symbols={host(takes),eyes(),lips(),levels(takes)};
    for (int i=0;i<takes.size();++i)
        doc.audioAssets.append({"voice"+QString::number(i),takes[i].name,"Sound",takes[i].pcm});
    s.use("levels","Speech meter",{175,281});
    s.part("Mixing desk",console,-s.center);
    auto &rest=s.part("Paw · Tap",deskPaw,{83,195});
    rest.motion.tracks[PositionY].keys={{0,soft(0)},{9,soft(0)},{12,soft(-9)},{15,soft(0)}};
    rest.motion.tracks[PositionY].keys.last().loop=3;
    s.part("Microphone",microphone,-s.center);
    auto &steam=s.part("Steam",[](Paint &p){
        for (int i=0;i<3;++i) {
            Path curl({i*24.,0});
            curl.cubicTo(i*24.+37,-26,i*24.-30,-33,i*24.+7,-68-i*9);
            QLinearGradient mist(0,3,0,-88);
            mist.setColorAt(0,c(0xffefd0,0));mist.setColorAt(.47,c(0xffefd0,180));
            mist.setColorAt(1,c(0xffefd0,0));
            p.strokePath(curl,QPen(mist,7));
        }
    },{465,154},{488,154});
    steam.motion.tracks[Rotation].keys={{0,soft(-5)},{31,soft(10)},{63,soft(-5)}};
    steam.motion.tracks[Rotation].keys.last().loop=2;
    steam.motion.tracks[ScaleY].keys={{0,soft(93)},{21,soft(132)},{41,soft(93)}};
    steam.motion.tracks[ScaleY].keys.last().loop=2;
    s.part("Midnight cocoa",workstation,-s.center);
    s.use("pip","Pip · Dialogue",hostOrigin);
    s.part("On air",sign,{-446,-249});
    auto &light=s.part("Beacon",[](Paint &p){
        glow(p,0,0,34,c(0xff5d52,240));oval(p,0,0,4,4,cream);
        for (int i=0;i<2;++i) {
            p.scale(-1,1);
            for (double r:{22.,36.}) arc(p,{r*.68,-r*.67},{r*1.24,0},{r*.68,r*.67},sun,3);
        }
    },{-487,-158});
    light.motion.tracks[Opacity].keys={{0,soft(100)},{10,soft(18)},{22,soft(100)}};
    light.motion.tracks[Opacity].keys.last().loop=2;
    auto &trail=s.part("Make a wish",fallingStar);
    trail.motion.tracks[PositionX].keys={{124,{520}},{151,{190}},{174,{-195}}};
    trail.motion.tracks[PositionY].keys={{124,{-295}},{151,{-172}},{174,{-29}}};
    trail.motion.tracks[Opacity].keys={{123,soft(0)},{139,soft(100)},{152,soft(100)},{170,soft(0)}};
    s.part("Night shift",twilight,-s.center);
    return doc;
}
// Four bars of a mellow station ident. Rings, electric piano and brushed
// percussion are synthesized locally. The score stays dry in the library.
AudioClip tune() {
    constexpr int n=frameSample(frames,fps);
    QVector<double> audio(n);
    auto bell=[&](int frame,int pitch,double amplitude,double decay){
        const double hz=440.*std::exp2((pitch-69)/12.);
        int first=frameSample(frame,fps),length=std::min(2*SampleRate,n-first);
        for (int i=0;i<length;++i) {
            const double t=double(i)/SampleRate,x=t*tau*hz;
            const double env=(1-std::exp(-310*t))*std::exp(-t*decay)*std::min(1.,double(length-i)/4000.);
            const double chime=std::sin(x+.6*std::sin(x*2.01)*std::exp(-13*t))+.22*std::sin(x*2.005)
                                +.085*std::sin(3.003*x);
            audio[first+i]+=env*amplitude*chime;
        }
    };
    const int chords[][5]={{41,57,60,64,67},{40,55,59,62,67},{38,53,57,60,65},{36,52,55,59,62}};
    for (int bar=0;bar<4;++bar) {
        const auto &notes=chords[bar];
        const int at=48*bar;
        bell(at,notes[0],.18,2.8);
        bell(at+24,notes[0]+7,.119,4);
        for (int j=1;j<5;++j) {
            bell(at,notes[j],.057,3.1);
            bell(at+31,notes[j],.037,4);
        }
    }
    for (auto [at,note]:QMap<int,int>{{0,81},{7,79},{12,72},{31,69},{36,72},{48,79},
            {55,76},{60,74},{79,71},{84,74},{96,77},{103,76},{108,72},{127,69},{132,72},
            {144,76},{151,79},{156,83},{168,84}}.asKeyValueRange()) bell(at,note,.109,3.2);
    QRandomGenerator rng(439);
    for (int beat=0;beat<15;++beat) {
        int first=frameSample(beat*12,fps);
        for (int i=0;i<10300;++i) {
            const double t=double(i)/SampleRate;
            const double noise=(rng.generateDouble()-.5)*.056*std::exp(-26*t);
            const double kick=.11*std::sin(tau*t*(105-220*t))*std::exp(-23*t);
            audio[first+i]+=(beat%2?noise:kick)*std::min(1.,double(i)/141.);
        }
    }
    QByteArray pcm(n*2,'\0');
    for (int i=0;i<n;++i) {
        constexpr int delay=SampleRate*3/8;
        const double wet=audio[i]+(i>=delay?.16*audio[i-delay]:0);
        qToLittleEndian<qint16>(qRound(30000*std::clamp(wet,-1.,1.)),pcm.data()+2*i);
    }
    AudioClip music{"Moonbeam · Station ident",pcm,0,0,n};
    for (const auto &phrase:script) {
        const int start=phrase.first,end=start+phrase.span;
        music.gainKeys[frameSample(start-6,fps)]=-2;
        music.gainKeys[frameSample(start,fps)]=-14;
        music.gainKeys[frameSample(end,fps)]=-14;
        music.gainKeys[frameSample(end+6,fps)]=-2;
    }
    music.gainKeys[frameSample(180,fps)]=-2;
    music.gainKeys[n-1]=-96;
    return music;
}

// Construct a two-second blue-pencil blocking pass. The imported movie is
// deliberately independent of subsequent edits to Pip's animation.
constexpr int guideFrames=48;
void makeGuide(const Symbol &pip,const QString &path) {
    QTemporaryDir staging;
    check(staging.isValid(),"Could not stage blocking frames");
    auto motion=[&](QString name) {
        for (const auto &row:pip.scene.layers) if (row.name==name) return row.motion;
        throw std::runtime_error("Missing guide rig");
    };
    const auto head=motion("Head tilt"),paw=motion("Hello · Paw");
    const auto blue=c(0x235c9e),guide=c(0x80b7df),red=c(0xe36b50);
    for (int f=0;f<guideFrames;++f) {
        QImage art(page,QImage::Format_RGB32);
        art.fill(c(0xfffcf0));
        Paint p(&art);
        p.setRenderHint(Paint::Antialiasing);
        p.translate(P(640,360)+hostOrigin);
        auto ring=[&](P center,double w,double h,QColor color,double weight=4.) {
            oval(p,center.x(),center.y(),w,h,Qt::transparent,weight,color);
        };
        label(p,"WAVE    /    "+QString::number(f+1).rightJustified(2,'0'),{388,-283},33,blue);
        ring({0,142},158,133,blue);
        line(p,{-602,200},{660,200},guide,3);
        line(p,{-119,116},elbow,blue,7);
        ring({-119,116},16,16,red);
        arc(p,{-309,-82},{-531,-51},{-462,118},guide,3);
        p.save();
        p.translate(paw.matrix(pip.size,f).map(elbow+P(450,360))-P(450,360));
        p.rotate(paw.value(Rotation,f));
        line(p,{0,0},{-48,-130},blue,7);ring({},20,20,red);
        arc(p,{-37,23},{-112,-34},{-76,-122},blue,5);
        arc(p,{37,0},{23,-94},{-15,-134},blue,5);
        p.translate(-48,-130); p.rotate(-14);
        ring({},52,47,blue);
        for (P pad:{P(-37,-22),P(-13,-40),P(20,-34),P(46,-7)}) ring(pad,16,23,blue);
        ring({-4,3},26,20,red);
        p.restore();
        p.translate(head.matrix(pip.size,f).map(headOrigin+P(450,360))-P(450,360));
        p.rotate(head.value(Rotation,f));
        ring({},177,141,blue,5);
        arc(p,{-181,14},{0,-10},{181,14},guide,3);
        arc(p,{0,-140},{20,0},{0,139},guide,3);
        for (int i:{-1,1}) {
            p.save();p.scale(i,1);
            arc(p,{82,-128},{196,-298},{172,-27},blue,5);
            ring({80,6},29,34,blue);ring({179,6},38,64,blue);
            p.restore();
        }
        ring({0,37},19,14,blue);
        arc(p,{-29,68},{0,88},{29,68},blue,4);
        p.end();
        check(art.save(staging.filePath(QString("%1.png").arg(f))),"Could not save guide cel");
    }
    const QStringList args{"-v","error","-nostdin","-n","-framerate",QString::number(fps),
        "-i",staging.filePath("%d.png"),"-c:v","mjpeg","-q:v","3","-pix_fmt","yuvj420p",path};
    check(QProcess::execute(ffmpegPath(),args)==0,"Guide movie encode failed");
}
Project build(const QString &guide) {
    Session session;
    session.target={};
    auto &doc=session.project.doc;
    doc=studio(dialogue());
    const auto music=tune();
    doc.audio.append(music);
    doc.audioAssets.append({"ident",music.name,"Sound",music.pcm});
    check(doc.valid(),"Invalid studio");
    makeGuide(*doc.symbol("pip"),guide);
    VideoOptions opt;
    opt.fps=fps;
    opt.includeAudio=false;
    opt.referenceOnly=true;
    QString error;
    check(importVideo(session,guide,opt,error,"Studio"),error);
    auto &overlay=doc.layers.first();
    const auto *source=doc.symbol(overlay.instance.source);
    check(overlay.referenceOnly && source && source->video && source->scene.length==guideFrames,
          "Missing video placement");
    overlay.name="Wave · Tracing guide";
    overlay.visible=false;
    return session.project;
}
void verify(const Project &original,const Document &doc) {
    const auto &prior=original.doc;
    check(prior.audio==doc.audio && prior.audioAssets==doc.audioAssets &&
          doc.symbol("pip") && doc.symbol("pip")->scene.audio==prior.symbol("pip")->scene.audio &&
          doc.symbols.size()==5,"Sound or library mismatch");
    const auto mix=doc.mix(fps);
    check(!mix.isEmpty() && mix==prior.mix(fps) && mix!=doc.Scene::mix(fps),"Nested mix mismatch");
    auto enabled=doc;
    enabled.layers.first().visible=true;
    check(doc.image(11)==enabled.image(11) && doc.image(11)!=enabled.image(11,true),
          "Reference did not stay in the editor");
    QSet<QByteArray> distinct;
    for (int f=0;f<frames;++f) {
        const auto image=doc.image(f);
        check(!image.isNull() && image==prior.image(f),QString("Mismatch on frame %1").arg(f+1));
        distinct.insert(QCryptographicHash::hash(QByteArrayView(
          reinterpret_cast<const char *>(image.constBits()),image.sizeInBytes()),QCryptographicHash::Sha256));
    }
    check(distinct.size()==frames,"Repeated frames");
}
} // namespace

int main(int argc,char **argv) {
    QGuiApplication app(argc,argv);
    try {
        check(argc==2,"Pass a fresh output directory");
        QDir out(app.arguments()[1]);
        check(QDir().mkpath(out.absolutePath()),"Cannot create sample folder");
        const auto project=out.absoluteFilePath("Airtime.celproj"),movie=out.absoluteFilePath("Airtime.mp4"),
                   guide=out.absoluteFilePath("Wave.mov");
        for (const auto &file:{project,movie,guide})
            check(!QFileInfo::exists(file),"The sample already exists here");
        auto original=build(guide);
        QString error;
        check(save(project,original,error),error);
        auto opened=load(project,error);
        check(opened && !opened->legacy && !opened->recovered,error);
        verify(original,opened->doc);
        std::cout<<frames<<" distinct frames, nested dialogue, gain keys and editor-only guide verified."<<std::endl;
        const auto video=writeMovie(opened->doc,{movie,false,1,frames,page,36,true});
        check(video.status==SequenceStatus::Completed,video.message);
        std::cout<<"Exported eight seconds at 36 fps with audio.\n";
    } catch (const std::exception &error) {
        std::cerr<<error.what()<<'\n';
        return 1;
    }
    return 0;
}
