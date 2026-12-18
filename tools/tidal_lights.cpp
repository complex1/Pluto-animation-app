// A painted reef, one animated fish clip, five independently paced swimmers.
// The camera and motion paths are editable project data throughout the shot.
#include "movie.h"
#include "store.h"
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QFileInfo>
#include <QPainterPath>
#include <QRandomGenerator>
#include <QSet>
#include <algorithm>
#include <cmath>
#include <iostream>
#include <numbers>
#include <stdexcept>

using namespace cel;
namespace {
const QSize page(1280,720);
const QColor cream("#fff5c6"), honey("#ffcc54"), dusk("#10294e");
const QString fishId = QStringLiteral("3be55de3-6d3b-440b-80b8-c9fc2cd12bc2");

void require(bool ok, const QString &message) {
    if (!ok) throw std::runtime_error(message.toStdString());
}

void halo(QPainter &p, QPointF pos, double r, QColor color) {
    QRadialGradient g(pos,r);
    g.setColorAt(0,color);
    color.setAlpha(color.alpha()/3);
    g.setColorAt(.45,color);
    color.setAlpha(0);
    g.setColorAt(1,color);
    p.setBrush(g);
    p.drawEllipse(pos,r,r);
}

void star(QPainter &p, QPointF at, double r) {
    p.save();
    p.translate(at);
    p.scale(.72*r,r);
    QPainterPath shape;
    shape.moveTo(0,-1);
    for (int i=1; i<=4; ++i) {
        const auto a = .5*i*std::numbers::pi;
        shape.quadTo(0,0,std::sin(a),-std::cos(a));
    }
    p.fillPath(shape,cream);
    p.restore();
}

// The upper water is bright and translucent. A school of distant fish cuts
// through the shafts of light, below a broken reflection on the surface.
void lagoon(QPainter &p) {
    QLinearGradient column(0,0,0,720);
    column.setColorAt(0,QColor("#33cec9"));
    column.setColorAt(.28,QColor("#0399b1"));
    column.setColorAt(.66,QColor("#096290"));
    column.setColorAt(1,QColor("#082746"));
    p.fillRect(QRect({},page),column);
    p.save();
    p.translate(719,0);
    p.scale(1.55,1);
    halo(p,{},600,QColor(116,255,212,215));
    halo(p,{},275,QColor(255,255,197,200));
    p.restore();
    QRandomGenerator rng(1081);
    for (int i=0; i<34; ++i) {
        double x=rng.bounded(220,1170), width=rng.bounded(3,56);
        double end=x+(x-945)*.63;
        QLinearGradient g(0,0,0,rng.bounded(370,710));
        g.setColorAt(0,QColor(232,255,205,rng.bounded(22,72)));
        g.setColorAt(1,QColor(82,255,223,0));
        p.setBrush(g);
        p.drawPolygon(QPolygonF{{x,0},{x+width,0},{end+1.65*width,720},{end,720}});
    }
    for (int i=0; i<245; ++i) {
        double x=rng.bounded(1330)-50, y=std::pow(rng.generateDouble(),2)*81;
        p.setBrush(QColor(230,255,218,rng.bounded(27,116)));
        p.drawEllipse(QPointF(x,y),rng.bounded(3,48),.6+3.8*(1-y/82)*rng.generateDouble());
    }
    for (int band=0; band<4; ++band) {
        QColor water(4,64-band*6,104-band*7,86+34*band);
        p.setBrush(water);
        QPainterPath floor;
        floor.moveTo(0,720);
        for (int x=0; x<=1300; x+=6) {
            const double f = x/1280.;
            const double y = 522+band*40 - 310*std::pow(2*f-1,2)
                + 30*std::sin(x*.013+band*3) + 4*std::sin(x*.043) + rng.bounded(5);
            floor.lineTo(x,y);
            if (rng.bounded(8)==0) {
                p.save();
                p.translate(x,y);
                const double h=rng.bounded(21,89);
                p.rotate(rng.bounded(29)-18);
                QPainterPath thicket;
                for (int i=-2; i<=2; ++i) {
                    const double top=-h*(1-.27*std::abs(i));
                    const double end=i*h*.35;
                    thicket.moveTo(0,15);
                    thicket.cubicTo(-19,.6*top,end-8,top+25,end,top);
                    thicket.cubicTo(end+24,top+25,0,.3*top,0,15);
                }
                thicket.setFillRule(Qt::WindingFill);
                p.drawPath(thicket);
                p.restore();
            }
        }
        floor.lineTo(1300,720);
        p.drawPath(floor);
    }
    for (int i=0; i<560; ++i) {
        QPointF point(rng.bounded(1280),rng.bounded(609));
        const double d=.36+2*std::pow(rng.generateDouble(),4);
        p.setBrush(QColor(203,253,221,rng.bounded(25,186)));
        p.drawEllipse(point,d,d);
        if (i%33==0) {
            halo(p,point,23,QColor(144,255,221,128));
            star(p,point,3.+d*2);
        }
    }
}

void shoal(QPainter &p) {
    QRandomGenerator rng(615);
    for (int i=0; i<46; ++i) {
        p.save();
        const double x = rng.bounded(322);
        p.translate(585+x,423-x*.11+std::sin(x*.053)*12+rng.bounded(54));
        p.rotate(rng.bounded(4,19)-13);
        const double r=.45+.72*rng.generateDouble();
        p.scale(r,r);
        p.setBrush(QColor(1,50,79,rng.bounded(94,160)));
        p.drawEllipse(QPointF(),11.,3.6);
        p.drawPolygon(QPolygonF{{-7,0},{-17,-4},{-16,0},{-17,4}});
        p.restore();
    }
}

void bubbles(QPainter &p) {
    QRandomGenerator rng(2801);
    for (const int root : {186,535,840,1100}) {
        for (int i=0; i<19; ++i) {
            const double y=130+rng.bounded(551);
            const double x=root+26*std::sin(.018*y)+rng.bounded(47)-24;
            const QPointF pos(x,y);
            const double r=rng.bounded(5) ? 1.5+3*rng.generateDouble() : 7.+9*rng.generateDouble();
            p.setBrush(QColor(118,248,234,31));
            p.setPen(QPen(QColor(160,255,247,157),.9));
            p.drawEllipse(pos,r,r);
            p.setPen(QPen(QColor(246,255,237,238),r*.145,Qt::SolidLine,Qt::RoundCap));
            const double a=.77*r;
            p.drawArc(QRectF(x-a,y-a,2*a,2*a),94*16,50*16);
            p.setPen(Qt::NoPen);
            p.setBrush(QColor(99,249,218,164));
            p.drawEllipse(pos+QPointF(.36*r,.62*r),r*.22,r*.13);
        }
    }
}

void kelp(QPainter &p, QPointF at, double height, QColor tip, QColor base) {
    p.save();
    p.translate(at);
    p.scale(height/250,height/250);
    for (int i=-3; i<=3; ++i) {
        p.save();
        p.rotate(i*17);
        p.scale(1,1-.17*std::abs(i));
        if (i%2) p.scale(-1,1);
        QPainterPath blade;
        blade.moveTo(0,6);
        blade.cubicTo(-45,-68,-49,-81,-16,-142);
        blade.cubicTo(2,-176,-18,-221,-11,-250);
        blade.cubicTo(5,-201,49,-201,5,-113);
        blade.cubicTo(-16,-73,11,-53,0,6);
        QLinearGradient tint(0,-250,0,0);
        tint.setColorAt(0,tip);
        tint.setColorAt(1,base);
        p.fillPath(blade,tint);
        QPainterPath rib;
        rib.moveTo(0,0);
        rib.cubicTo(-6,-55,-42,-64,-4,-132);
        rib.quadTo(12,-164,-5,-218);
        p.strokePath(rib,QPen(QColor(208,255,225,68),2));
        p.restore();
    }
    p.restore();
}

void coral(QPainter &p, QPointF at, double height, QColor base, QColor tip, unsigned seed) {
    QRandomGenerator rng(seed);
    p.save();
    p.translate(at);
    p.scale(height/210,height/210);
    auto fan = [&](auto &recurse, int level, double angle) -> void {
        p.save();
        p.rotate(angle);
        const double length=(.63+rng.generateDouble()*.52)*(33+level*7);
        const double width=4+level*4;
        const auto color = level ? base.lighter(100+12*(3-level)) : tip;
        QPainterPath arm;
        arm.moveTo(0,0);
        arm.quadTo(rng.bounded(19)-9,-length*.72,0,-length);
        p.strokePath(arm,QPen(color,width,Qt::SolidLine,Qt::RoundCap));
        p.strokePath(arm,QPen(QColor(255,239,166,52),width*.35,Qt::SolidLine,Qt::RoundCap));
        p.translate(0,-length);
        if (level) {
            recurse(recurse,level-1,-rng.bounded(21,42));
            recurse(recurse,level-1,rng.bounded(20,43));
            if (level>=2) recurse(recurse,level-1,rng.bounded(15)-7);
        } else {
            p.setBrush(cream);
            p.drawEllipse(QPointF(),2.15,2.15);
        }
        p.restore();
    };
    fan(fan,3,rng.bounded(25)-12);
    p.restore();
}

void garden(QPainter &p) {
    kelp(p,{55,555},419,QColor("#0baca1"),QColor("#112952"));
    coral(p,{1226,518},275,QColor("#b74b74"),QColor("#ffad84"),172);
    coral(p,{220,638},228,QColor("#dd4e60"),QColor("#ffae67"),241);
    kelp(p,{1051,707},254,QColor("#13e8c4"),QColor("#183e76"));
    kelp(p,{437,706},193,QColor("#49daba"),QColor("#0b5276"));
    kelp(p,{1198,654},277,QColor("#069ba0"),QColor("#112c5b"));
    coral(p,{906,673},149,QColor("#754783"),QColor("#ef90d7"),790);
    coral(p,{43,561},207,QColor("#884392"),QColor("#f285bb"),711);
}

void outcrop(QPainter &p, double x, double y, double size) {
    p.save();
    p.translate(x,y);
    p.scale(size,size);
    QLinearGradient shadow(0,-91,0,42);
    shadow.setColorAt(0,QColor("#135479"));
    shadow.setColorAt(.35,QColor("#0f325b"));
    shadow.setColorAt(1,QColor("#081d40"));
    QPainterPath rock;
    rock.moveTo(-144,54);
    rock.cubicTo(-145,-23,-85,-91,-58,-88);
    rock.cubicTo(-12,-124,139,-54,143,42);
    rock.lineTo(120,289);
    rock.lineTo(-137,289);
    p.fillPath(rock,shadow);
    p.setBrush(QColor("#227890"));
    p.drawEllipse(QPointF(-22,-91),35.,4.);
    p.drawEllipse(QPointF(-71,-79),14.,2.);
    for (int k=0; k<7; ++k) {
        const QPointF light(-72+k*19,-62+9*std::sin(k*1.21));
        p.setBrush(k%3?QColor("#02c8bd"):QColor("#d2fcbb"));
        p.drawEllipse(light,3.,2.5);
    }
    p.restore();
}

void sponge(QPainter &p, QPointF root, double scale) {
    p.save();
    p.translate(root);
    p.scale(scale,scale);
    for (int i=-2; i<3; ++i) {
        p.save();
        p.rotate(i*20);
        p.scale(1,(1.27-.24*std::abs(i)));
        QLinearGradient body(-20,-78,15,0);
        body.setColorAt(0,QColor("#ffab70"));
        body.setColorAt(.47,QColor("#ef4c67"));
        body.setColorAt(1,QColor("#7a3268"));
        QPainterPath stalk;
        stalk.moveTo(-11,0);
        stalk.quadTo(-19,-50,-22,-85);
        stalk.lineTo(22,-85);
        stalk.quadTo(14,-39,15,0);
        p.fillPath(stalk,body);
        p.setBrush(honey);
        p.drawEllipse(QPointF(0,-85),23.,9.);
        p.setBrush(QColor("#99254d"));
        p.drawEllipse(QPointF(0,-86),17.,5.);
        p.setBrush(QColor(255,223,162,112));
        for (int k=0;k<5;++k) p.drawEllipse(QPointF(-10+3*k,-69+k*9),2.+k*.28,2.+k*.28);
        p.restore();
    }
    p.restore();
}

void reef(QPainter &p) {
    outcrop(p,87,586,1.3);
    outcrop(p,1271,542,1.45);
    outcrop(p,308,709,1.2);
    outcrop(p,476,757,.86);
    outcrop(p,1072,710,1.4);
    outcrop(p,926,759,.77);
    kelp(p,{194,638},182,QColor("#28bdc5"),QColor("#173368"));
    kelp(p,{1219,612},190,QColor("#41edc7"),QColor("#17577c"));
    sponge(p,{105,599},.98);
    sponge(p,{1123,646},1.27);
    sponge(p,{399,724},.72);
    sponge(p,{890,729},.56);
    kelp(p,{1116,735},136,QColor("#07758d"),QColor("#081c44"));
    kelp(p,{110,678},103,QColor("#163c6c"),QColor("#061534"));
    kelp(p,{27,683},280,QColor("#092044"),QColor("#061837"));
    kelp(p,{271,735},159,QColor("#0f4f69"),QColor("#081d3f"));
    kelp(p,{1284,764},337,QColor("#0a224e"),QColor("#071532"));
    QRandomGenerator rng(837);
    for (int side : {0,1}) for (int i=0; i<34; ++i) {
        double x=rng.bounded(553), y=561+x*.41+rng.bounded(102);
        if (side) x=1280-x;
        QPointF center(x,y);
        halo(p,center,18,QColor(48,241,191,142));
        p.setBrush(cream);
        p.drawEllipse(center,3.,3.);
    }
}

// Eight separate poses in the shared clip. The tail narrows as it turns
// edge-on, with the pectoral fin following a quarter beat later.
void sunfin(QPainter &p, int pose) {
    constexpr double beat=2*std::numbers::pi/8;
    const double phase=std::sin(pose*beat);
    p.translate(168,104);
    p.save();
    p.translate(-74,0);
    p.rotate(phase*18);
    p.scale(.97-.31*std::abs(phase),1);
    QPainterPath tail;
    tail.moveTo(6,-6);
    tail.cubicTo(-21,-12,-55,-67,-78,-58);
    tail.quadTo(-94,-37,-67,-5);
    tail.cubicTo(-108,63,-66,84,-20,26);
    tail.quadTo(-8,14,6,9);
    QLinearGradient red(-81,-35,-5,16);
    red.setColorAt(0,QColor("#ffcb56"));
    red.setColorAt(.38,QColor("#ff7c37"));
    red.setColorAt(1,QColor("#d12e4c"));
    p.fillPath(tail,red);
    for (int side : {-1,1}) {
        p.save();
        p.scale(1,side);
        for (int k=0; k<3; ++k) {
            QPainterPath ray;
            ray.moveTo(-10,6);
            ray.quadTo(-61,31-k*7,-77+k*4,51-16*k);
            p.strokePath(ray,QPen(QColor(170,46,57,155),3,Qt::SolidLine,Qt::RoundCap));
        }
        p.restore();
    }
    p.restore();

    QPainterPath mane;
    mane.moveTo(-70,-14);
    mane.cubicTo(-48,-41,-101,-77,-66,-88);
    mane.quadTo(25,-127,70,-43);
    mane.lineTo(-70,-14);
    QLinearGradient flare(0,-98,0,-41);
    flare.setColorAt(0,honey);
    flare.setColorAt(.22,QColor("#ff6c37"));
    flare.setColorAt(1,QColor("#b32957"));
    p.fillPath(mane,flare);
    for (int i=0;i<6;++i) {
        QPainterPath line;
        line.moveTo(-63+i*15,-84-10*std::sin(i*.56));
        line.quadTo(-30+i*14,-65,5+i*10,-32);
        p.strokePath(line,QPen(QColor(159,26,78,144),3,Qt::SolidLine,Qt::RoundCap));
    }
    QPainterPath fan;
    fan.moveTo(-46,24);
    fan.quadTo(-49,65,-67,83);
    fan.quadTo(-18,117,38,42);
    p.fillPath(fan,red);
    QPainterPath body;
    body.moveTo(-97,-15);
    body.cubicTo(-56,-24,-47,-79,46,-71);
    body.cubicTo(103,-66,137,-33,139,4);
    body.cubicTo(132,49,77,74,19,65);
    body.cubicTo(-45,63,-52,24,-97,14);
    body.closeSubpath();
    QLinearGradient scales(4,-72,0,68);
    scales.setColorAt(0,QColor("#ffe785"));
    scales.setColorAt(.26,QColor("#ffae32"));
    scales.setColorAt(.57,QColor("#ff6b2b"));
    scales.setColorAt(.82,QColor("#ee4b39"));
    scales.setColorAt(1,QColor("#b81254"));
    p.fillPath(body,scales);
    p.save();
    p.setClipPath(body);
    p.setBrush(QColor("#ffd592"));
    p.drawEllipse(QPointF(91,73),91.,48.);
    p.setBrush(QColor("#fff3bf"));
    p.drawEllipse(QPointF(87,77),86.,46.);
    for (int i=0; i<2; ++i) {
        p.save();
        p.translate(40-i*79,0);
        if (i) p.scale(.62,.75);
        QPainterPath band;
        band.moveTo(-6,-90);
        band.cubicTo(-51,-50,-60,41,-9,90);
        band.lineTo(21,91);
        band.cubicTo(-26,39,-20,-49,19,-90);
        p.strokePath(band,QPen(QColor("#a62c42"),9));
        QLinearGradient white(0,-73,0,62);
        white.setColorAt(0,QColor("#fff9c8"));
        white.setColorAt(.43,QColor("#fffbdf"));
        white.setColorAt(1,QColor("#f0c0a2"));
        p.fillPath(band,white);
        p.restore();
    }
    for (int i=0;i<5;++i) {
        p.setBrush(QColor(255,245,167,181));
        p.drawEllipse(QPointF(-40+10*i,-23-8*std::sin(i*.58)),3.,3.);
    }
    p.restore();
    p.save();
    p.translate(24,19);
    p.rotate(-42-18*std::cos(beat*pose));
    p.scale(.92+.15*phase,1);
    QPainterPath paddle;
    paddle.moveTo(0,0);
    paddle.cubicTo(-42,-23,-86,-12,-68,19);
    paddle.quadTo(-44,54,0,0);
    QLinearGradient fin(-67,22,0,0);
    fin.setColorAt(0,honey);
    fin.setColorAt(.69,QColor("#ff7943"));
    fin.setColorAt(1,QColor("#bf2c49"));
    p.strokePath(paddle,QPen(QColor("#c23647"),4));
    p.fillPath(paddle,fin);
    p.setPen(QPen(QColor(175,34,57,125),2,Qt::SolidLine,Qt::RoundCap));
    for (int k=0; k<3; ++k) p.drawLine(-7,1,-58-3*k,17-k*10);
    p.restore();

    const QPointF eye(86,-14);
    p.setBrush(QColor("#be422f"));
    p.drawEllipse(eye+QPointF(0,-2),31.,31.);
    p.setBrush(cream);
    p.drawEllipse(eye,31.,31.);
    p.setBrush(dusk);
    p.drawEllipse(eye+QPointF(5,0),24.,24.);
    p.setBrush(QColor("#009c9e"));
    p.drawEllipse(eye+QPointF(6,3),21.,19.);
    p.setBrush(QColor("#131836"));
    p.drawEllipse(eye+QPointF(6,-3),19.,19.);
    p.setBrush(Qt::white);
    p.drawEllipse(eye+QPointF(-1,-11),7.,7.);
    p.drawEllipse(eye+QPointF(14,5),3.,3.);
    QPainterPath smile;
    smile.moveTo(100,24);
    smile.quadTo(113,35,130,13);
    p.strokePath(smile,QPen(QColor("#76223b"),4,Qt::SolidLine,Qt::RoundCap));
    p.setBrush(QColor("#f54346"));
    p.drawEllipse(QPointF(76,24),14.,7.);
    p.setBrush(cream);
    p.drawEllipse(QPointF(70,22),2.5,1.8);
    p.drawEllipse(QPointF(77,21),2.5,1.8);
}

template<class Draw>
void raster(Document &doc, Layer &layer, int start, int end, Draw paint) {
    auto drawing=doc.blankDrawing(start,end);
    auto &art=drawing.artwork.first();
    art.name=layer.name;
    QImage image(doc.size,QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    QPainter p(&image);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(Qt::NoPen);
    paint(p);
    p.end();
    art.pixels.importImage(image);
    art.pixels.tiles.removeIf([](const auto &it){
        const auto &tile=it.value();
        const auto *data=reinterpret_cast<const QRgb *>(tile.constBits());
        return std::none_of(data,data+tile.width()*tile.height(),[](QRgb value){return qAlpha(value);});
    });
    layer.drawings.append(std::move(drawing));
}

Document shot(bool longTake) {
    auto source=Document::create(false,{336,208},12);
    source.sceneName="Sunfin";
    source.length=8;
    auto &fish=source.layers.first();
    fish.name="Fin cycle";
    fish.drawings.clear();
    for (int n=0; n<source.length; ++n) raster(source,fish,n,n+1,[n](QPainter &p){sunfin(p,n);});
    auto doc=Document::create(false,page,longTake ? 36 : 12,
                              longTake ? "Long swim" : "Tidal lights",longTake ? 360 : Frames);
    const int last = doc.length-1;
    doc.sceneName="Coral passage";
    doc.symbols.append(Symbol{fishId,source,source.size,source.fps});
    doc.layers.clear();
    auto row = [&](QString name) -> Layer & {
        return doc.layers.emplaceBack(Layer{doc.nextId++,name,true,false,{}});
    };
    auto swim = [&](QString name, double size, int offset, QPointF a, QPointF b, QPointF c, QPointF d,
                    double from, double to) {
        auto &layer=row(name);
        layer.instance={fishId,0,offset,Playback::Loop,false};
        auto &tracks=layer.motion.tracks;
        tracks[PositionX].keys={{0,{a.x()-640,Ease::Linear,1,{},b.x()-a.x()}},
                                {last,{d.x()-640,Ease::Linear,1,c.x()-d.x(),{}}}};
        tracks[PositionY].keys={{0,{a.y()-360,Ease::Linear,1,{},b.y()-a.y()}},
                                {last,{d.y()-360,Ease::Linear,1,c.y()-d.y(),{}}}};
        tracks[ScaleX].base=tracks[ScaleY].base=size;
        tracks[Rotation].keys={{0,{from,Ease::Sine}},{last,{to}}};
    };
    swim("Sunfin · Lead",85,0,{457,381},{598,165},{786,179},{960,312},-23,21);
    swim("Sunfin · High",48,5,{237,193},{405,115},{536,123},{730,190},-13,11);
    swim("Sunfin · Low",56,3,{206,424},{382,383},{542,404},{722,373},-9,-16);
    swim("Sunfin · Scout",36,1,{106,303},{251,282},{379,267},{536,237},-13,-8);
    swim("Sunfin · Tiny",26,6,{82,177},{216,153},{341,168},{438,121},-14,-8);
    auto &camera=row("Camera");
    camera.camera=true;
    auto &lens=camera.motion.tracks;
    lens[PositionX].keys={{0,{0,Ease::Sine}},{last,{70}}};
    lens[PositionY].keys={{0,{0,Ease::Sine}},{last,{-34}}};
    lens[ScaleX].keys={{0,{100,Ease::Sine}},{last,{80}}};
    lens[ScaleY]=lens[ScaleX];

    auto paint = [&](QString name, void (*draw)(QPainter &)) -> Motion & {
        auto &layer=row(name);
        raster(doc,layer,0,doc.length,draw);
        return layer.motion;
    };
    paint("Reef",reef);
    paint("Bubbles",bubbles).tracks[PositionY].keys={{0,{0}},{last,{-127}}};
    auto &fronds=paint("Coral garden",garden).tracks;
    fronds[PivotY].base=330;
    fronds[Rotation].keys={{0,{-1.4,Ease::Sine}},{last/2,{1.4,Ease::Sine}},{last,{-1.4}}};
    paint("Distant shoal",shoal).tracks[PositionX].keys={{0,{-71}},{last,{104}}};
    paint("Lagoon",lagoon);
    require(doc.valid(),"Invalid scene");
    return doc;
}
} // namespace

int main(int argc, char **argv) {
    QCoreApplication app(argc,argv);
    try {
        const bool longTake = argc==3 && app.arguments()[2]=="--long";
        require(argc==2 || longTake,"Pass an output folder and optionally --long");
        QDir out(app.arguments()[1]);
        Project project{shot(longTake),{},0};
        const auto path = out.filePath(project.doc.name+".celproj");
        const auto movie = out.filePath(project.doc.name+".mp4");
        require(!QFileInfo::exists(path) && !QFileInfo::exists(movie),"Choose a fresh output folder");
        QString error;
        require(save(path,project,error),error);
        auto reopened = load(path,error);
        require(reopened && !reopened->legacy && !reopened->recovered,error);
        QSet<QByteArray> frames;
        for (int i=0; i<project.doc.length; ++i) {
            const auto frame = reopened->doc.image(i);
            require(!frame.isNull() && frame==project.doc.image(i),QString("Mismatch at %1").arg(i+1));
            QByteArrayView pixels(reinterpret_cast<const char *>(frame.constBits()),frame.sizeInBytes());
            frames.insert(QCryptographicHash::hash(pixels,QCryptographicHash::Sha256));
        }
        require(frames.size()==project.doc.length,"Expected distinct frames");
        const auto video = writeMovie(reopened->doc,{movie,false,1,project.doc.length,page,36,false});
        require(video.status==SequenceStatus::Completed,video.message);
        std::cout << frames.size() << " distinct frames matched after reopening. Exported at 36 fps.\n";
        return 0;
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
