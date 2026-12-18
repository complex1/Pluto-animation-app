// Original brush and color study. Regenerate into a fresh directory with
// QT_QPA_PLATFORM=offscreen build-local/kingfisher shot references
#include "movie.h"
#include "store.h"
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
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
using C=QColor;
using Path=QPainterPath;
const QSize page{1280,720};
constexpr int FPS=24,N=96;
constexpr double pi=3.141592653589793;
void check(bool ok,QString message) { if (!ok) throw std::runtime_error(message.toStdString()); }
QRandomGenerator rng(9316543);
double r(double from=0,double to=1) {return std::lerp(from,to,rng.generateDouble());}
C alpha(C c,int a) {c.setAlpha(a);return c;}
C blend(C a,C b,double f) {
    return {qRound(std::lerp(a.red(),b.red(),f)),qRound(std::lerp(a.green(),b.green(),f)),
            qRound(std::lerp(a.blue(),b.blue(),f))};
}
P radial(double radius,double angle) {return {radius*std::cos(angle),radius*std::sin(angle)};}
const C dark("#102747"),pine("#08484a"),lake("#107a7d"),jade("#1eae8a"),mint("#a0f5ce"),
        lime("#c9dd54"),cream("#fff2c9"),light("#ffffed"),gold("#ffd332"),apricot("#ffb079"),
        blush("#ff8269"),terra("#db4b48"),wine("#77283d"),azure("#225cb2"),navy("#18365a"),
        teal("#007eaa"),pool("#00daef"),ice("#8afffc");

Brush plumage(int preset) {
    auto brush=defaultBrush(preset);
    brush.perDab=true;
    brush.mix=11;brush.mixJitter=12;
    brush.hue=5;brush.brightnessJitter=9;
    return brush;
}
void writeSupplies(const QDir &dir) {
    auto write=[&](const QString &name,const QJsonObject &object) {
        QFile file(dir.filePath(name));
        const auto bytes=QJsonDocument(object).toJson(QJsonDocument::Indented);
        check(file.open(QIODevice::WriteOnly|QIODevice::NewOnly) && file.write(bytes)==bytes.size() &&
              file.flush(),"Could not write "+name);
    };
    auto brush=plumage(2);
    brush.name="Kingfisher pastel";
    write("Kingfisher.celbrush",{{"format","celstudio-brush"},{"version",1},{"width",35},
          {"strength",100},{"brush",encodeBrush(brush)}});
    QJsonArray swatches;
    for (C c:{dark,navy,azure,teal,pool,ice,pine,lake,jade,mint,
              wine,terra,blush,apricot,gold,lime,cream,light})
        swatches.append(c.name().toUpper());
    swatches.append(QJsonArray{"#FF876A","#FFE5A0"});
    swatches.append(QJsonArray{"#00DAEF","#8AFFFC"});
    for (C c:{pine,lake,jade,teal,azure,blush,terra,gold})
        swatches.append(QJsonArray{c.name().toUpper(),blend(c,cream,.48).name().toUpper()});
    write("Kingfisher.celpalette",{{"format","celstudio.palette"},{"version",1},
          {"name","Kingfisher"},{"swatches",swatches}});
}

QLinearGradient wash(P a,P b,C from,C to) {
    QLinearGradient g(a,b);g.setColorAt(0,from);g.setColorAt(1,to);return g;
}
Path leafPath(P a,P b,double half,double bend=0) {
    const auto v=b-a, n=P(-v.y(),v.x())/std::max(1.,std::hypot(v.x(),v.y()));
    Path path(a);
    path.cubicTo(a+.31*v+n*(half+bend),b-.34*v+n*(half+bend),b);
    path.cubicTo(b-.36*v+n*(bend-half),a+.12*v+n*(bend-half),a);
    return path;
}
int strokes=0;
struct Paint {
    QImage canvas{page,QImage::Format_ARGB32_Premultiplied};
    QPainter pen;
    Surface grains;
    Paint() {
        canvas.fill(Qt::transparent);
        pen.begin(&canvas);
        pen.setRenderHint(QPainter::Antialiasing);
        pen.setPen(Qt::NoPen);
        grains.size=page;
    }
    void fill(const Path &p,QBrush c) {pen.fillPath(p,c);}
    void poly(std::initializer_list<P> vertices,QBrush c) {
        Path p;p.addPolygon(QPolygonF(vertices));p.closeSubpath();fill(p,c);
    }
    void oval(P p,double w,double h,QBrush c,double degrees=0) {
        pen.save();pen.translate(p);pen.rotate(degrees);
        pen.setBrush(c);pen.drawEllipse(P{},w,h);pen.restore();
    }
    void mark(P a,P b,double half,C c,double bend=0) {fill(leafPath(a,b,half,bend),c);}
    void draw(const Path &path,C color,double width) {
        pen.strokePath(path,QPen(color,width,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));
    }
    void line(P a,P b,C c,double width) {
        Path path(a);path.lineTo(b);draw(path,c,width);
    }
    void sweep(P a,P b,P c,P d,C color,double width) {
        Path path(a);path.cubicTo(b,c,d);draw(path,color,width);
    }
    void glow(P center,double size,C color) {
        QRadialGradient g(center,size);
        g.setColorAt(0,color);g.setColorAt(1,alpha(color,0));
        pen.fillRect(canvas.rect(),g);
    }
    // Draw real, pressure-tapered pastel marks on a sparse overlay. Restrict
    // their texture to a shape when shading the crown, wing or flowering limb.
    void pastel(P a,P b,double width,C c,int preset=2) {
        Stroke stroke;
        stroke.brush=plumage(preset);
        stroke.width=width;
        stroke.color=c;
        stroke.secondary=alpha(blend(c,cream,.48),c.alpha());
        stroke.variant=++strokes;
        stroke.device="pen";
        stroke.points={{0,a,.38,0,0,{}},{16,a*.65+b*.35,.98,0,0,{}},
                       {32,a*.23+b*.77,.75,0,0,{}},{44,b,.17,0,0,{}}};
        grains.replay(stroke);
    }
    void finishMarks() {grains.composite(pen);grains.tiles.clear();}
    void clip(const Path &path) {pen.save();pen.setClipPath(path);}
    void release() {finishMarks();pen.restore();}
    // Fine paper tooth under the broader directional dry pastel marks.
    QImage finish(double amount) {
        finishMarks();
        pen.end();
        QRandomGenerator fibers(353176);
        for (int y=0;y<canvas.height();++y) {
            auto *line=reinterpret_cast<QRgb *>(canvas.scanLine(y));
            for (int x=0;x<canvas.width();++x) {
                const auto px=line[x];
                const int a=qAlpha(px);
                if (!a) continue;
                const auto noise=fibers.generate();
                const double v=(double(noise&255)+double((noise>>8)&255)-255.)/150.;
                const double lum=(qGreen(px)+qRed(px))/double(2*a);
                const int grain=qRound((v+(lum<.55 && (noise>>16)<825 ? 2.7 : 0))*amount*a/255.);
                auto channel=[&](int c){return std::clamp(c+grain,0,a);};
                line[x]=qRgba(channel(qRed(px)),channel(qGreen(px)),channel(qBlue(px)),a);
            }
        }
        return canvas;
    }
};
struct Paths {
    VectorArt art;
    void add(Path p,C c) {art.shapes.append(VectorShape{p,c,Qt::transparent,0});}
    void oval(P center,double w,double h,C c) {
        Path p;p.addEllipse(center,w,h);add(p,c);
    }
    void glint(P center,double s,C c) {
        Path p(center-P(0,s));
        p.quadTo(center,center+P(s*.7,0));p.quadTo(center,center+P(0,s));
        p.quadTo(center,center-P(s*.7,0));p.quadTo(center,center-P(0,s));add(p,c);
    }
};
Layer &vectorRow(Document &d,QString name,Paths &art) {
    Layer l{d.nextId++,name,true,false,{}};
    l.vectorArt=std::move(art.art);
    check(validVector(*l.vectorArt),"Invalid vector row "+name);
    d.layers.prepend(std::move(l));
    return d.layers.first();
}
Layer &raster(Document &d,QString name,Paint &p,double grain=9) {
    auto cel=d.blankDrawing(0,N);
    auto &pixels=cel.artwork.first().pixels;
    pixels.importImage(p.finish(grain));
    for (auto it=pixels.tiles.begin();it!=pixels.tiles.end();) {
        auto *px=reinterpret_cast<const QRgb *>(it->constBits());
        if (std::none_of(px,px+it->width()*it->height(),[](QRgb v){return qAlpha(v);}))
            it=pixels.tiles.erase(it);
        else ++it;
    }
    Layer l{d.nextId++,name,true,false,{std::move(cel)}};
    d.layers.prepend(std::move(l));
    return d.layers.first();
}
void keys(Layer &l,int channel,std::initializer_list<std::pair<int,double>> values,Ease curve=Ease::Sine) {
    for (auto [f,k] : values) l.motion.tracks[channel].keys.insert(f,Key{k,curve});
}
void pivot(Layer &l,P center) {
    l.motion.tracks[PivotX].base=center.x()-640;
    l.motion.tracks[PivotY].base=center.y()-360;
}
#include "kingfisher_art.h"

AudioClip music() {
    const int n=SampleRate*N/FPS;
    AudioClip clip{"First glimmer · Kalimba and reeds",QByteArray(n*2,0),0,0,n};
    QVector<double> mix(n);
    auto pluck=[&](double seconds,int pitch,double amp,double decay) {
        const auto hz=440*std::pow(2.,(pitch-69)/12.);
        const int start=qRound(seconds*SampleRate);
        for (int i=start;i<n;++i) {
            const double t=double(i-start)/SampleRate;
            const double a=2*pi*t*hz;
            mix[i]+=amp*(1.-std::exp(-180*t))*std::exp(-decay*t)*
                (std::sin(a)+.3*std::sin(2.02*a)*std::exp(-3*t)+.19*std::sin(5.93*a)*std::exp(-17*t));
        }
    };
    const int melody[]={66,69,73,76,74,69,71,78,74,73,71,69,66,69,71,73,81,76,74,69};
    const int bass[]={38,43,38,45};
    for (int i=0;i<20;++i) {
        pluck(.045+.1875*i,melody[i],i%5==0 ? .14 : .091,4.1);
        if (i%5==0) {
            pluck(i*.1875,bass[i/5],.102,1.95);
            pluck(i*.1875+.034,bass[i/5]+19,.04,2);
        }
    }
    // Paired descending whistles as the bird glances downstream.
    for (double start : {.78,.94,2.56,2.71,2.91}) {
        double phase=0;
        for (int i=0;i<SampleRate*.116;++i) {
            const double u=i/(SampleRate*.116);
            phase+=2*pi*(1720+650*std::sin(1.18*pi*u)+430*std::sin(29*start))/SampleRate;
            mix[i+qRound(start*SampleRate)]+=.031*std::sin(phase)*std::sin(u*pi);
        }
    }
    for (int i=0;i<n;++i) {
        if (i>12700) mix[i]+=.16*mix[i-12701];
        if (i>16400) mix[i]+=.12*mix[i-16401];
        qToLittleEndian<qint16>(qRound(31600*std::tanh(mix[i])),clip.pcm.data()+2*i);
    }
    clip.gainKeys={{0,-96},{620,-1},{n-13500,-1},{n-1,-96}};
    return clip;
}

Document build() {
    auto d=Document::create(false,page,FPS,"Kingfisher",N);
    auto top=d.layers.takeFirst();
    top.name="Pastel · Try here";
    d.sceneName="First light";
    landscape(d);
    orchard(d);
    bird(d);
    framing(d);
    drifting(d);
    Layer camera{d.nextId++,"Camera · Quiet approach",true,false,{}};
    camera.camera=true;
    keys(camera,PositionX,{{0,-7},{95,17}},Ease::Linear);
    keys(camera,PositionY,{{0,0},{95,-15}},Ease::Linear);
    for (int c : {ScaleX,ScaleY}) keys(camera,c,{{0,97},{95,91}},Ease::Linear);
    d.layers.prepend(camera);
    d.layers.prepend(top);
    d.audio.append(music());
    check(d.valid(),"Invalid scene");
    std::cout<<strokes<<" textured brush strokes on layered background, plumage and foliage.\n";
    return d;
}

QByteArray digest(const QImage &frame) {
    return QCryptographicHash::hash(QByteArrayView(
        reinterpret_cast<const char *>(frame.constBits()),frame.sizeInBytes()),QCryptographicHash::Sha256);
}
void verifyLook(Document d) {
    const auto frame=d.image(47);
    auto hide=[&](const QString &name){
        for (auto &row : d.layers) if (row.name.startsWith(name)) {
            row.visible=false;
            const bool changed=d.image(47)!=frame;
            row.visible=true;
            return changed;
        }
        return false;
    };
    for (const auto &name : {"Wing","Breast","Crown","Eye","Current","Peach tree"})
        check(hide(name),QString("Missing visible artwork on ")+name);
    check(!hide("Pastel"),"Try here layer should be blank");
    std::cout<<"Bird, flowering limb and current visible. Practice layer is clear.\n";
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
        const auto project=dir.filePath("Kingfisher.celproj");
        const auto movie=dir.filePath("Kingfisher.mp4");
        check(!QFileInfo::exists(project) && !QFileInfo::exists(movie),"Destination already exists");
        writeSupplies(dir);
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
