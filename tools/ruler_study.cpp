// QT_QPA_PLATFORM=offscreen build/ruler_study path/to/new-directory
#include "store.h"
#include <QDir>
#include <QGuiApplication>
#include <QPainterPath>
#include <QRandomGenerator>
#include <algorithm>
#include <cmath>
#include <iostream>
#include <numbers>
#include <stdexcept>

using namespace cel;
namespace {
constexpr QSize page{1280,1280};
constexpr int frames=72, fps=24;
constexpr double degree=std::numbers::pi/180., radius=1280*.48;
const QColor gold("#ffb55e"), lemon("#fff5af"), ivory("#fff6cf"), coral("#ff786a"),
             navy("#142043"), mint("#91f7ea");

void require(bool ok,const QString &reason) {
    if (!ok) throw std::runtime_error(reason.toStdString());
}
QColor fade(QColor c,int alpha) {
    c.setAlpha(alpha);
    return c;
}
QColor mix(QColor a,QColor b,double t) {
    auto channel=[=](int c,int d){return qRound(c+(d-c)*t);};
    return {channel(a.red(),b.red()),channel(a.green(),b.green()),channel(a.blue(),b.blue())};
}
void line(QPainter &p,QColor color,QPointF a,QPointF b,double w) {
    QPainterPath path(a);
    path.lineTo(b);
    p.strokePath(path,QPen(color,w,Qt::SolidLine,Qt::RoundCap));
}
void dot(QPainter &p,QBrush ink,QPointF center,double size) {
    p.setBrush(ink);
    p.drawEllipse(center,size,size);
}
void glow(QPainter &p,QColor color,QPointF position,double size) {
    QRadialGradient gradient(position,size);
    gradient.setColorAt(0,color);
    gradient.setColorAt(.33,fade(color,color.alpha()/2));
    gradient.setColorAt(1,fade(color,0));
    dot(p,gradient,position,size);
}
void poly(QPainter &p,QBrush ink,const QPolygonF &points) {
    p.setBrush(ink);
    p.drawPolygon(points);
}
void star(QPainter &p,QPointF center,double size,QColor ink) {
    p.save();
    p.translate(center);
    p.scale(size,size);
    QPainterPath path;
    path.moveTo(0,-1);
    path.quadTo(.035,-.06,.81,0);
    path.quadTo(.035,.06,0,1);
    path.quadTo(-.035,.06,-.81,0);
    path.quadTo(-.035,-.06,0,-1);
    p.fillPath(path,ink);
    p.restore();
}

void sky(QPainter &p) {
    QLinearGradient wash(405,150,835,1150);
    wash.setColorAt(0,QColor("#183469"));
    wash.setColorAt(.29,QColor("#197aaa"));
    wash.setColorAt(.48,QColor("#46c7cb"));
    wash.setColorAt(.7,QColor("#fadeac"));
    wash.setColorAt(.82,QColor("#fb9081"));
    wash.setColorAt(1,QColor("#b25c96"));
    p.fillRect(QRect({},page),wash);
    QRandomGenerator rng(320);
    for(int i=0;i<270;++i) {
        const QPointF point(rng.bounded(1280),rng.bounded(750));
        dot(p,fade(ivory,rng.bounded(46,220)),point,.3+rng.generateDouble()*1.1);
    }
    for(const auto point:QPolygonF{{373,347},{493,509},{561,289},{749,407},{903,490},
                                  {1018,581},{783,260},{425,636},{625,317},{309,467}}) {
        star(p,point,rng.bounded(6,15),ivory);
        glow(p,fade(mint,150),point,24);
    }
}

const QPointF sunCenter(652,608);
constexpr int sunRadius=137;
void sun(QPainter &p) {
    glow(p,fade(lemon,147),sunCenter,389);
    glow(p,fade(lemon,183),sunCenter,186);
    QLinearGradient light(660,487,660,745);
    light.setColorAt(0,QColor("#fffad7"));
    light.setColorAt(.68,QColor("#ffec93"));
    light.setColorAt(1,QColor("#ffb461"));
    dot(p,light,sunCenter,sunRadius);
    for(int i=0;i<3;++i) {
        QPainterPath arc;
        const auto r=sunRadius+12+i*7;
        arc.addEllipse(sunCenter,r,r);
        p.strokePath(arc,QPen(fade(lemon,138-i*32),i?1.:1.7));
    }
}

// Thin, backlit clouds leave room for the drawing along the flight path.
void bank(QPainter &p,QRandomGenerator &rng,int x,int y,int length,double size,double tilt) {
    p.save();
    p.translate(x,y);
    p.rotate(tilt);
    QPainterPath billows;
    billows.setFillRule(Qt::WindingFill);
    for(int i=0;i<61;++i) {
        const double t=i/60.;
        const double h=size*std::sin(t*std::numbers::pi)*(.68+.31*std::cos(17*t))*(.7+rng.generateDouble()*.35);
        billows.addEllipse(QPointF(t*length,-h*.3),h*1.7+3,h*.9+1);
    }
    QLinearGradient tint(0,-size,0,size*.53);
    tint.setColorAt(0,ivory);
    tint.setColorAt(.27,QColor("#ffe2a7"));
    tint.setColorAt(.68,QColor("#ffae88"));
    tint.setColorAt(1,QColor("#ec829b"));
    p.fillPath(billows,tint);
    QPainterPath edge({-length*.08,0});
    edge.quadTo(length*.46,size*.87,length*1.05,-size*.02);
    edge.quadTo(length*.47,size*.4,-length*.08,0);
    p.fillPath(edge,fade(ivory,188));
    for(int i=0;i<12;++i) {
        QPointF a(rng.bounded(length),size*(rng.generateDouble()-.47));
        line(p,fade(ivory,129),a,a+QPointF(rng.bounded(7,58),0),rng.bounded(1,3));
    }
    p.restore();
}
void clouds(QPainter &p) {
    QRandomGenerator rng(17);
    bank(p,rng,58,614,365,52,9);
    bank(p,rng,336,684,190,13,7);
    bank(p,rng,150,744,424,49,2);
    bank(p,rng,300,852,490,73,-11);
    bank(p,rng,468,800,185,12,-7);
    bank(p,rng,656,741,375,32,-14);
    bank(p,rng,775,857,412,78,-17);
    bank(p,rng,871,649,315,39,-12);
    bank(p,rng,658,714,121,7,-5);
    p.setOpacity(.57);
    bank(p,rng,202,424,253,23,6);
    bank(p,rng,143,463,315,8,6);
    bank(p,rng,833,390,320,26,-12);
    bank(p,rng,532,359,224,9,-1);
    p.setOpacity(1.);
}

// Project the corners of a world-space floor through a stereographic fisheye.
// Vertical edges converge on the zenith. Sites on a horizontal line describe
// a circular arc between the corresponding antipodes of the lens.
QPointF project(QPointF xy,double z) {
    const double r=QPointF::dotProduct(xy,xy);
    return xy*(radius/(std::sqrt(r+z*z)+z));
}
double height(double lensFraction) {return .5*(1./lensFraction-lensFraction);}
struct Facade {
    QPointF a,b;
    QPointF at(double t,double z) const {return project(a+(b-a)*t,z);}
    void panel(QPainter &p,QBrush fill,double u0,double u1,double z0,double z1) const {
        QPolygonF path;
        const int n=std::max(1,int((u1-u0)*20));
        for(int i=0;i<=n;++i) path<<at(u0+(u1-u0)*i/n,z0);
        for(int i=n;i>=0;--i) path<<at(u0+(u1-u0)*i/n,z1);
        poly(p,fill,path);
    }
};

void skyline(QPainter &p) {
    QRandomGenerator rng(5);
    p.translate(640,640);
    for(int tier=0;tier<2;++tier) {
        for(int i=0;i<100;++i) {
            p.save();
            p.rotate(3.6*i);
            const double depth=rng.bounded(67,93)/100.+tier*.11;
            const auto base=height(depth);
            const double w=rng.bounded(30,88)*.001;
            Facade face{{1,-w},{1,w}};
            QColor color=tier?QColor("#484877"):QColor("#a46d94");
            if (i>53 && i<98) color=mix(color,QColor("#254281"),.55);
            color=mix(color,coral,rng.generateDouble()*.17);
            face.panel(p,color,0,1,base,-.72);
            face.panel(p,mix(color,navy,.27),0,.32,base,-.72);
            if(i%3==0) {
                face.panel(p,color,.16,.8,base+.032,base-.008);
                line(p,color,face.at(.48,base),face.at(.48,base+.074),1.8);
                dot(p,lemon,face.at(.48,base+.074),1.6);
            }
            for(int j=0;j<9;++j) {
                double z=base-.011-j*.021;
                face.panel(p,fade(gold,rng.bounded(31,165)),.43,.81,z,z-.007);
            }
            p.restore();
        }
    }
}

struct Style {
    QColor dark,glass,edge;
    int pattern;
};
const Style teal{QColor("#132949"),QColor("#276485"),mint,0};
const Style plum{QColor("#271e44"),QColor("#844566"),gold,1};
const Style slate{QColor("#101d3c"),QColor("#414f79"),QColor("#99deff"),2};
const Style wine{QColor("#251e47"),QColor("#6e3c65"),QColor("#ff896b"),3};

void windows(QPainter &p,QRandomGenerator &rng,Facade side,double zTop,const Style &style,bool lit) {
    const double width=QLineF(side.a,side.b).length();
    const int bays=std::max(3,qRound(width*(style.pattern==1?9:14)));
    const double pitch=style.pattern==2?.082:.061;
    const auto shade=lit?style.glass:mix(style.glass,style.dark,.49);
    const auto base=lit?style.dark:mix(style.dark,QColor("#0f1430"),.48);
    QLinearGradient gradient(side.at(.5,zTop),side.at(.5,-.55));
    gradient.setColorAt(0,shade);
    gradient.setColorAt(.36,mix(base,shade,.47));
    gradient.setColorAt(1,base);
    side.panel(p,gradient,0,1,zTop,-1.38);
    for(int i=0;i<bays;++i) {
        const auto shadow=fade(base,rng.bounded(22,142));
        side.panel(p,shadow,double(i)/bays,double(i+1)/bays,zTop,-1.38);
    }
    for(int floor=0;;++floor) {
        double h=zTop-.024-pitch*floor;
        if(h<-1.07) break;
        const bool band=(style.pattern==1 && floor%6==2) || (style.pattern==0 && floor%9==5);
        if(band) {
            side.panel(p,base,0,1,h,h-pitch*.87);
            side.panel(p,fade(style.edge,138),0,1,h-pitch*.1,h-pitch*.17);
            continue;
        }
        if(style.pattern!=2)
            side.panel(p,fade(base,140),0,1,h-pitch*.81,h-pitch);
        for(int i=0;i<bays;++i) {
            const int stamp=rng.bounded(100);
            double a=(i+.11)/bays, b=(i+.89)/bays;
            if(style.pattern==1) { a+=.09/bays;b-=.09/bays; }
            const double lamp=h-pitch*(style.pattern==2?.88:.69);
            QColor pane=mix(base,shade,rng.generateDouble()*.8);
            if(stamp<17) pane=stamp<5?ivory:gold;
            else if(stamp<26)
                pane=mix(style.edge,shade,rng.generateDouble()*.75);
            else if(stamp>81) pane=mix(base,navy,.37);
            side.panel(p,pane,a,b,h,lamp);
            if(stamp<30) {
                side.panel(p,fade(base,129),a,b,h-.007,h-.011);
                if(stamp%3) side.panel(p,fade(base,177),a+.44/bays,a+.50/bays,h,lamp);
                if(stamp<4) glow(p,fade(gold,75),side.at((a+b)*.5,h-.017),11);
            }
        }
    }
    for(int i=0;i<=bays;++i) {
        const double t=double(i)/bays;
        if(style.pattern==2 || i%4==0)
            line(p,fade(style.edge,lit?104:55),side.at(t,zTop),side.at(t,-.95),style.pattern==2?1.8:1.);
    }
    side.panel(p,style.dark,0,1,zTop,zTop-.021);
    side.panel(p,style.edge,0,1,zTop,zTop-.004);
    line(p,lit?style.edge:style.dark,side.at(0,zTop),side.at(0,-.97),2.8);
}

void mast(QPainter &p,QPointF pos,double z,double high,const Style &style) {
    const auto light=project(pos,z+high);
    line(p,style.dark,project(pos,z),light,3.);
    line(p,style.glass,project(pos,z),project(pos,z+high*.26),6.2);
    for(int i=0;i<4;++i) {
        const auto w=QPointF(-pos.y(),pos.x())*(.026-.004*i);
        const auto at=project(pos,z+high*(.29+.16*i));
        line(p,style.dark,at-w*215,at+w*215,1.9);
    }
    glow(p,fade(coral,182),light,18);
    dot(p,coral,light,3.6);
    dot(p,ivory,light,1.6);
}

// Every quarter-turn uses the same vanishing points in the guide.
void tower(QPainter &p,int quarter,double low,double angle,double high,
           double top,const Style &style,bool antenna=false) {
    p.save();
    p.rotate(90.*quarter);
    QRandomGenerator rng((quarter+1)*2167+qRound((angle+20)*93));
    const double z=height(top);
    const QPointF corner(std::cos(angle*degree),std::sin(angle*degree));
    if (angle==0) {
        const Facade wall{{1,std::tan(low*degree)},{1,std::tan(high*degree)}};
        for(int i=0;i<5;++i) {
            const double a=rng.bounded(74)*.01;
            wall.panel(p,style.dark,a,a+.21,z+.01+rng.generateDouble()*.031,z-.02);
        }
        if(antenna) mast(p,wall.a*.29+wall.b*.71,z,.16,style);
        windows(p,rng,wall,z,style,true);
    } else {
        const Facade left{{corner.y()/std::tan(low*degree),corner.y()},corner};
        const Facade right{corner,{corner.x(),corner.x()*std::tan(high*degree)}};
        if(antenna) {
            mast(p,right.a*.64+right.b*.36,z,.19,style);
            mast(p,left.a*.34+left.b*.66,z,.11,style);
        }
        left.panel(p,style.dark,.65,1,z+.041,z-.02);
        right.panel(p,mix(style.dark,style.glass,.58),0,.63,z+.041,z-.02);
        left.panel(p,style.edge,.65,1,z+.041,z+.035);
        right.panel(p,style.edge,0,.63,z+.041,z+.035);
        windows(p,rng,left,z,style,false);
        windows(p,rng,right,z,style,true);
        line(p,style.edge,project(corner,z+.04),project(corner,-.88),2.8);
        for(const auto &pos:{left.a,right.b}) line(p,style.dark,project(pos,z),project(pos,-.88),3.4);
    }
    p.restore();
}

void east(QPainter &p) {
    p.translate(640,640);
    tower(p,0,-16,0,7,.58,slate,true);
    tower(p,0,9,16,24,.7,wine);
    tower(p,0,28,46,58,.42,teal,true);
    tower(p,0,61,67,73,.63,plum);
    tower(p,1,-15,0,12,.56,wine);
    tower(p,1,13,27,37,.44,slate,true);
    tower(p,1,38,49,57,.7,teal);
    tower(p,1,59,67,79,.53,plum);
}
void west(QPainter &p) {
    p.translate(640,640);
    tower(p,2,-9,0,9,.63,teal,true);
    tower(p,2,12,24,34,.46,slate,true);
    tower(p,2,38,47,55,.67,wine);
    tower(p,2,58,68,75,.59,teal);
    tower(p,3,-11,0,9,.49,plum,true);
    tower(p,3,10,17,28,.64,slate);
    tower(p,3,32,46,62,.52,wine,true);
    tower(p,3,64,69,73,.67,teal);
}
const QPointF tail(581,657),nose(817,494);
const QPointF trailStart(380,814),trailControl(591,894);
void wake(QPainter &p) {
    QPainterPath trail(trailStart);
    trail.quadTo(trailControl,tail);
    p.strokePath(trail,QPen(fade(ivory,112),5,Qt::SolidLine,Qt::RoundCap));
    p.strokePath(trail,QPen(ivory,2,Qt::SolidLine,Qt::RoundCap));
    QRandomGenerator rng(173);
    for(int i=0;i<110;++i) {
        const auto t=rng.generateDouble();
        const auto a=trail.pointAtPercent(t);
        const QPointF shift(rng.bounded(-38,38),rng.bounded(-34,34));
        dot(p,fade(ivory,rng.bounded(64,239)),a+shift*(1-t),rng.generateDouble()*2.);
    }
    for(const auto point:QPolygonF{{489,838},{568,768},{521,793},{551,832},{581,707},{449,813}}) {
        star(p,point,rng.bounded(6,17),ivory);
        glow(p,fade(lemon,146),point,16);
    }
}

void glider(QPainter &p) {
    const QPointF far(481,585),fold(586,620),near(685,734),crease(618,614);
    QLinearGradient paper(far,nose);
    paper.setColorAt(0,QColor("#ffab50"));
    paper.setColorAt(.41,QColor("#ff6b3c"));
    paper.setColorAt(1,QColor("#ff4839"));
    poly(p,paper,{far,nose,fold});
    poly(p,QColor("#851e4a"),{fold,nose,tail});
    poly(p,QColor("#bd2849"),{tail,crease,near});
    poly(p,QColor("#fa3445"),{crease,nose,near});
    poly(p,QColor("#ff7648"),{crease,nose,QPointF(628,627)});
    poly(p,ivory,{far,nose,{500,591}});
    poly(p,fade(ivory,218),{near,{675,717},{749,617}});
    poly(p,fade(ivory,214),{{671,710},{664,699},{720,632}});
    line(p,QColor("#511d49"),tail,crease,1.4);
    line(p,fade(lemon,185),fold,nose,1.4);
    line(p,QColor("#8f2850"),near,nose,1.5);
    star(p,nose,18,ivory);
    glow(p,fade(ivory,132),nose,19);
}

void grain(QImage &image,int seed) {
    QRandomGenerator rng(seed);
    for(int y=0;y<image.height();++y) {
        auto row=reinterpret_cast<QRgb *>(image.scanLine(y));
        for(int x=0;x<image.width();++x) {
            if(qAlpha(row[x])<255) continue;
            const int change=rng.bounded(9)-rng.bounded(9);
            auto noise=[&](int n){return std::clamp(n+change,0,255);};
            row[x]=qRgb(noise(qRed(row[x])),noise(qGreen(row[x])),noise(qBlue(row[x])));
        }
    }
}

Document study() {
    auto doc=Document::create(false,page,fps,"Skyward",frames);
    doc.sceneName="Above the avenues";
    doc.layers[0].name="Ink · Try the guides";
    auto add=[&](const QString &name,auto draw) {
        Layer row{doc.nextId++,name,true,false,{doc.blankDrawing(0,frames)}};
        QImage image(page,QImage::Format_ARGB32_Premultiplied);
        image.fill(Qt::transparent);
        QPainter p(&image);
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(Qt::NoPen);
        draw(p);
        p.end();
        grain(image,row.id);
        auto &art=row.drawings.first().artwork.first();
        art.name=name;
        art.pixels.importImage(image);
        art.pixels.tiles.removeIf([](const auto &entry) {
            const auto &tile=entry.value();
            const auto data=reinterpret_cast<const QRgb *>(tile.constBits());
            return std::none_of(data,data+tile.width()*tile.height(),[](auto pixel){return qAlpha(pixel);});
        });
        doc.layers.append(row);
    };
    add("Paper glider",glider);
    add("Stardust",wake);
    add("North towers",west);
    add("South towers",east);
    add("Distant skyline",skyline);
    add("Apricot clouds",clouds);
    add("Sun halo",sun);
    add("Turquoise hour",sky);
    // The arc retraces the stardust trail. The caliper follows a tower
    // corner. Reveal the third ruler to draw another ring around the sun.
    doc.guide.mode=GuideMode::Fisheye;
    doc.guide.origin={.5,.5};
    doc.guide.radius=radius/page.width();
    doc.guide.spacing=.075;
    doc.guide.opacity=.32;
    doc.guide.visible=doc.guide.assist=true;
    doc.guide.color=mint;
    doc.guide.secondColor=ivory;
    doc.guide.thirdColor=QColor("#c9d6ff");
    doc.symmetry.mode=SymmetryMode::Rotation;
    doc.symmetry.sectors=8;
    const QPointF edge(std::cos(46*degree),std::sin(46*degree));
    const QPointF center(640,640);
    doc.rulers={
        {RulerKind::Curve,trailStart,tail,trailControl,true,true},
        {RulerKind::Measure,center+project(edge,height(.42)),center+project(edge,height(.92)),{},true,false},
        {RulerKind::Ellipse,sunCenter,sunCenter+QPointF(163,0),sunCenter+QPointF(0,163),false,true}
    };
    require(doc.valid(),"Invalid Skyward project.");
    return doc;
}
}

int main(int argc,char **argv) {
    QGuiApplication app(argc,argv);
    try {
        require(argc==2,"Pass a new or empty destination folder.");
        QDir dir(app.arguments().at(1));
        require((dir.exists() || dir.mkpath(".")) && dir.isEmpty(QDir::AllEntries|QDir::Hidden|QDir::NoDotAndDotDot),
                "Choose a fresh destination for Skyward.");
        Project project{study(),{},0};
        const auto stem=dir.absoluteFilePath(project.doc.name);
        QString error;
        require(save(stem+".celproj",project,error),error);
        const auto saved=load(stem+".celproj",error);
        require(saved && !saved->recovered && !saved->legacy,"Could not reopen Skyward. "+error);
        const auto &doc=saved->doc;
        require(doc.size==page && doc.length==frames && doc.layers.size()==9,"Canvas or layers changed on reload.");
        require(doc.guide==project.doc.guide && doc.rulers==project.doc.rulers &&
                doc.symmetry==project.doc.symmetry,"Drawing tools changed on reload.");
        const auto image=doc.image(0);
        require(image.size()==page && image==project.doc.image(0),"Drawing changed on reload.");
        auto clean=doc;
        static_cast<DrawingTools &>(clean)={};
        require(clean.image(0)==image,"The drawing aids appeared in the render.");
        require(image.save(stem+".png"),"Could not write Skyward PNG.");
        std::cout<<"Verified Skyward, a 1280 x 1280 layered city scene. Fisheye, three rulers, rotation settings and artwork unchanged on reload. Clean PNG verified.\n";
    } catch (const std::exception &e) {std::cerr<<e.what()<<'\n';return 1;}
}
