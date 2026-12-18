#include "movie.h"
#include "store.h"
#include <QDir>
#include <QGuiApplication>
#include <QCryptographicHash>
#include <QSet>
#include <QRandomGenerator>
#include <QtEndian>
#include <cmath>
#include <iostream>
#include <stdexcept>

using namespace cel;
namespace {
using P=QPointF;
using Path=QPainterPath;
const QColor none=Qt::transparent,ink("#201e37"),gold("#ffc471"),cream("#fff3cb");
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
QRandomGenerator randomizer(15869);
double unit() {return randomizer.generateDouble();}
QColor alpha(QColor c,int opacity) {c.setAlpha(opacity);return c;}
void gradient(Art &a,P p,P q,QColor low,QColor high,QGradientStops stops={}) {
    a.tint(p,q,low,high);
    a.art.shapes.last().gradient->stops=std::move(stops);
}
void translate(Art &a,const QTransform &matrix) {
    for (auto &v : a.art.shapes) {
        v.path=matrix.map(v.path);
        if (v.gradient) {
            auto &g=*v.gradient;
            g.start=matrix.map(g.start);g.end=matrix.map(g.end);
        }
    }
}
Path curve(P a,P b,P c,P d) { Path p(a);p.cubicTo(b,c,d);return p; }
void pen(Art &a,P start,P one,P two,P end,QColor color,double width) {
    a.draw(curve(start,one,two,end),none,color,width);
}
constexpr double speed=8.;
double travelAt(int frame) {return (frame-71)*speed;}
void follow(Layer &l,double relativeSpeed=1) {
    travel(l,PositionX,-relativeSpeed*travelAt(0),-relativeSpeed*travelAt(N-1));
}
const QColor navy("#252441"),slate("#383654"),jade("#1e6464"),rouge("#ed3e36"),wine("#91294a"),
             saffron("#ffae27"),lemon("#ffea86"),skin("#ffa36b"),cheek("#df6656");
const P hip{625,376},neck{652,230},shoulder{645,260},elbow{630,330},wrist{656,394};
const P hipKnee[2]={{678,472},{632,486}},ankle[2]={{689,585},{560,573}};
enum Part { Spine=1, Head,Hair, FrontThigh,FrontShin,FrontFoot,BackThigh,BackShin,BackFoot,FrontArm,FrontWrist,BackArm,BackWrist };
Layer &bind(Document &d,QString name,Art art,int id) {
    auto &l=add(d,std::move(name),std::move(art.art));
    l.stack.depth=1;
    l.binding={BindMode::Rigid,{id}};
    return l;
}
#include "stride_art.h"

// Each cycle advances by 288 px. The target remains still relative to
// the trail through each stance, while the camera follows the hips.
Skeleton walk() {
    Skeleton rig;
    auto bone=[&](int id,int parent,QString name,P a,P b) -> Bone & {
        rig.bones.append({id,parent,name,a,b});
        return rig.bones.last();
    };
    bone(Spine,0,"Hips",hip,neck);
    bone(Head,Spine,"Head",neck,{668,154});
    bone(Hair,Head,"Ponytail",{597,161},{504,207});
    for (int side=0;side<2;++side) {
        const QString prefix=side ? "Far " : "Near ";
        const int start=side ? BackThigh : FrontThigh;
        bone(start,Spine,prefix+"thigh",hip,hipKnee[side]);
        bone(start+1,start,prefix+"shin",hipKnee[side],ankle[side]);
        auto &foot=bone(start+2,start+1,prefix+"boot",ankle[side],ankle[side]+P(47,2));
        foot.independent=true;
        IK lock;
        lock.tip=start+1;
        lock.count=2;
        lock.target=ankle[side];
        // Key the contacts and the passing arc, with separate boot pitch.
        struct Step {int time;double x,y,angle;};
        const Step steps[]={{0,72,582,0},{15,-48,582,0},{18,-72,582,0},
                            {20,-87,562,25},{23,-86,531,46},{26,-62,521,38},
                            {28,-27,529,24},{30,13,547,7},{33,58,564,-10},
                            {35,75,577,-5},{36,72,582,0}};
        for (int f=0;f<N;++f) {
            const int phase=(f+1+side*18)%36;
            for (int k=1;k<int(std::size(steps));k++) {
                const auto a=steps[k-1],b=steps[k];
                if (phase<a.time || phase>=b.time) continue;
                if (phase==a.time || f==0 || f==N-1) {
                    const double t=double(phase-a.time)/(b.time-a.time);
                    P target(hip.x()+travelAt(f)+std::lerp(a.x,b.x,t),std::lerp(a.y,b.y,t));
                    lock.keys.insert(f,{target,Ease::Linear});
                    foot.rotation.keys.insert(f,Key{std::lerp(a.angle,b.angle,t)});
                }
                break;
            }
        }
        rig.chains.append(lock);
    }
    for (int side=0;side<2;++side) {
        const QString prefix=side ? "Far " : "Near ";
        const int root=side ? BackArm : FrontArm;
        bone(root,Spine,prefix+"upper arm",shoulder,elbow).radius=47;
        bone(root+1,root,prefix+"forearm",elbow,wrist).radius=47;
    }
    auto get=[&](int id) -> Bone & {return rig.bones[boneIndex(rig,id)];};
    for (int f=0;f<N;++f) {
        const double t=(f+1)*pi/18;
        if (f%3!=0 && f!=N-1 && f!=71) continue;
        const double rise=9.1*std::cos(t*2-.68)-5;
        get(Spine).translation.insert(f,{{travelAt(f),rise},Ease::Linear});
        auto rotate=[&](int id,double angle) {get(id).rotation.keys.insert(f,Key{angle});};
        rotate(Head,-2+2.1*std::sin(2*t)-5.4*std::cos(t*.33-3.8));
        rotate(Hair,8-11*std::sin(2*t-.71)+4*std::cos(t*1.4));
        for (int side=0;side<2;++side) {
            const double swing=(side ? -1. : 1.)*std::cos(t-.08);
            const int root=side ? BackArm : FrontArm;
            rotate(root,27*swing-5);
            rotate(root+1,5+8*swing-3*std::sin(t*2));
        }
    }
    check(validSkeleton(rig),"Invalid skeleton");
    // This is a per-frame physical constraint. Evaluate every frame,
    // including the last-to-first step boundary.
    for (int f=N-1;f>=0;--f) {
        const auto pose=solve(rig,f);
        check(pose.size()==rig.bones.size(),"Solver failed");
        for (const auto &chain : std::as_const(rig.chains)) {
            const auto foot=pose[boneIndex(rig,chain.tip)].tail;
            const auto target=pointAt(chain.keys,f);
            check(QLineF(foot,target).length()<.04,QString("Unreachable foot at frame %1, bone %2: %3")
                .arg(f+1).arg(chain.tip).arg(QLineF(foot,target).length()));
        }
    }
    return rig;
}
AudioClip music();
Document build() {
    auto d=Document::create(false,page,FPS,"Stride",N);
    d.layers.clear();
    d.sceneName="Autumn pass";
    alpine(d);
    auto bones=walk();
    shadows(d,bones);
    character(d);
    Layer rig{d.nextId++,"Mira · Rig",true,false,{}};
    rig.stack.group=true;
    rig.skeleton=std::move(bones);
    follow(rig);
    d.layers.prepend(std::move(rig));
    wind(d);
    d.audio.append(music());
    check(d.valid(),"Invalid scene");
    return d;
}
AudioClip music(){
    const int n=SampleRate*N/FPS;
    AudioClip clip{"Pine trail · Steps & strings",QByteArray(n*2,0),0,0,n};
    // Warm wooden plucks and sympathetic strings over an eight-beat phrase.
    const int melody[]={71,74,78,76,74,71,69,66,67,71,74,78,76,74,71,74};
    const int roots[]={43,43,50,50,40,40,45,43};
    QVector<double> score(n);
    for (int beat=0;beat<16;++beat) {
        const int start=qRound((.07+beat*.375)*SampleRate);
        auto note=[&](int pitch,double gain,double decay) {
            const auto frequency=440.*std::pow(2.,(pitch-69)/12.);
            for (int i=start;i<n && i-start<SampleRate*2;++i) {
                const double t=double(i-start)/SampleRate;
                const double phi=2*pi*frequency*t;
                const double envelope=(1-std::exp(-190*t))*std::exp(-decay*t);
                const double wave=std::sin(phi)+.25*std::sin(phi*1.0023)+
                                  (.3*std::sin(2.002*phi)+.13*std::sin(3.03*phi))*std::exp(-9*t);
                score[i]+=gain*wave*envelope;
            }
        };
        note(melody[beat],beat%2 ? .078 : .145,3.8);
        if (beat%2==0) {
            note(roots[beat/2],.108,2.25);
            note(roots[beat/2]+19,.048,2.6);
        }
    }
    // Heel and toe transients follow the IK contacts, 18 frames apart.
    double low=0,air=0;
    for (int i=0;i<n;++i) {
        const double t=double(i)/SampleRate;
        const double age=std::fmod(t+1./FPS,.75);
        const double noise=unit()-.5;
        low=low*.78+noise*.22;
        air=air*.984+noise*.016;
        score[i]+=.28*air*(.65+.31*std::sin(t*4))+
            (.138*std::sin(2*pi*(88*age+.8*(1-std::exp(-52*age))))+.58*low)*std::exp(-23*age)+
            .16*noise*std::exp(-51*std::abs(age-.083));
        if (i>7999) score[i]+=.112*score[i-8000];
        if (i>13099) score[i]+=.088*score[i-13100];
        qToLittleEndian<qint16>(qRound(std::clamp(score[i],-.98,.98)*30800),clip.pcm.data()+2*i);
    }
    clip.gainKeys={{0,-96},{1200,-1},{n-18000,-1},{n-1,-96}};
    return clip;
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
        const auto project=dir.filePath("Stride.celproj");
        const auto movie=dir.filePath("Stride.mp4");
        check(!QFileInfo::exists(project) && !QFileInfo::exists(movie),"Destination already exists");
        Project original{doc,{},0};QString error;
        check(save(project,original,error),error);
        const auto loaded=load(project,error);
        check(loaded && !loaded->legacy && !loaded->recovered,"Could not reopen demo "+error);
        check(loaded->doc.mix(FPS)==doc.mix(FPS),"Audio mismatch");
        QVector<QByteArray> frames;
        auto digest=[](const QImage &frame) {
            return QCryptographicHash::hash(QByteArrayView(
                reinterpret_cast<const char *>(frame.constBits()),frame.sizeInBytes()),QCryptographicHash::Sha256);
        };
        for (int i=0;i<N;++i) {
            const auto frame=doc.image(i);
            check(frame==loaded->doc.image(i),"Changed on reopen at frame "+QString::number(i+1));
            if (QList<int>{0,12,45,71,110,143}.contains(i))
                check(frame.save(ref.filePath(QString::number(i)+".png")),"PNG failure");
            frames.append(digest(frame));
        }
        check(QSet<QByteArray>(frames.cbegin(),frames.cend()).size()==N,"Duplicate frames");
        std::cout<<frames.size()<<" unique frames and audio match after reopening."<<std::endl;
        // 47 is coprime to 144. This visits every frame exactly once,
        // jumping across contacts instead of playing the rig sequentially.
        for (int j=0;j<N;++j) {
            const int f=(71+47*j)%N;
            check(digest(loaded->doc.image(f))==frames[f],"Pose changed after seeking to frame "+QString::number(f+1));
        }
        std::cout<<N<<" frames reproduced exactly out of order. Both foot targets solved within 0.04 px."<<std::endl;
        const auto result=writeMovie(loaded->doc,{movie,false,1,N,page,36,true});
        check(result.status==SequenceStatus::Completed,result.message);
        std::cout<<"Exported six seconds at 36 fps."<<std::endl;
    } catch(const std::exception &e) {std::cerr<<e.what()<<'\n';return 1;}
}
