// QT_QPA_PLATFORM=offscreen build/psd_study path/to/new-directory
#include "store.h"
#include <QDir>
#include <QGuiApplication>
#include <QPainter>
#include <QPainterPath>
#include <QRandomGenerator>
#include <algorithm>
#include <cmath>
#include <iostream>
#include <numbers>
#include <stdexcept>

using namespace cel;
namespace {
constexpr QSize page{1280,720};
constexpr double pi=std::numbers::pi;
const QColor pearl("#fffbd8"),ice("#acfffd"),peach("#ffab7f"),rose("#ff5789"),violet("#9940ac");

void check(bool ok,const QString &message) {
    if (!ok) throw std::runtime_error(message.toStdString());
}
QColor tint(QColor c,int a) {
    c.setAlpha(a);
    return c;
}
void oval(QPainter &p,QBrush brush,QPointF at,double rx,double ry) {
    p.setBrush(brush);
    p.drawEllipse(at,rx,ry);
}
void stroke(QPainter &p,QBrush brush,const QPainterPath &path,double width) {
    p.strokePath(path,QPen(brush,width,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));
}
void glow(QPainter &p,QPointF at,double radius,QColor c) {
    QRadialGradient glow(at,radius);
    glow.setColorAt(0,c);
    glow.setColorAt(.52,tint(c,c.alpha()/3));
    glow.setColorAt(1,tint(c,0));
    oval(p,glow,at,radius,radius);
}
void star(QPainter &p,QPointF at,double r,QColor color) {
    QPainterPath path({0,-r});
    for (QPointF point : {QPointF(.65*r,0),QPointF(0,r),QPointF(-.65*r,0),QPointF(0,-r)})
        path.quadTo(0,0,point.x(),point.y());
    p.fillPath(path.translated(at),color);
}

void sea(QPainter &p) {
    QRadialGradient g(910,-210,1010);
    g.setColorAt(0,QColor("#d1ffdf"));
    g.setColorAt(.27,QColor("#24d4cb"));
    g.setColorAt(.46,QColor("#028496"));
    g.setColorAt(.72,QColor("#123d6a"));
    g.setColorAt(1,QColor("#181733"));
    p.fillRect(QRect({},page),g);
    glow(p,{150,30},390,QColor(16,193,199,95));
}
void rays(QPainter &p) {
    QRandomGenerator rng(6811);
    for (int i=0;i<30;++i) {
        const double x=450+rng.bounded(835),w=3+rng.bounded(74),reach=140+rng.bounded(400);
        QLinearGradient beam(x,0,x,reach);
        beam.setColorAt(0,tint(ice,rng.bounded(50,131)));
        beam.setColorAt(1,tint(ice,0));
        auto bottom=[&](double a){return QPointF(a+(a-1250)*reach/760,reach);};
        p.setBrush(beam);
        p.drawPolygon(QPolygonF{{x,0},{x+w,0},bottom(x+w),bottom(x)});
    }
    for (int i=0;i<130;++i) {
        const double x=rng.bounded(1400),y=52*std::pow(rng.generateDouble(),2);
        oval(p,tint(pearl,rng.bounded(30,140)),{x,y},rng.bounded(9,76),.5+rng.bounded(4));
    }
}
void plankton(QPainter &p) {
    QRandomGenerator rng(689025);
    for (int i=0;i<760;++i) {
        const QPointF at(rng.bounded(1280),rng.bounded(720));
        const double r=.45+2.1*std::pow(rng.generateDouble(),3);
        const auto color=i%5?ice:pearl;
        if (i%29==0) {
            glow(p,at,18,tint(color,85));
            star(p,at,4+2*r,color);
        } else oval(p,tint(color,rng.bounded(48,181)),at,r,r);
    }
    for (auto at:{QPoint(127,259),QPoint(440,207),QPoint(953,326),QPoint(1126,159),QPoint(617,610)}) {
        for (int i=0;i<6;++i) {
            const double r=i==0?10:rng.bounded(2,7);
            oval(p,QColor(146,255,249,45),at,r,r);
            QPainterPath shine;
            QRectF bubble(at.x()-r,at.y()-r,2*r,2*r);
            shine.arcMoveTo(bubble,70);
            shine.arcTo(bubble,70,93);
            stroke(p,tint(ice,181),shine,1.5);
            oval(p,pearl,at+QPointF(-.38*r,-.51*r),r*.17,r*.17);
            at+=QPoint(rng.bounded(-19,25),-rng.bounded(12,42));
        }
    }
}

// All parts share the bell's local coordinates. The tendrils bend away
// from the direction of travel, with the longest strands catching the light.
void underside(QPainter &p) {
    QRadialGradient g(0,2,192);
    g.setColorAt(0,peach);
    g.setColorAt(.54,rose);
    g.setColorAt(1,violet);
    oval(p,g,{0,-4},187,47);
    for (int i=-7;i<=7;++i) {
        const double x=i*23;
        oval(p,tint(peach,162),{x,25-.00086*x*x},14,13);
    }
}
void threads(QPainter &p) {
    QRandomGenerator rng(943);
    for (int i=0;i<22;++i) {
        const double start=-164+328.*i/21,phase=1.5*i,h=316+rng.bounded(183)-.63*std::abs(start);
        auto point=[&](double t) {
            const double y=h*t;
            const double drift=(15+14*t)*std::sin(10*t+phase)+4*std::cos(27*t-phase);
            return QPointF(start*(1-.25*t)-.60*y*t+drift,y+drift*t);
        };
        QPainterPath path(point(0));
        for (int j=1;j<=140;++j) path.lineTo(point(j/140.));
        QLinearGradient g(0,0,0,h);
        g.setColorAt(0,pearl);
        g.setColorAt(.46,i%2?rose:ice);
        g.setColorAt(1,tint(i%2?peach:ice,30));
        stroke(p,g,path,1.4+1.45*(i%3));
        if (i%3==1) {
            for (int j=0;j<13;++j) {
                const double t=.25+j*.057;
                const auto r=3.6-1.95*t;
                oval(p,pearl,point(t),r,r);
            }
        }
    }
}
void ribbons(QPainter &p) {
    // Two fluttering edges form each oral arm. A shorter highlight on every
    // crest makes the folds read even when scaled down for a thumbnail.
    for (int i:{0,4,1,3,2}) {
        const double start=(i-2)*43,h=442-std::abs(i-2)*52+(i%2)*22;
        auto point=[&](double t,double side) {
            const double y=h*t,s=10*t+1.6*i;
            const double fold=46*t+2.2*i;
            const double r=std::pow(1-t,.6)*(19+6*std::sin(fold)+4*side*std::cos(fold));
            const double drift=24*std::sin(s)+side*r;
            return QPointF(start-.56*y*t+drift,y+drift*t);
        };
        QPainterPath edge(point(0,-1));
        for (int j=1;j<=180;++j) edge.lineTo(point(j/180.,-1));
        auto arm=edge;
        for (int j=180;j>=0;--j) arm.lineTo(point(j/180.,1));
        QLinearGradient g(0,0,0,h);
        g.setColorAt(0,i==2?pearl:peach);
        g.setColorAt(.34,i%2?QColor("#ad54c0"):QColor("#ff6b83"));
        g.setColorAt(.7,i%2?QColor("#7e6fdd"):QColor("#fe99b0"));
        g.setColorAt(1,tint(ice,145));
        p.fillPath(arm,g);
        stroke(p,tint(pearl,175),edge,2.8);
        for (int j=0;j<8;++j) {
            const double t=((j+.5)*2*pi-2.2*i)/46;
            if (t<.04 || t>.91) continue;
            QPainterPath fold(point(t-.03,-1));
            fold.quadTo(point(t,-.3),point(t+.025,1));
            fold.quadTo(point(t+.02,-.46),point(t-.03,-1));
            p.fillPath(fold,tint(pearl,111));
        }
    }
}
QPainterPath cap() {
    QPainterPath shell({-188,0});
    shell.cubicTo(-202,-95,-118,-180,-3,-180);
    shell.cubicTo(106,-180,199,-106,188,0);
    for (int i=0;i<8;++i) {
        const double x=188-47*i;
        auto rim=[](double x){return 23*(1-x*x/(188*188));};
        shell.quadTo(x-23.5,34+rim(x-23.5),x-47,rim(x-47));
    }
    return shell;
}
void bell(QPainter &p,bool cool) {
    const auto shell=cap();
    QRadialGradient g(-52,-165,235);
    g.setColorAt(0,pearl);
    g.setColorAt(.37,cool?ice:peach);
    g.setColorAt(.75,cool?QColor("#39bbff"):rose);
    g.setColorAt(1,cool?QColor("#6756eb"):violet);
    p.fillPath(shell,g);
    p.save();
    p.setClipPath(shell);
    for (int i=-3;i<=3;++i) {
        const double x=i*47;
        QPainterPath rib({x,38});
        rib.cubicTo(x*1.14,-54,x*.52,-157,-16,-180);
        rib.cubicTo(x*.7,-144,x*1.32+27,-53,x+24,38);
        p.fillPath(rib,QColor(255,250,210,53));
    }
    QLinearGradient lip(0,-60,0,38);
    lip.setColorAt(0,tint(pearl,0));
    lip.setColorAt(1,cool?ice:peach);
    p.fillRect(shell.boundingRect(),lip);
    p.restore();
}
void freckles(QPainter &p) {
    const auto shell=cap();
    stroke(p,pearl,shell,5.5);
    QPainterPath shine({-164,-62});
    shine.cubicTo(-145,-116,-70,-169,-11,-161);
    shine.cubicTo(-90,-151,-137,-90,-164,-62);
    p.fillPath(shine,pearl);
    QRandomGenerator rng(695);
    for (int i=0;i<86;++i) {
        const double x=rng.bounded(-188,189),y=rng.bounded(-136,-20);
        const double r=.7+3.7*std::pow(rng.generateDouble(),2);
        if (shell.contains(QRectF(x-11,y-11,22,22)))
            oval(p,tint(pearl,rng.bounded(130,255)),{x,y},r,r*.89);
    }
    for (int i=-19;i<=19;++i) {
        const double x=i*9.4;
        const double r=(i%5==0)?5:2;
        oval(p,pearl,{x,-19-.00053*x*x+8*std::pow(std::sin(i*pi/5),2)},r,r);
    }
    star(p,{-105,-120},19,pearl);
    star(p,{124,-66},12,pearl);
}
void distant(QPainter &p) {
    auto small=[&](int x,int y,double scale,double angle) {
        p.save();
        p.translate(x,y);
        p.rotate(angle);
        p.scale(scale,scale);
        underside(p);
        threads(p);
        ribbons(p);
        bell(p,true);
        freckles(p);
        p.restore();
    };
    small(316,179,.36,16);
    small(1053,250,.27,-13);
}
void bloom(QPainter &p) {
    glow(p,{735,274},320,QColor(255,90,146,135));
    glow(p,{610,414},230,QColor(198,73,195,121));
    glow(p,{316,179},147,QColor(4,237,249,153));
    glow(p,{1053,250},119,QColor(4,237,249,173));
}

void kelp(QPainter &p) {
    QRandomGenerator rng(3119);
    for (int i=0;i<100;++i) {
        const double x=rng.bounded(1320),w=rng.bounded(9,32),sway=rng.bounded(-30,31);
        const double h=65+std::pow(std::abs(x-640)/640,2)*420*rng.generateDouble();
        QPainterPath blade({x-w,726});
        blade.cubicTo(x+2*sway,720-h*.41,x-2*sway,720-h*.65,x+sway,720-h);
        blade.cubicTo(x-sway,720-h*.75,x+2*sway+w,720-h*.39,x+w,726);
        p.fillPath(blade,QColor(42,78,144,rng.bounded(105,208)));
    }
}
void garden(QPainter &p) {
    QRandomGenerator rng(889);
    auto fan=[&](double x,double y,double scale,double tilt) {
        p.save();
        p.translate(x,y);
        p.rotate(tilt);
        p.scale(scale,scale);
        QLinearGradient reef(0,0,0,-248);
        reef.setColorAt(0,QColor("#482067"));
        reef.setColorAt(.63,rose);
        reef.setColorAt(1,QColor("#ffc589"));
        auto sprout=[&](auto &self,QPointF start,double angle,double length,int n)->void {
            const auto a=angle*pi/180;
            auto end=start+QPointF(std::sin(a),-std::cos(a))*length;
            QPainterPath path(start);
            path.quadTo(start+QPointF(.4*length*std::sin(a),-.63*length),end);
            stroke(p,reef,path,3+2.6*n);
            if (n==0) {
                glow(p,end,13,QColor(255,115,121,123));
                oval(p,peach,end,3.2,3.8);
                return;
            }
            for (int side:{-1,1})
                self(self,end,.58*angle+side*rng.bounded(20,59),length*(.62+.19*rng.generateDouble()),n-1);
        };
        sprout(sprout,{0,0},0,84,5);
        p.restore();
    };
    fan(54,665,1.16,12);
    fan(229,744,.91,29);
    fan(1237,665,1.17,-17);
    fan(1059,730,.94,-25);
    auto leaves=[&](double x,double y,double scale) {
        p.save();
        p.translate(x,y);
        p.scale(scale,scale);
        for (int i=0;i<16;++i) {
            p.save();
            p.rotate(rng.bounded(-74,75));
            const double h=rng.bounded(62,198),w=rng.bounded(14,40);
            QPainterPath leaf({0,0});
            leaf.cubicTo(-w,-.4*h,-w*1.4,-.9*h,12,-h);
            leaf.cubicTo(w*1.42,-.63*h,w,-.3*h,0,0);
            QLinearGradient g(0,-h,0,0);
            g.setColorAt(0,i%2?QColor("#259faa"):QColor("#674899"));
            g.setColorAt(.82,QColor("#130e39"));
            p.fillPath(leaf,g);
            QPainterPath vein({0,-6});
            vein.quadTo(-9,-.65*h,9,-.93*h);
            stroke(p,QColor(125,234,221,87),vein,2);
            p.restore();
        }
        p.restore();
    };
    leaves(114,725,1.27);
    leaves(388,770,.97);
    leaves(930,748,.84);
    leaves(1178,710,1.28);
    QPainterPath bed({-10,483});
    bed.cubicTo(95,555,56,653,229,678);
    bed.cubicTo(421,707,471,764,637,776);
    bed.cubicTo(976,656,1150,726,1291,484);
    bed.lineTo(1291,778);
    bed.lineTo(-10,778);
    p.fillPath(bed,QColor("#110e2b"));
    for (int i=0;i<220;++i) {
        const double x=rng.bounded(1280);
        const double y=700-145*std::pow((x-640)/640,6)+rng.bounded(50);
        const double r=rng.bounded(2,10);
        oval(p,QColor(146,126,174,149),{x,y},r,r*.52);
    }
    for (int i=0;i<93;++i) {
        const double x=rng.bounded(1290);
        const double y=rng.bounded(666,758)-130*std::pow((x-640)/640,6)+48*std::sin(.018*x);
        const double r=rng.bounded(5,14);
        const auto color=i%3?peach:rose;
        QPainterPath stem({x,758});
        stem.quadTo(x-24,y+45,x,y);
        stroke(p,QColor("#40234e"),stem,r*1.46);
        oval(p,color,{x,y},r,r*.76);
        oval(p,QColor("#b83561"),{x,y-1},r*.58,r*.37);
        oval(p,pearl,{x-r*.64,y-r*.27},1.8,1.8);
    }
}

void grain(QImage &image) {
    QRandomGenerator rng(6805);
    for (int y=0;y<image.height();++y) {
        auto *row=reinterpret_cast<QRgb *>(image.scanLine(y));
        for (int x=0;x<image.width();++x) {
            const auto pixel=row[x];
            if (qAlpha(pixel)!=255) continue;
            const int noise=rng.bounded(11)-rng.bounded(11);
            auto tone=[&](int c){return std::clamp(c+noise,0,255);};
            row[x]=qRgb(tone(qRed(pixel)),tone(qGreen(pixel)),tone(qBlue(pixel)));
        }
    }
}

Document study() {
    auto doc=Document::create(false,page,12,"Moon tide",1);
    doc.layers.clear();
    auto group=[&](const QString &name,int depth) {
        Layer layer{doc.nextId++,name,true,false,{}};
        layer.stack.group=true;
        layer.stack.depth=depth;
        doc.layers.append(layer);
    };
    auto add=[&](const QString &name,int depth,auto draw,double opacity=1,Blend blend=Blend::Normal,
                 bool visible=true) {
        Layer layer{doc.nextId++,name,visible,false,{doc.blankDrawing(0,1)},opacity};
        layer.stack.depth=depth;
        layer.stack.blend=blend;
        auto &art=layer.drawings.first().artwork.first();
        art.name=name;
        QImage image(page,QImage::Format_ARGB32_Premultiplied);
        image.fill(Qt::transparent);
        QPainter p(&image);
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(Qt::NoPen);
        draw(p);
        p.end();
        grain(image);
        art.pixels.importImage(image);
        art.pixels.tiles.removeIf([](const auto &entry) {
            const auto &tile=entry.value();
            const auto *data=reinterpret_cast<const QRgb *>(tile.constBits());
            return std::none_of(data,data+tile.width()*tile.height(),[](QRgb value){return qAlpha(value);});
        });
        doc.layers.append(layer);
    };
    auto jelly=[](auto draw) {
        return [draw](QPainter &p) {
            p.translate(746,295);
            p.rotate(24);
            draw(p);
        };
    };
    add("Coral garden",0,garden);
    group("Moon jelly",0);
    group("Bell",1);
    add("Pearl highlights",2,jelly(freckles));
    add("Blue moon",2,jelly([](QPainter &p){bell(p,true);}),1,Blend::Normal,false);
    add("Apricot",2,jelly([](QPainter &p){bell(p,false);}));
    add("Silk ribbons",1,jelly(ribbons));
    add("Trailing threads",1,jelly(threads),.85);
    add("Underside",1,jelly(underside));
    group("Lagoon",0);
    add("Bioluminescence",1,bloom,.85,Blend::Screen);
    add("Distant drifters",1,distant,.7);
    add("Plankton",1,plankton);
    add("Kelp forest",1,kelp,.75,Blend::Multiply);
    add("Sunbeams",1,rays,.5,Blend::Screen);
    add("Deep water",1,sea);
    check(doc.valid(),"Invalid Moon tide study");
    return doc;
}
}

int main(int argc,char **argv) {
    QGuiApplication app(argc,argv);
    try {
        check(argc==2,"Usage: psd_study output-directory");
        QDir dir(app.arguments().at(1));
        check((dir.exists() && dir.isEmpty()) || (!dir.exists() && QDir().mkpath(dir.absolutePath())),
              "Choose a fresh output directory");
        Project project{study(),{},0};
        const auto illustration=project.doc.image(0);
        const auto folder=dir.filePath(project.doc.name+".celproj");
        const auto png=dir.filePath(project.doc.name+".png");
        QString error;
        check(save(folder,project,error),error);
        auto saved=load(folder,error);
        check(saved && !saved->recovered && !saved->legacy && saved->doc.size==page &&
              !saved->doc.background.isValid() && saved->doc.length==1 && saved->doc.layers.size()==16 &&
              saved->doc.image(0)==illustration,"Moon tide changed after reopening "+error);
        check(illustration.save(png) && QImage(png).convertToFormat(illustration.format())==illustration,
              "Moon tide PNG changed on reload");
        for (int i=0;i<saved->doc.layers.size();++i) {
            const auto &layer=saved->doc.layers[i];
            const auto &source=project.doc.layers[i];
            check(layer.name==source.name && layer.stack==source.stack && layer.visible==source.visible &&
                  !layer.locked && layer.opacity==source.opacity,"Layer changed on reload "+source.name);
        }
        for (auto *doc:{&saved->doc,&project.doc}) {
            check(!doc->layers[4].visible,"Expected a hidden alternate bell");
            doc->layers[4].visible=true;
        }
        const auto alternate=saved->doc.image(0);
        check(alternate!=illustration && alternate==project.doc.image(0),"Alternate bell changed on reload");
        std::cout<<"Verified Moon tide, its 1280 x 720 PNG, nested layers and alternate bell.\n";
    } catch (const std::exception &e) {
        std::cerr<<e.what()<<'\n';
        return 1;
    }
}
