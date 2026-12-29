#include "canvas.h"
#include <QApplication>
#include <QJsonDocument>
#include <QMouseEvent>
#include <stdexcept>

using namespace cel;
#define CHECK(expr) do { if (!(expr)) throw std::runtime_error("Line "+std::to_string(__LINE__)+" " #expr); } while (false)
namespace {
const QSize page(512,256);
const QPoint center(256,128);
Stroke tap() {
    Stroke s;
    s.width=40;
    s.color=QColor("#c43b57");
    s.points={{0,center,1,0,0,{}}};
    return s;
}
QImage flatten(const Surface &surface) {
    QImage image(page,QImage::Format_ARGB32_Premultiplied);
    image.fill(0);
    QPainter p(&image);
    surface.composite(p);
    p.end();
    return image;
}
QImage paint(const Stroke &s,int edge=TileEdge) {
    Surface dst{edge,{},page};
    dst.replay(s);
    return flatten(dst);
}
QRect bounds(const QImage &image) {
    QRect result;
    for (int y=0;y<image.height();++y) {
        const auto *line=reinterpret_cast<const QRgb *>(image.constScanLine(y));
        for (int x=0;x<image.width();++x)
            if (qAlpha(line[x])) result|=QRect(x,y,1,1);
    }
    return result;
}
Stroke roundTrip(const Stroke &s) {
    const auto bytes=QJsonDocument(s.toJson()).toJson(QJsonDocument::Compact);
    const auto parsed=Stroke::parse(QJsonDocument::fromJson(bytes).object());
    CHECK(parsed && parsed->brush==s.brush && parsed->variant==s.variant);
    return *parsed;
}

void scatter() {
    auto s=tap();
    s.width=24;
    s.points={{0,{80,128},1,0,0,{}},{176,{432,128},1,0,0,{}}};
    auto &d=s.brush.dynamics;
    d.count=7;
    d.scatter=160;
    d.size.base=45;
    d.size.jitter=18;
    d.flow.base=70;
    d.flow.jitter=20;
    d.opacity.base=85;
    d.opacity.jitter=15;
    s.brush.spacing=95;
    s.brush.seed=1203;
    s.variant=0xabcdeff0u;
    const auto spray=paint(s);
    CHECK(bounds(spray).height()>32);
    CHECK(spray==paint(roundTrip(s),31));
    for (auto *response:{&d.size,&d.opacity,&d.flow}) {
        const auto jitter=response->jitter;
        response->jitter=0;
        CHECK(paint(s)!=spray);
        response->jitter=jitter;
    }
    ++s.variant;
    CHECK(paint(s)!=spray);
    --s.variant;
    ++s.brush.seed;
    CHECK(paint(s)!=spray);
    --s.brush.seed;
    d.countJitter=100;
    CHECK(paint(s)!=spray);
    d.countJitter=0;
    s.points.clear();
    for (int x=80;x<=432;x+=2) s.points.append({quint64((x-80)/2),{double(x),128},1,0,0,{}});
    CHECK(paint(s)==spray); // Same speed, many events. The dab sequence must stay fixed.
    d.direction=ScatterMode::Along;
    CHECK(bounds(paint(s)).height()<=24);
    d.direction=ScatterMode::Across;
    CHECK(bounds(paint(s)).height()>32);
    d.direction=ScatterMode::Fixed;
    d.scatterAngle=0;
    const auto fixed=paint(s);
    d.scatterAngle=90;
    CHECK(paint(s)!=fixed);
    s.device="pen";
    d.direction=ScatterMode::Radial;
    d.scatterPressure=80;
    CHECK(paint(s)!=spray);
    d.scatterPressure=0;
    d.scatterTilt=75;
    for (auto &p:s.points) p.tiltX=60;
    CHECK(paint(s)!=spray);
}

void sensors() {
    // Two separate impressions 80 px apart. Probe the last one so speed
    // has a real time interval, independent of the first contact.
    for (auto member : {&StampDynamics::size,&StampDynamics::opacity,&StampDynamics::flow}) {
        auto s=tap();
        s.device="pen";
        s.brush.spacing=200;
        s.points.prepend({0,{176,128},1,0,0,{}});
        auto &d=s.brush.dynamics;
        d.size.pressure=0;
        auto &r=d.*member;
        r={70,20,90};
        auto measure=[&] {
            const auto image=paint(s);
            if (member==&StampDynamics::size) return bounds(image.copy(216,88,80,80)).width();
            return qAlpha(image.pixel(center));
        };
        const int base=measure();
        CHECK(base>0);
        r.pressure=100;
        CHECK(measure()==base);
        s.points.last().pressure=0;
        const int low=measure();
        CHECK(low>0 && low<base);
        r.pressure=-100;
        CHECK(measure()==base);
        s.points.last().pressure=1;
        CHECK(measure()==low);
        r.pressure=0;
        r.tilt=r.roll=r.speed=100;
        CHECK(measure()==base); // No tilt or barrel data and coincident timestamps.
        s.points.last().tiltY=60;
        const int high=measure();
        CHECK(high>base);
        s.points.last().tiltY=0;
        for (auto &p:s.points) p.rotation=180;
        CHECK(measure()==high);
        for (auto &p:s.points) p.rotation.reset();
        s.points.last().timeMs=40;
        CHECK(measure()==high);
        r.speed=-100;
        CHECK(measure()==low);
        CHECK(paint(roundTrip(s),19)==paint(s));
    }
}

void shape() {
    auto s=tap();
    s.device="pen";
    auto &d=s.brush.dynamics;
    d.compression=60;
    const auto flat=bounds(paint(s));
    CHECK(flat.width()>2*flat.height());
    d.stretch=60;
    CHECK(bounds(paint(s)).width()>flat.width());
    d.shift=50;
    CHECK(bounds(paint(s)).center().y()!=flat.center().y());
    d.shift=0;
    d.rotationRoll=100;
    const auto noRoll=paint(s);
    s.points[0].rotation=0;
    CHECK(paint(s)==noRoll);
    s.points[0].rotation=90;
    const auto rotated=bounds(paint(s));
    CHECK(rotated.height()>rotated.width());
    d={};
    d.gradation=100;
    const auto soft=paint(s);
    CHECK(qAlpha(soft.pixel(center))>qAlpha(soft.pixel(center+QPoint(15,0))));
    d.bleed=100;
    const auto spread=paint(s);
    CHECK(bounds(spread).width()>bounds(soft).width());
    CHECK(spread==paint(roundTrip(s),13));
}

void coverage() {
    auto s=tap();
    auto &d=s.brush.dynamics;
    d.opacity.base=50;
    d.flow.base=20;
    const int single=qAlpha(paint(s).pixel(center));
    d.count=8;
    const int built=qAlpha(paint(s).pixel(center));
    CHECK(single>0 && single<built && built<=128);
    d.flow.base=100;
    CHECK(qAbs(qAlpha(paint(s).pixel(center))-128)<=1);
    d.flow.base=1;
    d.opacity.base=10;
    // An individual stamp contributes less than one alpha code. Repeated
    // stamps must add up on either the primary or a secondary mask.
    const int faint=qAlpha(paint(s).pixel(center));
    CHECK(faint>=1 && faint<=3);
    s.brush.dual.enabled=true;
    s.brush.dual.size=100;
    CHECK(qAlpha(paint(s).pixel(center))==faint);
    s.brush.dual.enabled=false;
    d.opacity.base=50;
    d.flow.base=0;
    CHECK(bounds(paint(s)).isEmpty());
    d.flow.base=100;
    // A soft selection must constrain the finished opacity, even when the
    // same pixel is covered repeatedly across several input events.
    s.points.append({12,center+QPoint(16,0),1,0,0,{}});
    QImage mask(page,QImage::Format_Alpha8);
    mask.fill(0);
    mask.scanLine(center.y())[center.x()]=128;
    Surface surface{19,{},page};
    auto apply=[&](bool locked) {
        DabState state;
        for (int i=0;i<s.points.size();++i)
            paintDabs(surface,s,i,mask,locked,-1,{},&state);
        return flatten(surface);
    };
    CHECK(bounds(apply(true)).isEmpty());
    const auto selected=apply(false);
    CHECK(bounds(selected)==QRect(center,QSize(1,1)));
    CHECK(qAbs(qAlpha(selected.pixel(center))-64)<=1);
    s.color=Qt::blue;
    const auto locked=apply(true);
    CHECK(locked!=selected && qAlpha(locked.pixel(center))==qAlpha(selected.pixel(center)));
    s.erase=true;
    const auto erased=apply(false);
    CHECK(qAbs(qAlpha(erased.pixel(center))-48)<=1);
}

void dualAndWet() {
    auto s=tap();
    auto &dual=s.brush.dual;
    dual.enabled=true;
    dual.size=100;
    dual.secondary.dynamics.compression=60;
    dual.secondary.dynamics.opacity.base=65;
    const auto horizontal=paint(s);
    CHECK(bounds(horizontal).height()<bounds(horizontal).width());
    CHECK(qAbs(qAlpha(horizontal.pixel(center))-166)<=1);
    s.brush.dynamics.compression=65;
    s.brush.angle=90;
    const auto crossed=paint(s);
    CHECK(bounds(crossed).width()<bounds(horizontal).width());
    CHECK(crossed==paint(roundTrip(s),17));
    dual.enabled=false;
    CHECK(bounds(paint(s)).height()>bounds(crossed).height());
    s.brush=defaultBrush(7);
    s.brush.dynamics.scatter=24;
    s.brush.dynamics.count=3;
    s.brush.dynamics.flow.base=45;
    s.points.append({80,{430,128},1,0,0,{}});
    const auto wet=paint(s);
    CHECK(!bounds(wet).isEmpty() && wet==paint(roundTrip(s),29));
    s.brush.wet.wetness=0;
    CHECK(paint(s)!=wet);
}

QImage live(double zoom,bool symmetry) {
    Session session;
    session.project.doc=Document::create(false,page);
    session.select({0,0});
    Canvas canvas(session);
    canvas.prepare=canvas.changed=canvas.monitor=[]{};
    canvas.resize(page.width()+48,page.height()+44);
    canvas.zoomBy(zoom,canvas.rect().center());
    canvas.symmetry.enabled=symmetry;
    canvas.brush=defaultBrush(11);
    canvas.penSize=24;
    auto send=[&](QEvent::Type type,QPointF point,ulong time) {
        const auto pos=canvas.sceneTransform().map(point);
        const auto button=type==QEvent::MouseMove ? Qt::NoButton : Qt::LeftButton;
        const auto buttons=type==QEvent::MouseButtonRelease ? Qt::NoButton : Qt::LeftButton;
        QMouseEvent event(type,pos,pos,pos,button,buttons,{},Qt::MouseEventNotSynthesized);
        event.setTimestamp(time);
        QApplication::sendEvent(&canvas,&event);
    };
    send(QEvent::MouseButtonPress,{132,92},10);
    send(QEvent::MouseMove,{168,152},46);
    send(QEvent::MouseButtonRelease,{208,111},92);
    const auto image=flatten(session.pixels());
    CHECK(session.before.size()==1 && !bounds(image).isEmpty());
    if (symmetry) CHECK(image==image.transformed(QTransform::fromScale(-1,1)));
    else CHECK(image==paint(roundTrip(session.trace)));
    CHECK(session.history(true) && session.pixels().tiles.isEmpty());
    CHECK(session.history(false) && flatten(session.pixels())==image);
    return image;
}
}

int main(int argc,char **argv) {
    QApplication app(argc,argv);
    try {
        auto options=tap();
        auto &b=options.brush;
        b.blend=Blend::Multiply;b.behind=true;b.pixelPerfect=true;
        b.depthPressure=40;b.depthSpeed=-65;b.depthTilt=30;b.depthJitter=25;
        b.light=12;b.medium=39;b.firm=72;b.gap=7;b.catchUp=26;
        b.falloff=34;b.autoFill=true;b.target=InkTarget::VectorStroke;
        CHECK(decodeBrush(encodeBrush(b))==b);
        CHECK(qFuzzyCompare(b.pressureAt(.5),.39));
        auto ink=paint(options);
        CHECK(ink.pixelColor(center)==options.color);
        for (int i=0;i<ink.width();++i) {
            auto a=qAlpha(ink.pixel(i,128));
            CHECK(a==0 || a==255);
        }
        scatter();
        sensors();
        shape();
        coverage();
        dualAndWet();
        CHECK(live(1,false)==live(2,false));
        CHECK(live(1,true)==live(2,true));
        qInfo("Scatter, pen responses, shape, flow, masking, wet and dual stamps, symmetry and zoom replay passed");
        return 0;
    } catch (const std::exception &e) {
        qCritical("%s",e.what());
        return 1;
    }
}
