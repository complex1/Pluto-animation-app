#include "canvas.h"
#include "brush_context.h"
#include "vector_erase_bar.h"
#include <QtWidgets>
#include <iostream>
#include <stdexcept>

using namespace cel;
namespace {
#define CHECK(expr) do { if (!(expr)) throw std::runtime_error("Line "+std::to_string(__LINE__)+" " #expr); } while (false)
using Capability=QInputDevice::Capability;
const auto capabilities=Capability::Position | Capability::Pressure | Capability::XTilt | Capability::YTilt;
const QSize page(480,300);

struct Fixture {
    Session s{Project{Document::create(false,page,24,"Paths",48),{},0},{0,0,0},{},{},{},{}};
    Canvas canvas{s};
    QPointingDevice pen{"Tip",304,QInputDevice::DeviceType::Stylus,QPointingDevice::PointerType::Pen,capabilities,1,1};
    QPointingDevice eraser{"Tail",305,QInputDevice::DeviceType::Stylus,QPointingDevice::PointerType::Eraser,capabilities,1,1};
    quint64 tick=1000;
    Fixture() {
        auto &doc=s.project.doc;
        Layer layer{doc.nextId++,"Vector",true,false,{}};
        layer.vectorArt=VectorArt{};
        doc.layers.prepend(layer);
        s.select({0,0,0});
        canvas.prepare=canvas.changed=canvas.monitor=[] {};
        canvas.resize(page.width()+48,page.height()+44);
        canvas.penSize=32;
        canvas.eraserSize=16;
        canvas.strength=100;
        canvas.color=Qt::red;
        CHECK(doc.valid());
    }
    Layer &row() { return s.project.doc.layers[s.target.row]; }
    const QVector<VectorShape> &shapes() const { return s.row().vectorArt->shapes; }
    void send(QEvent::Type type,QPointF scene,double pressure=1,bool tail=false) {
        const auto screen=canvas.sceneTransform().map(scene);
        const bool stop=type==QEvent::TabletRelease || type==QEvent::MouseButtonRelease;
        const auto edge=type==QEvent::TabletMove || type==QEvent::MouseMove ? Qt::NoButton : Qt::LeftButton;
        const auto buttons=stop ? Qt::NoButton : Qt::LeftButton;
        tick+=5;
        if (type==QEvent::TabletPress || type==QEvent::TabletMove || type==QEvent::TabletRelease) {
            QTabletEvent e(type,tail ? &eraser : &pen,screen,screen,pressure,24,-20,0,0,0,Qt::NoModifier,edge,buttons);
            e.setTimestamp(tick);
            QApplication::sendEvent(&canvas,&e);
        } else {
            QMouseEvent e(type,screen,screen,screen,edge,buttons,Qt::NoModifier,Qt::MouseEventNotSynthesized);
            e.setTimestamp(tick);
            QApplication::sendEvent(&canvas,&e);
        }
    }
    void mouse(QPointF from,QPointF to) {
        send(QEvent::MouseButtonPress,from);
        send(QEvent::MouseMove,(from+to)/2);
        send(QEvent::MouseButtonRelease,to);
    }
    void pressureLine() {
        send(QEvent::TabletPress,{40,120},.2);
        send(QEvent::TabletMove,{120,120},.2);
        send(QEvent::TabletMove,{240,120},1.);
        send(QEvent::TabletMove,{360,120},1.);
        send(QEvent::TabletRelease,{360,120},0.);
    }
    void cancel() {
        QKeyEvent esc(QEvent::KeyPress,Qt::Key_Escape,Qt::NoModifier);
        QApplication::sendEvent(&canvas,&esc);
    }
    void box() {
        VectorShape shape;
        shape.path.addRect(50,50,210,140);
        row().vectorArt->shapes.append(shape);
    }
};

void brushOverrides() {
    Fixture f;
    f.canvas.brush.target=InkTarget::Pixel;
    const auto original=f.canvas.brush;
    f.canvas.nextStroke=original;
    f.canvas.nextStroke->target=InkTarget::VectorShape;
    BrushOutput output(f.canvas,f.s);
    output.sync();
    CHECK(output.text().contains("1× Shape"));
    f.mouse({40,100},{200,100});
    CHECK(f.shapes().size()==1 && f.shapes().first().width==0);
    CHECK(!f.canvas.nextStroke && f.canvas.brush==original);
    output.sync();
    CHECK(output.text().contains("Needs pixels"));
    const auto points=f.s.trace.points.size();
    PressureTest strip(f.canvas);
    const auto idle=strip.grab().toImage();
    QTabletEvent pen(QEvent::TabletPress,&f.pen,{20,10},{20,10},.42,24,-20,0,0,0,
        Qt::NoModifier,Qt::LeftButton,Qt::LeftButton);
    QApplication::sendEvent(&strip,&pen);
    CHECK(strip.grab().toImage()!=idle && f.s.trace.points.size()==points && f.canvas.brush==original);
}

void effectHandles() {
    Fixture f;
    f.box();
    auto &view=f.canvas.fx;
    view.active=true;
    view.index=0;
    auto &layer=f.row();
    layer.motion.tracks[Rotation].base=90;
    layer.effects={makeEffect(Fx::Shadow)};
    auto &effect=layer.effects[0];
    const QPointF center(240,150);
    QPointF moved;
    int commits=0;
    f.canvas.effectMoved=[&](int i,QPointF delta,bool done,int linked,QPointF) {
        CHECK(!i && linked==-1);
        moved=delta;
        if (done) ++commits;
    };
    f.mouse(center+QPointF(8,12),center+QPointF(28,22));
    CHECK(commits==1 && QLineF(moved,{28,22}).length()<.001);
    effect.params[4].base=1;
    f.mouse(center+QPointF(-12,8),center+QPointF(8,18));
    CHECK(commits==2 && QLineF(moved,{18,-8}).length()<.001);
    effect=makeEffect(Fx::Stroke);
    f.mouse(center+QPointF(36,0),center+QPointF(57,8));
    CHECK(commits==3 && std::abs(moved.x()-25)<.001);
    view.comparison=1;
    f.canvas.returnToEffect=[&]{view.comparison=0;};
    const auto back=f.canvas.sceneTransform().inverted().map(f.canvas.sceneTransform().map(center)+QPointF(0,35));
    f.mouse(back,back);
    CHECK(view.comparison==0 && commits==3);
}

void effectSampling() {
    Fixture f;
    f.box();
    auto &doc=f.s.project.doc;
    auto foreground=f.row();
    foreground.id=doc.nextId++;
    foreground.vectorArt->shapes[0].fill=Qt::red;
    f.row().vectorArt->shapes[0].fill=Qt::green;
    f.row().effects={makeEffect(Fx::Chroma)};
    doc.layers.prepend(foreground);
    f.s.select({1,0,0});
    auto &view=f.canvas.fx;
    view.active=view.picking=true;
    view.index=0;
    QColor sampled;
    f.canvas.effectPicked=[&](QColor c){sampled=c;};
    const auto exported=doc.image(0);
    f.mouse({125,110},{125,110});
    CHECK(sampled==Qt::red);
    view.inspect.layerOnly=true;
    f.mouse({125,110},{125,110});
    CHECK(sampled==Qt::green);
    view.picking=false;
    view.inspect.matte=1;
    const auto black=f.canvas.grab().toImage();
    view.inspect.matte=2;
    CHECK(black!=f.canvas.grab().toImage() && doc.image(0)==exported && f.s.before.isEmpty());
    view.inspect.matte=0;
    f.row().effects={makeEffect(Fx::Sharpness)};
    f.canvas.effectDivisor=4;
    const auto reduced=f.canvas.grab().toImage();
    view.inspect.full=true;
    CHECK(reduced!=f.canvas.grab().toImage());
    view.inspect.full=false;
    CHECK(reduced==f.canvas.grab().toImage() && f.canvas.effectDivisor==4);
}

void mixedVectorTools() {
    Fixture f;
    auto &doc=f.s.project.doc;
    // A vector, nested in an animated artwork group above a raster sibling.
    // All pointer inputs below are stage positions after the three shifts.
    doc.layers.removeFirst();
    doc.layers[0].motion.tracks[PositionX].base=30;
    auto &items=doc.layers[0].drawings[0].artwork;
    Artwork art;
    art.vectorArt=VectorArt{};
    art.pixels.size=doc.size;
    art.motion.tracks[PositionX].base=10;
    art.stack.depth=1;
    items.prepend(art);
    Artwork group;
    group.pixels.size=doc.size;
    group.stack.group=true;
    group.motion.tracks[PositionX].base=20;
    items.prepend(group);
    QImage mark(page,QImage::Format_ARGB32_Premultiplied);
    mark.fill(0);
    mark.setPixelColor(390,42,Qt::blue);
    items[2].pixels.importImage(mark);
    f.s.artworkScope=true;
    f.s.select({0,0,1});
    CHECK(doc.valid() && f.s.graphicChild());
    const auto paths=[&]() -> const QVector<VectorShape> & {return f.s.artwork()->vectorArt->shapes;};
    f.canvas.penSize=8;
    f.mouse({85,45},{200,45});
    CHECK(paths().size()==1 && paths().first().path.elementAt(0).x==25);
    CHECK(doc.image(0).pixelColor(100,45)==Qt::red && !f.s.row().vectorArt);
    f.canvas.tool=Tool::Figure;
    f.canvas.figureKind=FigureKind::Rectangle;
    f.canvas.figureStyle=FigureStyle::Outline;
    f.mouse({100,80},{160,130});
    CHECK(paths().size()==2 && paths().last().path.boundingRect()==QRectF(40,80,60,50));
    f.canvas.tool=Tool::Fill;
    f.canvas.color=Qt::green;
    f.mouse({112,100},{112,100});
    CHECK(paths().last().fill==Qt::green && doc.image(0).pixelColor(112,100)==Qt::green);
    CHECK(fillReference(f.s,{}).pixelColor(52,100)==Qt::green);
    FillOptions reference;
    reference.reference=FillOptions::Reference::Visible;
    CHECK(fillReference(f.s,reference).pixelColor(52,100)==Qt::green);
    f.s.select({0,0,2});
    reference.rowId=f.s.row().id;
    reference.artName=f.s.drawing()->artwork.at(1).name;
    reference.artIndex=1;
    for (auto scope:{FillOptions::Reference::Row,FillOptions::Reference::Artwork}) {
        reference.reference=scope;
        CHECK(fillReference(f.s,reference).pixelColor(82,100)==Qt::green);
    }
    f.s.select({0,0,1});
    f.canvas.tool=Tool::Select;
    f.mouse({80,65},{175,149});
    CHECK(f.canvas.hasSelection());
    f.mouse({114,98},{214,98});
    CHECK(paths().size()==2 && paths().last().path.boundingRect()==QRectF(140,80,60,50));
    CHECK(doc.image(0).pixelColor(212,100)==Qt::green && !doc.image(0).pixelColor(112,100).alpha());
    CHECK(f.canvas.clearSelectedPixels() && paths().size()==1 && f.canvas.history(true) && paths().size()==2);
    f.canvas.clearSelection();
    f.canvas.tool=Tool::Eraser;
    f.canvas.wholePathEraser=true;
    f.mouse({107,32},{107,59});
    CHECK(paths().size()==1 && paths().first().fill==Qt::green);
    CHECK(doc.valid() && f.s.drawing()->artwork.size()==3 && doc.image(0).pixelColor(420,42)==Qt::blue);
    const auto history=f.s.before.size();
    doc.layers[0].drawings[0].artwork[0].locked=true;
    f.canvas.tool=Tool::Pen;
    f.mouse({80,180},{235,180});
    f.canvas.tool=Tool::Fill;
    f.canvas.color=Qt::red;
    f.mouse({212,100},{212,100});
    f.canvas.tool=Tool::Figure;
    f.mouse({88,180},{203,265});
    CHECK(f.s.before.size()==history && paths().size()==1 && paths().first().fill==Qt::green);
}

void largeBrush() {
    Fixture f;
    f.canvas.brush.maxSize=MaxBrushSize;
    f.canvas.penSize=MaxBrushSize;
    f.mouse({60,120},{360,120});
    CHECK(f.shapes().size()==1 && f.shapes().first().width==MaxBrushSize);
    CHECK(f.s.project.doc.valid() && f.s.project.doc.image(0).pixelColor(10,10)==Qt::red);
    const auto art=*f.row().vectorArt;
    CHECK(decodeVector(encodeVector(art))==art);
    CHECK(f.canvas.history(true) && f.shapes().isEmpty());
    CHECK(f.canvas.history(false) && *f.row().vectorArt==art);
}

void animatedDrawingTools() {
    Fixture f;
    VectorEraseBar controls(f.canvas,f.s);
    f.canvas.changed=[&]{controls.sync(f.canvas.tool==Tool::Eraser);};
    auto &v=f.row();
    VectorShape line;
    line.path=QPainterPath(QPointF(48,50));
    line.path.lineTo({260,50});
    auto vertical=line;
    vertical.path=QPainterPath(QPointF(120,30));
    vertical.path.lineTo({120,180});
    v.vectorArt=VectorArt{{line,vertical}};
    v.morph[{0,0}]={{0,{{48,50},Ease::Linear}},{10,{{48,150},Ease::Linear}}};
    v.morph[{0,1}]={{0,{{260,50},Ease::Linear}},{10,{{260,150},Ease::Linear}}};
    f.s.select({0,5,0});
    const auto before=f.row().morph;
    f.canvas.tool=Tool::Eraser;
    controls.sync(true);
    const auto choose=[&](const char *id){
        auto *button=controls.findChild<QPushButton *>(id);
        CHECK(button && !button->isHidden() && button->isEnabled());
        button->click();
    };
    choose("eraseTrim");
    CHECK(f.canvas.trimEraser && !f.canvas.wholePathEraser);
    f.mouse({75,85},{75,115});
    CHECK(f.shapes().first().hiddenSegments.size()==1 && f.row().morph==before);
    CHECK(f.s.project.doc.image(5).pixelColor(85,100).alpha()==0);
    CHECK(f.s.project.doc.image(5).pixelColor(155,100).alpha()>0);
    f.row().locked=true;
    CHECK(!f.canvas.restoreVectorCuts(0));
    f.row().locked=false;
    choose("eraseRestore");
    CHECK(f.shapes().first().hiddenSegments.isEmpty() && f.row().morph==before);
    CHECK(f.canvas.history(true) && !f.shapes().first().hiddenSegments.isEmpty());
    CHECK(f.canvas.history(true) && f.shapes().first().hiddenSegments.isEmpty());
    choose("eraseWhole");
    CHECK(f.canvas.wholePathEraser && !f.canvas.trimEraser);
    const auto initial=f.canvas.grab().toImage();
    const auto image=f.s.project.doc.image(5);
    const auto pos=f.canvas.artworkTransform().map(QPointF{75,100});
    QHoverEvent hover(QEvent::HoverMove,pos,pos,QPointF{-1,-1});
    QApplication::sendEvent(&f.canvas,&hover);
    CHECK(f.canvas.eraseHover==pos);
    CHECK(f.canvas.grab().toImage()!=initial);
    CHECK(f.s.project.doc.image(5)==image && f.s.before.isEmpty());
    choose("eraseCut");
    CHECK(!f.canvas.eraseHover && !f.canvas.trimEraser && !f.canvas.wholePathEraser);
    f.mouse({75,85},{75,115});
    CHECK(f.shapes().first().hiddenSegments.size()==1 && f.row().morph==before);
    CHECK(f.s.project.doc.image(5).pixelColor(75,100).alpha()==0);
    CHECK(f.s.project.doc.image(5).pixelColor(90,100).alpha()>0);
    CHECK(f.canvas.history(true));
    f.canvas.tool=Tool::Smudge;
    f.mouse({48,100},{80,100});
    CHECK(f.s.before.size()==1 && f.row().morph.value({0,0}).contains(5));
    CHECK(f.row().vectorAt(5).shapes.first().path.elementAt(0).x>70);
    CHECK(f.row().vectorAt(0).shapes.first().path==line.path && f.row().vectorAt(10).shapes.first().path.elementAt(0).x==48);
    CHECK(f.canvas.history(true) && f.row().morph==before && f.shapes().first()==line);
}

void uniformAndPressure() {
    Fixture f;
    f.pressureLine();
    CHECK(f.shapes().size()==1 && f.s.before.size()==1);
    auto line=f.shapes().first();
    CHECK(line.stroke==Qt::red && !line.fill.alpha() && line.width==32);
    CHECK(line.path.elementCount()>=4 && line.path.elementAt(1).isCurveTo());
    CHECK(f.s.trace.device=="pen" && f.s.trace.points.size()==5);
    CHECK(f.s.trace.points.first().tiltX==24 && f.s.trace.points.first().tiltY==-20);
    const auto fixed=f.s.project.doc.image(0);
    CHECK(fixed.pixelColor(90,132).red()==255 && fixed.pixelColor(310,132).red()==255);
    CHECK(f.canvas.history(true) && f.shapes().isEmpty() && !f.s.dirty());
    CHECK(f.canvas.history(false) && f.shapes().first()==line);
    CHECK(f.canvas.history(true));
    f.canvas.pressureShape=true;
    f.pressureLine();
    CHECK(f.shapes().size()==1 && f.s.after.isEmpty());
    const auto &silhouette=f.shapes().first();
    CHECK(silhouette.fill==Qt::red && !silhouette.stroke.alpha() && silhouette.width==0);
    CHECK(!silhouette.path.contains({90,132}) && silhouette.path.contains({310,132}));
    CHECK(silhouette.path.contains({90,120}));
    const auto pressure=f.s.project.doc.image(0);
    CHECK(pressure.pixelColor(90,132).alpha()==0 && pressure.pixelColor(310,132)==Qt::red);
    CHECK(f.canvas.history(true) && f.shapes().isEmpty());
    CHECK(f.canvas.history(false) && f.s.project.doc.image(0)==pressure);
    CHECK(f.canvas.history(true));
    f.canvas.pressureExponent=2;
    f.pressureLine();
    CHECK(!f.shapes().first().path.contains({90,122}));
    CHECK(f.shapes().first().path.contains({310,132}));
    f.mouse({45,180},{180,180});
    CHECK(f.shapes().size()==2 && f.shapes().last().width==32 && f.s.trace.device=="mouse");
    f.mouse({200,250},{200,250});
    CHECK(f.shapes().last().path.contains({200,250}) && f.shapes().last().fill==Qt::red);
}

void gestures() {
    Fixture f;
    f.canvas.wholePathEraser=true;
    f.canvas.pressureShape=true;
    f.send(QEvent::TabletPress,{20,60},.5);
    f.send(QEvent::TabletMove,{100,60},1);
    CHECK(f.canvas.tracing && f.shapes().isEmpty() && !f.s.dirty());
    f.send(QEvent::MouseButtonRelease,{150,60});
    CHECK(f.canvas.tracing);
    f.cancel();
    f.send(QEvent::TabletRelease,{140,60},0);
    CHECK(!f.canvas.tracing && f.shapes().isEmpty() && !f.s.dirty());
    f.send(QEvent::MouseButtonPress,{30,40});
    f.send(QEvent::MouseMove,{90,40});
    f.cancel();
    f.send(QEvent::MouseButtonRelease,{210,40});
    CHECK(f.shapes().isEmpty() && f.s.before.isEmpty());
    f.mouse({30,40},{210,40});
    f.pressureLine();
    CHECK(f.shapes().size()==2);
    f.canvas.tool=Tool::Eraser;
    f.mouse({50,220},{380,220});
    CHECK(f.s.before.size()==2 && f.shapes().size()==2);
    f.mouse({110,20},{110,52});
    CHECK(f.shapes().size()==1 && f.shapes()[0].fill==Qt::red);
    f.canvas.tool=Tool::Pen;
    f.send(QEvent::TabletPress,{300,120},.8,true);
    f.send(QEvent::TabletRelease,{300,120},0,true);
    CHECK(f.s.trace.device=="eraser" && f.shapes().isEmpty() && f.s.project.doc.valid());
    CHECK(f.s.before.size()==4 && f.canvas.history(true) && f.shapes().size()==1);
    CHECK(f.canvas.history(true) && f.shapes().size()==2);
    CHECK(f.canvas.history(false) && f.shapes().size()==1);
    CHECK(f.canvas.history(false) && f.shapes().isEmpty());
    f.mouse({10,30},{70,30});
    CHECK(f.shapes().size()==1 && f.shapes().first().stroke==Qt::red);
}

void transformedFill() {
    Fixture f;
    f.box();
    f.row().motion.tracks[PositionX].base=100;
    f.row().motion.tracks[PositionY].base=25;
    f.canvas.rotate(90);
    f.canvas.flip(true);
    f.canvas.zoomBy(1.35,{240,160});
    f.canvas.tool=Tool::Fill;
    f.canvas.strength=60;
    f.mouse({80,80},{80,80});
    CHECK(!f.s.dirty());
    f.mouse({310,100},{310,100});
    CHECK(f.shapes().first().fill.alpha()==153 && f.shapes().first().fill.red()==255);
    CHECK(f.s.project.doc.image(0).pixelColor(310,100).alpha()==153);
    f.mouse({310,100},{310,100});
    CHECK(f.s.before.size()==1);
    CHECK(f.canvas.history(true) && f.shapes().first().fill.alpha()==0);
    CHECK(f.canvas.history(false) && f.shapes().first().fill.alpha()==153);
    f.canvas.tool=Tool::Pen;
    f.mouse({120,250},{270,250});
    CHECK(f.shapes().size()==2);
    CHECK(QLineF(f.shapes().last().path.elementAt(0),QPointF(20,225)).length()<1.e-6);
    CHECK(QLineF(f.shapes().last().path.currentPosition(),QPointF(170,225)).length()<1.e-6);
}

void networkFill() {
    Fixture f;
    auto &doc=f.s.project.doc;
    f.canvas.tool=Tool::Fill;
    // The target is empty and shifted. Two other rows close the rectangle,
    // one of them a locked, animated artwork child.
    Layer edges{doc.nextId++,"Edges",true,true,{}};
    VectorShape left;
    left.path.moveTo(40,40);left.path.lineTo(40,180);left.path.lineTo(230,180);
    edges.vectorArt=VectorArt{{left}};
    doc.layers.append(edges);
    auto &drawing=doc.layers[1].drawings.first();
    drawing.end=24;
    Artwork child;
    child.pixels.size=doc.size;
    child.motion.tracks[PositionX].base=30;
    child.locked=true;
    VectorShape right;
    right.path.moveTo(10,40);right.path.lineTo(200,40);right.path.lineTo(200,180);
    child.vectorArt=VectorArt{{right}};
    drawing.artwork.append(child);
    f.row().motion.tracks[PositionX].base=25;
    f.canvas.rotate(90);
    f.canvas.flip(true);
    auto tap=[&]{f.mouse({140,80},{140,80});};
    CHECK(doc.valid());tap();
    CHECK(!f.s.dirty());
    f.canvas.vectorAllLayers=true;
    doc.layers[2].visible=false;
    tap();CHECK(!f.s.dirty());
    doc.layers[2].visible=true;
    tap();
    CHECK(f.shapes().size()==1 && f.shapes().first().path.contains({115,80}));
    CHECK(doc.image(0).pixelColor(140,80)==Qt::red && doc.image(0).pixelColor(245,80).alpha()==0);
    CHECK(doc.layers[2].vectorArt==edges.vectorArt && doc.layers[1].drawings.first().artwork.last().vectorArt==child.vectorArt);
    CHECK(f.canvas.history(true) && f.shapes().isEmpty());
    // A real break and an unrelated open stroke. Highlight only the gap
    // which lets the tapped region leak into the exterior.
    auto &outline=doc.layers[2].vectorArt->shapes[0].path;
    outline.setElementPositionAt(2,222,180);
    outline.moveTo(315,207);outline.lineTo(368,209);
    f.canvas.vectorCloseGap=7;
    tap();
    CHECK(f.shapes().isEmpty() && f.canvas.vectorGaps.size()==1);
    const auto gap=f.canvas.vectorGaps.first();
    CHECK(std::abs(gap.length()-8)<.1 && QLineF(gap.center(),QPointF(201,180)).length()<.1);
    f.canvas.vectorCloseGap=8;
    tap();
    CHECK(f.canvas.vectorGaps.isEmpty() && f.shapes().size()==1 && doc.valid());
    CHECK(doc.layers[2].vectorArt->shapes.first().path.elementAt(2).x==222);
    CHECK(f.canvas.history(true));
    // The endpoint now ends above the middle of the lower edge.
    doc.layers[2].vectorArt->shapes.first().path.setElementPositionAt(2,263,180);
    doc.layers[1].drawings.first().artwork.last().vectorArt->shapes.first().path.setElementPositionAt(2,200,174);
    f.canvas.vectorCloseGap=0;
    tap();
    CHECK(f.shapes().isEmpty() && f.canvas.vectorGaps.size()==1);
    CHECK(std::abs(f.canvas.vectorGaps.first().length()-6)<.1);
    f.canvas.vectorCloseGap=6;
    tap();
    CHECK(f.shapes().size()==1 && f.canvas.vectorGaps.isEmpty());

    // A cross-layer divider almost reaches the bottom of a closed outline.
    // The gap control should still work when the outside is already closed.
    Fixture split;
    split.canvas.tool=Tool::Fill;
    split.canvas.vectorAllLayers=true;
    split.canvas.vectorCloseGap=6;
    VectorShape boxOutline,divider;
    boxOutline.path.addRect(40,40,190,140);
    split.row().vectorArt->shapes.append(boxOutline);
    divider.path.moveTo(130,40);
    divider.path.lineTo(130,174);
    Layer middle{split.s.project.doc.nextId++,"Divider",true,true,{}};
    middle.vectorArt=VectorArt{{divider}};
    split.s.project.doc.layers.append(middle);
    split.mouse({90,80},{90,80});
    CHECK(split.shapes().size()==2 && split.shapes().last().fill.alpha()==0);
    CHECK(split.shapes().first().path.contains({90,80}) && !split.shapes().first().path.contains({190,80}));
    split.canvas.color=Qt::blue;
    split.mouse({90,80},{90,80});
    CHECK(split.shapes().size()==2 && split.shapes().last().fill.alpha()==0);
    CHECK(split.shapes().first().fill==Qt::blue);
    split.mouse({90,80},{90,80});
    CHECK(split.s.before.size()==2);
}

void boundaries() {
    Fixture f;
    f.canvas.tool=Tool::Fill;
    VectorShape open;
    open.path.moveTo(40,40);
    open.path.lineTo(210,40);
    open.path.lineTo(210,190);
    f.row().vectorArt->shapes.append(open);
    const auto tap=[&]{
        f.send(QEvent::TabletPress,{150,75});
        f.send(QEvent::TabletRelease,{150,75},0.);
    };
    tap();
    CHECK(!f.s.dirty() && f.shapes()[0].fill.alpha()==0);
    f.box();
    f.row().vectorArt->shapes.last().gradient=Gradient{false,{25,45},{230,93},Qt::blue,Qt::yellow};
    tap();
    CHECK(f.s.before.size()==1 && !f.shapes().last().gradient && f.shapes().last().fill==Qt::red);
    CHECK(f.canvas.history(true) && f.shapes().last().gradient);
    CHECK(f.canvas.history(false) && f.shapes().last().fill==Qt::red);
    auto &closed=f.row().vectorArt->shapes;
    closed.move(0,1);
    closed.last().path.closeSubpath();
    f.canvas.color=Qt::green;
    tap();
    CHECK(f.shapes()[0].fill==Qt::red && f.shapes()[1].fill==Qt::green);
}
void barriers() {
    Fixture f;
    f.box();
    const auto baseline=f.shapes();
    auto blocked=[&]{
        for (auto tool : {Tool::Pen,Tool::Eraser,Tool::Fill}) {
            f.canvas.tool=tool;
            f.mouse({75,85},{280,85});
            CHECK(!f.s.dirty() && f.shapes()==baseline && !f.canvas.tracing);
        }
    };
    f.row().locked=true;
    blocked();
    f.row().locked=false;
    f.row().visible=false;
    blocked();
    f.row().visible=true;
    f.row().opacity=0;
    blocked();
    f.row().opacity=1;
    f.row().reveal.start=5;
    blocked();
    f.row().reveal={};
    auto &doc=f.s.project.doc;
    Layer group{doc.nextId++,"Parent",true,true,{}};
    group.stack.group=true;
    f.row().stack.depth=1;
    doc.layers.prepend(group);
    f.s.select({1,0,0});
    CHECK(doc.valid());
    blocked();
    doc.layers[0].locked=false;
    doc.layers[0].playback=GroupPlayback{0,4,0,Playback::Loop};
    f.s.select({1,6,0});
    CHECK(!f.s.atSource());
    blocked();
}

void checkSymmetryHistory(Fixture &f,const QImage &original) {
    const auto painted=f.s.project.doc.image(0);
    CHECK(painted!=original && f.s.project.doc.valid() && f.s.dirty());
    CHECK(f.s.before.size()==1 && f.s.after.isEmpty());
    CHECK(f.canvas.history(true) && !f.s.dirty() && f.s.before.isEmpty());
    CHECK(f.s.project.doc.image(0)==original && f.s.after.size()==1);
    if (f.s.row().vectorArt) {
        // A cancelled gesture must also preserve the previous redo branch.
        f.send(QEvent::MouseButtonPress,{144,85});
        f.send(QEvent::MouseMove,{170,92});
        CHECK(f.canvas.tracing && f.shapes().isEmpty());
        f.cancel();
        f.send(QEvent::MouseButtonRelease,{180,93});
        CHECK(!f.canvas.tracing && f.shapes().isEmpty() && !f.s.dirty());
        CHECK(f.s.before.isEmpty() && f.s.after.size()==1);
    } else CHECK(f.s.pixels().tiles.isEmpty());
    CHECK(f.canvas.history(false) && f.s.project.doc.image(0)==painted);
    CHECK(f.s.before.size()==1 && f.s.after.isEmpty());
}

void symmetryInStageSpace() {
    for (bool vector : {true,false}) {
        Fixture f;
        if (!vector) f.s.select({1,0,0});
        auto &tracks=f.row().motion.tracks;
        tracks[PositionX].base=13;
        tracks[PositionY].base=-3;
        tracks[Rotation].base=27;
        tracks[ScaleX].base=130;
        tracks[ScaleY].base=90;
        const auto world=f.row().motion.matrix(page,0);
        const auto original=f.s.project.doc.image(0);
        f.canvas.rotate(90);
        f.canvas.flip(true);
        f.canvas.zoomBy(1.34,{240,160});
        f.canvas.penSize=10;
        auto &s=f.canvas.symmetry;
        s.enabled=true;
        s.visible=false;
        s.mode=SymmetryMode::Rotation;
        s.sectors=4;
        s.center={.45,.4};
        f.mouse({128,82},{164,106});
        // Quarter turns around (216,120) in stage space. Neither the layer's
        // nonuniform scale nor the viewport should move the pivot.
        const auto painted=f.s.project.doc.image(0);
        for (const auto p : {QPoint(146,94),QPoint(242,50),QPoint(286,146),QPoint(190,190)})
            CHECK(painted.pixelColor(p)==Qt::red);
        CHECK(!painted.pixelColor(216,120).alpha());
        CHECK(f.s.trace.device=="mouse" && f.s.trace.points.size()==3);
        CHECK(QLineF(world.map(f.s.trace.points[0].position),QPointF(128,82)).length()<1.e-6);
        if (vector) {
            CHECK(f.shapes().size()==4);
            for (const auto &start : {QPointF(128,82),QPointF(254,32),QPointF(304,158),QPointF(178,208)}) {
                bool found=false;
                for (const auto &shape : f.shapes()) {
                    const QPointF point=shape.path.elementAt(0);
                    if (QLineF(world.map(point),start).length()<1.e-6) found=true;
                }
                CHECK(found);
            }
        }
        checkSymmetryHistory(f,original);
    }
}

void symmetryWithPressure() {
    for (bool vector : {true,false}) {
        Fixture f;
        if (!vector) f.s.select({1,0,0});
        const auto original=f.s.project.doc.image(0);
        f.canvas.pressureShape=true;
        f.canvas.symmetry.enabled=true;
        f.canvas.symmetry.mode=SymmetryMode::Horizontal;
        if (vector) {
            f.send(QEvent::TabletPress,{40,120},.3);
            f.send(QEvent::TabletMove,{120,120},.9);
            CHECK(f.canvas.tracing);
            f.cancel();
            f.send(QEvent::TabletRelease,{150,120},0.);
            CHECK(!f.canvas.tracing && f.shapes().isEmpty() && f.s.before.isEmpty());
        }
        f.pressureLine();
        CHECK(f.s.trace.device=="pen" && f.s.trace.points.size()==5);
        CHECK(f.s.trace.points[0].pressure==.2 && f.s.trace.points[2].pressure==1.);
        if (vector) CHECK(f.shapes().size()==2 && f.shapes()[0].width==0 && f.shapes()[1].width==0);
        const auto painted=f.s.project.doc.image(0);
        for (int y : {120,180}) {
            CHECK(painted.pixelColor(90,y)==Qt::red);
            CHECK(!painted.pixelColor(90,y+10).alpha());
            CHECK(painted.pixelColor(310,y+10)==Qt::red);
        }
        checkSymmetryHistory(f,original);
    }
}

void coincidentCopies() {
    Fixture f,reference;
    for (auto *row : {&f,&reference}) {
        row->s.select({1,0,0});
        row->canvas.penSize=12;
        row->canvas.strength=40;
    }
    const auto original=f.s.project.doc.image(0);
    f.canvas.symmetry.enabled=true;
    f.canvas.symmetry.mode=SymmetryMode::Dual;
    f.mouse({240,42},{240,100});
    // Both the original segment and its opposite have two coincident
    // images. Stamping either twice would darken translucent ink.
    reference.mouse({240,42},{240,100});
    reference.mouse({240,258},{240,200});
    const auto expected=reference.s.project.doc.image(0);
    CHECK(expected.pixelColor(239,59).alpha()==102 && expected.pixelColor(239,240).alpha()==102);
    CHECK(f.s.project.doc.image(0)==expected);
    checkSymmetryHistory(f,original);
    Fixture paths;
    paths.canvas.symmetry=f.canvas.symmetry;
    paths.mouse({240,42},{240,100});
    CHECK(paths.shapes().size()==2 && paths.s.before.size()==1);
}
} // namespace
int main(int argc,char **argv) {
    QApplication app(argc,argv);
    try {
        mixedVectorTools();
        brushOverrides();
        effectHandles();
        effectSampling();
        largeBrush();
        animatedDrawingTools();
        uniformAndPressure();
        gestures();
        transformedFill();
        networkFill();
        boundaries();
        barriers();
        symmetryInStageSpace();
        symmetryWithPressure();
        coincidentCopies();
        std::cout<<"Stage-space symmetry, translucent copies, pressure, cancellation and undo passed\n";
        std::cout<<"Vector mouse, tablet, pressure, eraser, fill, history, transforms and edit guards passed\n";
    } catch (const std::exception &error) {
        std::cerr<<error.what()<<'\n';
        return 1;
    }
    return 0;
}
