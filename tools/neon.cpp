#include "movie.h"
#include "store.h"
#include "svg_import.h"
#include "night_train.h"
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
const QColor none=Qt::transparent,ink("#161535"),navy("#211f4b"),gold("#ffc471"),cream("#fff3cb");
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
void sky(Document &d) {
    Art a;
    a.box(0,0,1280,720,navy);a.tint({0,0},{0,420},"#18194a","#bc5893");
    a.box(0,200,1280,330,none);a.tint({0,200},{0,441},"#00f63d89","#ffae67");
    a.glow(934,319,456,"#a9ffc678");
    for (int i=0;i<122;++i) {
        double x=unit()*1280,y=unit()*313;
        if (x<733 && x>55 && y>33 && y<239) continue;
        a.oval(x,y,.5+unit()*1.5,.5+unit(),"#a8fff4d8");
    }
    a.glow(945,182,183,"#bfffc273");
    a.oval(945,182,86,86,cream);
    a.tint({945,105},{945,244},"#fff9d9","#ffbb6e");
    a.oval(917,133,12,8,"#29eaa466");
    a.oval(900,153,7,6,"#29eaa466");
    a.oval(976,202,20,14,"#29eaa466");
    a.oval(996,179,7,6,"#29eaa466");
    add(d,"Lavender sky",a.art);
    Art lights;
    for (const auto pt : QList<P>{{69,46},{726,132},{800,66},{1137,40},{1192,150},{432,39},{593,78},{1020,92}}) {
        const double r=5+unit()*5;
        lights.star(pt.x(),pt.y(),r,cream);
        lights.glow(pt.x(),pt.y(),r*2,"#76ffd7b3");
    }
    auto &l=add(d,"First stars",lights.art);
    l.motion.tracks[Opacity].keys={{0,Key{45,Ease::Sine}},{20,Key{100,Ease::Sine}},{40,Key{45}}};
    l.motion.setLoop(Opacity,40,2);
    Art clouds;
    for (const auto center : QList<P>{{-4,261},{289,295},{595,258},{794,227},{1143,164},{1261,231},{982,273}}) {
        double x=center.x(),y=center.y();
        Path path({x-143,y});
        path.cubicTo(x-95,y-11,x-74,y+1,x-56,y-18);
        path.cubicTo(x-34,y-40,x-13,y-17,x+11,y-20);
        path.cubicTo(x+51,y-27,x+35,y-4,x+131,y-5);
        path.closeSubpath();
        clouds.draw(path,"#ffa479");
        clouds.tint({x,y-30},{x,y},"#f7a49a","#be598b");
        clouds.line({x-170,y+6},{x+16,y+5},"#e4868e",2);
        clouds.line({x+26,y+5},{x+66,y+5},"#e4868e",2);
    }
    travel(add(d,"Ribbon clouds",clouds.art),PositionX,70,-55);
}
void city(Document &d) {
    Art far;
    Path hills({-50,353});
    for (int i=0;i<19;++i) {
        const double x=i*85;
        hills.lineTo(x,274+unit()*56);
        hills.lineTo(x+29,248+unit()*63);
        hills.lineTo(x+40,272+unit()*50);
    }
    hills.lineTo(1500,532);hills.lineTo(-50,532);hills.closeSubpath();
    far.draw(hills,"#ac5485");
    far.tint({0,246},{0,415},"#a75186","#ed9785");
    for (int x=-45;x<1370;) {
        int w=17+int(unit()*38),h=32+int(unit()*122);
        const int y=436-h;
        far.box(x,y,w,h,"#8b4376");
        far.box(x+2,y+1,4,h,"#b05580");
        if (unit()>.6) far.box(x+3,y-6,w*.5,8,"#854075");
        if (unit()>.76) far.line({double(x+8),double(y)},{double(x+8),double(y-18)},"#834372",2);
        x+=w+1;
    }
    travel(add(d,"Distant rooftops",far.art),PositionX,5,-12);
    Art blocks;
    for (int x=-45;x<1370;) {
        const int w=32+int(unit()*46);
        const int y=322+int(unit()*68)-((x<112 || x>1170)?65:0);
        QColor c=unit()>.5 ? QColor("#503266") : QColor("#5f3469");
        blocks.box(x,y,w,474-y,c);
        blocks.box(x,y,w*.26,474-y,"#3f2d61");
        blocks.box(x-2,y-3,w+4,5,"#372553");
        blocks.box(x+w*.6,y-11,w*.3,8,"#482c5e");
        for (int j=x+6;j<x+w-6;j+=10) for (int yy=y+9;yy<442;yy+=14) {
            if (unit()<.55) continue;
            blocks.box(j,yy,4,7,unit()>.32 ? QColor("#f18b76") : QColor("#ffd081"),.6);
        }
        x+=w+4;
    }
    travel(add(d,"Harbor windows",blocks.art),PositionX,18,-18);
    Art tower;
    const double x=1100;
    tower.box(x-40,278,80,158,navy);
    tower.box(x-32,269,66,165,"#302753");
    tower.box(x-28,276,43,158,"#594071");
    tower.box(x-23,172,46,80,ink);
    for (int i=-2;i<=2;++i) tower.box(x+i*8-2,185,5,47,"#ffbe64",2.5);
    tower.poly({{x-43,177},{x-21,163},{x,75},{x+20,161},{x+43,177}},ink);
    tower.poly({{x-38,173},{x-18,160},{x,78},{x-7,157},{x-2,172}},"#65406d");
    tower.line({x,102},{x,47},navy,3);
    tower.oval(x,80,6,6,gold);
    tower.glow(x,47,21,"#c2ff7e65");
    tower.oval(x,47,3,3,cream);
    tower.box(x-42,221,84,87,ink,5);
    tower.box(x-37,224,74,80,"#433161",3);
    tower.box(x-47,221,94,6,navy,2);
    tower.box(x-48,302,96,8,navy,2);
    tower.oval(x,265,34,34,ink);
    tower.oval(x,265,30,30,gold);
    tower.oval(x,265,26,26,"#ffedb2");
    for (int i=0;i<12;++i) {
        const double angle=i*pi/6.;
        const P v(std::cos(angle),std::sin(angle));
        tower.line(P(x,265)+v*23,P(x,265)+v*20,ink,1.8);
    }
    tower.line({x,265},{x-15,252},ink,3);
    tower.line({x,265},{x-4,251},ink,4);
    tower.oval(x,265,3,3,ink);
    for (int i=-2;i<=2;++i) tower.box(x+i*12-3,323,6,41,i%2 ? gold : ink,3);
    tower.box(x-37,374,74,8,ink);
    travel(add(d,"Observatory",tower.art),PositionX,12,-12);
}

void water(Document &d) {
    Art water;
    water.box(0,438,1280,290,"#413665");
    water.tint({0,500},{0,720},"#d7668d","#191c49");
    for (int i=0;i<130;++i) {
        double x=unit()*1280,y=546+unit()*174;
        const auto c=unit()>.6 ? QColor("#6fff9598") : QColor("#80383369");
        water.box(x,y,12+unit()*80,1+unit()*2,c,.6);
    }
    // Break up the horizon behind the viaduct. Reflected window lights
    // remain visible as the train enters and clears the bridge.
    water.box(0,435,1280,6,"#302551");
    for (int i=0;i<190;++i) {
        const double x=unit()*1280,y=442+unit()*103;
        water.box(x,y,5+unit()*61,1+unit()*3,unit()>.5 ? QColor("#54ffa96d") : QColor("#68453e79"),1);
    }
    add(d,"Still water",water.art);
    Art glow;
    for (int i=0;i<20;++i) {
        double x=50+unit()*1180;
        for (int j=0;j<10;++j) {
            const double w=5+unit()*36;
            glow.box(x+unit()*31-w*.5,567+j*14+unit()*6,w,1+unit()*4,
                     i%3 ? QColor("#94ffaf78") : QColor("#adffed93"),1);
        }
    }
    for (int i=0;i<18;++i) {
        double x=27+unit()*1220;
        QColor c=unit()>.65 ? QColor("#b8ffe182") : QColor("#7dffb084");
        for (int k=0;k<9;++k)
            glow.box(x+unit()*20,443+k*10+unit()*4,4+unit()*24,1+unit()*4,c,1);
    }
    auto &reflections=add(d,"Reflections",glow.art);
    reflections.motion.tracks[PositionX].keys={{0,Key{-6,Ease::Sine}},{19,Key{7,Ease::Sine}},{38,Key{-6}}};
    reflections.motion.setLoop(PositionX,38,2);
    Art bridge;
    bridge.box(0,551,1280,34,ink);
    for (int i=-1;i<6;++i) {
        double x=i*240;
        Path arch({x,577});
        arch.lineTo(x+240,577);arch.lineTo(x+240,735);arch.lineTo(x+214,735);
        arch.lineTo(x+214,666);arch.cubicTo(x+214,568,x+26,568,x+26,666);
        arch.lineTo(x+26,735);arch.lineTo(x,735);arch.closeSubpath();
        bridge.draw(arch,ink);
        Path rim({x+25,696});
        rim.lineTo(x+25,668);rim.cubicTo(x+25,565,x+215,565,x+215,668);rim.lineTo(x+215,696);
        bridge.draw(rim,none,"#45305b",6);
        bridge.box(x-33,665,66,13,navy);
        bridge.box(x-12,579,24,26,"#3b2852",3);
        bridge.glow(x,599,28,"#75ff8544");
        bridge.box(x-6,588,12,12,gold,5);
        bridge.box(x-5,589,10,3,cream);
    }
    bridge.box(0,570,1280,5,"#593154");
    bridge.box(0,557,1280,3,"#f89675");
    for (int i=0;i<1280;i+=12) bridge.box(i,561,5,6,"#623552");
    add(d,"Railway arches",bridge.art);
}
void headers(Document &d,const QDir &dir) {
    auto text=[&](QString label,QString name,QRectF box,double size,double spacing,int start,int frames,QColor fill) {
        Layer layer{d.nextId++,name,true,false,{}};
        auto &t=layer.title.emplace();
        t.text=label;t.family="Avenir Next";t.size=size;t.bold=true;t.letterSpacing=spacing;
        t.alignment=Qt::AlignLeft;t.box=box;t.fill=fill;
        layer.reveal={start,frames,false,true};
        check(!titleClipped(t),"Clipped sample title "+label);
        d.layers.prepend(layer);
    };
    text("NIGHT LINE","Night Line",{82,68,724,156},110,5,3,30,cream);
    text("07   /   HARBOR EXPRESS","Harbor Express",{92,47,598,40},20,5,10,31,gold);
    const QString source=dir.filePath("Route.svg");
    QFile file(source);
    check(file.open(QIODevice::WriteOnly | QIODevice::NewOnly),"Cannot create route SVG");
    file.write(R"SVG(<svg xmlns="http://www.w3.org/2000/svg" width="1280" height="720" viewBox="0 0 1280 720">
  <g fill="none" stroke-linecap="round" stroke-linejoin="round">
    <path d="M94 217 H228 C268 217 252 236 288 236 H470 C510 236 501 216 537 216 H683 C730 216 752 162 800 162 H820" stroke="#fe926d" stroke-width="5"/>
    <path d="M94 217 H228 C268 217 252 236 288 236 H470 C510 236 501 216 537 216 H683 C730 216 752 162 800 162 H820" stroke="#ffecb6" stroke-width="2"/>
    <circle cx="94" cy="217" r="6" fill="#4a2965" stroke="#ffefcf" stroke-width="3"/>
    <circle cx="376" cy="236" r="6" fill="#4a2965" stroke="#ffefcf" stroke-width="3"/>
    <circle cx="660" cy="216" r="6" fill="#4a2965" stroke="#ffefcf" stroke-width="3"/>
    <path d="M829 144 L833 157 L846 162 L833 166 L829 180 L825 166 L812 162 L825 157 Z" fill="#fff3c9"/>
  </g>
</svg>)SVG");
    file.close();
    QString error;
    auto svg=importSvg(source,page,error);
    check(svg.has_value(),error);
    check(svg->warnings.isEmpty(),svg->warnings.join(", "));
    auto &route=add(d,"Route · SVG",svg->art);
    route.reveal={8,46,false,true};
}
void foreground(Document &d) {
    Art fg;
    fg.box(-10,702,1300,34,ink);
    fg.box(0,702,1280,3,"#ab5082");
    for (int j=0;j<40;++j) {
        const double x=unit()*270-45,y=714-unit()*55;
        fg.poly({{x-8,726},{x,y},{x+8,726}},navy);
    }
    // A cat perched on a stone parapet in the foreground.
    fg.box(980,663,350,76,ink,6);
    fg.box(981,663,349,4,"#f29488",2);
    fg.box(999,676,281,10,"#302148",2);
    Path cat({1051,666});
    cat.cubicTo(1035,637,1053,617,1050,602);
    cat.cubicTo(1028,598,1027,581,1034,565);
    cat.lineTo(1032,543);cat.lineTo(1053,558);
    cat.quadTo(1063,555,1072,558);
    cat.lineTo(1089,542);cat.lineTo(1092,569);
    cat.cubicTo(1101,590,1084,598,1084,607);
    cat.cubicTo(1106,622,1116,654,1101,666);cat.closeSubpath();
    fg.draw(cat,"#13132e","#ff9977",2.5);
    fg.poly({{1037,551},{1046,559},{1038,564}},"#e77782");
    fg.poly({{1087,550},{1085,564},{1079,560}},"#e77782");
    fg.line({1044,582},{1021,578},ink,1.6);fg.line({1040,587},{1022,590},ink,1.3);
    Path collar({1049,605});collar.quadTo({1067,610},{1085,604});
    fg.draw(collar,none,"#ff5a56",6);
    fg.oval(1056,611,4,4,gold);
    Path tail({1099,656});tail.cubicTo(1124,648,1134,674,1155,657);
    tail.cubicTo(1172,643,1154,635,1166,623);
    fg.draw(tail,none,"#12132e",13);
    fg.line({1159,648},{1164,648},"#c05565",4);
    fg.line({1159,638},{1164,638},"#c05565",4);
    add(d,"Platform cat",fg.art);
}
AudioClip music() {
    const int n=SampleRate*N/FPS;
    AudioClip clip{"Departure chime",QByteArray(n*2,0),0,0,n};
    const double notes[]={329.63,493.88,659.26,739.99,493.88,587.33,392,440,493.88,329.63,246.94,493.88};
    for (int i=0;i<n;++i) {
        const double t=double(i)/SampleRate;
        double v=0;
        for (int k=0;k<12;++k) {
            const double age=t-.12-.4375*k;
            if (age<0 || age>2.4) continue;
            const double p=2*pi*notes[k]*age;
            const double wave=std::sin(p)+.33*std::sin(2.01*p)*std::exp(-age*3)+.17*std::sin(3.02*p);
            v+=wave*(1-std::exp(-age*200))*std::exp(-age*2.9)*.24;
        }
        v+=.043*std::sin(2*pi*82.407*t)+.03*std::sin(2*pi*123.47*t);
        v+=(unit()-.5)*(.023+.07*std::exp(-std::fmod(t,.24)*45))*std::pow(std::sin(t*pi/6),2);
        qToLittleEndian<qint16>(qRound(v*31000),clip.pcm.data()+2*i);
    }
    clip.gainKeys={{0,-96},{2200,-2},{n-27500,-2},{n-1,-96}};
    return clip;
}
Document build(QDir dir) {
    auto doc=Document::create(false,page,FPS,"Neon",N);
    doc.layers.clear();
    doc.sceneName="Last departure";
    sky(doc);city(doc);water(doc);
    auto &train=add(doc,"Night train",nightTrain());
    train.motion.tracks[PositionY].base=408;
    // Move at constant speed through the middle of the shot.
    train.motion.tracks[PositionX].keys={{0,Key{-1615,Ease::EaseIn}},{22,Key{-1392}},{112,Key{380}},{143,Key{1090}}};
    foreground(doc);
    headers(doc,dir);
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
        auto doc=build(dir);
        if (argc==2) check(doc.image(71).save(dir.filePath("Poster.png")),"Cannot write poster");
        if (argc==2) return 0;
        QDir ref(app.arguments().at(2));
        check(QDir().mkpath(ref.absolutePath()),"Cannot create renders");
        const auto project=dir.filePath("Neon.celproj");
        const auto movie=dir.filePath("Neon.mp4");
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
