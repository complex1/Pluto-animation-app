// QT_QPA_PLATFORM=offscreen build/panorama_study path/to/new-directory
#include "movie.h"
#include "store.h"
#include <QDir>
#include <QGuiApplication>
#include <QPainter>
#include <QPainterPath>
#include <QRandomGenerator>
#include <algorithm>
#include <cmath>
#include <iostream>
#include <stdexcept>

using namespace cel;
namespace {
constexpr QSize stage{3072,720},camera{1280,720};
constexpr int frames=96,rate=24;
const QColor cream("#fff2c2"),gold("#ffba68"),dusk("#392f59"),dark("#1b203e");

void check(bool ok,const QString &message) {
    if (!ok) throw std::runtime_error(message.toStdString());
}
QColor fade(QColor color,int alpha) {
    color.setAlpha(alpha);
    return color;
}
void poly(QPainter &p,QBrush fill,const QPolygonF &shape) {
    p.setBrush(fill);p.drawPolygon(shape);
}
void oval(QPainter &p,QBrush fill,double x,double y,double rx,double ry) {
    p.setBrush(fill);p.drawEllipse(QPointF(x,y),rx,ry);
}
void rect(QPainter &p,QBrush fill,double x,double y,double w,double h,double r=0.) {
    p.setBrush(fill);p.drawRoundedRect(QRectF(x,y,w,h),r,r);
}
void line(QPainter &p,QColor ink,double x,double y,double dx,double dy,double width=1) {
    QPainterPath path({x,y});
    path.lineTo(x+dx,y+dy);
    p.strokePath(path,QPen(ink,width,Qt::SolidLine,Qt::RoundCap));
}
QLinearGradient wash(double y,double end,QColor top,QColor base) {
    QLinearGradient g(0,y,0,end);g.setColorAt(0,top);g.setColorAt(1,base);
    return g;
}
void halo(QPainter &p,QColor color,double x,double y,double r) {
    QRadialGradient g(x,y,r);
    g.setColorAt(0,color);
    g.setColorAt(.5,fade(color,color.alpha()/3));g.setColorAt(1,fade(color,0));
    oval(p,g,x,y,r,r);
}

void sky(QPainter &p) {
    QLinearGradient sunset=wash(0,420,QColor("#6659a7"),QColor("#ffe395"));
    sunset.setColorAt(.29,QColor("#d977a1"));sunset.setColorAt(.56,QColor("#ff9d75"));
    p.fillRect(QRect({},stage),sunset);
    QRandomGenerator rng(321);
    for (int i=0;i<190;++i)
        oval(p,fade(cream,rng.bounded(100,240)),rng.bounded(stage.width()),rng.bounded(116),rng.bounded(4)*.27+.2,.8);
}

void sunlight(QPainter &p) {
    halo(p,QColor(255,196,108,220),1092,208,497);
    halo(p,QColor(255,224,120,252),1092,208,210);
    oval(p,QColor("#fff7ca"),1092,208,87,87);
}

void clouds(QPainter &p) {
    QRandomGenerator rng(888);
    auto cloud=[&](double x,double y,double width,double height) {
        p.save();p.translate(x,y);p.scale(width/400.,height/100.);
        QPainterPath top({0,91});
        top.cubicTo(50,82,69,96,97,68);
        top.quadTo(127,39,153,57);
        top.cubicTo(158,18,190,36,204,14);
        top.cubicTo(245,-19,306,13,310,53);
        top.quadTo(340,39,360,76);
        top.lineTo(423,88);
        top.cubicTo(367,97,80,97,0,91);
        p.fillPath(top,wash(0,97,QColor("#e387a3"),QColor("#ffd486")));
        p.fillPath(top.translated(5,-4),wash(-14,94,QColor("#a05ba0"),QColor("#ffab81")));
        p.restore();
    };
    cloud(38,40,271,38);cloud(523,76,319,51);cloud(1065,36,515,78);
    cloud(1413,114,202,32);cloud(1821,56,399,49);cloud(2489,29,410,64);
    for (int i=0;i<160;++i) {
        const double x=rng.bounded(2650),y=rng.bounded(60,290);
        const double w=rng.bounded(30,236),h=rng.bounded(2,9);
        poly(p,fade(cream,rng.bounded(38,125)),{{x,y},{x+w*.65,y-h},{x+w,y-2},{x+w*.2,y+1}});
    }
    for (int i=0;i<8;++i) {
        const double x=718+i*24.,y=99-9*std::sin(i*.88)-i*6.;
        const double w=5+rng.bounded(8);
        QPainterPath path({x-w,y-2});path.quadTo(x-3,y-4,x,y+2);path.quadTo(x+2,y-5,x+w,y-6);
        p.strokePath(path,QPen(dusk,1.7));
    }
}

// A shared ridgeline, subdivided with progressively finer broken rock.
void split(QPolygonF &outline,QPointF a,QPointF b,double roughness,QRandomGenerator &rng) {
    if (b.x()-a.x()<6) {outline<<a;return;}
    QPointF mid=(a+b)*.5;
    mid.ry()+=roughness*(rng.generateDouble()-.5);
    split(outline,a,mid,roughness*.62,rng);
    split(outline,mid,b,roughness*.62,rng);
}
QPolygonF ridge(const QPolygonF &anchors,double amount,QRandomGenerator &rng) {
    QPolygonF profile;
    for (int i=1;i<anchors.size();++i) split(profile,anchors[i-1],anchors[i],amount,rng);
    return profile<<anchors.last();
}

void peaks(QPainter &p) {
    QRandomGenerator rng(166);
    auto mountain=[&](double x,double y,double scale,bool rightLit) {
        p.save();p.translate(x,y);p.scale(rightLit?-scale:scale,scale);
        p.shear(.22*std::sin(x*.012),0);
        auto silhouette=ridge({{-495,356},{-309,212},{-291,216},{-219,146},{-189,179},
            {-112,78},{-93,85},{-63,54},{-54,43},{0,0},{65,88},{89,102},{147,171},
            {173,147},{265,223},{343,272},{366,266},{492,370}},12,rng);
        silhouette<<QPointF(492,433)<<QPointF(-495,433);
        auto shade=wash(-5,304,QColor("#544385"),QColor("#e6868a"));
        auto light=wash(4,283,QColor("#ffae79"),QColor("#f58b80"));
        poly(p,shade,silhouette);
        p.save();
        QPainterPath mask;mask.addPolygon(silhouette);
        p.setClipPath(mask);
        poly(p,light,{{-552,390},{-197,393},{-90,202},{-56,178},{-18,113},{-30,120},
            {-11,89},{-13,70},{2,6},{0,-42},{-492,67}});
        poly(p,QColor("#9a5782"),{{2,0},{130,319},{45,172},{22,158},{3,67},{11,110},{-13,119}});
        poly(p,QColor("#c16a80"),{{-38,89},{-128,269},{-147,245},{-249,374},{-201,223}});
        poly(p,QColor("#a25982"),{{-113,68},{-191,251},{-118,181},{-141,225},{-57,120}});
        poly(p,light,{{173,142},{77,215},{96,261},{73,315},{152,227},{135,226}});
        poly(p,QColor("#784987"),{{171,145},{186,211},{213,236},{202,188}});
        poly(p,QColor("#f39778"),{{-226,143},{-289,307},{-198,227}});
        // A broken snow line with sunlit and shaded facets.
        const auto snow=QColor("#ffedbd"),shadow=QColor("#e9a3af");
        poly(p,snow,{{-245,161},{-230,207},{-193,164},{-180,182},{-171,249},{-133,170},
            {-146,178},{-104,95},{-115,167},{-70,124},{-81,159},{-12,53},{-2,44},{2,-12},{-97,-15}});
        poly(p,shadow,{{0,-5},{-2,43},{8,32},{45,136},{50,119},{53,158},{71,123},
            {106,172},{87,104},{177,159},{182,104},{92,21}});
        poly(p,snow,{{170,136},{112,200},{142,183},{130,202},{175,161},{182,174},{181,146}});
        poly(p,shadow,{{175,144},{225,223},{223,199},{271,247},{255,186}});
        for (int i=0;i<240;++i) {
            const double u=rng.bounded(-366,286),v=rng.bounded(57,306),h=rng.bounded(4,39);
            if (v<67+std::abs(u)*.8) continue;
            double run=(u<0?-.77:.55)*h;
            if (i%3==0) run*=-.7;
            poly(p,fade(i%3?snow:dusk,rng.bounded(23,90)),{{u,v},{u+run,v+h},{u+3,v+h*.26}});
        }
        p.restore();p.restore();
    };
    mountain(683,187,.72,true);mountain(312,96,1.08,true);
    mountain(1560,203,.83,false);mountain(2257,145,.92,false);mountain(1936,65,1.13,false);
    mountain(2754,121,1,true);
}

void tree(QPainter &p,double x,double y,double height,QColor color) {
    p.save();p.translate(x,y);p.scale(height/100.,height/100.);
    auto bough=[](int i) {return 5+i*2.4;};
    QPolygonF left;
    left<<QPointF(0,-100);
    for (int i=0;i<7;++i) {
        const double w=bough(i),v=-82+i*11;
        left<<QPointF(-w*.62,v-3)<<QPointF(-w,v)<<QPointF(-w*.55,v-1)
            <<QPointF(-w*.76,v+1.5)<<QPointF(-w*.36,v);
    }
    QPolygonF pine=left;
    for (auto it=left.crbegin();it!=left.crend();++it) pine<<QPointF(-it->x(),it->y()+1.5);
    rect(p,color,-1.3,-49,2.6,50);poly(p,color,pine);p.restore();
}

void valley(QPainter &p) {
    QRandomGenerator rng(810);
    for (int j=0;j<3;++j) {
        const QColor top[]={QColor("#b4658e"),QColor("#795486"),QColor("#463f72")};
        const QColor low[]={QColor("#ffbc87"),QColor("#c5768a"),QColor("#816086")};
        QPolygonF points;
        for (int i=0;i<19;++i) {
            const double x=i*176;
            points<<QPointF(x,298.+j*53+std::sin(x/170+j*4)*33+rng.bounded(39));
        }
        auto profile=ridge(points,33-j*4,rng);
        QPolygonF shape=profile;
        shape<<QPointF(3168,552)<<QPointF(0,552);
        poly(p,wash(254+j*52,431+j*58,top[j],low[j]),shape);
        if (j==2) for (auto point:profile)
            tree(p,point.x(),point.y()+6,rng.bounded(11,39),top[j]);
    }
    p.fillRect(0,505,3072,215,wash(501,734,QColor("#feac74"),QColor("#705288")));
    for (int i=0;i<1300;++i) {
        const double x=rng.bounded(3072),y=rng.bounded(508,720);
        rect(p,fade(i%2?cream:dusk,rng.bounded(28,100)),x,y,rng.bounded(4,110),rng.bounded(2)+.8);
    }
    for (int i=0;i<26;++i) {
        const double x=rng.bounded(10,3072),y=rng.bounded(495,510);
        tree(p,x,y,47+rng.bounded(60),QColor("#50426c"));
        tree(p,x+17,y,26+rng.bounded(48),QColor("#474569"));
    }
    for (int i=0;i<200;++i) {
        const double x=rng.bounded(3072),y=rng.bounded(445,483);
        if (std::sin(x/128.)<0) continue;
        rect(p,gold,x,y,3,2);
    }
}

void bridge(QPainter &p) {
    const auto stone=wash(492,707,QColor("#58324f"),QColor("#2a2949"));
    auto arcade=[&](int x,int y,QBrush fill) {
        QPainterPath path;
        path.setFillRule(Qt::OddEvenFill);
        path.addRect(-100,500,3400,350);
        for (int j=-1;j<=16;++j) {
            const double u=192*j+x,h=535+y;
            path.moveTo(u+17,813);path.lineTo(u+17,h+79);
            path.arcTo(QRectF(u+17,h,158,158),180,-180);
            path.lineTo(u+175,813);
        }
        p.fillPath(path,fill);
    };
    arcade(-12,8,QColor("#201f3d"));
    arcade(0,0,stone);
    for (int i=0;i<=16;++i) {
        const double x=i*192;
        rect(p,fade(gold,65),x-14,528,4,192);
        rect(p,fade(dark,95),x-7,587,21,158);
        rect(p,QColor("#352c49"),x-22,604,44,13);
        rect(p,QColor("#8a5260"),x-22,602,44,4);
        rect(p,dark,x-17,616,34,4);
        QPainterPath keystone;
        keystone.moveTo(x+17,614);
        keystone.arcTo(QRectF(x+15,533,162,162),180,-180);
        p.strokePath(keystone,QPen(QColor("#9b5460"),4));
        for (int j=0;j<20;++j) {
            const double a=j*3.14159265/19;
            line(p,fade(dark,155),x+96+81*std::cos(a),614-81*std::sin(a),
                 9*std::cos(a),-9*std::sin(a),2);
        }
    }
    rect(p,dark,0,480,3072,31);rect(p,QColor("#ad5d57"),0,491,3072,4);
    rect(p,QColor("#332643"),0,516,3072,6);
    rect(p,gold,0,481,3072,2);
    for (int i=0;i<3072;i+=16) {
        rect(p,QColor("#372540"),i,470,4,11);
        rect(p,QColor("#e69261"),i,470,1.5,11);
    }
    rect(p,QColor("#402b3d"),0,468,3072,4);
    rect(p,cream,0,468,3072,1);
}

void carriage(QPainter &p,bool engine) {
    const QColor red("#e43843"),shade("#9e2449");
    const int width=engine?193:176;
    rect(p,dark,-7,458,width+7,11,2);
    for (double base : {12.,123.}) {
        rect(p,dark,base,452,40,20,5);
        for (double i:{base+10,base+30}) {
            oval(p,QColor("#211a34"),i,470,10,10);
            oval(p,QColor("#6e4958"),i,470,6,6);
            oval(p,dark,i,470,3,3);
        }
    }
    for (int i=0;i<3;++i) {
        rect(p,QColor("#5d4059"),22+i*44,400,34,12,4);
        rect(p,QColor("#eda369"),24+i*44,400,31,2,1);
    }
    QPainterPath body({1,462});
    body.lineTo(1,415);body.quadTo(1,406,10,406);
    if (engine) {
        body.lineTo(148,406);body.cubicTo(173,406,195,435,194,453);
        body.quadTo(193,462,181,462);
    } else {
        body.lineTo(166,406);body.quadTo(175,406,175,415);body.lineTo(175,462);
    }
    body.closeSubpath();
    p.save();p.setClipPath(body);
    p.fillPath(body,wash(406,462,QColor("#ff5d36"),QColor("#b81246")));
    rect(p,cream,0,406,194,4);
    rect(p,cream,0,415,194,23);
    rect(p,gold,0,438,194,2);
    rect(p,shade,0,454,194,6);rect(p,gold,0,458,194,2);
    for (int i=0;i<6;++i) {
        const double x=27+i*20;
        if (i==5 && engine) break;
        rect(p,QColor("#732d42"),x,418,15,17,2.5);
        rect(p,wash(418,434,cream,QColor("#f38d50")),x+1,419,13,15,2);
        rect(p,shade,x+1,422,13,1);
        if (i%3!=1) {
            oval(p,dusk,x+8,429,2.7,2.7);
            oval(p,dusk,x+7,434,4.5,2.5);
        }
        rect(p,fade(cream,110),x+2,419,2,14);
    }
    auto door=[&](double x) {
        rect(p,shade,x,414,18,46,2);
        rect(p,red,x+1,415,16,41,2);
        rect(p,dark,x+4,419,10,14,1.8);
        rect(p,gold,x+3,440,3,1.2);
        rect(p,dark,x+3,456,12,2);
    };
    door(4);door(engine?126:152);
    if (engine) {
        poly(p,dusk,{{150,417},{178,417},{193,438},{157,435}});
        poly(p,QColor("#613565"),{{152,418},{165,418},{174,434},{159,433}});
        poly(p,fade(cream,165),{{170,418},{180,418},{189,430}});
        oval(p,cream,187,447,6,3);
        rect(p,cream,163,450,22,1.7);
    }
    for (int i=0;i<3;++i) line(p,cream,68+4*i,451,5,-7,1.7);
    p.restore();
    p.strokePath(body,QPen(QColor("#84244a"),1.4));
    if (engine) {
        poly(p,fade(cream,48),{{188,446},{255,431},{255,466},{188,449}});
        halo(p,QColor(255,235,150,198),189,447,23);
        oval(p,cream,188,447,4,2);
    }
}
void express(QPainter &p) {
    p.save();p.translate(248,0);
    carriage(p,false);p.translate(182,0);carriage(p,false);
    p.translate(182,0);carriage(p,true);p.restore();
}

void grove(QPainter &p) {
    const QColor blue("#2c3158"),purple("#241f43"),navy("#171b36");
    QRandomGenerator rng(3776);
    for (int i=0;i<250;++i) {
        double x=rng.bounded(3072);
        double h=52.+37*std::sin(.016*x)+27*std::cos(.041*x)+rng.bounded(15,96);
        tree(p,x,734,h,blue);
    }
    for (int i=0;i<260;++i) {
        const double x=rng.bounded(3072);
        tree(p,x,737,47.+44*std::cos(x*.018)+rng.bounded(14,81),purple);
    }
    for (auto point:QPolygonF{{15,474},{86,339},{183,261},{1146,247},{1203,316},{1274,181},
                               {1545,226},{1803,300},{1839,231},{2855,263},{2965,386},{3061,461}})
        tree(p,point.x(),762,point.y(),navy);
    for (int i=0;i<740;++i) {
        const double x=rng.bounded(3072);
        tree(p,x,733,48.+28*std::sin(x*.013)+rng.bounded(30),navy);
    }
}
void foreground(QPainter &p) {
    QRandomGenerator rng(61);
    for (double x:{137.,172.,1360.,1470.,1970.,2445.,2592.,2900.})
        tree(p,x,783,rng.bounded(243,358),QColor("#161932"));
    for (int i=0;i<140;++i) {
        const double x=rng.bounded(3072),y=601+rng.bounded(112);
        halo(p,fade(gold,40),x,y,11);
        oval(p,fade(gold,rng.bounded(120,250)),x,y,rng.bounded(1,3),1.2);
    }
}

void texture(QImage &image,int seed) {
    QRandomGenerator rng(seed);
    for (int y=0;y<image.height();++y) {
        auto *row=reinterpret_cast<QRgb *>(image.scanLine(y));
        for (int x=0;x<image.width();++x) {
            if (qAlpha(row[x])!=255) continue;
            const int grain=rng.bounded(8)-rng.bounded(8);
            auto channel=[&](int c){return std::clamp(c+grain,0,255);};
            row[x]=qRgb(channel(qRed(row[x])),channel(qGreen(row[x])),channel(qBlue(row[x])));
        }
    }
}

// Linear travel between two constant-acceleration ramps. Far scenery
// moves with the camera, nearby boughs move against it.
void travel(Layer &layer,double distance) {
    auto &keys=layer.motion.tracks[PositionX].keys;
    const double ramp=distance*7.5/68.; // 53 linear frames + two half-speed spans of 15
    keys={{6,Key{0,Ease::EaseIn}},{21,Key{ramp}},{74,Key{distance-ramp,Ease::EaseOut}},{89,Key{distance}}};
}

Document study() {
    auto doc=Document::create(false,stage,rate,"Alpine crossing",frames);
    doc.sceneName="The last train";
    doc.frameRect=QRect(QPoint(),camera);
    doc.layers.clear();
    Layer lens{doc.nextId++,"Camera",true,false,{}};
    lens.camera=true;
    travel(lens,stage.width()-camera.width());
    doc.layers.append(lens);
    auto add=[&](const QString &name,auto draw,double distance=0.) {
        Layer row{doc.nextId++,name,true,false,{doc.blankDrawing(0,frames)}};
        QImage image(stage,QImage::Format_ARGB32_Premultiplied);
        image.fill(Qt::transparent);
        QPainter p(&image);
        p.setPen(Qt::NoPen);
        p.setRenderHint(QPainter::Antialiasing);
        draw(p);p.end();
        texture(image,row.id);
        auto &art=row.drawings.first().artwork.first();
        art.name=name; art.pixels.importImage(image);
        art.pixels.tiles.removeIf([](const auto &entry) {
            const auto &tile=entry.value();
            const auto *data=reinterpret_cast<const QRgb *>(tile.constBits());
            return std::none_of(data,data+tile.width()*tile.height(),[](QRgb value){return qAlpha(value);});
        });
        if (distance) travel(row,distance);
        doc.layers.append(row);
    };
    add("Fireflies",foreground,-114);
    add("Pine branches",grove);
    add("Mountain express",express);
    doc.layers.last().motion.tracks[PositionX].keys={{0,Key{0}},{frames-1,Key{1984}}};
    add("Viaduct",bridge);
    add("Cedar lake",valley);
    add("Alpenglow",peaks,264);
    add("Evening clouds",clouds,495);
    add("Setting sun",sunlight,824);
    add("Apricot sky",sky);
    check(doc.valid(),"Invalid Alpine crossing project.");
    return doc;
}
}

int main(int argc,char **argv) {
    QGuiApplication app(argc,argv);
    try {
        check(argc==2,"Pass a new or empty sample folder.");
        QDir dir(app.arguments().at(1));
        check((dir.exists() || dir.mkpath(".")) && dir.isEmpty(QDir::AllEntries|QDir::Hidden|QDir::NoDotAndDotDot),
              "Choose a fresh destination.");
        Project project{study(),{},0};
        const auto stem=dir.absoluteFilePath(project.doc.name);
        const auto folder=stem+".celproj";
        QString error;
        check(save(folder,project,error),error);
        const auto saved=load(folder,error);
        check(saved && !saved->recovered && !saved->legacy,"Could not reopen the panorama. "+error);
        const auto &doc=saved->doc;
        check(doc.size==stage && doc.outputSize()==camera && doc.length==frames && doc.fps==rate,
              "Frame or canvas size changed on reload.");
        check(doc.stageImage(0).save(stem+".png"),"Cannot write stage PNG.");
        for (int time:{0,6,21,47,74,89,95}) {
            const auto output=doc.image(time);
            check(output.size()==camera && output==project.doc.image(time),"Framing changed on reload.");
            if (time<=6 || time>=89) {
                const int x=time<=6?0:stage.width()-camera.width();
                check(doc.cameraFrame(time)==QTransform::fromTranslate(x,0),"Incorrect camera position.");
                check(output==doc.stageImage(time).copy(QRect({x,0},camera)),"Camera differs from the stage crop.");
            }
        }
        check(doc.image(0)!=doc.image(frames-1),"Missing camera movement.");
        std::cout<<"Verified Alpine crossing, 3072 x 720 stage, 1280 x 720 camera and both endpoint crops.\n";
        const auto result=writeMovie(doc,{stem+".mp4",false,1,frames,{960,540},rate,false});
        check(result.status==SequenceStatus::Completed,result.message);
        std::cout<<"Exported 96 frames at 24 fps to a 960 x 540 MP4.\n";
    } catch(const std::exception &e) { std::cerr<<e.what()<<'\n';return 1; }
}
