#include "movie.h"
#include "store.h"
#include "path_erase.h"
#include "symmetry.h"
#include "koi.h"
#include <QDir>
#include <QGuiApplication>
#include <QCryptographicHash>
#include <QFile>
#include <QRandomGenerator>
#include <QtEndian>
#include <cmath>
#include <iostream>
#include <stdexcept>

using namespace cel;
namespace {
using P=QPointF;
using Path=QPainterPath;
const QColor none=Qt::transparent,ink("#081935"),gold("#ffc471"),cream("#fff3cb");
const QSize page{1280,720};
constexpr int FPS=24,N=144;
constexpr double pi=3.141592653589793;
void check(bool ok,QString message) { if (!ok) throw std::runtime_error(message.toStdString()); }
struct Art {
    VectorArt art;
    void draw(Path path,QColor fill,QColor edge=Qt::transparent,double width=0) {
        art.shapes.append(VectorShape{path,fill,edge,width});
    }
    void box(double x,double y,double w,double h,QColor c,double r=0) {
        Path p; p.addRoundedRect({x,y,w,h},r,r);draw(p,c);
    }
    void oval(double x,double y,double a,double b,QColor c) {
        Path p;p.addEllipse({x,y},a,b);draw(p,c);
    }
    void poly(std::initializer_list<P> pts,QColor c) {
        Path path;path.addPolygon(QPolygonF(pts));path.closeSubpath();draw(path,c);
    }
    void line(P a,P b,QColor color,double width) {
        Path p(a);p.lineTo(b);draw(p,none,color,width);
    }
    void tint(P a,P b,QColor from,QColor to,bool radial=false) {
        art.shapes.last().gradient=Gradient{radial,a,b,from,to};
    }
    void glow(double x,double y,double radius,QColor c) {
        oval(x,y,radius,radius,c);
        auto t=c;t.setAlpha(0);tint({x,y},{x+radius,y},c,t,true);
    }
    void star(double x,double y,double r,QColor color) {
        poly({{x,y-r},{x+.15*r,y-.2*r},{x+.74*r,y},{x+.15*r,y+.2*r},{x,y+r},
              {x-.15*r,y+.2*r},{x-.74*r,y},{x-.15*r,y-.2*r}},color);
    }
};
Layer &add(Document &d,QString name,VectorArt art) {
    Layer layer{d.nextId++,name,true,false,{}};
    layer.vectorArt=std::move(art);
    check(validVector(*layer.vectorArt),"Invalid graphic "+name);
    d.layers.prepend(std::move(layer));
    return d.layers.first();
}
void travel(Layer &layer,int channel,double from,double to) {
    layer.motion.tracks[channel].keys={{0,Key{from}},{N-1,Key{to}}};
}
QRandomGenerator randomizer(96243);
double unit() {return randomizer.generateDouble();}
const P center{742,324};
P polar(double angle,double r) {return P(std::cos(angle)*r,std::sin(angle)*r);}
QColor alpha(QColor c,int a) {c.setAlpha(a);return c;}
void gradient(Art &a,P p,P q,QColor low,QColor high,QGradientStops stops,bool radial=false) {
    a.tint(p,q,low,high,radial);
    a.art.shapes.last().gradient->stops=std::move(stops);
}
void pond(Document &d) {
    Art a;
    a.box(0,0,1280,720,ink);
    gradient(a,{120,730},{1030,-110},"#061b39","#05152e",
             {{.25,"#103656"},{.49,"#116076"},{.68,"#10556a"},{.91,"#092342"}});
    a.glow(855,545,550,QColor(0,168,157,81));
    a.glow(278,118,415,QColor(31,103,161,99));
    for (int j=0;j<19;++j) {
        const double y=-200+65*j;
        Path shape(P(-90,y+55));
        shape.cubicTo({320,y+131},{544,y-234},{905,y-67});
        shape.cubicTo({1100,y+28},{1300,y-250},{1400,y-124});
        shape.cubicTo({1255,y-225},{1130,y+63},{886,y-41});
        shape.cubicTo({556,y-182},{400,y+132},{-90,y+55});
        a.draw(shape,QColor(3,22,56,12+j%4*3));
    }
    for (int j=0;j<36;++j) {
        const double x=unit()*1380-70,y=unit()*790-30,r=unit()*137+35;
        Path arc(P(x-r,y));
        arc.cubicTo({x-r*.7,y-54},{x+r*.4,y+24},{x+r,y-42});
        a.draw(arc,none,QColor(109,249,232,16+int(24*unit())),.7+unit()*1.3);
    }
    add(d,"Indigo current",a.art);
    Art flecks;
    for (int i=0;i<220;++i) {
        const double x=unit()*1280,y=unit()*720,r=.45+unit()*1.8;
        flecks.oval(x,y,r,r,QColor(167,255,231,26+int(100*unit())));
    }
    for (int i=0;i<40;++i) {
        const double x=unit()*1280,y=unit()*720,r=unit()*6+2;
        Path bubble; bubble.addEllipse(P(x,y),r,r);
        flecks.draw(bubble,QColor(8,38,83,56),QColor(157,253,248,82),1);
        flecks.oval(x-r*.43,y-r*.45,r*.24,r*.17,QColor(212,255,249,165));
    }
    travel(add(d,"Air bubbles",flecks.art),PositionY,21,-24);
}
void pads(Document &d) {
    Art a;
    auto leaf=[&](double x,double y,double r,double angle,bool jade) {
        const P c(x,y);
        auto at=[&](double t,double distance){return c+polar(t+angle,r*distance);};
        a.oval(x+3,y+11,r+2,r,alpha(ink,75));
        a.oval(x+1,y+6,r,r,alpha(ink,110));
        Path leaf(c);
        leaf.lineTo(at(.16,1));
        for (int i=0;i<14;++i) {
            const double t=.16+(2*pi-.32)*i/14, end=.16+(2*pi-.32)*(i+1)/14;
            leaf.cubicTo(at(t+.065,1.01),at(end-.1,1.025),at(end,.985+unit()*.025));
        }
        leaf.closeSubpath();
        a.draw(leaf,none,jade ? "#84d8a8" : "#369793",1.4);
        gradient(a,c+P(-r*.45,-r*.84),c+P(.44*r,.94*r),
            jade ? "#98dfa1" : "#408f83",jade ? "#095263" : "#072b47",
            {{.22,jade ? "#55bd90" : "#237470"},{.67,jade ? "#137774" : "#124860"}});
        for (int i=0;i<15;++i) {
            double t=.18+(2*pi-.36)*i/14;
            Path v(c);
            v.quadTo(at(t+.12,.48),at(t,.93));
            a.draw(v,none,QColor(163,240,196,jade ? 68 : 52),r*.009);
        }
        a.oval(x,y,.065*r,.065*r,alpha("#dafcc8",100));
        for (int j=0;j<4;++j) {
            const auto pos=at(.5+unit()*5.3,.2+.64*unit());
            const double size=r*(.014+unit()*.045);
            a.oval(pos.x()+1,pos.y()+2,size,size,QColor(9,41,61,125));
            a.oval(pos.x(),pos.y(),size,size,QColor(175,255,231,135));
            a.oval(pos.x()-size*.32,pos.y()-size*.32,size*.4,size*.36,cream);
        }
    };
    leaf(38,-42,166,.68,false);leaf(194,-14,64,1.9,true);
    leaf(-13,115,98,-.45,true);leaf(161,95,34,-1.35,false);
    leaf(1335,218,129,3.6,false);leaf(1236,-4,158,2.74,true);
    leaf(1093,19,58,2.54,false);leaf(1186,169,51,1.87,false);
    leaf(1195,774,141,-2.9,false);leaf(1297,637,92,3.38,true);
    leaf(1123,696,44,3.5,true);leaf(1058,723,27,5.7,false);
    leaf(58,760,176,-.8,true);leaf(245,694,84,-2.87,false);
    leaf(178,596,45,.3,true);leaf(289,593,28,-1.4,false);
    leaf(-31,520,77,.39,false);leaf(511,32,42,-.1,false);
    leaf(576,-24,68,1.3,true);
    add(d,"Lily pads",a.art);
}
// Cut through actual editable outlines so that the wavelets remain open paths.
void ripples(Document &d) {
    Art a;
    for (double radius : {212.,219.,246.,282.}) {
        Path ring;ring.addEllipse(center,radius,radius);
        a.draw(ring,none,alpha("#81fbea",radius==219 ? 135 : 94),radius==212 ? 2.6 : 1.2);
    }
    for (double angle : {.6,2.9,4.25,5.4}) {
        Stroke cut;
        cut.width=angle==2.9 ? 124 : 72;
        cut.points={{0,center+polar(angle,130),1,0,0,{}},{12,center+polar(angle,380),1,0,0,{}}};
        check(erasePaths(a.art,cut,false)==EraseResult::Changed,"Ripple cut failed");
    }
    for (int j=0;j<22;++j) {
        P at=center+polar(unit()*pi*2,205+unit()*88);
        a.oval(at.x(),at.y(),1.7,1.7,alpha(cream,124));
    }
    auto &r=add(d,"Ripples · Cut arcs",a.art);
    for (auto channel : {ScaleX,ScaleY})
        r.motion.tracks[channel].keys={{0,Key{66,Ease::Sine}},{78,Key{103,Ease::Sine}},{143,Key{118}}};
    r.motion.tracks[Opacity].keys={{0,Key{0}},{60,Key{92}},{143,Key{0}}};
}
void swimmer(Document &doc,bool pearl) {
    auto art=koi(pearl);
    const P offset(640,360);
    for (auto &shape : art.shapes) {
        shape.path.translate(offset);
        if (shape.gradient) {shape.gradient->start+=offset;shape.gradient->end+=offset;}
    }
    auto &layer=add(doc,pearl ? "Koi · Pearl" : "Koi · Ember",art);
    auto &m=layer.motion;
    const double scale=pearl ? 84 : 112;
    m.tracks[ScaleX].base=scale;
    m.tracks[ScaleY].base=scale;
    // Traveling lateral wave. The head stays almost still while amplitude
    // builds behind the pectoral fins and peaks at the tail.
    for (int f=0;f<=144;f+=6) {
        const int time=std::min(f,143);
        const double t=time/143.;
        const double x=pearl ? 1420-1060*t : -45+793*t;
        const double y=pearl ? 258+548*t+82*std::sin(pi*t) : 702-756*t+20*std::sin(2*pi*t);
        const double dy=pearl ? 548+82*pi*std::cos(pi*t) : -756+40*pi*std::cos(2*pi*t);
        const double heading=std::atan2(dy,pearl ? -1060. : 793.)*180/pi;
        m.tracks[PositionX].keys.insert(time,Key{x-640});
        m.tracks[PositionY].keys.insert(time,Key{y-360});
        m.tracks[Rotation].keys.insert(time,Key{heading});
        for (int i=0;i<art.shapes.size();++i) {
            const auto &path=art.shapes.at(i).path;
            for (int k=0;k<path.elementCount();++k) {
                P p=path.elementAt(k);
                const double u=std::clamp((offset.x()+112-p.x())/320.,0.,1.);
                if (u<.12) continue;
                const double phase=2*pi*((pearl ? 2.85 : 3.55)*t-u*.9)+int(pearl)*1.2;
                p+=P(5.5*u*u*(1-std::cos(phase*2)),47*u*u*std::sin(phase));
                layer.morph[{i,k}].insert(time,{p,Ease::Linear});
            }
        }
    }
}
QVector<QTransform> spokes(P pos,int count) {
    Symmetry s;
    s.enabled=true;
    s.mode=SymmetryMode::Rotation;
    s.center={pos.x()/page.width(),pos.y()/page.height()};
    s.sectors=count;
    return symmetryTransforms(s,page);
}
void petals(Document &d,int band,int count,double size,double angle) {
    Art a;
    Morph morph;
    const auto transforms=spokes(center,count);
    for (int i=0;i<count;++i) {
        const double variation=1-.057*std::sin(i*4.9+band*.3);
        const double radius=size*variation;
        auto at=[&](double u,double v) {
            P p=center+polar(angle,radius*v)+polar(angle+pi/2,radius*u);
            return transforms[i].map(p);
        };
        // The two cubics return to the same root, with a fine point at the rim.
        Path petal(at(0,.055));
        petal.cubicTo(at(-.31,.2),at(-.32,.56),at(0,1));
        petal.cubicTo(at(.12,.81),at(.5,.36),at(0,.055));
        petal.closeSubpath();
        const int base=a.art.shapes.size();
        a.draw(petal,none,alpha("#ffebda",201),band==2 ? 1.7 : 1.15);
        gradient(a,at(.04,.02),at(.02,.99),band==2 ? "#ab184b" : "#781846",cream,
                 {{.24,band==2 ? "#f04260" : "#c52f66"},{.63,band==0 ? "#f95889" : "#ff808a"},
                  {.82,band==0 ? "#ff97a7" : "#ffb59d"}});
        Path shade(at(0,.055));
        shade.cubicTo(at(-.26,.26),at(-.28,.63),at(0,1));
        shade.cubicTo(at(-.08,.74),at(-.05,.4),at(0,.055));
        a.draw(shade,QColor(181,18,91,69));
        for (int side : {-1,0,1}) {
            Path vein(at(.008*side,.18));
            vein.cubicTo(at(.093*side,.43),at(.094*side,.6),at(.03*side,side ? .79 : .92));
            a.draw(vein,none,alpha("#fff3cd",side ? 62 : 148),side ? .78 : 1.25);
        }
        // The petal tip extends earlier than its sides unfold. All secondary
        // paths follow the same deformation as the main contour.
        for (int shape=base;shape<a.art.shapes.size();++shape) {
            const auto &path=a.art.shapes.at(shape).path;
            const P forward=(at(0,1)-center)/radius;
            const P lateral(-forward.y(),forward.x());
            for (int k=0;k<path.elementCount();++k) {
                const P local=QPointF(path.elementAt(k))-center;
                const double v=P::dotProduct(local,forward),u=P::dotProduct(local,lateral);
                auto key=[&](int f,double length,double width,double bend) {
                    const P pos=center+forward*(v*length)+lateral*(u*width+bend*v*v/radius);
                    morph[{shape,k}].insert(f,{pos,Ease::Sine});
                };
                const int delay=band*6+i%3*2;
                key(delay,.32,.63,.22);
                key(31+delay,.71,.69,.13);
                key(60+delay,1.,1.,0);
                key(99+delay,.964,1.04,-.045);
                key(143,.74,.8,.12);
            }
        }
    }
    auto &layer=add(d,QStringList{"Outer petals","Middle petals","Heart petals"}[band],a.art);
    layer.morph=std::move(morph);
}
void lotus(Document &d) {
    Art shadow;
    shadow.glow(center.x(),center.y()+18,275,QColor(3,10,45,232));
    shadow.glow(center.x(),center.y(),249,QColor(251,99,124,85));
    add(d,"Lotus · Soft shadow",shadow.art);
    petals(d,0,12,206,-pi/2);
    petals(d,1,12,154,-pi/2+pi/12);
    petals(d,2,9,114,-pi/2+.11);
    Art stamens;
    const double x=center.x(),y=center.y();
    stamens.glow(x,y,88,QColor(255,207,70,163));
    stamens.oval(x,y,43,43,none);
    gradient(stamens,center,center+P(39,0),cream,QColor(255,85,34,158),
             {{.6,"#ffca3f"},{.85,"#ff9a29"}},true);
    for (int i=0;i<42;++i) {
        const double t=i*pi/21,r=40+14*unit();
        const auto p=center+polar(t,r);
        stamens.line(center+polar(t-.14,16),p,alpha("#ffdc61",234),2.3);
        stamens.oval(p.x(),p.y(),2+unit(),2+unit(),i%2 ? cream : gold);
    }
    stamens.oval(x,y,21,21,cream);
    gradient(stamens,center+P(-4,-6),center+P(21,0),"#fffba9","#ff9a31",
             {{.5,"#ffdf37"},{.78,"#ffbc23"}},true);
    for (int j=0;j<8;++j) {
        auto p=center+polar(j*pi/4,13);
        stamens.oval(p.x(),p.y(),2.1,2.1,"#bf6928");
    }
    auto &layer=add(d,"Golden stamens",stamens.art);
    layer.motion.tracks[Opacity].keys={{0,Key{0}},{24,Key{0,Ease::Sine}},{68,Key{100}}};
}
void lights(Document &d) {
    Art glow;
    auto bloom=[&](P p,double r) {
        glow.glow(p.x(),p.y(),r*1.4,QColor(239,133,134,112));
        for (const auto &t : spokes(p,8)) {
            Path path(p);
            path.cubicTo(p+P(-.4*r,-.3*r),p+P(-.23*r,-.63*r),p+P(0,-r));
            path.cubicTo(p+P(.35*r,-.45*r),p+P(.21*r,-.21*r),p);
            glow.draw(t.map(path),cream);
            gradient(glow,p,t.map(p+P(0,-r)),"#f59432","#fff6d3",{{.5,"#ff9692"},{.84,"#ffe8bd"}});
        }
        glow.oval(p.x(),p.y(),r*.17,r*.17,"#ffbf46");
    };
    bloom({126,65},43);bloom({80,121},25);bloom({1192,101},46);bloom({1247,107},25);
    bloom({112,641},66);bloom({214,660},27);bloom({1241,671},44);
    add(d,"Small blossoms",glow.art);
    for (int group=0;group<3;++group) {
        Art glints;
        for (int j=0;j<13;++j) {
            const double x=unit()*1280,y=unit()*720,r=3+unit()*6;
            glints.glow(x,y,r*3.4,QColor(255,193,42,90));
            glints.oval(x,y,r*.32,r*.32,cream);
            if (j%3==0) glints.star(x,y,1.6*r,"#fff5c2");
        }
        auto &layer=add(d,QString("Fireflies %1").arg(group+1),glints.art);
        for (int i=0;i<7;++i) {
            int f=std::min(i*24,143);
            layer.motion.tracks[PositionX].keys.insert(f,Key{16*std::sin(i*2.+group),Ease::Sine});
            layer.motion.tracks[PositionY].keys.insert(f,Key{39.-i*13,Ease::Sine});
            layer.motion.tracks[Opacity].keys.insert(f,Key{58+41*std::sin(i*2.18+group*2.25),Ease::Sine});
        }
    }
}
AudioClip music() {
    const int n=SampleRate*N/FPS;
    AudioClip clip{"Glass petals",QByteArray(n*2,0),0,0,n};
    const double notes[]={293.66,440,659.25,880,554.37,739.99,587.33,1108.73,880,659.25,440,587.33};
    double noise=0;
    for (int i=0;i<n;++i) {
        const double t=double(i)/SampleRate;
        double v=0;
        for (int k=0;k<12;++k) {
            const double age=t-.16-.43*k-.12*(k%3==1);
            if (age<0 || age>3.) continue;
            const double p=2*pi*notes[k]*age;
            const double wave=std::sin(p)+.46*std::sin(2.018*p)*std::exp(-age*4)+.13*std::sin(4.06*p);
            v+=wave*(1-std::exp(-age*120))*std::exp(-age*2)*.21;
        }
        noise=noise*.965+(unit()-.5)*.035;
        v+=.04*std::sin(2*pi*146.83*t)+.045*std::sin(2*pi*110*t)+noise*.3;
        qToLittleEndian<qint16>(qRound(v*31000),clip.pcm.data()+2*i);
    }
    clip.gainKeys={{0,-96},{3600,-2},{n-35600,-2},{n-1,-96}};
    return clip;
}
Document build() {
    auto doc=Document::create(false,page,FPS,"Bloom",N);
    doc.layers.clear();
    doc.sceneName="Lotus pond";
    pond(doc);
    swimmer(doc,false);
    swimmer(doc,true);
    ripples(doc);
    pads(doc);
    lotus(doc);
    lights(doc);
    doc.audio.append(music());
    check(doc.valid(),"Invalid scene");
    return doc;
}
}
int main(int argc,char **argv) {
    QGuiApplication app(argc,argv);
    try {
        check(argc>=2,"Pass a fresh project folder and optional reference image folder");
        QDir dir(app.arguments().at(1));
        check(QDir().mkpath(dir.absolutePath()),"Cannot create output folder");
        auto doc=build();
        if (argc==2) check(doc.image(71).save(dir.filePath("Poster.png")),"Cannot write poster");
        if (argc==2) return 0;
        QDir ref(app.arguments().at(2));
        check(QDir().mkpath(ref.absolutePath()),"Cannot create renders");
        const auto project=dir.filePath("Bloom.celproj");
        const auto movie=dir.filePath("Bloom.mp4");
        check(!QFileInfo::exists(project) && !QFileInfo::exists(movie),"Destination already exists");
        Project original{doc,{},0};QString error;
        check(save(project,original,error),error);
        const auto loaded=load(project,error);
        check(loaded && !loaded->legacy && !loaded->recovered,"Could not reopen demo "+error);
        check(loaded->doc.mix(FPS)==doc.mix(FPS),"Audio mismatch");
        QSet<QByteArray> frames;
        for (int i=0;i<N;++i) {
            const auto frame=doc.image(i);
            check(frame==loaded->doc.image(i),"Changed on reopen at frame "+QString::number(i+1));
            if (QList<int>{0,12,45,71,110,143}.contains(i))
                check(frame.save(ref.filePath(QString::number(i)+".png")),"PNG failure");
            frames.insert(QCryptographicHash::hash(QByteArrayView(reinterpret_cast<const char *>(frame.constBits()),
                frame.sizeInBytes()),QCryptographicHash::Sha256));
        }
        check(frames.size()==N,"Duplicate frames");
        std::cout<<frames.size()<<" unique frames and audio match after reopening."<<std::endl;
        const auto result=writeMovie(loaded->doc,{movie,false,1,N,page,36,true});
        check(result.status==SequenceStatus::Completed,result.message);
        std::cout<<"Exported six seconds at 36 fps."<<std::endl;
    } catch(const std::exception &e) {std::cerr<<e.what()<<'\n';return 1;}
}
