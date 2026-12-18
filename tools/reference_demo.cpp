// Add two floating reference boards to the Wing beats sample without
// baking them into the drawings, camera or exported frames.
#include "store.h"
#include "references.h"
#include <QDebug>
#include <QDir>
#include <QGuiApplication>
#include <QPainter>
#include <QPainterPath>
#include <QRandomGenerator>
#include <array>
#include <cmath>

namespace {
using namespace cel;
using Path=QPainterPath;
const QColor ink("#20213d"),cobalt("#345587"),teal("#54aaca"),rust("#d75735");
const QColor orange("#fc8b40"),cream("#fff1cc"),shadow("#dca06f"),paper("#f8ecd1");
QPen pen(QColor color,double w=3) {return {color,w,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin};}

void paint(QPainter &p,const Path &shape,QColor color,double outline=0) {
    p.fillPath(shape,color);
    if (outline>0) p.strokePath(shape,pen(ink,outline));
}

void oval(QPainter &p,QPointF center,double rx,double ry,QColor color) {
    p.setPen(Qt::NoPen);p.setBrush(color);p.drawEllipse(center,rx,ry);
}

void triangle(QPainter &p,QPointF a,QPointF b,QPointF c,QColor color) {
    p.setPen(Qt::NoPen);p.setBrush(color);p.drawPolygon(QPolygonF{a,b,c});
}

// The grain is baked only into these opaque reference cards. A fixed seed
// keeps it stable between builds and when a card is repeatedly zoomed.
QImage card(QSize size,QColor ground,auto draw) {
    QImage image(size,QImage::Format_ARGB32_Premultiplied);
    image.fill(ground);
    QPainter p(&image);
    p.setRenderHint(QPainter::Antialiasing);
    draw(p);
    p.end();
    QRandomGenerator noise(761);
    for (int y=0;y<image.height();++y) {
        auto *row=reinterpret_cast<QRgb *>(image.scanLine(y));
        for (int x=0;x<image.width();++x) {
            const int grain=noise.bounded(18)-9;
            const auto channel=[&](int c){return qBound(0,c+grain,255);};
            row[x]=qRgb(channel(qRed(row[x])),channel(qGreen(row[x])),channel(qBlue(row[x])));
        }
    }
    return image;
}

void caption(QPainter &p,int index,QString title,int width,int y) {
    p.save();
    p.setPen(pen(QColor(39,50,65,120),2));
    p.drawLine(30,y+42,width-30,y+42);
    p.drawLine(width-55,y,width-29,y);
    p.drawLine(width-42,y-13,width-42,y+13);
    p.setPen(rust);
    QFont number("Avenir Next");
    number.setPixelSize(29);number.setBold(true);
    p.setFont(number);
    p.drawText(31,y+12,QString::number(index).rightJustified(2,'0'));
    QFont label("Georgia");
    label.setStyleHint(QFont::Serif);
    label.setPixelSize(47);label.setItalic(true);
    p.setFont(label);p.setPen(ink);
    p.drawText(103,y+15,title);
    p.restore();
}

void swatches(QPainter &p,int y,int width,std::array<QColor,5> colors) {
    QRandomGenerator noise(25);
    p.save();
    const int step=(width-80)/5;
    for (int i=0;i<5;++i) {
        p.setPen(pen(colors[i],4));
        for (int x=0;x<step-19;x+=2) {
            const int at=39+step*i+x;
            p.drawLine(at+15,y-20+noise.bounded(7),at,y+21-noise.bounded(6));
        }
    }
    p.restore();
}

void arrow(QPainter &p,const Path &arc) {
    p.save();
    auto stroke=pen(rust,3);
    stroke.setDashPattern({5,4});
    p.strokePath(arc,stroke);
    p.translate(arc.currentPosition());
    p.rotate(-arc.angleAtPercent(1));
    p.setPen(pen(rust,4));
    p.drawPolyline(QPolygonF{{-21,-10},{0,0},{-22,9}});
    p.restore();
}

// Long asymmetric outer primary feathers and a short band of coverts.
void liftedWing(QPainter &p) {
    Path wing({456,355});
    wing.cubicTo(440,227,334,135,104,109);
    wing.quadTo(160,156,253,198);
    wing.quadTo(198,187,136,162);
    wing.quadTo(196,225,256,239);
    wing.lineTo(186,224);
    wing.quadTo(214,257,282,280);
    wing.lineTo(225,269);
    wing.quadTo(276,324,321,328);
    wing.lineTo(279,325);
    wing.quadTo(360,406,456,355);
    paint(p,wing,ink);
    Path vane({448,350});
    vane.cubicTo(429,234,338,149,130,118);
    vane.cubicTo(253,163,313,234,353,319);
    vane.quadTo(388,370,448,350);
    paint(p,vane,cobalt);
    Path rim({432,312});
    rim.quadTo(359,150,156,129);
    rim.quadTo(326,173,432,312);
    paint(p,rim,teal);
    for (int i=0;i<5;++i) {
        p.save();
        p.translate(261+19*i,192+35*i);
        p.rotate(19-5*i);
        p.scale(1.-i*.12,1.);
        Path feather({46,20});
        feather.quadTo(24,-4,-75,0);
        feather.quadTo(2,20,46,20);
        paint(p,feather,cobalt);
        p.restore();
    }
    triangle(p,{315,246},{367,249},{342,274},cream);
    p.setPen(pen(teal,3));
    for (int i=0;i<5;++i) p.drawLine(376+i*9,307+i*4,380+i*9,319+i*4);
    p.strokePath(wing,pen(ink,6));
}

void profile(QPainter &p) {
    caption(p,1,"Barn swallow",680,47);
    Path guide({81,458});
    guide.quadTo(27,231,323,129);
    arrow(p,guide);
    Path trail({397,550});
    trail.quadTo(568,542,611,406);
    arrow(p,trail);
    Path far({417,349});
    far.cubicTo(471,243,445,194,360,107);
    far.quadTo(372,168,369,195);
    far.lineTo(353,169);
    far.quadTo(337,286,387,352);
    paint(p,far,teal,6);
    Path tail({280,369});
    tail.quadTo(175,408,32,461);
    tail.quadTo(86,463,198,450);
    tail.quadTo(138,536,58,625);
    tail.quadTo(206,520,337,434);
    paint(p,tail,ink,5);
    triangle(p,{233,431},{100,590},{281,442},cobalt);
    triangle(p,{143,438},{185,418},{205,425},cream);
    triangle(p,{170,523},{222,475},{249,464},cream);

    Path body({182,420});
    body.cubicTo(357,357,402,258,506,248);
    body.quadTo(572,245,591,302);
    body.cubicTo(587,439,414,517,278,462);
    body.quadTo(218,424,182,420);
    paint(p,body,ink);
    Path breast({213,421});
    breast.cubicTo(417,471,454,318,578,316);
    breast.cubicTo(544,476,385,520,213,421);
    paint(p,breast,shadow);
    Path belly({234,430});
    belly.cubicTo(439,470,409,381,575,328);
    belly.cubicTo(547,438,389,518,234,430);
    paint(p,belly,cream);
    Path cap({421,289});
    cap.quadTo(514,222,567,278);
    cap.quadTo(534,257,421,289);
    paint(p,cap,cobalt);
    Path bib({497,315});
    bib.quadTo(512,266,588,295);
    bib.quadTo(601,333,540,388);
    bib.quadTo(497,381,497,315);
    paint(p,bib,rust);
    Path cheek({502,318});
    cheek.quadTo(521,272,593,300);
    cheek.quadTo(576,382,502,318);
    paint(p,cheek,orange);
    p.strokePath(body,pen(ink,7));
    triangle(p,{578,292},{650,297},{582,323},ink);
    triangle(p,{583,299},{625,298},{584,308},orange);
    oval(p,{539,302},24,24,cream);
    oval(p,{543,301},18,19,ink);
    oval(p,{549,294},5,5,Qt::white);
    p.setPen(pen(rust,3));
    for (int i=0;i<5;++i) p.drawLine(395+i*13,431-i*4,401+i*13,420-i*4);
    liftedWing(p);
    swatches(p,673,655,{ink,cobalt,teal,rust,orange});
}

void bank(QPainter &p) {
    caption(p,2,"Banking turn",680,47);
    Path guide({137,190});
    guide.cubicTo(-18,318,52,560,245,607);
    arrow(p,guide);
    Path roll({524,530});
    roll.quadTo(710,399,579,168);
    arrow(p,roll);

    Path tail({351,333});
    tail.quadTo(516,297,601,244);
    tail.quadTo(536,314,483,344);
    tail.lineTo(644,395);
    tail.quadTo(476,389,361,377);
    paint(p,tail,ink,6);
    triangle(p,{400,335},{565,265},{422,355},cobalt);
    triangle(p,{441,367},{593,385},{427,342},cobalt);
    triangle(p,{484,359},{521,374},{482,369},cream);
    triangle(p,{476,314},{512,300},{479,327},cream);

    // Fan the primaries on the outside of the turn.
    const auto fan=[&](QPointF root,double scale,double angle) {
        p.save();
        p.translate(root);
        p.rotate(angle);
        p.scale(std::abs(scale),scale);
        Path wing({-60,25});
        wing.cubicTo(-53,-100,73,-239,267,-270);
        wing.quadTo(241,-236,167,-179);
        wing.lineTo(248,-221);
        wing.quadTo(215,-169,155,-143);
        wing.lineTo(211,-164);
        wing.quadTo(186,-125,125,-101);
        wing.lineTo(167,-111);
        wing.quadTo(148,-73,101,-61);
        wing.lineTo(132,-65);
        wing.quadTo(104,-26,46,5);
        paint(p,wing,ink,5);
        Path cap({-48,14});
        cap.quadTo(6,-191,221,-255);
        cap.quadTo(68,-158,54,-5);
        paint(p,cap,teal);
        for (int i=0;i<5;++i) {
            p.save();
            p.translate(114-16*i,-159+33*i);
            p.rotate(-39+2*i);
            p.scale(1.-i*.105,1.);
            Path vane({-55,17});
            vane.quadTo(24,-21,134,0);
            vane.quadTo(63,11,-55,17);
            paint(p,vane,cobalt);
            p.restore();
        }
        Path inside({-26,12});
        inside.quadTo(-17,-96,95,-167);
        inside.quadTo(125,-144,77,-103);
        inside.quadTo(95,-83,49,-62);
        inside.quadTo(75,-54,46,-28);
        inside.lineTo(37,8);
        paint(p,inside,cream,3);
        triangle(p,{4,-8},{33,-57},{37,6},shadow);
        p.setPen(pen(shadow,3));
        for (int i=0;i<5;++i) p.drawLine(21+i*8,-94-i*7,34+i*8,-96-i*7);
        p.restore();
    };
    fan({266,342},.82,-1);
    fan({244,388},-1.04,-9);

    Path body({86,376});
    body.cubicTo(98,288,172,294,319,330);
    body.quadTo(386,342,459,346);
    body.cubicTo(278,434,111,493,86,376);
    paint(p,body,ink,6);
    Path underside({136,375});
    underside.cubicTo(154,318,203,330,265,345);
    underside.quadTo(334,362,418,349);
    underside.cubicTo(238,422,146,473,136,375);
    paint(p,underside,shadow);
    Path glow({154,383});
    glow.quadTo(196,329,283,362);
    glow.quadTo(311,372,384,359);
    glow.quadTo(196,458,154,383);
    paint(p,glow,cream);
    oval(p,{142,375},48,49,rust);
    oval(p,{137,374},42,36,orange);
    oval(p,{125,358},18,18,cream);
    oval(p,{121,358},14,14,ink);
    oval(p,{116,354},4,4,Qt::white);
    triangle(p,{99,365},{32,388},{110,390},ink);
    triangle(p,{95,372},{56,384},{100,382},orange);
    swatches(p,673,655,{teal,cobalt,ink,shadow,orange});
}

// Repaint the same view of the arcade at three times of day. Keeping
// geometry fixed makes the shifts in value and temperature easy to see.
struct Light {
    QString name;
    QColor sky,haze,wall,shade,tree,rim,sun;
    QPointF position;
};
const Light lighting[]{
    {"First light","#ae8ac4","#ffc487","#e79472","#925268","#3f3458","#f78b60","#fff4ab",{221,146}},
    {"High noon","#229bd0","#bce7e8","#ee8448","#6e424b","#105267","#80ab49","#fff9ce",{409,68}},
    {"Blue hour","#242a68","#ea8299","#81466e","#422e58","#191f42","#79508c","#ffeabc",{226,99}}
};

void glint(QPainter &p,QPointF at,double radius,QColor color) {
    p.save();
    p.translate(at);
    p.scale(radius*.7,radius);
    Path star({0,-1});
    star.quadTo(.11,-.14,1,0);
    star.quadTo(.11,.14,0,1);
    star.quadTo(-.11,.14,-1,0);
    star.quadTo(-.11,-.14,0,-1);
    paint(p,star,color);
    p.restore();
}

void campus(QPainter &p,int index) {
    const auto &light=lighting[index];
    const bool dusk=index==2;
    caption(p,index+1,light.name,800,47);
    swatches(p,514,800,{light.tree,light.shade,light.wall,light.haze,light.sky});
    p.save();
    p.translate(28,105);
    p.setClipRect(0,0,744,352);
    QLinearGradient sky(0,0,0,233);
    sky.setColorAt(0,light.sky);sky.setColorAt(1,light.haze);
    p.fillRect(0,0,744,352,sky);
    const auto sun=light.position;
    QRadialGradient halo(sun,150);
    halo.setColorAt(0,light.sun);
    halo.setColorAt(1,QColor(255,215,117,0));
    p.fillRect(0,0,744,352,halo);
    const int radius=dusk?26:42;
    oval(p,sun,radius,radius,light.sun);
    QRandomGenerator noise(21);
    const auto flecks=[&](int x,int y,int w,int h,QColor color,int count) {
        p.setPen(pen(color,4));
        for (int i=0;i<count;++i) {
            const QPoint at(x+noise.bounded(w),y+noise.bounded(h));
            p.drawLine(at,at+QPoint(2+noise.bounded(7),-4));
        }
    };
    if (dusk) {
        for (int i=0;i<24;++i)
            glint(p,{noise.generateDouble()*545,noise.generateDouble()*145},4+noise.bounded(9),light.sun);
    } else {
        for (int i=0;i<5;++i) {
            const int x=noise.bounded(500),y=75+noise.bounded(100);
            oval(p,{double(x),double(y)},65,4,QColor(255,249,203,139));
        }
    }
    // Distant clock tower above the trees.
    p.fillRect(0,220,744,132,light.haze);
    p.fillRect(138,189,367,70,light.wall);
    p.fillRect(138,197,367,5,light.haze);
    p.fillRect(280,130,50,115,light.wall);
    p.fillRect(318,130,15,115,light.shade);
    p.fillRect(274,125,65,10,light.shade);
    triangle(p,{274,125},{305,83},{339,125},light.shade);
    triangle(p,{274,125},{305,83},{315,125},light.wall);
    oval(p,{300,153},14,14,light.sun);
    const QPointF hours[]{{295,160},{300,148},{292,158}};
    p.setPen(pen(light.shade,3));
    p.drawPolyline(QPolygonF{{300,142},{300,153},hours[index]});
    for (int i=0;i<14;++i) {
        const int x=150+i*25;
        const auto window=dusk && i%3 ? light.sun : light.shade;
        oval(p,{double(x),220},7,9,window);
        p.fillRect(x-7,220,14,31,window);
    }
    // Converging cast shadows and golden reflections break up the walk.
    triangle(p,{338,254},{744,266},{744,390},light.wall);
    triangle(p,{338,254},{0,269},{0,366},light.wall);
    for (int i=0;i<7;++i) {
        const double y=260+i*i*2.5;
        const double end=395+i*49;
        triangle(p,{end,y},{end+44,y+16},{end-178+index*51,y+11},light.shade);
    }
    for (int i=0;i<35;++i) {
        const int x=130+noise.bounded(396),y=265+noise.bounded(80);
        p.fillRect(x,y,22+noise.bounded(39),3,light.sun);
    }

    // Repeated arches shrink towards the vanishing point.
    p.setBrush(light.wall);p.setPen(Qt::NoPen);
    p.drawPolygon(QPolygonF{{416,175},{744,-92},{744,344},{416,253}});
    for (int i=0;i<4;++i) {
        const double w=31*(1<<i),x=389+w;
        const double spring=-29-.52*w;
        p.save();
        p.translate(x,259+(x-420)*.28);
        Path opening({0,0});
        opening.lineTo(0,spring);
        opening.cubicTo(0,spring-.56*w,.86*w,spring-.83*w,.86*w,spring-.24*w);
        opening.lineTo(.86*w,.24*w);
        paint(p,opening,light.shade);
        p.save();
        p.setClipPath(opening,Qt::IntersectClip);
        const double inset=.18*w;
        p.translate(inset,0);
        paint(p,opening,light.tree);
        if (dusk) glint(p,{w*.17,spring+.12*w},w*.12,light.sun);
        p.restore();
        const auto trim=dusk?light.wall.lighter(140):light.haze;
        p.setPen(pen(trim,.036*w));
        p.drawLine(QPointF(-.044*w,0),QPointF(-.044*w,spring));
        p.drawLine(QPointF(-.131*w,spring),QPointF(.044*w,spring));
        p.drawLine(QPointF(.809*w,spring-.24*w),QPointF(.941*w,spring-.24*w));
        p.restore();
    }
    p.setPen(pen(light.haze,6));
    p.drawLine(409,179,673,-37);
    p.drawLine(424,181,683,-27);

    noise.seed(54);
    // Nearer cypresses and the overhanging branch frame the sky.
    for (int side:{-1,1}) {
        for (int i=0;i<(side<0?6:3);++i) {
            const int h=62+22*i;
            const QPointF pos(333+side*(61+i*35),239-h*.32);
            oval(p,pos,h*.17,h*.62,light.tree);
            oval(p,pos+QPointF(0,h*.4),h*.3,h*.24,light.tree);
            flecks(int(pos.x())-h/8,int(pos.y())-h/3,h/6,h/2,light.rim,12);
            flecks(int(pos.x())-h/5,int(pos.y())+h/3,h/3,h/8,light.rim,10);
        }
    }
    Path tree({0,340});
    tree.cubicTo(121,208,4,114,204,28);
    tree.lineTo(98,52);
    tree.quadTo(44,114,0,14);
    paint(p,tree,light.tree);
    for (int i=0;i<37;++i) {
        const int x=noise.bounded(238),y=noise.bounded(125)-x/3;
        oval(p,{double(x),double(y)},47,36,light.tree);
        flecks(x-34,y,66,32,light.rim,17);
    }
    for (int i=0;i<4;++i) {
        const int x=339+24*i,y=95+9*(i%2)-i*14;
        p.setPen(pen(dusk?light.sun:light.tree,3));
        p.drawPolyline(QPolygon{{x-9,y-4},{x,y+2},{x+6,y-7}});
    }
    glint(p,{513,97},22,light.sun);
    glint(p,{541,80},10,light.sun);
    glint(p,{283,314},13,light.sun);
    p.restore();
}

ReferenceBoards studies() {
    ReferenceBoard birds{"Swallow studies",{
        {"Barn swallow",card({680,736},paper,profile),{.159,.346},.481,-4.5},
        {"Banking turn",card({680,736},"#d4e9dc",bank),{.841,.642},.473,4.5}
    }};
    ReferenceBoard light{"Color script",{}};
    const QPointF at[]{{.157,.26},{.157,.736},{.838,.498}};
    const double angles[]{-4.,2.,5.};
    for (int i=0;i<3;++i) {
        const auto image=card({800,563},"#fbf3e0",[i](QPainter &p){campus(p,i);});
        light.images.append({lighting[i].name,image,at[i],.444,angles[i]});
    }
    return {{birds,light}};
}
} // namespace

int main(int argc,char **argv) {
    QGuiApplication app(argc,argv);
    if ((argc!=3 && argc!=4) || QFileInfo::exists(argv[2]) ||
        (argc==4 && QFileInfo::exists(argv[3]))) {
        qWarning()<<"Usage: reference_demo <Wing beats.celproj> <new project> [new preview folder]";
        return 2;
    }
    QString error;
    const auto source=load(argv[1],error);
    if (!source) {qWarning()<<error;return 3;}
    Project study{source->doc,{},0};
    auto &doc=study.doc;
    if (doc.size!=QSize(1920,1080) || doc.length!=24 || doc.fps!=24 ||
        doc.layers.size()!=4 || doc.layers.first().name!="Birds" || !doc.references.boards.isEmpty()) {
        qWarning()<<"Start from the bundled Wing beats sample.";
        return 3;
    }
    doc.name="Field notes";
    doc.references=studies();
    if (!save(argv[2],study,error)) {qWarning()<<error;return 1;}
    const auto check=load(argv[2],error);
    if (!check) {qWarning()<<error;return 1;}
    if (check->doc.references!=doc.references) {
        qWarning()<<"Reference images or placement changed on reload.";
        return 1;
    }
    for (int f=0;f<doc.length;++f) {
        if (source->doc.image(f)!=check->doc.image(f)) {
            qWarning()<<"Render mismatch on frame"<<f+1;
            return 1;
        }
    }
    if (argc==4) {
        QDir previews(argv[3]);
        if (!QDir().mkdir(previews.absolutePath()) ||
            !check->doc.image(11).save(previews.filePath("frame-12.png"))) return 1;
        for (const auto &board:check->doc.references.boards) {
            for (const auto &image:board.images) {
                const auto file=image.name.toLower().replace(' ','-')+".png";
                if (!image.pixels.save(previews.filePath(file))) return 1;
            }
        }
    }
    qInfo()<<"Field notes · 2 boards and 5 cards verified. All 24 frames match Wing beats.";
    return 0;
}
