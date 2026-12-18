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
const QSize page{1280,720};
constexpr int FPS=24,N=96;
constexpr double pi=3.141592653589793;
void check(bool ok,QString message) { if (!ok) throw std::runtime_error(message.toStdString()); }
QRandomGenerator rng(148879);
double r(double from=0,double to=1) {return std::lerp(from,to,rng.generateDouble());}
QColor alpha(QColor c,int a) {c.setAlpha(a);return c;}
const QColor none=Qt::transparent,ink("#10182f"),night("#1a2949"),roof("#163752"),
    teal("#2ab9bc"),frost("#b4fcf4"),ivory("#fffac8"),honey("#ffcb64"),
    peach("#ff914b"),fire("#ff5528"),red("#bd2334"),wine("#6d2642");

struct Art {
    VectorArt art;
    QTransform matrix;
    void draw(Path p,QColor fill,QColor stroke=Qt::transparent,double width=0) {
        art.shapes.append(VectorShape{matrix.map(p),fill,stroke,width*std::hypot(matrix.m11(),matrix.m12())});
    }
    void box(double x,double y,double w,double h,QColor c) {
        Path p;p.addRect({x,y,w,h});draw(p,c);
    }
    void oval(double x,double y,double a,double b,QColor c) {
        Path p;p.addEllipse({x,y},a,b);draw(p,c);
    }
    void poly(std::initializer_list<P> pts,QColor c) {
        Path p;p.addPolygon(QPolygonF(pts));p.closeSubpath();draw(p,c);
    }
    void line(P a,P b,QColor color,double width) {
        Path p(a);p.lineTo(b);draw(p,none,color,width);
    }
    void curve(P a,P b,P c,P d,QColor color,double width) {
        Path p(a);p.cubicTo(b,c,d);draw(p,none,color,width);
    }
    void tint(P a,P b,QColor from,QColor to,QGradientStops stops={},bool radial=false) {
        art.shapes.last().gradient=Gradient{radial,matrix.map(a),matrix.map(b),from,to,stops};
    }
    void glow(double x,double y,double radius,QColor c) {
        oval(x,y,radius,radius,c);
        tint({x,y},{x+radius,y},c,alpha(c,0),{{.52,alpha(c,c.alpha()/3)}},true);
    }
    void star(double x,double y,double a,QColor c) {
        poly({{x,y-a},{x+.14*a,y-.15*a},{x+.68*a,y},{x+.14*a,y+.15*a},{x,y+a},
              {x-.14*a,y+.15*a},{x-.68*a,y},{x-.14*a,y-.15*a}},c);
    }
    void place(double x,double y,double scale=1,double degrees=0) {
        matrix={};matrix.translate(x,y);matrix.rotate(degrees);matrix.scale(scale,scale);
    }
};
Layer &add(Document &d,QString name,Art a,int depth=0) {
    Layer row{d.nextId++,name,true,false,{}};
    row.stack.depth=depth;
    row.vectorArt=std::move(a.art);
    check(validVector(*row.vectorArt),"Invalid art "+name);
    d.layers.prepend(std::move(row));
    return d.layers.first();
}
void travel(Layer &row,int c,double a,double b) {
    row.motion.tracks[c].keys={{0,Key{a}},{N-1,Key{b}}};
}
void depth(Layer &row,double percent) {
    auto e=makeEffect(Fx::Parallax);
    e.params[0].base=percent;
    e.params[1].base=48;
    row.effects.append(e);
}
#include "lanterns_art.h"

AudioClip music() {
    const int n=SampleRate*N/FPS;
    AudioClip clip{"Moonrise · Glass bells",QByteArray(n*2,0),0,0,n};
    QVector<double> mix(n);
    auto note=[&](double seconds,int pitch,double amp,double decay) {
        const auto hz=440*std::pow(2.,(pitch-69)/12.);
        const int start=qRound(seconds*SampleRate);
        for (int i=start;i<n;++i) {
            const double t=double(i-start)/SampleRate;
            const double a=2*pi*t*hz;
            // The slight detuning produces a slow shimmer as the bell rings.
            mix[i]+=amp*(1.-std::exp(-60*t))*std::exp(-decay*t)*
                (std::sin(a)+.37*std::sin(1.003*a)+.29*std::sin(2.006*a)+.1*std::sin(5.13*a)*std::exp(-5*t));
        }
    };
    const int melody[]={71,78,81,86,83,78,76,74,81,83,88,90,86,81,78,83};
    const int bass[]={47,43,50,45};
    for (int i=0;i<16;++i) {
        note(.1+.235*i,melody[i],i%4==0 ? .098 : .062,3.7);
        if (i%4==0) {
            note(i*.235,bass[i/4],.103,1.4);
            note(i*.235+.04,bass[i/4]+19,.046,1.8);
        }
    }
    for (int i=0;i<n;++i) {
        if (i>15100) mix[i]+=.21*mix[i-15101];
        if (i>20300) mix[i]+=.11*mix[i-20301];
        qToLittleEndian<qint16>(qRound(31600*std::tanh(mix[i])),clip.pcm.data()+2*i);
    }
    clip.gainKeys={{0,-96},{1400,-1},{n-18000,-1},{n-1,-96}};
    return clip;
}

Document build() {
    auto d=Document::create(false,page,FPS,"Lanterns",N);
    d.layers.clear();
    d.sceneName="River of wishes";
    moonrise(d);
    harbor(d);
    festival(d);
    Layer camera{d.nextId++,"Camera · Upstream",true,false,{}};
    camera.camera=true;
    travel(camera,PositionX,-72,72);
    travel(camera,PositionY,16,-16);
    d.layers.prepend(camera);
    d.audio.append(music());
    check(d.valid(),"Invalid scene");
    return d;
}

QByteArray digest(const QImage &frame) {
    return QCryptographicHash::hash(QByteArrayView(
        reinterpret_cast<const char *>(frame.constBits()),frame.sizeInBytes()),QCryptographicHash::Sha256);
}
void verifyLook(Document doc) {
    const int f=47;
    const auto frame=doc.image(f);
    auto &stack=doc.layers[1].effects;
    check(stack.size()==2,"Missing paper effects");
    stack[1].enabled=false;
    check(doc.image(f)!=frame,"Shadow is not visible");
    stack[1].enabled=true;
    stack[0].enabled=false;
    check(doc.image(f)!=frame,"Grade is not visible");
    stack[0].enabled=true;
    stack.swapItemsAt(0,1);
    check(doc.image(f)!=frame,"Effect order has no impact");
    stack.swapItemsAt(0,1);
    for (auto &row : doc.layers) {
        for (auto &e : row.effects) if (e.type==Fx::Blur) e.enabled=false;
    }
    check(doc.image(f)!=frame,"No depth blur visible");
    const auto last=doc.image(N-1);
    for (auto &row : doc.layers)
        for (auto &e : row.effects) if (e.type==Fx::Parallax) e.enabled=false;
    check(doc.image(N-1)!=last,"No parallax visible");
    std::cout<<"Grade, shadow, stack order, blur and camera parallax changed rendered pixels.\n";
}
}

int main(int argc,char **argv) {
    QGuiApplication app(argc,argv);
    try {
        check(argc>=2,"Pass a fresh project folder and a reference image folder");
        QDir dir(app.arguments().at(1));
        check(QDir().mkpath(dir.absolutePath()),"Cannot create output folder");
        auto doc=build();
        if (argc==2) {
            check(doc.image(47).save(dir.filePath("Poster.png")),"Cannot write poster");
            return 0;
        }
        QDir ref(app.arguments().at(2));
        check(QDir().mkpath(ref.absolutePath()),"Cannot create renders");
        const auto project=dir.filePath("Lanterns.celproj");
        const auto movie=dir.filePath("Lanterns.mp4");
        check(!QFileInfo::exists(project) && !QFileInfo::exists(movie),"Destination already exists");
        Project original{doc,{},0};QString error;
        check(save(project,original,error),error);
        const auto loaded=load(project,error);
        check(loaded && !loaded->legacy && !loaded->recovered,"Could not reopen demo "+error);
        check(loaded->doc.mix(FPS)==doc.mix(FPS),"Audio mismatch");
        verifyLook(loaded->doc);
        QVector<QByteArray> frames;
        for (int i=0;i<N;++i) {
            const auto frame=doc.image(i);
            check(frame==loaded->doc.image(i),"Changed on reopen at frame "+QString::number(i+1));
            if (QList<int>{0,17,32,47,72,95}.contains(i))
                check(frame.save(ref.filePath(QString::number(i)+".png")),"PNG failure");
            frames.append(digest(frame));
        }
        check(QSet<QByteArray>(frames.cbegin(),frames.cend()).size()==N,"Duplicate frames");
        std::cout<<frames.size()<<" unique frames and audio match after reopening."<<std::endl;
        // Coprime stride visits every frame once in nonsequential order.
        for (int j=0;j<N;++j) {
            const int f=(47+31*j)%N;
            check(digest(loaded->doc.image(f))==frames[f],"Changed at frame "+QString::number(f+1));
        }
        std::cout<<N<<" frames reproduced exactly out of order."<<std::endl;
        const auto result=writeMovie(loaded->doc,{movie,false,1,N,page,36,true});
        check(result.status==SequenceStatus::Completed,result.message);
        std::cout<<"Exported four seconds at 36 fps."<<std::endl;
    } catch(const std::exception &e) {std::cerr<<e.what()<<'\n';return 1;}
}
