#include "canvas.h"
#include "brush_tip.h"
#include "paint.h"
#include <QtWidgets>
#include <stdexcept>

using namespace cel;

namespace {
void check(bool ok,const char *why) {
    if (!ok) throw std::runtime_error(why);
}
const QSize page(576,272);
QImage flatten(const Surface &source) {
    QImage image(source.size,QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    QPainter painter(&image);
    source.composite(painter);
    painter.end();
    return image;
}
QImage rendered(const Stroke &stroke,int edge=TileEdge) {
    Surface source;
    source.edge=edge;
    source.size=page;
    source.replay(stroke);
    return flatten(source);
}
Stroke line(int preset=2) {
    Stroke s;
    s.brush=defaultBrush(preset);
    s.points={{0,{28.,132.},1,0,0,{}},{100,{540.,132.},1,0,0,{}}};
    s.width=32;
    s.color=QColor("#f48671");
    s.secondary=QColor("#ffdc98");
    return s;
}
QJsonObject exchange(const QJsonObject &object) {
    return QJsonDocument::fromJson(QJsonDocument(object).toJson(QJsonDocument::Compact)).object();
}

void portable() {
    check(!defaultBrush(0).active() && brushNames().size()==14,"brush defaults");
    for (int i=0;i<brushNames().size();++i) {
        auto s=line(i);
        s.variant=0xfedcba98u;
        const auto o=exchange(s.toJson());
        const auto parsed=Stroke::parse(o);
        check(o["version"].toInt()==(i==0 ? 1 : 2) && parsed && s.brush==parsed->brush,"preset trace round trip");
        check(rendered(s)==rendered(*parsed),"preset replay pixels");
        if (i) check(parsed->variant==s.variant && parsed->secondary==s.secondary,"variant or color lost");
    }
    QTemporaryDir temp;
    const QString file=temp.filePath("shape.png");
    QImage map(7,3,QImage::Format_ARGB32);
    map.fill(Qt::white);
    map.setPixelColor(0,0,Qt::transparent);
    map.setPixelColor(1,0,QColor(255,255,255,127));
    map.setPixelColor(2,0,Qt::black);
    QString error;
    check(map.save(file),"write odd width texture");
    auto s=line();
    auto &b=s.brush;
    b.tip=loadTexture(file,error);
    check(b.tip.size()==map.size() && b.tip.format()==QImage::Format_Grayscale8 &&
          b.tip.constScanLine(0)[0]==0 && b.tip.constScanLine(0)[1]==127 &&
          b.tip.constScanLine(0)[2]==0 && b.tip.constScanLine(0)[3]==255,"alpha and luma");
    check(map.scaled(1024,200).save(file),"write large grain");
    b.grain=loadTexture(file,error);
    check(b.grain.size()==QSize(512,100) && QFile::remove(file),"bounded grain");
    check(loadTexture(file,error).isNull() && !error.isEmpty(),"missing source accepted");
    b.flipTipX=b.invertTip=b.flipGrainY=b.follow=true;
    b.mode=GrainMode::Stroke;
    b.movement=52;
    const auto o=exchange(s.toJson());
    const auto parsed=Stroke::parse(o);
    check(parsed && parsed->brush==b && rendered(s)==rendered(*parsed),"embedded textures");
    auto bad=o;
    auto brush=bad["brush"].toObject();
    auto tip=brush["tip"].toObject();
    tip["sha256"]="broken";
    brush["tip"]=tip;
    bad["brush"]=brush;
    check(!Stroke::parse(bad),"tampered texture accepted");
    for (const auto &key:{"spacing","depth","hue","seed","mode","movement","scale"}) {
        brush=o["brush"].toObject();
        brush[key]=-1;
        check(!decodeBrush(brush),"invalid preset accepted");
    }
    bad=o;
    bad["variant"]=qint64(UINT32_MAX)+1;
    check(!Stroke::parse(bad),"variant overflow");
    bad=o;
    bad["version"]=1;
    check(!Stroke::parse(bad),"v2 trace misread as v1");
}

void paddedTextures() {
    // Imported textures may have more padding than Qt's own allocations.
    QByteArray storage(5*16,'\0');
    QImage padded(reinterpret_cast<uchar *>(storage.data()),7,5,16,QImage::Format_Grayscale8);
    for (int y=0;y<padded.height();++y)
        for (int x=0;x<padded.width();++x)
            padded.scanLine(y)[x]=uchar(40+20*x+15*y);
    const auto packed=padded.copy();
    check(packed.bytesPerLine()!=padded.bytesPerLine(),"texture stride fixture");
    for (int id:{2,7,9}) {
        auto s=line(id);
        auto texture=[&](const QImage &image) {
            s.brush.tip=s.brush.grain=image;
            if (s.brush.dual.enabled) {
                auto &second=s.brush.dual.secondary;
                second.tip=second.grain=image;
            }
            return rendered(s);
        };
        const auto reference=texture(packed);
        check(texture(padded)==reference,"texture sampling depends on scanline padding");
    }
}

void largeBrushStrokes() {
    for (bool textured:{false,true}) {
        auto s=line(0);
        s.brush.maxSize=MaxBrushSize;
        if (textured) s.brush.tip=rectangleTip();
        for (const int width:{512,5000,MaxBrushSize}) {
            s.width=width;
            // Place the right edge at x=544 even for a tip larger than the
            // canvas. A silently clamped stamp would miss the test pixels.
            s.points={{0,{544.-width/2.,136.},1,0,0,{}}};
            const auto trace=exchange(s.toJson());
            const auto restored=Stroke::parse(trace);
            check(restored && restored->width==width,"large brush trace width");
            if (textured) check(restored->brush==s.brush,"large tip settings lost in replay");
            const auto pixels=rendered(*restored);
            check(pixels.pixelColor(530,136)==s.color && !pixels.pixel(550,136),"large stamp edge");
            if (width==512) check(bool(pixels.pixel(530,14))==textured,"rectangle lost its corners");
            check(rendered(s)==pixels,"replaying the large stroke changed its pixels");
            const auto other=rendered(s,37);
            if (textured) check(other==pixels,"large stamp depends on tile size");
            else if (other!=pixels) {
                // Qt clips a very large antialiased ellipse separately for
                // each tile. Rounding can differ only at its subpixel edge.
                for (int y=0;y<pixels.height();++y) for (int x=0;x<pixels.width();++x) {
                    const auto a=pixels.pixel(x,y),b=other.pixel(x,y);
                    if (a==b) continue;
                    const auto radius=QLineF(s.points.first().position,QPointF(x+.5,y+.5)).length();
                    check(std::abs(radius-width*.5)<1. && qAbs(qAlpha(a)-qAlpha(b))<=2 &&
                          qAbs(qRed(a)-qRed(b))<=2 && qAbs(qGreen(a)-qGreen(b))<=2 &&
                          qAbs(qBlue(a)-qBlue(b))<=2,"solid brush tile seam");
                }
            }
        }
        for (double invalid:{0.,-1.,MaxBrushSize+1.}) {
            s.width=invalid;
            check(!Stroke::parse(exchange(s.toJson())),"invalid trace width accepted");
            Surface blank{TileEdge,{},page};
            blank.replay(s);
            check(blank.tiles.isEmpty(),"invalid brush allocated surface tiles");
        }
    }
}

void distribution() {
    for (int i=1;i<brushNames().size();++i) {
        auto s=line(i);
        const auto pixels=rendered(s);
        const auto empty=flatten(Surface{TileEdge,{},page});
        check(i==8 ? pixels==empty : pixels!=empty,"unexpected mark on blank paper");
        check(pixels==rendered(s,37),"tile seams");
        s.points.clear();
        for (int x=28;x<=540;x+=2) s.points.append({quint64(x),{double(x),132.},1,0,0,{}});
        s.points.append(s.points.last());
        check(pixels==rendered(s),"event rate changed a straight stroke");
    }
    auto s=line();
    const auto paper=rendered(s);
    s.brush.mode=GrainMode::Stroke;
    const auto moving=rendered(s);
    s.brush.movement=0;
    const auto pinned=rendered(s);
    s.brush.mode=GrainMode::Stamp;
    const auto local=rendered(s);
    check(paper!=moving && paper!=pinned && moving!=pinned && moving!=local && local!=paper,"grain anchors");
    s.brush.depth=0;
    const auto tip=rendered(s);
    s.brush.grain={};
    check(local!=tip && rendered(s)==tip,"grain bypass");
    s.brush.flipTipY=true;
    check(rendered(s)!=tip,"tip orientation");
    s.device="pen";
    s.points[0].pressure=.02;
    s.pressureExponent=1.8;
    const auto pressure=rendered(s);
    auto count=[&](int x) {
        int n=0;
        for (int y=0;y<page.height();++y) n+=qAlpha(pressure.pixel(x,y))!=0;
        return n;
    };
    check(count(525)>count(30)+10,"pen pressure");
}
void colorAndMasks() {
    auto s=line(0);
    s.brush.spacing=150;
    s.color=Qt::red;
    s.secondary=Qt::blue;
    const QPoint p(28,132),q(76,132);
    check(rendered(s).pixelColor(p)==s.color,"primary ink");
    s.brush.mix=100;
    check(rendered(s).pixelColor(p)==s.secondary,"secondary ink");
    s.brush.mix=50;
    check(rendered(s).pixelColor(p)==QColor(128,0,128),"ink blend");
    s.brush.hue=180;
    const auto one=rendered(s);
    check(one.pixel(p)==one.pixel(q),"stroke hue jitter changed per stamp");
    ++s.variant;
    check(one!=rendered(s),"identical colors on different strokes");
    s.brush.perDab=true;
    const auto many=rendered(s);
    check(many.pixel(p)!=many.pixel(q),"per stamp hue did not vary");
    ++s.brush.seed;
    check(many!=rendered(s),"seed ignored");
    s.brush.hue=0;
    s.brush.mix=100;
    s.points.resize(1);
    Surface surface{TileEdge,{},page};
    QImage mask(page,QImage::Format_Alpha8);
    mask.fill(0);
    mask.scanLine(p.y())[p.x()]=128;
    check(paintSegment(surface,s,mask,true).isEmpty() && surface.tiles.isEmpty(),"alpha lock painted clear space");
    check(!paintSegment(surface,s,mask,false).isEmpty(),"masked stroke");
    const auto image=flatten(surface);
    check(image.pixelColor(p)==QColor(0,0,255,128) && !image.pixel(p+QPoint(1,0)),"selection coverage");
    s.brush.mix=0;
    s.linearBlend=true;
    paintSegment(surface,s,{},true);
    check(flatten(surface).pixelColor(p)==QColor(255,0,0,128),"locked alpha changed");
    s.erase=true;
    paintSegment(surface,s,mask,true);
    check(qAlpha(flatten(surface).pixel(p))==64,"eraser selection");
}

Surface stripe(int edge=TileEdge) {
    Surface paint{edge,{},page};
    QImage image(page,QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    QPainter p(&image);
    p.fillRect(78,0,100,page.height(),QColor("#0847ef"));
    p.end();
    paint.importImage(image);
    return paint;
}

void wetAndDual() {
    for (int id:{7,8,9,10}) for (bool linear:{false,true}) {
        auto stroke=line(id);
        stroke.linearBlend=linear;
        stroke.color=QColor("#e43b24");
        auto src=stripe(),small=stripe(31);
        const auto before=flatten(src);
        src.replay(stroke);
        const auto result=flatten(src);
        check(result!=before,"no paint on stripe");
        if (id==8) {
            check(result.pixelColor(203,132).blue()>200 && result.pixelColor(203,132).alpha()>0,"lost pigment at boundary");
            check(result.pixelColor(203,132).alpha()>result.pixelColor(494,132).alpha(),"wet pigment did not fade");
            check(!result.pixel(46,132),"empty blender added selected color");
        }
        small.replay(*Stroke::parse(exchange(stroke.toJson())));
        check(flatten(small)==result,"stored stroke, tile layout or pickup order changed pixels");
        if (stroke.brush.wetActive()) {
            // x=178 is the edge of the paint stripe and a tile boundary.
            // Pickup must dilute identically with missing or clear neighbors.
            auto sparse=stripe(89);
            for (int key=0;key<sparse.tileCount();++key)
                if (sparse.tileRect(key).left()>=178) sparse.tiles.remove(key);
            sparse.replay(stroke);
            check(flatten(sparse)==result,"wet pickup changed across absent tiles");
        }
        stroke.points.clear();
        for (int x=28;x<=540;x+=4) stroke.points.append({quint64(x),{double(x),132.},1,0,0,{}});
        auto split=stripe();
        split.replay(stroke);
        check(flatten(split)==result,"point density altered cross-boundary stroke");
        auto locked=stripe();
        DabState live;
        for (int i=0;i<stroke.points.size();++i) paintDabs(locked,stroke,i,{},true,i ? (i-1)*4 : 0,{},&live);
        const auto clipped=flatten(locked);
        for (int x=0;x<page.width();++x)
            check(qAlpha(clipped.pixel(x,132))==qAlpha(before.pixel(x,132)),"alpha lock changed coverage");
    }
    auto wet=line(7);
    wet.color=Qt::red;
    auto wash=stripe(),dry=wash;
    wash.replay(wet);
    wet.brush.wet.wetness=0;
    dry.replay(wet);
    check(flatten(wash).pixelColor(205,132).blue()>flatten(dry).pixelColor(205,132).blue(),"wet and dry pickup identical");
    auto mixer=line(8);
    auto isolated=stripe();
    QImage mask(page,QImage::Format_Alpha8);
    mask.fill(255);
    for (int y=0;y<page.height();++y) std::fill_n(mask.scanLine(y),178,0);
    DabState state;
    for (int i=0;i<2;++i)
        check(paintDabs(isolated,mixer,i,mask,false,0,{},&state).isEmpty(),"sampled pigment outside selection");

    // A hollow ribbon crossing old paint must reveal the actual background
    // through its center, even when a new tip reverses earlier coverage.
    auto ribbon=line(10);
    auto stripes=stripe();
    const auto before=flatten(stripes);
    stripes.replay(ribbon);
    const auto band=flatten(stripes);
    check(band.pixel(128,132)==before.pixel(128,132) && band.pixel(128,145)!=before.pixel(128,145),"ribbon cut through old paint");
    check(!band.pixel(300,132) && band.pixel(300,145),"missing hollow ribbon");
    ribbon.erase=true;
    auto erase=stripe();
    erase.replay(ribbon);
    check(flatten(erase).pixel(128,132)==before.pixel(128,132) && !flatten(erase).pixel(128,145),"dual eraser");
    ribbon.erase=false;
    ribbon.brush.dual.mode=DualMode::Multiply;
    ribbon.brush.dual.size=100;
    ribbon.brush.dual.secondary.spacing=200;
    const auto dotted=rendered(ribbon);
    check(dotted.pixel(28,132) && !dotted.pixel(60,132) && dotted.pixel(92,132),"independent second spacing");
    ribbon.points.resize(1);
    ribbon.color=QColor(255,0,0,128);
    mask.fill(128);
    Surface soft{TileEdge,{},page};
    paintSegment(soft,ribbon,mask,false);
    check(qAlpha(flatten(soft).pixel(28,132))==64,"strength or feather applied twice");
    ribbon.brush.wet={99,0,0};
    check(!rendered(ribbon).pixel(28,132),"wet dual blender added ink to blank artwork");
    ribbon.brush.wetWithDual=false;
    check(rendered(ribbon).pixelColor(28,132)==ribbon.color,"legacy dry dual mask changed");
    ribbon.brush.tip=QImage(8,8,QImage::Format_Grayscale8);ribbon.brush.tip.fill(160);
    ribbon.brush.dual.secondary.tip=QImage(8,8,QImage::Format_Grayscale8);ribbon.brush.dual.secondary.tip.fill(96);
    ribbon.color=Qt::blue;
    const int values[]={60,96,160,196,255,64,64,137};
    for (int k=0;k<int(DualMode::Count);++k) {
        ribbon.brush.dual.mode=DualMode(k);
        check(qAlpha(rendered(ribbon).pixel(28,132))==values[k],"wrong mask blend calculation");
    }
}

void simultaneous() {
    for (int i=0;i<int(DualMode::Count);++i) for (const bool linear:{false,true}) {
        auto stroke=line(8);
        stroke.linearBlend=linear;
        stroke.color=Qt::red;
        auto &pair=stroke.brush.dual;
        pair.enabled=true;
        pair.size=72;
        pair.mode=DualMode(i);
        pair.secondary.spacing=27;
        const auto original=stripe();
        auto result=original;
        result.replay(stroke);
        const auto painted=flatten(result);
        check(painted!=flatten(original),"dual blender left pigment behind");
        check(!painted.pixel(46,132),"wet dual stroke leaked selected color");
        const auto saved=Stroke::parse(exchange(stroke.toJson()));
        check(saved && saved->brush==stroke.brush,"wet dual serialization");
        auto small=stripe(37);
        small.replay(*saved);
        check(flatten(small)==painted,"wet dual pickup depends on tile boundaries");
        stroke.points.clear();
        for (int x=28;x<=540;x+=4) stroke.points.append({quint64(x),{double(x),132.},1,0,0,{}});
        auto detailed=original;
        detailed.replay(stroke);
        check(flatten(detailed)==painted,"independent wet reservoirs changed with input density");
        auto blank=Surface{TileEdge,{},page};
        blank.replay(stroke);
        check(blank.tiles.isEmpty(),"secondary tip painted from an empty reservoir");
    }
    auto wet=line(7);
    wet.brush.dual.enabled=true;
    wet.brush.dual.size=155;
    wet.brush.dual.mode=DualMode::Screen;
    wet.brush.wet={100,0,0};
    auto image=stripe();
    image.replay(wet);
    const auto carried=flatten(image).pixelColor(198,151);
    check(carried.alpha()>0 && carried.blue()>200,"wet pigment was missing on secondary-only coverage");
    auto clipped=stripe();
    QImage mask(page,QImage::Format_Alpha8);
    mask.fill(255);
    for (int y=0;y<page.height();++y) std::fill_n(mask.scanLine(y),178,0);
    DabState state;
    for (int i=0;i<2;++i)
        check(paintDabs(clipped,wet,i,mask,false,0,{},&state).isEmpty(),"dual pigment sampled outside selection");
}

void live() {
    Session session;
    session.project.doc=Document::create(false,page);
    session.select({0,0});
    Canvas c(session);
    c.prepare=c.changed=c.monitor=[] {};
    c.resize(page.width()+48,page.height()+44);
    c.tool=Tool::Pen;
    c.color=QColor(170,80,40,194);
    c.secondary=QColor(100,160,215,128);
    c.strength=50;
    c.penSize=34;
    c.brush.tip=rectangleTip();
    auto footprint=[&] {
        c.updateCursor();
        const auto image=c.cursor().pixmap().toImage();
        QRect bounds;
        for (int y=0;y<image.height();++y)
            for (int x=0;x<image.width();++x)
                if (image.pixelColor(x,y).alpha()) bounds|=QRect(x,y,1,1);
        return bounds.size();
    };
    const auto flat=footprint();
    c.brush.angle=90;
    const auto upright=footprint();
    check(flat.height()>0 && flat.width()>flat.height() && upright==flat.transposed(),
          "rectangular brush cursor lost the tip angle");
    c.brush=defaultBrush(2);
    auto send=[&](QEvent::Type type,QPointF point) {
        const auto pos=c.sceneTransform().map(point);
        const auto button=type==QEvent::MouseMove ? Qt::NoButton : Qt::LeftButton;
        const auto buttons=type==QEvent::MouseButtonRelease ? Qt::NoButton : Qt::LeftButton;
        QMouseEvent event(type,pos,pos,pos,button,buttons,{},Qt::MouseEventNotSynthesized);
        QApplication::sendEvent(&c,&event);
    };
    auto draw=[&] {
        send(QEvent::MouseButtonPress,{45,45});
        send(QEvent::MouseMove,{132,95});
        send(QEvent::MouseButtonRelease,{226,152});
    };
    draw();
    const auto original=flatten(session.pixels());
    const auto trace=Stroke::parse(exchange(session.trace.toJson()));
    check(trace && trace->color.alpha()==97 && trace->secondary.alpha()==64,"ink opacity × strength");
    check(session.before.size()==1 && rendered(*trace)==original,"canvas differs from replay");
    check(session.history(true) && session.pixels().tiles.isEmpty(),"single-step undo");
    check(session.history(false) && original==flatten(session.pixels()),"redo changed texture");
    c.tool=Tool::Eraser;
    draw();
    check(flatten(session.pixels())!=original && session.trace.erase,"textured eraser");
    check(session.history(true) && session.history(true),"undo eraser and brush");
    c.tool=Tool::Pen;
    c.symmetry.enabled=true;
    c.brush.grain={};
    draw();
    const auto pair=flatten(session.pixels());
    check(pair.pixel(45,45) &&
          pair.pixel(45,45)==pair.pixel(530,45) && pair.pixel(132,95)==pair.pixel(443,95),"symmetry stamp reflection");
    check(session.history(true) && session.before.isEmpty(),"copies share one undo step");
    c.brush.tip.fill(0);
    draw();
    check(session.before.isEmpty() && session.pixels().tiles.isEmpty(),"empty brush dirtied project");
    c.symmetry.enabled=false;
    c.brush=defaultBrush(8);
    draw();
    check(session.before.isEmpty() && session.pixels().tiles.isEmpty(),"blank blender created undo");
    for (int id:{7,8,9,10}) {
        c.brush=defaultBrush(id);
        session.pixels()=stripe();
        auto reference=session.pixels();
        draw();
        reference.replay(*Stroke::parse(exchange(session.trace.toJson())));
        check(session.before.size()==1 && flatten(session.pixels())==flatten(reference),"live marks differ from replay over paint");
        check(session.history(true) && flatten(session.pixels())==flatten(stripe()),"wet/dual undo");
        check(session.history(false) && flatten(session.pixels())==flatten(reference),"wet/dual redo");
        check(session.history(true),"rollback failed");
    }
    c.tool=Tool::Smudge;
    c.brush=defaultBrush(0);
    c.brush.dual.enabled=true;
    c.brush.dual.mode=DualMode::Screen;
    c.brush.dual.size=128;
    c.brush.smudge={92,28,4,Blend::Difference};
    c.brush.spacing=22;
    const auto brush=c.brush;
    auto source=stripe();
    session.pixels()=source;
    draw();
    check(c.brush==brush && session.trace.brush==brush.smudger(),"smudge overwrote preset or lost properties");
    const auto smudged=flatten(session.pixels());
    auto replay=source;
    replay.replay(*Stroke::parse(exchange(session.trace.toJson())));
    check(smudged!=flatten(source) && smudged==flatten(replay),"smudge replay changed");
    check(session.history(true) && flatten(session.pixels())==flatten(source),"smudge undo");
    c.brush.smudge.blend=Blend::Normal;
    draw();
    check(flatten(session.pixels())!=smudged && session.history(true),"smudge blend did not affect pigment");
    c.symmetry.enabled=true;
    draw();
    check(!flatten(session.pixels()).pixel(349,152) && flatten(session.pixels()).pixel(226,152),
          "smudge symmetry shared dual pigment");
    check(session.history(true),"smudge symmetry undo");
    c.tool=Tool::Pen;
    c.brush=defaultBrush(8);
    draw();
    const auto oneSide=flatten(session.pixels());
    check(!oneSide.pixel(349,152) && oneSide.pixel(226,152),"symmetry shared its wet reservoir");
    check(session.history(true),"blender symmetry undo");
    c.brush=defaultBrush(10);
    session.pixels()=Surface{TileEdge,{},page};
    draw();
    const auto reflected=flatten(session.pixels());
    check(reflected==reflected.transformed(QTransform::fromScale(-1.,1.)),"asymmetric dual ribbon");
}
}
int main(int argc,char **argv) {
    QApplication app(argc,argv);
    try {
        portable();
        paddedTextures();
        largeBrushStrokes();
        distribution();
        colorAndMasks();
        wetAndDual();
        simultaneous();
        live();
        qInfo("Brush exchange, spacing, wet pickup, dual masks, color, symmetry, live replay and history passed");
        return 0;
    } catch (const std::exception &e) {
        qCritical("%s",e.what());
        return 1;
    }
}
