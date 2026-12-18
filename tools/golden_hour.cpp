// End-to-end example. Generate a fresh editable project with the same pixel,
// mask and timing operations used by the editor, then export its saved revision.
#include "layer_ops.h"
#include "movie.h"
#include "retime.h"
#include "transform.h"
#include <QCoreApplication>
#include <QDir>
#include <QRandomGenerator>
#include <QSet>
#include <cmath>
#include <iostream>
#include <stdexcept>

using namespace cel;
namespace {
using Paint = std::function<void(QPainter &)>;
const QSize size(Width,Height);
const QPointF center(960,540);
constexpr double tau = 6.283185307179586;
void require(bool ok, const QString &message) {
    if (!ok) throw std::runtime_error(message.toStdString());
}

Artwork piece(QString name, const Paint &paint) {
    Artwork result;
    result.name = name;
    QImage image(size,QImage::Format_ARGB32_Premultiplied);
    image.fill(0);
    QPainter p(&image);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(Qt::NoPen);
    paint(p);
    p.end();
    result.pixels.importImage(image);
    auto &tiles = result.pixels.tiles;
    for (auto it = tiles.begin(); it != tiles.end();) {
        const auto &tile = it.value();
        const auto *pixels = reinterpret_cast<const QRgb *>(tile.constBits());
        if (std::none_of(pixels, pixels + tile.width()*tile.height(), [](QRgb c){ return qAlpha(c); }))
            it = tiles.erase(it);
        else ++it;
    }
    return result;
}
void star(QPainter &p, QPointF pos, double r, QColor c) {
    p.save();
    p.translate(pos);
    p.setBrush(c);
    p.setPen(Qt::NoPen);
    QPainterPath shape;
    shape.moveTo(0,-r);
    for (int i = 0; i < 4; ++i) {
        QTransform t;
        t.rotate(90*i);
        shape.quadTo(t.map(QPointF(.09*r,-.09*r)), t.map(QPointF(r,0)));
    }
    p.scale(.71,1);
    p.drawPath(shape);
    p.restore();
}

void night(QPainter &p) {
    QRadialGradient g(center,960);
    g.setColorAt(0,QColor("#584577"));
    g.setColorAt(.7,QColor("#221f43"));
    g.setColorAt(1,QColor("#141633"));
    p.fillRect(Bounds,g);
    QRandomGenerator random(128);
    for (int i=0; i<320; ++i) {
        const QPointF pos(random.bounded(Width),random.bounded(Height));
        const double r = .7+random.generateDouble()*1.7;
        p.setBrush(QColor(255,221,175,random.bounded(70,220)));
        p.drawEllipse(pos,r,r);
    }
    p.setBrush(Qt::NoBrush);
    for (double r : {462.,474.,510.,765.}) {
        p.setPen(QPen(QColor(247,192,126,r<=474 ? 210 : 56),r==462 ? 4 : 1.5));
        p.drawEllipse(center,r,r);
    }
    for (int side : {-1,1}) {
        auto offset = [=](int x,int y) { return center+QPointF(side*x,y); };
        p.setPen(QPen(QColor("#c38d6d"),2));
        p.drawLine(offset(475,0),offset(610,0));
        p.drawLine(offset(710,0),offset(815,0));
        p.drawEllipse(offset(660,0),39,39);
        star(p,offset(660,0),54,QColor("#ffdb95"));
        star(p,offset(829,0),11,QColor("#ffc592"));
        star(p,offset(592,side*312),17,QColor("#ffe9ae"));
        star(p,offset(795,-side*223),20,QColor("#ef9d80"));
        star(p,offset(540,-side*153),9,QColor("#ffeaac"));
    }
}
void sky(QPainter &p) {
    QLinearGradient g(0,80,0,690);
    g.setColorAt(0,QColor("#61487c")); g.setColorAt(.35,QColor("#d75a76"));
    g.setColorAt(.68,QColor("#ff9565")); g.setColorAt(1,QColor("#ffde87"));
    p.fillRect(Bounds,g);
    p.setBrush(QColor("#fff0af"));
    p.drawEllipse(QPointF(1024,506),159,159);
    for (int i=0;i<3;++i) {
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(QColor(255,228,161,131-i*34),2));
        p.drawEllipse(QPointF(1024,506),177+25*i,177+25*i);
    }
    QRandomGenerator random(9073);
    p.setPen(Qt::NoPen);
    for (int i=0;i<50;++i) {
        const auto pt = QPointF(random.bounded(510,1420),random.bounded(90,350));
        star(p,pt,random.bounded(3,10),QColor("#ffe9ab"));
    }
    p.setBrush(QColor("#ffb27a"));
    for (auto r : {QRectF(528,358,306,10),QRectF(589,381,171,6),QRectF(1134,414,323,9),
                   QRectF(1225,395,162,5),QRectF(836,474,131,5),QRectF(590,457,287,6)})
        p.drawRoundedRect(r,6,6);
}
void pine(QPainter &p, int x, int base, int h, QColor c) {
    p.setBrush(c);
    p.drawRect(QRectF(x-h*.022,base-h*.8,h*.044,h*.8));
    for (int j=0;j<7;++j) {
        double y = base-h*(1-j*.095), w = h*(.064+.021*j);
        p.drawPolygon(QPolygonF{{double(x),y},{x-w,y+.31*h},{double(x),y+.27*h},{x+w,y+.31*h}});
    }
}
void mountains(QPainter &p) {
    p.setBrush(QColor("#c95862"));
    p.drawPolygon(QPolygonF{{420,451},{615,392},{802,573},{868,525},{995,612},{1111,553},
        {1170,577},{1280,461},{1510,510},{1510,890},{420,890}});
    p.setBrush(QColor("#883f64"));
    p.drawPolygon(QPolygonF{{416,366},{570,420},{788,596},{829,581},{960,681},{1132,616},
        {1261,510},{1335,540},{1495,380},{1495,805},{416,805}});
    p.setBrush(QColor("#54315d"));
    p.drawPolygon(QPolygonF{{460,497},{610,553},{650,545},{766,619},{966,698},{1230,626},
        {1394,552},{1499,390},{1499,827},{460,827}});
    QLinearGradient lake(0,685,0,1000);
    lake.setColorAt(0,QColor("#ffb675")); lake.setColorAt(.36,QColor("#d66270"));
    lake.setColorAt(1,QColor("#593e77"));
    p.fillRect(QRect(455,685,1000,370),lake);
    QRandomGenerator rng(22);
    for (int j=0;j<125;++j) {
        const int y = rng.bounded(686,998), x = rng.bounded(674,1270);
        p.fillRect(x,y,rng.bounded(8,58),rng.bounded(1,5),QColor(255,218,132,88));
    }
    for (int side : {-1,1}) {
        p.save();
        p.translate(960,0);
        p.scale(side,1);
        p.setBrush(QColor("#342855"));
        p.drawPolygon(QPolygonF{{420,568},{94,704},{140,703},{-5,718},{65,727},{600,752},{600,400}});
        for (int i=120;i<500;i+=9)
            pine(p,i,int(778-i*.45),rng.bounded(32,108),QColor("#342855"));
        p.setBrush(QColor("#171932"));
        p.drawPolygon(QPolygonF{{530,595},{163,777},{49,803},{222,842},{98,880},{-10,988},{540,1090}});
        for (int i=175;i<510;i+=28)
            pine(p,i,int(870-i*.45),rng.bounded(90,250),QColor("#171932"));
        p.restore();
    }
}

void plane(QPainter &p) {
    p.setPen(QPen(QColor("#482842"),6,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));
    p.translate(center);
    p.setBrush(QColor("#fd9776"));
    p.drawPolygon(QPolygonF{{-62,-24},{-37,69},{139,-40}});
    p.setBrush(QColor("#fff9db"));
    p.drawPolygon(QPolygonF{{-118,-65},{139,-40},{-62,-8}});
    p.setBrush(QColor("#ffd599"));
    p.drawPolygon(QPolygonF{{-37,69},{-22,25},{139,-40}});
    p.setBrush(QColor("#fffbed"));
    p.drawPolygon(QPolygonF{{-108,23},{139,-40},{-3,48}});
}

QPointF flight(double t) {
    return {418 + 1120*t, 504 - 166*t - 147*std::sin(t*tau)};
}
Document shot() {
    Session s;
    auto &doc = s.project.doc;
    doc = Document::create(false,size,12,"Golden hour");
    doc.layers.clear();
    doc.sceneName = "Over the lake";
    auto track = [&](QString name, int depth) -> Layer & {
        Layer layer{doc.nextId++,name,true,false,{}};
        layer.stack.depth = depth;
        return doc.layers.emplaceBack(std::move(layer));
    };
    auto expose = [&](Layer &row, Artwork art, int first=0, int end=Frames) {
        art.stack.depth = 0;
        Drawing pose = doc.blankDrawing(first,end);
        pose.artwork = {std::move(art)};
        row.drawings.append(pose);
        return pose.id;
    };

    // Both moving rows use the same group mask. A separate clipped landscape
    // shares that aperture. The background and the brass rim stay outside it.
    auto &air = track("Flight",0);
    air.stack.group = air.stack.clipped = true;
    air.stack.blend = Blend::PassThrough;
    const auto master = piece("Folded paper",plane);
    auto &paper = track("Plane",1);
    QSet<int> animated;
    for (int i=0;i<18;++i) animated.insert(expose(paper,master,i,i+1));
    auto &wind = track("Slipstream",1);
    for (int i=0;i<18;++i) {
        double t = (i+.5)/18;
        auto trail = piece("Stardust",[&](QPainter &p) {
            for (int n=1;n<=26;++n) {
                double u=t-.014*n;
                if (u<0) break;
                p.setPen(QPen(QColor(255,247,198,255-9*n),6-.175*n,Qt::SolidLine,Qt::RoundCap));
                p.drawLine(flight(u),flight(u-.007));
                if (n%6==0) star(p,flight(u)+QPointF(-9,24*std::sin(n+i)),17-.43*n,QColor("#fff3bb"));
            }
        });
        animated.insert(expose(wind,trail,i,i+1));
    }
    auto &land = track("Alpine dusk",0);
    land.stack.clipped = true;
    expose(land,piece("Peaks and water",mountains));
    auto &art = land.drawings.first().artwork;
    auto lights = piece("Sun path",[](QPainter &p) {
        QRandomGenerator rng(19);
        for (int i=0;i<52;++i) {
            int y=690+i*5;
            p.setBrush(QColor(255,230,143,210-3*i));
            p.drawRoundedRect(QRectF(920+i+rng.bounded(72),y,165-2*i,3),1.5,1.5);
        }
    });
    lights.stack.blend = Blend::Screen;
    art.prepend(lights);
    PixelSelection lake;
    QPainterPath water;
    water.addPolygon(QPolygonF{{885,686},{1034,686},{974,716},{1053,735},{1105,772},
        {998,806},{1134,843},{1020,882},{960,946},{900,882},{833,850},{938,805},
        {819,774},{875,735},{945,716}});
    water.closeSubpath();
    lake.apply(size,water,SelectionOptions::Operation::Replace,4);
    require(layerops::addMask(art,0,lake.mask,size),"Missing reflection mask");
    art[1].name = "Lake light";
    art.append(piece("Last light",sky));
    layerops::Batch reflect(art,{0,1},0,false,false);
    require(reflect.can(layerops::Edit::Group),"Reflection group blocked");
    reflect.restructure(layerops::Edit::Group,art,doc,{});
    art[0].name = "Reflections";

    auto &matte = track("Window",0);
    matte.stack.mask = Mask::Hide;
    expose(matte,piece("Aperture",[](QPainter &p) {
        p.setBrush(Qt::white);
        p.drawEllipse(center,448,448);
    }));
    auto &border = track("Night sky",0);
    expose(border,piece("Brass and stars",night));
    border.locked = true;
    require(doc.valid(),"Invalid layer structure");

    // Use the transform and timeline tools on the actual project. Preserve
    // each original selection until the transform has committed.
    PixelSelection region;
    QPainterPath rect;
    rect.addRect(QRectF(810,450,300,175));
    region.apply(size,rect,SelectionOptions::Operation::Replace,0);
    for (int i=0;i<18;++i) {
        s.select({1,i,0});
        auto selection = region;
        double t = (i+.5)/18;
        auto tangent = flight(t+.003)-flight(t-.003);
        double angle = 11 + std::atan2(tangent.y(),tangent.x())*360/tau;
        double scale = .55 + .57*std::sin(t*3.14159265359);
        PixelPose pose{center,flight(t)-center,angle,scale,scale};
        require(transformPixels(s,selection,pose.matrix()),"Pixel transform failed");
    }
    auto edit = retime(doc,animated,{TimingEdit::RightEdge,18});
    require(edit.next && s.commit(std::move(*edit.next),{1,0,0}),"Could not retime both rows");
    require(s.history(true) && !doc.layers[1].at(18) && s.history(false) &&
            doc.layers[1].at(35) && doc.layers[2].at(35),"Retime undo failed");
    return doc;
}
} // namespace

int main(int argc, char **argv) {
    QCoreApplication app(argc,argv);
    try {
        require(argc==2,"Pass a fresh output folder");
        QDir out(app.arguments()[1]);
        const auto path = out.filePath("Golden hour.celproj");
        const auto movie = out.filePath("Golden hour.mp4");
        require(!QFileInfo::exists(path) && !QFileInfo::exists(movie),"Choose a fresh output folder");
        Project project{shot(),{},0};
        QString error;
        const bool saved = save(path,project,error);
        require(saved,error);
        auto result = load(path,error);
        require(result && !result->legacy && !result->recovered,error);
        for (int i=0;i<Frames;++i) {
            auto frame = result->doc.image(i);
            require(frame==project.doc.image(i),QString("Mismatch at %1").arg(i+1));
            require(frame.pixelColor(0,0).alpha()==255,"Missing backdrop");
        }
        const auto video = writeMovie(result->doc,{movie,false,1,Frames,size,24,false});
        require(video.status==SequenceStatus::Completed,video.message);
        std::cout << "36/36 saved frames matched. Exported 72 silent frames at 24 fps.\n";
        return 0;
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
