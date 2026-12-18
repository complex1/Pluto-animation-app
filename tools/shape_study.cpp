// QT_QPA_PLATFORM=offscreen build/shape_study path/to/new-directory
#include "store.h"
#include <QDir>
#include <QFont>
#include <QGuiApplication>
#include <QPainter>
#include <QRandomGenerator>
#include <algorithm>
#include <array>
#include <cmath>
#include <iostream>
#include <stdexcept>

using namespace cel;
namespace {
constexpr QSize page{1280,720};
const QColor cream("#fff5da"),amber("#ffe680"),orange("#ff8557"),blue("#0d2246"),
             navy("#0a1732"),jade("#7ae5ce"),sky("#a7deed"),silver("#d6ebea");
void check(bool ok,const QString &message) {
    if (!ok) throw std::runtime_error(message.toStdString());
}

template<typename Draw>
QImage paint(Draw draw) {
    QImage layer(page,QImage::Format_ARGB32_Premultiplied);
    layer.fill(Qt::transparent);
    QPainter p(&layer);
    p.setRenderHints(QPainter::Antialiasing|QPainter::TextAntialiasing);
    p.setPen(Qt::NoPen);
    draw(p);
    return layer;
}

void line(QPainter &p,QColor color,double thickness,QPointF a,QPointF b) {
    p.setPen(QPen(color,thickness,Qt::SolidLine,Qt::RoundCap));
    p.drawLine(a,b);
    p.setPen(Qt::NoPen);
}
void disc(QPainter &p,QColor color,QPointF center,double radius) {
    p.setBrush(color);
    p.drawEllipse(center,radius,radius);
}
void poly(QPainter &p,QColor color,const QPolygonF &points) {
    p.setBrush(color);
    p.drawPolygon(points);
}
void star(QPainter &p,QColor color,QPointF center,double size) {
    p.save();
    p.translate(center);
    p.scale(size,.81*size);
    QPainterPath ray({0,-1});
    ray.cubicTo(.095,-.14,.16,-.1,1,0);
    ray.lineTo(0,0);
    for (int i=0;i<4;++i) {
        p.fillPath(ray,color);
        p.rotate(90);
    }
    p.restore();
}
void grain(QImage &image) {
    QRandomGenerator noise(670028);
    for (int y=0;y<image.height();++y) {
        auto *row=reinterpret_cast<QRgb *>(image.scanLine(y));
        for (int x=0;x<image.width();++x) {
            if (qAlpha(row[x])!=255) continue;
            const int n=noise.bounded(10)-noise.bounded(10);
            auto tone=[&](int channel){return std::clamp(channel+n,0,255);};
            row[x]=qRgb(tone(qRed(row[x])),tone(qGreen(row[x])),tone(qBlue(row[x])));
        }
    }
}
void stars(QPainter &p) {
    QLinearGradient gradient(380,0,465,574);
    gradient.setColorAt(0,QColor("#0d1539"));
    gradient.setColorAt(.48,QColor("#183667"));
    gradient.setColorAt(.79,QColor("#24517c"));
    gradient.setColorAt(1,QColor("#397593"));
    p.fillRect(QRect({},page),gradient);
    QRadialGradient glow(676,317,467);
    glow.setColorAt(0,QColor(87,185,168,134));
    glow.setColorAt(.56,QColor(42,147,173,85));
    glow.setColorAt(1,QColor(22,83,146,0));
    p.fillRect(QRect({},page),glow);
    QRandomGenerator r(15948);
    for (int i=0;i<500;++i) {
        const int x=r.bounded(page.width()),y=r.bounded(525);
        if ((x<350 && y<189) || (x>1010 && x<1130 && y>226 && y<261)) continue;
        QColor tone=i%4 ? sky : cream;
        tone.setAlpha(r.bounded(40,204));
        disc(p,tone,{double(x),double(y)},r.generateDouble()*1.3+.32);
    }
    for (auto [x,y,size]:std::initializer_list<std::array<double,3>>{
        {68,248,9},{308,287,10},{374,80,13},{401,263,6},{489,114,6},
        {835,68,9},{915,136,8},{1007,98,5},{993,321,7},{1181,319,12},
        {869,456,8},{505,494,7},{263,515,6},{60,475,10},{762,89,4}}) {
        star(p,cream,{x,y},size);
    }
    // Chalky mint moon and the sharp crescent of its terminator.
    disc(p,QColor("#346587"),{438,174},39);
    QPainterPath crescent({472,155});
    crescent.cubicTo(439,109,378,159,407,198);
    crescent.cubicTo(421,216,441,216,455,209);
    crescent.cubicTo(411,209,410,137,472,155);
    p.fillPath(crescent,jade);
    disc(p,QColor("#72b5c6"),{415,167},4.5);
    disc(p,QColor("#72b5c6"),{411,181},2);
    disc(p,QColor("#72b5c6"),{410,174},1.5);
    disc(p,QColor("#a1e5d3"),{1256,178},5.5);
    disc(p,amber,{955,376},3.5);
    disc(p,orange,{309,183},4);
    disc(p,orange,{621,87},6);
    for (auto [x,y,len]:std::initializer_list<std::array<double,3>>{
        {497,68,116},{552,62,101},{514,105,39},{58,321,65},{1000,150,57},{1172,234,85}}) {
        QLinearGradient beam(x,y,x+len,y-len*.45);
        beam.setColorAt(0,QColor(152,204,217,0));
        beam.setColorAt(1,QColor(152,204,217,138));
        p.setBrush(beam);
        p.drawPolygon(QPolygonF{{x,y},{x+len,y-len*.45},{x+len,y-len*.45+1.75}});
    }
}

void planet(QPainter &p) {
    p.save();
    p.translate(664,313);
    p.rotate(-17);
    const QRectF globe(-114,-114,228,228);
    QPainterPath planet;
    planet.addEllipse(globe);
    p.setClipPath(planet);
    QLinearGradient base(-25,-115,32,106);
    base.setColorAt(0,QColor("#ffd18d"));
    base.setColorAt(.39,QColor("#ff8450"));
    base.setColorAt(1,QColor("#e04345"));
    p.fillRect(globe,base);
    // Each band rises at both limbs of the sphere.
    auto band=[&](QColor color,double altitude,double depth,double wave) {
        QPainterPath curve({-120,altitude});
        curve.cubicTo(-60,altitude+wave,-38,altitude+wave*.53,3,altitude+wave*.68);
        curve.cubicTo(69,altitude+wave*.95,96,altitude+wave*.37,120,altitude);
        curve.lineTo(120,altitude+depth);
        curve.cubicTo(45,altitude+depth+wave,-75,altitude+depth+wave,-120,altitude+depth);
        p.fillPath(curve,color);
    };
    band(cream,-105,7,14);
    band(QColor("#ffad69"),-90,19,27);
    band(QColor("#ffd596"),-78,6,28);
    band(QColor("#ed5740"),-57,17,23);
    band(QColor("#ffab65"),-46,5,28);
    band(QColor("#ffe6aa"),-29,9,22);
    band(QColor("#ffc185"),-17,19,20);
    band(QColor("#e33847"),7,20,16);
    band(QColor("#ff9257"),14,9,15);
    band(QColor("#ffcf82"),19,2,10);
    band(QColor("#bc2849"),38,25,10);
    band(QColor("#ff6543"),47,8,8);
    band(QColor("#ff8e55"),58,10,4);
    band(QColor("#9f264f"),73,42,7);
    band(QColor("#ea4141"),81,6,4);
    band(QColor("#f26347"),98,3,3);
    // A spinning storm embedded in the cloud bands.
    p.setBrush(QColor("#ffb770"));
    p.drawEllipse(QPointF(-34,24),37,14);
    p.setBrush(QColor("#d44340"));
    p.drawEllipse(QPointF(-32,24),28,10);
    p.setBrush(QColor("#ff8351"));
    p.drawEllipse(QPointF(-26,23),17,6);
    QPainterPath shade;
    shade.addEllipse(QRectF(-183,-169,252,259));
    p.fillPath(planet.subtracted(shade),QColor(73,16,80,106));
    QRadialGradient gleam(-74,-68,136);
    gleam.setColorAt(0,QColor(255,236,161,147));
    gleam.setColorAt(1,QColor(255,202,146,0));
    p.fillRect(globe,gleam);
    p.setPen(QPen(QColor(255,245,170,173),8));
    p.setBrush(Qt::NoBrush);
    p.drawArc(globe,52*16,122*16);
    p.restore();
}

// A small silver survey rocket, nose toward the end of the line exercise.
void rocket(QPainter &p) {
    p.save();
    p.translate(1145,122);
    p.rotate(-30.7);
    QPainterPath plume({7,0});
    plume.cubicTo(18,-4,24,-9,33,-7);
    plume.lineTo(45,0);
    plume.lineTo(33,7);
    plume.cubicTo(24,9,18,4,7,0);
    p.fillPath(plume,orange);
    poly(p,amber,{{20,0},{40,-5},{40,5}});
    for (int side:{1,-1}) {
        p.save();p.scale(1,side);
        QPainterPath fin({70,-11});
        fin.cubicTo(63,-23,53,-29,29,-32);
        fin.lineTo(42,-10);
        fin.lineTo(48,-5);
        p.fillPath(fin,orange);
        p.restore();
    }
    poly(p,navy,{{36,-8},{47,-12},{47,12},{36,8}});
    QPainterPath body({42,-12});
    body.cubicTo(68,-25,105,-20,132,0);
    body.cubicTo(105,20,68,25,42,12);
    body.closeSubpath();
    p.fillPath(body,cream);
    p.setClipPath(body);
    QPainterPath underside({37,4});
    underside.cubicTo(72,13,101,8,134,0);
    underside.lineTo(134,31);underside.lineTo(37,31);
    p.fillPath(underside,QColor("#7ac9c8"));
    p.fillRect(QRectF(107,-18,30,36),orange);
    p.fillRect(QRectF(48,-18,5,36),QColor("#ec5445"));
    disc(p,navy,{85,-2},11);
    disc(p,jade,{85,-2},7.3);
    disc(p,cream,{87,-4},2);
    poly(p,QColor("#dd5040"),{{74,2},{38,2},{32,6},{62,6}});
    p.restore();
}

void landscape(QPainter &p) {
    // Build a range of distant foothills with a cool, uneven silhouette.
    QRandomGenerator random(311);
    for (int i=0;i<3;++i) {
        const auto tone=std::array{QColor("#56769c"),QColor("#375581"),QColor("#273467")}[i];
        QPolygonF ridge{{-1,720}};
        for (double x=-1;x<1320;x+=random.bounded(18,53)) {
            const double y=538+i*29-22*std::cos(x/155.-i*1.6)+random.bounded(-9,10);
            ridge.append({x,y});
        }
        ridge.append({1343,720});
        poly(p,tone,ridge);
    }
    const QColor shadow("#112648"),lit("#3c7490"),edge("#79b9ba");
    poly(p,shadow,{{-1,447},{63,504},{108,493},{177,534},{254,542},{340,577},
                   {433,567},{628,640},{618,720},{-1,720}});
    poly(p,lit,{{-1,447},{63,504},{108,493},{177,534},{108,515},{92,538},{52,512}});
    poly(p,edge,{{-1,447},{63,504},{108,493},{63,511}});
    poly(p,lit,{{177,534},{256,542},{340,577},{253,560}});
    poly(p,lit,{{358,575},{433,567},{549,615},{416,579}});
    poly(p,shadow,{{670,644},{811,551},{887,520},{932,497},{963,461},{996,467},
                   {1054,438},{1134,443},{1232,394},{1280,380},{1280,720},{670,720}});
    poly(p,lit,{{766,599},{811,551},{887,520},{932,497},{966,461},{996,467},{959,481},
                {931,514},{905,517},{864,550},{830,553}});
    poly(p,edge,{{809,556},{887,520},{932,497},{903,519}});
    poly(p,lit,{{1134,444},{1232,394},{1280,380},{1280,403},{1224,405},{1190,436},{1170,431}});
    poly(p,navy,{{0,534},{193,575},{332,611},{494,625},{756,648},{898,587},{1006,565},
                 {1108,510},{1198,514},{1280,473},{1280,720},{0,720}});
    for (int i=0;i<21;++i) {
        const double x=random.bounded(910,1280),y=random.bounded(523,579);
        poly(p,shadow,{{x,y},{x+random.bounded(5,35),y-6},{x+17,y}});
    }
}

void observatory(QPainter &p) {
    p.save();
    p.translate(1084,437);
    poly(p,QColor("#112648"),{{-152,60},{-103,11},{-90,-3},{-9,-3},{89,-3},{128,27},
                 {77,43},{6,35},{-52,60},{-81,48}});
    poly(p,QColor("#46859a"),{{-137,58},{-103,11},{-90,-3},{-60,-3},{-102,33}});
    poly(p,QColor("#274872"),{{-85,30},{-64,2},{-23,0},{-36,14},{-60,17}});
    poly(p,QColor("#274872"),{{21,30},{84,5},{95,11},{47,20}});
    p.fillRect(QRectF(-81,-14,166,22),navy);
    p.fillRect(QRectF(-64,-57,128,44),silver);
    p.fillRect(QRectF(17,-57,47,44),QColor("#4592a8"));
    p.fillRect(QRectF(-63,-56,126,6),QColor("#246082"));
    for (int x=-52;x<52;x+=17) {
        p.fillRect(QRectF(x,-42,10,13),navy);
        p.fillRect(QRectF(x,-40,7,8),x%3 ? QColor("#5ab7c2") : amber);
    }
    // Slit and projecting telescope rotate about the center of the dome.
    p.setBrush(cream);
    p.drawChord(QRectF(-67,-126,134,134),0,180*16);
    p.setBrush(QColor("#78c4cb"));
    p.drawChord(QRectF(-31,-126,98,134),0,180*16);
    p.setBrush(QColor("#29749a"));
    p.drawChord(QRectF(9,-119,58,120),0,180*16);
    p.setBrush(navy);
    p.drawChord(QRectF(-58,-119,31,120),0,180*16);
    p.fillRect(QRectF(-71,-62,142,8),blue);
    p.fillRect(QRectF(-70,-62,139,3),orange);
    p.save();
    p.translate(-44,-78);p.rotate(26);
    p.fillRect(QRectF(-57,-9,61,20),blue);
    p.fillRect(QRectF(-57,-9,47,12),silver);
    p.fillRect(QRectF(-61,-13,11,29),orange);
    p.fillRect(QRectF(-61,2,11,14),QColor("#d05051"));
    p.restore();
    for (int x:{-86,-92,75}) {
        line(p,navy,2,{double(x),3},{double(x),-46});
        disc(p,x==-92 ? orange : cream,{double(x),-46},3);
    }
    p.restore();
}

std::array<QPainterPath,3> paths() {
    QPainterPath triangle({75,409});
    triangle.lineTo(204,232);triangle.lineTo(315,385);triangle.closeSubpath();
    QPainterPath orbit;
    orbit.addEllipse(QPointF(),264,142);
    QTransform transform;
    transform.translate(664,313);transform.rotate(-17);
    QPainterPath trail({953,236});trail.lineTo(1145,122);
    return {triangle,transform.map(orbit),trail};
}
void targets(QPainter &p) {
    for (const auto &path:paths()) {
        QPen dash(QColor("#bee3df"),3.2,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin);
        dash.setDashPattern({1.3,2.9});
        p.setPen(dash);
        p.drawPath(path);
    }
    p.setPen(Qt::NoPen);
    for (QPointF point:QPolygonF{{75,409},{204,232},{315,385},{953,236},{1145,122}}) {
        star(p,cream,point,14);
        disc(p,cream,point,4);
    }
}

void lettering(QPainter &p) {
    auto text=[&](QRect rect,QString title,int size,QColor color,double tracking=0.,
                  QFont::Weight weight=QFont::DemiBold,bool centered=false) {
        QFont font("Avenir Next");
        font.setPixelSize(size);
        font.setWeight(weight);
        font.setLetterSpacing(QFont::AbsoluteSpacing,tracking);
        p.setFont(font);
        p.setPen(color);
        p.drawText(rect,Qt::AlignVCenter|(centered ? Qt::AlignHCenter : Qt::AlignLeft),title);
        p.setPen(Qt::NoPen);
    };
    text({52,27,300,31},"SHAPE ASSIST",17,jade,3.3);
    text({46,44,324,112},"Orbit",96,cream,-4,QFont::Bold);
    text({53,149,330,37},"Trace the dotted paths.",22,silver);
    for (const auto &[center,caption]:std::array<std::pair<QPoint,QString>,3>{
                {{QPoint(202,449),"TRIANGLE"},{QPoint(664,504),"ELLIPSE"},{QPoint(1068,244),"LINE"}}}) {
        text({center.x()-108,center.y()-18,216,36},caption,17,cream,2.3,QFont::DemiBold,true);
    }
    // The four cues are part of a separate layer, so hiding the lettering
    // and the dotted paths leaves a clean, full-bleed space illustration.
    p.fillRect(QRect{0,604,1280,116},cream);
    p.fillRect(QRect{0,604,1280,5},jade);
    const QColor teal("#12666e");
    constexpr int y=660;
    for (int i=0;i<2;++i) {
        const double x=i ? 350 : 60;
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(teal,2.5));
        if (i==0) {
            p.drawEllipse(QPointF(x+18,y+2),17,17);
            p.setPen(Qt::NoPen);
            disc(p,teal,{x+18,662},6.5);
        } else {
            p.drawLine(QPointF(x,y+2),QPointF(x+38,y+2));
            p.setBrush(cream);
            for (int offset:{0,38}) p.drawEllipse(QPointF(x+offset,y+2),5.5,5.5);
        }
        p.setPen(Qt::NoPen);
    }
    auto key=[&](int x,int w,const QString &label) {
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(teal,2.25));
        p.drawRoundedRect(QRectF(x,y-17,w,38),7,7);
        text({x,y-17,w,38},label,19,teal,0,QFont::DemiBold,true);
    };
    key(647,74,"Enter");key(921,57,"Esc");
    text({114,y-24,218,52},"Hold to snap",23,navy);
    text({413,y-24,220,52},"Drag handles",23,navy);
    text({741,y-24,150,52},"to apply",23,navy);
    text({998,y-24,233,52},"for freehand",23,navy);
}

Document study() {
    auto doc=Document::create(false,page,12,"Orbit",1);
    doc.layers.first().name="Practice · Draw here";
    doc.layers.first().drawings.first().artwork.first().name="Practice";
    auto add=[&](const QString &name,bool visible=true)->Surface & {
        auto drawing=doc.blankDrawing(0,1);
        drawing.artwork.first().name=name;
        doc.layers.append(Layer{doc.nextId++,name,visible,true,{drawing}});
        return doc.layers.last().drawings.first().artwork.first().pixels;
    };
    auto &examples=add("Answer key",false);
    for (const auto &path:paths()) {
        Stroke stroke;
        stroke.color=amber;
        stroke.width=8;
        const int samples=qCeil(path.length());
        for (int i=0;i<=samples;++i)
            stroke.points.append({quint64(i),path.pointAtPercent(double(i)/samples),1,0,0,{}});
        examples.replay(stroke);
    }
    add("Dotted paths").importImage(paint(targets));
    add("Instructions").importImage(paint(lettering));
    auto hills=paint([](QPainter &p){landscape(p);observatory(p);});
    grain(hills);
    add("Observatory").importImage(hills);
    auto sphere=paint(planet);
    grain(sphere);
    add("Gas giant").importImage(sphere);
    add("Survey rocket").importImage(paint(rocket));
    auto backdrop=paint(stars);
    grain(backdrop);
    add("Starlight").importImage(backdrop);
    check(doc.valid(),"Invalid Orbit study");
    return doc;
}
}

int main(int argc,char **argv) {
    QGuiApplication app(argc,argv);
    try {
        check(argc==2,"Usage: shape_study output-directory");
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
        check(saved && !saved->recovered && !saved->legacy && saved->doc.length==1 &&
              saved->doc.layers.size()==8 && !saved->doc.layers.first().locked &&
              saved->doc.layers.first().drawings.first().artwork.first().pixels.tiles.isEmpty() &&
              saved->doc.image(0)==illustration,"Orbit changed after reopening "+error);
        check(illustration.save(png) && QImage(png).convertToFormat(illustration.format())==illustration,
              "Orbit PNG changed on reload");
        for (int i=1;i<saved->doc.layers.size();++i)
            check(saved->doc.layers[i].locked,"An instruction or art layer is unlocked");
        for (auto *doc:{&saved->doc,&project.doc}) {
            check(!doc->layers[1].visible,"Expected a hidden answer key");
            doc->layers[1].visible=true;
        }
        const auto answers=saved->doc.image(0);
        check(answers!=illustration && answers==project.doc.image(0),"Answer key changed on reload");
        std::cout<<"Verified Orbit, its 1280 x 720 PNG, blank practice layer, locked artwork and hidden answer key.\n";
    } catch (const std::exception &e) {
        std::cerr<<e.what()<<'\n';
        return 1;
    }
}
