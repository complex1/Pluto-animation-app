// An editable cut-paper scene. Every painted row has one held drawing.
// The balloon's flight, the swing of the basket and the weather are all keys.
#include "movie.h"
#include "store.h"
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QPainterPath>
#include <QRandomGenerator>
#include <QSet>
#include <algorithm>
#include <cmath>
#include <iostream>
#include <stdexcept>

using namespace cel;
namespace {
const QSize page(1280,720);
const QPointF hub(640,280);
const QColor ivory("#fff6cd"), gold("#ffcf67"), ink("#48243b");

void require(bool ok, const QString &message) {
    if (!ok) throw std::runtime_error(message.toStdString());
}

void halo(QPainter &p, QPointF at, double radius, QColor color) {
    QRadialGradient g(at,radius);
    g.setColorAt(0,color);
    color.setAlpha(color.alpha()/3);
    g.setColorAt(.38,color);
    color.setAlpha(0);
    g.setColorAt(1,color);
    p.setBrush(g);
    p.drawEllipse(at,radius,radius);
}

void spark(QPainter &p, QPointF at, double r, QColor color) {
    p.save();
    p.translate(at);
    p.scale(.7*r,r);
    p.setBrush(color);
    QPainterPath star;
    star.moveTo(0,-1);
    star.quadTo(.06,-.06,1,0);
    star.quadTo(.06,.06,0,1);
    star.quadTo(-.06,.06,-1,0);
    star.quadTo(-.06,-.06,0,-1);
    p.drawPath(star);
    p.restore();
}

void sky(QPainter &p) {
    QLinearGradient dusk(0,0,0,560);
    dusk.setColorAt(0,QColor("#102541"));
    dusk.setColorAt(.42,QColor("#0e596e"));
    dusk.setColorAt(.74,QColor("#409996"));
    dusk.setColorAt(.92,QColor("#ffce92"));
    dusk.setColorAt(1,QColor("#fa946e"));
    p.fillRect(QRect({},page),dusk);
    const QPointF moon(1052,144);
    halo(p,moon,370,QColor(106,224,201,96));
    halo(p,moon,154,QColor(255,249,171,130));
    QRandomGenerator rng(992);
    for (int i=0; i<510; ++i) {
        const QPointF at(rng.bounded(1280),rng.bounded(405));
        if (QLineF(at,moon).length()<75) continue;
        double r = .45+1.3*std::pow(rng.generateDouble(),3);
        p.setBrush(QColor(252,255,221,rng.bounded(55,229)));
        p.drawEllipse(at,r,r);
        if (i%21==0) spark(p,at,4*r,ivory);
    }
    p.setBrush(Qt::NoBrush);
    for (int r : {84,91,132}) {
        p.setPen(QPen(QColor(255,250,193,r==84?95:48),1));
        p.drawEllipse(moon,r,r);
    }
    p.setPen(Qt::NoPen);
    QPainterPath disk, shadow;
    disk.addEllipse(moon,64,64);
    shadow.addEllipse(moon+QPointF(31,-22),61,61);
    QLinearGradient light(0,80,0,208);
    light.setColorAt(0,QColor("#ffda96"));
    light.setColorAt(1,QColor("#ffffda"));
    p.fillPath(disk.subtracted(shadow),light);
    spark(p,moon+QPointF(31,-9),17,ivory);
    spark(p,moon+QPointF(52,-30),6,gold);
}

void starlight(QPainter &p) {
    for (auto at : {QPointF(96,163),{215,79},{365,59},{603,265},{778,29},{888,209},
                    {1194,267},{1218,55},{523,30},{325,319},{661,118},{165,276}}) {
        const int r = 8 + int(at.y())%13;
        halo(p,at,2.8*r,QColor(255,213,104,110));
        spark(p,at,r,ivory);
    }
}

void clouds(QPainter &p) {
    // A lit upper edge, a ragged flat base and wisps that catch the last sun.
    auto bank = [&](int x,int y,double w) {
        p.save();
        p.translate(x,y);
        p.scale(w,w);
        QPainterPath body;
        body.moveTo(0,0);
        body.quadTo(30,-7,58,-8);
        body.quadTo(78,-33,106,-23);
        body.cubicTo(124,-67,185,-74,208,-30);
        body.quadTo(245,-46,269,-11);
        body.quadTo(320,-7,353,0);
        body.closeSubpath();
        QLinearGradient g(0,-63,0,0);
        g.setColorAt(0,QColor(255,221,164,208));
        g.setColorAt(.38,QColor(182,214,185,158));
        g.setColorAt(1,QColor(137,199,187,119));
        p.fillPath(body,g);
        p.setBrush(QColor(247,231,176,151));
        p.drawRoundedRect(QRectF(66,6,175,3),2,2);
        p.drawRoundedRect(QRectF(35,14,75,2),1,1);
        p.drawRoundedRect(QRectF(242,-17,61,2),1,1);
        p.restore();
    };
    bank(70,250,.64);
    bank(16,400,1.34);
    bank(483,337,.77);
    bank(774,409,.64);
    bank(928,314,.95);
    bank(645,153,.42);
}

void spruce(QPainter &p, double x, double y, double h, QColor color) {
    p.save();
    p.translate(x,y);
    p.scale(h/100,h/100);
    p.setBrush(color);
    p.drawRect(QRectF(-1.4,-36,2.8,36));
    for (int i=0; i<5; ++i) {
        const double top = -100+i*14, w = 7+i*2.8;
        p.drawPolygon(QPolygonF{{0,top},{w,top+33},{0,top+29},{-w,top+33}});
    }
    p.restore();
}

void cottage(QPainter &p, QPointF at, double s, bool tower = false) {
    p.save();
    p.translate(at);
    p.scale(s,s);
    p.setBrush(QColor("#224058"));
    p.drawPolygon(QPolygonF{{-18,0},{-18,-23},{-5,-37},{20,-24},{20,0}});
    p.setBrush(QColor("#315360"));
    p.drawPolygon(QPolygonF{{-18,0},{-18,-23},{-5,-37},{6,-24},{6,0}});
    p.setBrush(QColor("#932f43"));
    p.drawPolygon(QPolygonF{{-22,-22},{-6,-40},{12,-40},{24,-22},{5,-22},{-6,-35},{-18,-22}});
    p.setBrush(QColor("#fb8151"));
    p.drawPolygon(QPolygonF{{-22,-22},{-6,-40},{12,-40},{13,-38},{-5,-38}});
    if (tower) {
        p.fillRect(-17,-57,18,52,QColor("#295164"));
        p.setBrush(QColor("#26334b"));
        p.drawPolygon(QPolygonF{{-21,-55},{-8,-91},{4,-55}});
        p.setBrush(gold);
        p.drawEllipse(QPointF(-8,-91),1.8,1.8);
        p.setBrush(ivory);
        p.drawEllipse(QPointF(-8,-48),4.4,4.4);
        halo(p,{-8,-48},12,QColor(255,158,49,133));
    }
    for (int x : {-12,-4,11}) {
        p.fillRect(x,-16,4,8,x==11?gold:ivory);
        halo(p,{x+2.,-12},14,QColor(255,137,25,129));
    }
    p.restore();
}

void valley(QPainter &p) {
    p.setBrush(QColor("#67a7a0"));
    p.drawPolygon(QPolygonF{{0,355},{116,411},{207,433},{291,483},{405,438},{465,480},
        {542,500},{644,464},{744,511},{909,414},{936,428},{1002,384},{1068,435},
        {1198,380},{1280,362},{1280,720},{0,720}});
    p.setBrush(QColor("#438b88"));
    p.drawPolygon(QPolygonF{{0,361},{115,425},{250,491},{362,474},{479,522},{584,486},
        {740,535},{818,486},{851,489},{953,429},{1025,467},{1157,381},{1280,410},
        {1280,720},{0,720}});
    QPainterPath slope;
    slope.moveTo(0,425);
    slope.cubicTo(181,413,407,564,757,535);
    slope.cubicTo(957,517,1033,446,1280,396);
    slope.lineTo(1280,720);
    slope.lineTo(0,720);
    p.fillPath(slope,QColor("#286773"));
    QRandomGenerator rng(451);
    for (int i=0; i<270; ++i) {
        const double x = rng.bounded(1280);
        double y = 540 - std::pow(std::abs((x-717)/700),1.7)*110;
        spruce(p,x,y+17,rng.bounded(15,41),QColor("#286773"));
    }
    // Lanterns climbing both banks. The foreground follows the river bend.
    for (int side : {-1,1}) {
        p.save();
        if (side>0) {
            p.translate(1280,-7);
            p.scale(-1,1);
        }
        QPainterPath bank;
        bank.moveTo(0,455);
        bank.cubicTo(167,452,284,590,536,591);
        bank.lineTo(796,640);
        bank.quadTo(462,655,250,720);
        bank.lineTo(0,720);
        p.fillPath(bank,QColor("#1c4c61"));
        for (int x=0; x<478; x+=rng.bounded(8,22)) {
            const double y = 458 + x*.29;
            spruce(p,x,y+18,rng.bounded(23,65),QColor("#1c4c61"));
        }
        for (int x=100; x<453; x+=rng.bounded(29,46)) {
            const double y = 486+x*.27+rng.bounded(17);
            cottage(p,{double(x),y},rng.bounded(52,104)/100.);
        }
        if (side>0) cottage(p,{290,565},1.21,true);
        for (int i=0; i<110; ++i) {
            const double x = rng.bounded(60,455), y = 510 + x*.24 + rng.bounded(38);
            p.setBrush(QColor(255,195,93,rng.bounded(64,231)));
            p.drawEllipse(QPointF(x,y),1.6,1.1);
        }
        p.restore();
    }
    QPainterPath water;
    water.moveTo(700,535);
    water.cubicTo(918,553,270,555,576,601);
    water.cubicTo(874,647,422,641,194,720);
    water.lineTo(903,720);
    water.cubicTo(1140,578,427,591,637,567);
    water.cubicTo(722,555,882,552,700,535);
    QLinearGradient river(0,536,0,720);
    river.setColorAt(0,QColor("#ffdd96"));
    river.setColorAt(.28,QColor("#81c6a7"));
    river.setColorAt(.85,QColor("#25637a"));
    river.setColorAt(1,QColor("#183a5c"));
    p.fillPath(water,river);
    p.save();
    p.setClipPath(water);
    for (int i=0; i<270; ++i)
        p.fillRect(rng.bounded(340,862),rng.bounded(536,720),rng.bounded(6,92),rng.bounded(1,4),
                   QColor(255,220,145,rng.bounded(45,175)));
    p.restore();

    // Silhouettes at the foot of the valley.
    for (int i=0; i<2; ++i) {
        const QColor c(i?"#0b1e34":"#10334a");
        for (int side : {-1,1}) {
            p.save();
            if (side>0) {
                p.translate(1280,0);
                p.scale(-1,1);
            }
            const double rise = (side>0?35:0) + i*83;
            QPainterPath hill;
            hill.moveTo(0,511+rise);
            hill.quadTo(120,562+rise,260,625+rise);
            hill.lineTo(527,720+rise);
            hill.lineTo(0,720+rise);
            p.fillPath(hill,c);
            for (int x=0; x<485; x+=rng.bounded(9,28)) {
                const double y = 537 + rise + x*.4;
                spruce(p,x,y,(.27-x/2400.)*rng.bounded(210,575),c);
            }
            if (i) {
                spruce(p,40,686,side>0?342:281,c);
                spruce(p,119,705,side>0?203:247,c);
                spruce(p,181,740,185,c);
            }
            p.restore();
        }
    }
}

void basket(QPainter &p) {
    p.translate(hub);
    p.translate(0,133);
    // The bunting follows the basket's pivot at the mouth of the balloon.
    QPainterPath cord;
    cord.moveTo(-24,64);
    cord.cubicTo(-104,103,-147,3,-221,42);
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(ink,2));
    p.drawPath(cord);
    p.setPen(Qt::NoPen);
    for (int i=0; i<8; ++i) {
        const double t=.08+.118*i;
        const auto a = cord.pointAtPercent(t), b = cord.pointAtPercent(t+.09);
        p.setBrush(i%3==0?gold:i%3==1?QColor("#fa5a47"):ivory);
        p.drawPolygon(QPolygonF{a,b,(a+b)*.5+QPointF(-7,23-1.25*i)});
    }
    p.setPen(QPen(ink,3));
    for (int side : {-1,1}) {
        p.drawLine(QPointF(25*side,0),QPointF(27*side,69));
        p.drawLine(QPointF(12*side,0),QPointF(22*side,69));
    }
    p.setPen(Qt::NoPen);
    halo(p,{0,14},54,QColor(255,148,25,199));
    p.setBrush(gold);
    p.drawPolygon(QPolygonF{{0,0},{8,17},{5,22},{-5,22},{-8,17}});
    p.fillRect(-9,22,18,5,ink);
    // A little midnight passenger peeking over the rim.
    p.setBrush(QColor("#1a2537"));
    p.drawEllipse(QPointF(2,58),15,14);
    p.drawPolygon(QPolygonF{{-13,57},{-12,38},{-1,47},{10,46},{17,37},{17,57}});
    p.setBrush(ivory);
    for (int x : {3,12}) p.drawEllipse(QPointF(x,54),1.8,2.5);
    p.setBrush(ink);
    p.drawPolygon(QPolygonF{{-32,66},{32,66},{25,102},{-25,102}});
    p.setBrush(QColor("#ab4930"));
    p.drawPolygon(QPolygonF{{-28,69},{28,69},{22,99},{-22,99}});
    for (int i=0; i<4; ++i)
        for (int j=-2; j<=2; ++j)
            p.fillRect(j*9-4,74+i*6,8,5,(i+j)%2?QColor("#d76a31"):QColor("#f89c42"));
    p.setBrush(ink);
    p.drawRoundedRect(QRectF(-36,62,72,12),5,5);
    p.setBrush(gold);
    p.drawRoundedRect(QRectF(-33,64,66,5),2,2);
    for (int x : {-24,24}) {
        p.setBrush(ink);
        p.drawEllipse(QPointF(x,85),8,13);
        p.setBrush(QColor("#ffcc79"));
        p.drawEllipse(QPointF(x,85),6,10);
    }
}

void silk(QPainter &p) {
    p.translate(hub);
    auto panel = [](double x) {
        QPainterPath shape;
        shape.moveTo(0,-158);
        shape.cubicTo(82*x,-158,141*x,-101,141*x,-26);
        shape.cubicTo(141*x,52,54*x,91,29*x,137);
        shape.lineTo(-29*x,137);
        shape.cubicTo(-54*x,91,-141*x,52,-141*x,-26);
        shape.cubicTo(-141*x,-101,-82*x,-158,0,-158);
        return shape;
    };
    const auto balloon = panel(1);
    QRadialGradient red(QPointF(63,-64),222);
    red.setColorAt(0,QColor("#ff9754"));
    red.setColorAt(.54,QColor("#fa553d"));
    red.setColorAt(1,QColor("#9f2348"));
    QLinearGradient ribbon(0,-150,0,123);
    ribbon.setColorAt(0,ivory);
    ribbon.setColorAt(.48,QColor("#ffcd53"));
    ribbon.setColorAt(1,QColor("#e76d26"));
    p.fillPath(balloon,red);
    for (double width : {.92,.53}) {
        p.fillPath(panel(width),ribbon);
        p.fillPath(panel(width-.21),red);
    }
    p.save();
    p.setClipPath(balloon);
    QLinearGradient shade(-142,0,142,0);
    shade.setColorAt(0,QColor(79,13,71,157));
    shade.setColorAt(.55,QColor(173,33,36,0));
    shade.setColorAt(.88,QColor(255,248,173,72));
    shade.setColorAt(1,QColor(255,228,131,193));
    p.fillPath(balloon,shade);
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(QColor(131,31,52,111),1.6));
    for (double width : {.92,.71,.53,.32}) p.drawPath(panel(width));
    QPainterPath trim;
    trim.moveTo(-134,18);
    trim.quadTo(0,105,134,18);
    p.setPen(QPen(QColor("#962245"),20));
    p.drawPath(trim);
    p.setPen(QPen(gold,13));
    p.drawPath(trim);
    p.setPen(QPen(ivory,3));
    p.drawPath(trim);
    for (int i=0; i<4; ++i) {
        auto left = trim.pointAtPercent(i*.25), right = trim.pointAtPercent((i+1)*.25);
        QPainterPath swag(left);
        swag.quadTo((left+right)*.5+QPointF(0,36),right);
        p.setPen(QPen(QColor("#ffc064"),2.5));
        p.drawPath(swag);
    }
    p.setPen(Qt::NoPen);
    for (double t : {.25,.5,.75}) {
        const auto at = trim.pointAtPercent(t);
        p.setBrush(QColor("#9a3541"));
        p.drawEllipse(at,9,9);
        p.setBrush(ivory);
        p.drawEllipse(at,6,6);
        spark(p,at+QPointF(0,20),12,gold);
    }
    p.restore();
    // An enamel compass set into the fabric.
    p.setPen(QPen(QColor("#ffce68"),3));
    p.setBrush(QColor("#bb343d"));
    p.drawEllipse(QPointF(0,-22),39,39);
    p.setPen(QPen(ivory,2));
    p.setBrush(QColor("#123f54"));
    p.drawEllipse(QPointF(0,-22),33,33);
    p.setPen(Qt::NoPen);
    p.save();
    p.translate(0,-22);
    for (int i=0; i<8; ++i) {
        const double r = i%2?19:29;
        p.setBrush(ivory);
        p.drawPolygon(QPolygonF{{0,-r},{6,-5},{0,2}});
        p.setBrush(gold);
        p.drawPolygon(QPolygonF{{0,-r},{-6,-5},{0,2}});
        p.rotate(45);
    }
    p.setBrush(QColor("#ef4c3d"));
    p.drawEllipse(QPointF(),4,4);
    p.restore();
    p.setBrush(ink);
    p.drawRoundedRect(QRectF(-34,125,68,17),6,6);
    p.fillRect(-29,129,58,5,gold);
}

Document shot() {
    auto doc = Document::create(false,page,12,"Night drift");
    doc.sceneName = "River of stars";
    doc.layers.clear();
    auto row = [&](QString name, void (*paint)(QPainter &), int depth=0) -> Motion & {
        Layer layer{doc.nextId++,name,true,false,{}};
        layer.stack.depth = depth;
        auto drawing = doc.blankDrawing(0,Frames);
        auto &art = drawing.artwork.first();
        art.name = name;
        QImage image(page,QImage::Format_ARGB32_Premultiplied);
        image.fill(Qt::transparent);
        QPainter p(&image);
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(Qt::NoPen);
        paint(p);
        p.end();
        art.pixels.importImage(image);
        art.pixels.tiles.removeIf([](auto it) {
            const auto &tile = it.value();
            const auto *pixels = reinterpret_cast<const QRgb *>(tile.constBits());
            return std::none_of(pixels,pixels+tile.width()*tile.height(),[](QRgb c){return qAlpha(c);});
        });
        layer.drawings.append(std::move(drawing));
        return doc.layers.emplaceBack(std::move(layer)).motion;
    };

    Layer balloon{doc.nextId++,"Balloon",true,false,{}};
    balloon.stack.group = true;
    balloon.stack.blend = Blend::PassThrough;
    auto &flight = balloon.motion.tracks;
    flight[PivotY].base = hub.y() - page.height()*.5;
    flight[PositionX].keys = {{0,{-263}},{35,{155}}};
    flight[PositionY].keys = {{0,{-21,Ease::Sine}},{15,{-70,Ease::Sine}},
                              {24,{-27,Ease::Sine}},{35,{-78}}};
    flight[Rotation].keys = {{0,{-5,Ease::Sine}},{12,{4,Ease::Sine}},
                             {24,{-4,Ease::Sine}},{35,{3}}};
    flight[ScaleX].keys = {{0,{95,Ease::Sine}},{18,{106,Ease::Sine}},{35,{90}}};
    flight[ScaleY] = flight[ScaleX];
    doc.layers.append(std::move(balloon));
    row("Silk",silk,1);
    auto &swing = row("Basket",basket,1).tracks;
    swing[PivotY].base = hub.y()+133-page.height()*.5;
    swing[Rotation].keys = {{0,{12,Ease::Sine}},{8,{-5,Ease::Sine}},{17,{8,Ease::Sine}},
                            {26,{-4,Ease::Sine}},{35,{10}}};
    row("Valley",valley);
    row("Clouds",clouds).tracks[PositionX].keys = {{0,{15}},{35,{-88}}};
    row("Twinkle",starlight).tracks[Opacity].keys = {
        {0,{100,Ease::Sine}},{8,{25,Ease::Sine}},{16,{93,Ease::Sine}},
        {25,{21,Ease::Sine}},{34,{100}}};
    row("Moonrise",sky);
    require(doc.valid(),"Invalid scene");
    return doc;
}
} // namespace

int main(int argc, char **argv) {
    QCoreApplication app(argc,argv);
    try {
        require(argc==2,"Pass an output folder");
        QDir out(app.arguments()[1]);
        const auto path = out.filePath("Night drift.celproj");
        const auto movie = out.filePath("Night drift.mp4");
        require(!QFileInfo::exists(path) && !QFileInfo::exists(movie),"Choose a fresh output folder");
        Project project{shot(),{},0};
        QString error;
        require(save(path,project,error),error);
        auto reopened = load(path,error);
        require(reopened && !reopened->legacy && !reopened->recovered,error);
        QSet<QByteArray> frames;
        for (int i=0; i<Frames; ++i) {
            const auto frame = reopened->doc.image(i);
            require(!frame.isNull() && frame==project.doc.image(i),QString("Mismatch at %1").arg(i+1));
            QByteArrayView pixels(reinterpret_cast<const char *>(frame.constBits()),frame.sizeInBytes());
            frames.insert(QCryptographicHash::hash(pixels,QCryptographicHash::Sha256));
        }
        require(frames.size()==Frames,"Expected 36 distinct frames");
        const auto video = writeMovie(reopened->doc,{movie,false,1,Frames,page,36,false});
        require(video.status==SequenceStatus::Completed,video.message);
        std::cout << "36 distinct frames matched after reopening. Exported 108 silent frames at 36 fps.\n";
        return 0;
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
