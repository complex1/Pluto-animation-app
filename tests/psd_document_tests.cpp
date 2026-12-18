#include "psd_document.h"
#include "session.h"
#include <QtWidgets>
#include <iostream>

using namespace cel;
#define CHECK(test) do { if (!(test)) throw std::runtime_error("Line "+std::to_string(__LINE__)+" " #test); } while (false)
namespace {
QImage solid(QSize size,QColor color) {
    QImage image(size,QImage::Format_ARGB32_Premultiplied);
    image.fill(color);
    return image;
}

Layer paint(Document &doc,QString name,QRect bounds,QColor color,int depth=0) {
    Layer row{doc.nextId++,name,true,false,{doc.blankDrawing(0,doc.length)}};
    row.stack.depth=depth;
    auto image=solid(doc.size,Qt::transparent);
    { QPainter p(&image);p.fillRect(bounds,color); }
    row.drawings.first().artwork.first().pixels.importImage(image);
    return row;
}

PsdFile roundTrip(const Document &doc,int frame=0) {
    CHECK(doc.valid());
    const auto file=psdFrame(doc,frame);
    CHECK(!file.layers.isEmpty() && file.composite==doc.image(frame));
    QString error;
    auto data=encodePsd(file,error);
    CHECK(!data.isEmpty() && error.isEmpty());
    auto loaded=decodePsd(data,error);
    CHECK(loaded && loaded->layers.size()==file.layers.size() && loaded->layersError.isEmpty());
    CHECK(!comparePsd(file.composite,loaded->composite).maximum);
    auto edit=psdDocument(*loaded,false,doc.name,error);
    CHECK(edit && edit->valid());
    const auto result=comparePsd(file.composite,edit->image(0));
    if (result.changed) qWarning()<<"Round trip"<<doc.name<<result.changed<<result.maximum<<file.warnings;
    CHECK(result.changed==0);
    auto flat=psdDocument(*loaded,true,doc.name,error);
    CHECK(flat && flat->layers.size()==1 && comparePsd(flat->image(0),file.composite).maximum==0);
    return file;
}

void nativeLayers() {
    auto doc=Document::create(false,{513,280},24,"River",90);
    Layer folder{doc.nextId++,"水 · River",true,false,{}};
    folder.stack={0,true,true,false,Blend::PassThrough};
    auto top=paint(doc,"Ripple",{224,247,47,32},QColor(130,190,250,120),1);
    top.stack.blend=Blend::Screen;
    top.alphaLocked=true;
    top.opacity=.67;
    auto alt=paint(doc,"Alternate",{510,277,3,3},Qt::yellow,1);
    alt.visible=false;
    alt.locked=true;
    auto base=paint(doc,"Reeds",{240,220,80,60},QColor(40,90,140,180));
    doc.layers={folder,top,alt,base};
    auto file=roundTrip(doc);
    CHECK(file.layers.size()==4 && file.layers[0].stack==folder.stack);
    CHECK(file.layers[1].image.size()==QSize(47,32) && file.layers[1].offset==QPoint(224,247));
    CHECK(file.layers[1].alphaLocked && file.layers[1].stack.blend==Blend::Screen);
    CHECK(file.layers[2].image.pixelColor(0,0)==Qt::yellow && !file.layers[2].visible && file.layers[2].locked);
    CHECK(file.composite.pixelColor(512,279).alpha()==0);

    QTemporaryDir dir;
    QString error;
    auto path=dir.filePath("River.psd");
    CHECK(writePsd(path,file,error));
    const auto loaded=readPsd(path,error);
    CHECK(loaded && loaded->layers[0].name==folder.name);
    CHECK(!writePsd(path,PsdFile{},error) && readPsd(path,error));
    auto imported=psdDocument(*loaded,false,"River",error);
    CHECK(imported && imported->layers[1].alphaLocked && imported->layers[2].locked);
    Project project{*imported,{},0};
    CHECK(save(dir.filePath("River.celproj"),project,error));
    const auto saved=load(dir.filePath("River.celproj"),error);
    CHECK(saved && saved->doc.image(0)==imported->image(0));
    imported->layers[2].visible=true;
    CHECK(imported->image(0).pixelColor(512,279)==Qt::yellow);
    CHECK(!readPsd(dir.filePath("missing"),error) && !error.isEmpty());
    CHECK(psdFrame(doc,doc.length).layers.isEmpty());
}

void placement() {
    PsdFile file;
    file.size={16,12};
    file.layers={{"Offset",solid({10,6},Qt::red),{-3,2}},{"Empty",{},{}}};
    QString error;
    auto native=psdDocument(file,false,"Patch",error);
    CHECK(native && native->size==file.size);
    CHECK(native->image(0).pixelColor(6,2)==Qt::red && !native->image(0).pixelColor(7,2).alpha());
    CHECK(!psdDocument(file,true,"Patch",error));
    auto host=Document::create(false,{32,24},24,"Host",42);
    Session session{{host,{},0},{0,10,0},{},{},{},{}};
    auto next=psdDocument(file,false,"Patch",error,&host,10);
    CHECK(next && next->layers.size()==4 && next->layers[0].stack.group);
    CHECK(next->layers[1].stack.depth==1 && next->layers[1].at(41) && !next->layers[1].at(9));
    CHECK(next->image(10).pixelColor(8,8)==Qt::red && !next->image(10).pixelColor(7,8).alpha());
    CHECK(session.commit(*next,{0,10,0}) && session.history(true) && !session.dirty());
    CHECK(session.project.doc.layers.size()==1 && session.history(false) && session.project.doc.layers.size()==4);
    auto fit=psdDocument(file,false,"Patch",error,&host,10,true);
    CHECK(fit && fit->image(41).pixelColor(1,6)==Qt::red && !fit->image(41).pixelColor(20,6).alpha());
    CHECK(!psdDocument(file,false,"Patch",error,&host,host.length));
    file.composite=native->image(0);
    file.layers.resize(MaxLayers+1);
    CHECK(!psdDocument(file,false,"Large",error) && !error.isEmpty());
    CHECK(psdDocument(file,true,"Large",error));
    file.layers.clear();
    file.layersError="Bad layer data";
    CHECK(!psdDocument(file,false,"Broken",error) && error==file.layersError);
    CHECK(psdDocument(file,true,"Merged",error));
}

void animation() {
    auto doc=Document::create(false,{160,96},24,"Motion",36);
    auto block=paint(doc,"Block",{20,16,31,24},Qt::red);
    block.motion.tracks[Opacity].base=50;
    auto noise=makeEffect(Fx::Noise);
    noise.params[0].base=Opacity;
    noise.params[1].base=1;
    noise.params[2].base=noise.params[3].base=25;
    block.effects={noise};
    doc.layers={block};
    CHECK(qRound(roundTrip(doc).layers[0].opacity*255)==64);
    doc.layers[0].motion.tracks[PositionX].keys={{0,Key{0}},{10,Key{40}}};
    Layer camera{doc.nextId++,"Lens",true,false,{}};
    camera.camera=true;
    camera.motion.tracks[PositionY].base=10;
    doc.layers.prepend(camera);
    auto moved=roundTrip(doc,10);
    CHECK(moved.layers.size()==1 && moved.layers[0].offset==QPoint(60,6));
    CHECK(qRound(moved.layers[0].opacity*255)==64 && !moved.warnings.isEmpty());
    doc.layers[1].effects.append(makeEffect(Fx::Blur));
    CHECK(roundTrip(doc,10).warnings.join(" ").contains("effects"));

    Layer group{doc.nextId++,"Arm",true,false,{}};
    group.stack.group=true;
    Bone elbow{1,0,"Elbow",{40,48},{80,48}};
    elbow.rotation.keys={{0,Key{0}},{12,Key{90}}};
    group.skeleton=Skeleton{{elbow},{}};
    auto cuff=paint(doc,"Cuff",{65,43,10,10},Qt::blue,1);
    cuff.binding={BindMode::Rigid,{1}};
    doc.layers={group,cuff};
    const auto posed=roundTrip(doc,12);
    CHECK(posed.layers[1].image.pixelColor(5,5)==Qt::blue && posed.layers[1].offset==QPoint(35,73));
    CHECK(posed.warnings.join(" ").contains("rig"));
}

void masksAndArtwork() {
    auto doc=Document::create(false,{100,80},24,"Clip",2);
    auto color=paint(doc,"Color",{0,0,100,80},Qt::red);
    auto mask=paint(doc,"Base",{20,20,60,40},Qt::white);
    color.stack.clipped=true;
    doc.layers={color,mask};
    CHECK(roundTrip(doc).layers[0].stack.clipped);
    doc.background=Qt::green;
    doc.layers[0].stack.blend=Blend::Multiply;
    for (Mask m:{Mask::Hide,Mask::Invert}) {
        doc.layers[1].stack.mask=m;
        auto masked=roundTrip(doc);
        CHECK(masked.layers.size()==2 && masked.layers.last().locked && !masked.warnings.isEmpty());
    }
    auto &drawing=mask.drawings.first();
    auto ink=color.drawings.first().artwork.first();
    ink.name="Dots";
    ink.opacity=.75;
    drawing.artwork.prepend(ink);
    doc.layers={mask};
    const auto expanded=roundTrip(doc);
    CHECK(expanded.layers.size()==4 && expanded.layers[0].stack.group);
    CHECK(expanded.layers[1].name=="Dots" && expanded.layers[1].stack.depth==1);

    Layer group{doc.nextId++,"Folder",true,false,{}};
    group.stack.group=true;
    group.effects={makeEffect(Fx::Blur)};
    mask.stack.depth=1;
    doc.layers={group,mask};
    CHECK(roundTrip(doc).layers.size()==2);
    doc.background=QColor();
    group.effects.clear();
    Layer reference{doc.nextId++,"Reference",true,false,{}};
    reference.stack.depth=1;
    reference.video=VideoTrack{doc.size,{"reference"}};
    reference.referenceOnly=true;
    doc.layers={group,reference};
    CHECK(roundTrip(doc).layers.last().image.isNull());
}
}
int main(int argc,char **argv) {
    QApplication app(argc,argv);
    try {
        nativeLayers();
        placement();
        animation();
        masksAndArtwork();
        std::cout<<"PSD project, placement, undo, layer structure, camera, rig, opacity, mask and file checks passed\n";
    } catch (const std::exception &e) {std::cerr<<e.what()<<'\n';return 1;}
}
