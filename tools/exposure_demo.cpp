// Make a one-second X-sheet exercise from the bundled Paper arc project.
#include "spacing_math.h"
#include "store.h"
#include <QDebug>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QPainter>
#include <QPainterPath>
#include <algorithm>
#include <cmath>

namespace {
using namespace cel;

// Two views of the same wing stroke give the birds a banked silhouette.
void swallow(QPainter &p,QPointF center,double pitch,double scale,double beat,double farBeat) {
    p.save();
    p.translate(center);
    p.rotate(pitch);
    p.scale(scale,scale);
    const QColor ink("#242240"),sky("#5698bf"),cream("#fff3d9"),orange("#ff8842");
    const QPen outline(ink,4,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin);
    const auto wing=[&](double lift,bool far) {
        p.save();
        p.translate(far ? 10 : -6,far ? -8 : 1);
        const double reach=far ? .82 : 1.;
        p.scale(reach,reach);
        const double h=std::abs(lift);
        const double tip=-137+51*h;
        // Keep a little volume at midstroke as the tips come edge-on.
        const double y=-126*lift;
        const double s=lift>0 ? 1 : -1;
        QPainterPath shape;
        shape.moveTo(19,0);
        shape.cubicTo(-3,.71*y-13*s,-24,.76*y-16*s,tip,y);
        shape.quadTo(tip+16,.78*y,-62,.60*y+6*s);
        shape.lineTo(-76,.62*y+7*s);
        shape.quadTo(-61,.41*y+6*s,-48,.36*y+9*s);
        shape.lineTo(-58,.37*y+10*s);
        shape.quadTo(-37,13*s,-12,9*s);
        shape.quadTo(9,8*s,19,0);
        p.setPen(outline);p.setBrush(far ? sky : QColor("#38547d"));p.drawPath(shape);
        if (!far) {
            QPainterPath stripe;
            stripe.moveTo(13,-2*s);
            stripe.quadTo(-16,.56*y-18*s,tip+14,.94*y);
            stripe.quadTo(-24,.42*y-10*s,13,-2*s);
            p.fillPath(stripe,sky);
            p.setPen(Qt::NoPen);p.setBrush(cream);
            p.drawPolygon(QPolygonF{{-43,.33*y},{-21,.34*y-5*s},{-28,.23*y}});
        }
        p.restore();
    };
    wing(farBeat,true);
    p.setPen(outline);p.setBrush(ink);
    p.drawPolygon(QPolygonF{{-34,-4},{-126,-17},{-76,4},{-124,39},{-27,11}});
    QPainterPath body;
    body.moveTo(-69,4);
    body.cubicTo(-25,-4,3,-43,36,-42);
    body.quadTo(62,-43,72,-15);
    body.cubicTo(65,22,22,44,-23,21);
    body.closeSubpath();
    p.drawPath(body);
    QPainterPath bib;
    bib.moveTo(-56,6);
    bib.cubicTo(32,23,42,-20,68,-15);
    bib.cubicTo(60,23,21,40,-23,18);
    p.fillPath(bib,cream);
    p.setBrush(orange);p.setPen(Qt::NoPen);
    p.drawEllipse(QRectF(38,-24,30,25));
    p.setPen(outline);
    p.drawPolygon(QPolygonF{{65,-21},{89,-15},{67,-9}});
    p.setBrush(cream);p.setPen(Qt::NoPen);
    p.drawEllipse(QPointF(49,-22),8,8);
    p.setBrush(ink);p.drawEllipse(QPointF(51,-22),5.5,5.5);
    p.setBrush(Qt::white);p.drawEllipse(QPointF(52,-24),1.8,1.8);
    wing(beat,false);
    p.restore();
}

void sparkle(QPainter &p,QPointF at,double radius) {
    p.save();
    p.translate(at);p.rotate(10);
    p.scale(radius*.72,radius);
    QPainterPath star;
    star.moveTo(0,-1);
    star.quadTo(.08,-.1,1,0);
    star.quadTo(.08,.1,0,1);
    star.quadTo(-.08,.1,-1,0);
    star.quadTo(-.08,-.1,0,-1);
    p.setBrush(QColor("#fffbd4"));
    p.setPen(QPen(QColor("#e18732"),.10));
    p.drawPath(star);
    p.restore();
}

void paint(Drawing &drawing,QString name,auto draw) {
    auto &art=drawing.artwork.first();
    art.name=name;
    auto &pixels=art.pixels;
    QImage frame(pixels.size,QImage::Format_ARGB32_Premultiplied);
    frame.fill(Qt::transparent);
    QPainter p(&frame);
    p.setRenderHint(QPainter::Antialiasing);
    draw(p);
    p.end();
    pixels.importImage(frame);
    // Preserve sparse tiles so each cel remains cheap to duplicate and edit.
    pixels.tiles.removeIf([](auto it) {
        const auto &image=it.value();
        const auto *start=reinterpret_cast<const QRgb *>(image.constBits());
        return std::none_of(start,start+image.width()*image.height(),[](QRgb c){return qAlpha(c);});
    });
}
}

int main(int argc,char **argv) {
    QGuiApplication app(argc,argv);
    using namespace cel;
    if ((argc!=3 && argc!=4) || QFileInfo::exists(argv[2]) ||
        (argc==4 && QFileInfo::exists(argv[3]))) {
        qWarning()<<"Usage: exposure_demo <Paper arc.celproj> <new project> [new preview.png]";
        return 2;
    }
    QString error;
    const auto source=load(argv[1],error);
    if (!source) {qWarning()<<error;return 3;}
    Project study{source->doc,{},0};
    auto &doc=study.doc;
    if (doc.layers.size()!=3 || doc.size!=QSize(1920,1080) || doc.length!=24 || doc.fps!=24 ||
        doc.spacing.paths.size()!=1 || doc.spacing.paths.first().points.size()!=9 ||
        doc.layers[0].drawings.size()!=9 || doc.layers[1].drawings.size()!=9) return 3;
    doc.name="Wing beats";
    doc.sceneName="Glide";
    doc.layers[2].name="BG";
    doc.spacing.visible=false;
    const auto &guide=doc.spacing.paths.first();
    const SpacingCurve curve(guide.line);
    doc.layers[0].name="Birds";
    doc.layers[1].name="Plane";
    doc.layers[1].locked=false;
    Layer glints{doc.nextId++,"Glints",true,false,{}};
    const double lift[]={.38,1.,.38,-.83,-.55,1.,.53,-.85,-.25,1.,.47};
    // The plane jumps ahead at takeoff and gains a frame on the descent.
    // Match Spacing on this column brings both sets of poses back in sync.
    const int planeStarts[]={0,1,4,7,10,14,16,19,21,24};
    for (int i=0;i<9;++i) {
        auto &cel=doc.layers[0].drawings[i];
        if (cel.begin!=guide.points[i].frame || cel.end!=(i==8?24:guide.points[i+1].frame)) return 3;
        const auto pos=curve.position(guide.points[i]);
        const double pitch=-10-17*std::cos(5.*i/8.);
        paint(cel,"Swallows",[&](QPainter &p){
            // The plane catches up as the leader banks at the arch.
            const double lead=242-9*std::pow(std::max(0,i-4),2);
            swallow(p,pos+QPointF(lead,235-19*lift[i+1]),pitch,1.07,lift[i+1],lift[i+2]);
            swallow(p,pos+QPointF(-52-48*i,195-22*lift[i]),pitch-8,.72,lift[i],lift[i+1]);
        });
        auto &plane=doc.layers[1].drawings[i];
        plane.begin=planeStarts[i];
        plane.end=planeStarts[i+1];
        // A highlight can twinkle during a longer hold without redrawing
        // the other columns. The shortest poses keep the same light.
        for (int f=plane.begin;f<plane.end;f+=2) {
            auto light=doc.blankDrawing(f,std::min(plane.end,f+2));
            paint(light,"Sunlight",[&](QPainter &p){
                const double pulse=f==plane.begin ? 1. : .55;
                sparkle(p,pos+QPointF(185,-60),33*pulse);
                sparkle(p,pos+QPointF(213,-89),12*(1.5-pulse));
                sparkle(p,pos+QPointF(42,142),21*(1.5-pulse));
                sparkle(p,pos+QPointF(-126,116),12*pulse);
            });
            glints.drawings.append(light);
        }
    }
    doc.layers.insert(2,glints);
    if (!save(argv[2],study,error)) {qWarning()<<error;return 1;}
    const auto check=load(argv[2],error);
    if (!check || check->doc.spacing!=doc.spacing || check->doc.layers.size()!=4 ||
        check->doc.length!=24 || check->doc.fps!=24) {qWarning()<<error;return 1;}
    for (int f=0;f<doc.length;++f)
        if (check->doc.image(f)!=doc.image(f)) {qWarning()<<"Frame mismatch"<<f+1;return 1;}
    if (argc==4) {
        QFile preview(argv[3]);
        if (!preview.open(QIODevice::WriteOnly|QIODevice::NewOnly) ||
            !check->doc.image(11).save(&preview,"PNG")) return 1;
    }
    qInfo()<<"Wing beats · 24 frames, 3 editable columns and 1 backdrop. All frames round-tripped.";
}
