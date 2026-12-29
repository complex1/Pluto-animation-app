#include "psd_document.h"
#include "psd_animation.h"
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

void projectArchive() {
    auto doc=Document::create(false,{80,48},24,"Editable",8);
    auto &art=doc.layers.first();
    art.drawings[0].artwork[0].pixels.importImage(solid(doc.size,Qt::yellow));
    art.motion.tracks[PositionX].keys={{1,{2}},{6,{21}}};
    art.effects.append(makeEffect(Fx::Blur));
    Layer type{doc.nextId++,"Lettering",false,false,{}};
    Title title;
    title.text="Keep hidden";title.box=QRectF(0,0,80,42);title.size=10;
    type.title=title;
    doc.layers.prepend(type);
    doc.audio.append(AudioClip{"Cue",QByteArray(120,35),0,0,60});
    CHECK(doc.addScene("Second",true) && doc.valid());
    QTemporaryDir dir;
    const auto path=dir.filePath("Editable.psd");
    QString error;
    for (const auto mode:{PsdOutput::EditableFrames,PsdOutput::EditableVideo}) {
        CHECK(writePsdAnimation(doc,2,4,mode,path,error));
        auto file=readPsd(path,error);
        CHECK(file && !file->source.isEmpty() && separatePsdExposures(*file));
        CHECK(file->layers.size()==3);
        const auto visible=psdDocument(*file,false,"External",error);
        CHECK(visible && visible->layers.size()==1 && visible->audio.isEmpty());
        const auto restored=restorePsdSource(*file,error);
        CHECK(restored && restored->length==8 && restored->fps==24 && restored->sceneCount()==2);
        CHECK(restored->activeScene==doc.activeScene && restored->audio==doc.audio);
        CHECK(restored->layers[0].title==title && !restored->layers[0].visible);
        CHECK(restored->layers.last().motion.tracks[PositionX].keys==doc.layers.last().motion.tracks[PositionX].keys);
        CHECK(restored->image(6)==doc.image(6) && restored->layers.last().effects==doc.layers.last().effects);
        auto corrupt=*file;
        corrupt.source[32]^=1;
        CHECK(!restorePsdSource(corrupt,error) && !error.isEmpty());
        CHECK(psdDocument(corrupt,false,"Fallback",error));
        corrupt.source.truncate(30);
        CHECK(!restorePsdSource(corrupt,error) && !error.isEmpty());
    }
    CHECK(writePsdAnimation(doc,2,4,PsdOutput::Frames,path,error));
    const auto rendered=readPsd(path,error);
    CHECK(rendered && rendered->source.isEmpty() && !restorePsdSource(*rendered,error));
}

void editableObjects() {
    const auto blue=solid({40,30},Qt::blue);
    auto file=mergedPsd(blue,"Paper");
    auto &layer=file.layers.first();
    layer.unmasked=blue;
    layer.mask=QImage(blue.size(),QImage::Format_Alpha8);
    layer.mask.fill(0);
    for (int y=0;y<blue.height();++y) memset(layer.mask.scanLine(y),192,20);
    QString error;
    const auto editable=[&]{return psdDocument(file,false,"Conversion",error,nullptr,0,false,{},true);};
    auto pixels=editable();
    CHECK(pixels && pixels->layers[0].at(0)->artwork.size()==2);
    CHECK(pixels->image(0).pixelColor(5,5).alpha()==192 && pixels->image(0).pixelColor(25,5).alpha()==0);
    auto &children=pixels->layers[0].drawings.first().artwork;
    children[0].stack.clipped=false;
    CHECK(pixels->image(0).pixelColor(25,5)==Qt::blue);
    layer.vectorMask=QPainterPath{};
    layer.vectorMask->addRect(0,0,40,15);
    auto combined=editable();
    CHECK(combined && combined->layers[0].at(0)->artwork.size()==4);
    CHECK(combined->image(0).pixelColor(5,5).alpha()==192 && combined->image(0).pixelColor(5,24).alpha()==0);
    CHECK(combined->image(0).pixelColor(25,5).alpha()==0);
    layer.mask={};layer.unmasked={};layer.vectorMask.reset();
    auto art=Document::create(false,{16,12},24,"Placed",1);
    art.layers={paint(art,"Half",{0,0,8,12},Qt::red),paint(art,"Whole",{0,0,16,12},Qt::green)};
    layer.smart=true;
    layer.embedded=encodePsd(psdFrame(art,0),error);
    layer.corners={{5,4},{21,4},{21,16},{5,16}};
    layer.smartId="Design";
    auto placed=editable();
    CHECK(placed && placed->symbols.size()==1 && placed->symbols.first().scene.layers.size()==2);
    CHECK(placed->image(0).pixelColor(6,5)==Qt::red && placed->image(0).pixelColor(19,5)==Qt::green);
    layer.filters.append(makeEffect(Fx::Blur));
    auto twin=layer;
    twin.corners.translate(16,0);
    file.layers.append(twin);
    placed=editable();
    CHECK(placed && placed->symbols.size()==1 && placed->layers[0].instance.source==placed->layers[1].instance.source);
    CHECK(placed->layers[0].effects==twin.filters);
    file.layers.last().embedded.clear();
    file.layers.last().smartId.clear();
    placed=editable();
    CHECK(placed && placed->symbols.size()==2 && placed->layers[1].effects.isEmpty());
    file=mergedPsd(blue,"Runs");
    Title t;
    t.text="One";t.size=10;t.box=QRectF(0,0,32,20);
    file.layers.first().spans.append(t);
    t.text="Two";t.bold=true;
    file.layers.first().spans.append(t);
    file.layers.first().textWarp="warpArch";
    file.layers.first().bend=32;
    const auto runs=editable();
    CHECK(runs && runs->layers.first().effects.first().type==Fx::Warp);
    const auto &parts=runs->layers.first().drawings.first().artwork;
    CHECK(parts.size()==2 && parts[1].title->bold && parts[1].title->box.left()>parts[0].title->box.left());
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

void selectivePlacement() {
    auto host=Document::create(false,{48,32},12,"Unrelated",17);
    host.layers={paint(host,"Existing",{0,0,48,32},Qt::green)};
    auto original=host.image(0);
    PsdFile file;
    file.size=host.size;
    file.layers={{"Body",{},{},{0,true,false,false,Blend::PassThrough}},
                 {"Face",{},{},{1,true}},
                 {"Light",solid({12,12},Qt::red),{5,6},{2,false,false,true}},
                 {"Tone",solid({12,12},Qt::yellow),{5,6},{2,false,false,true}},
                 {"Base",solid({5,5},Qt::white),{5,6},{2}},
                 {"Spare",solid({12,12},Qt::black),{5,6},{2},.5,false,true,true},
                 {"Backdrop",solid(host.size,Qt::blue),{}}};
    QString error;
    auto next=psdDocument(file,false,"Picked",error,&host,4,false,QVector<int>{5,4,2,2});
    CHECK(next && next->valid() && next->layers.size()==7);
    CHECK(next->name==host.name && next->length==17 && next->fps==12);
    CHECK(next->layers[1].stack.blend==Blend::PassThrough && next->layers[2].name=="Face");
    CHECK(next->layers[3].stack.clipped && next->layers[3].stack.depth==3 && next->layers[4].name=="Base");
    const auto &spare=next->layers[5];
    CHECK(spare.locked && spare.alphaLocked && !spare.visible && spare.opacity==.5);
    CHECK(spare.at(16) && !spare.at(3));
    CHECK(next->image(3)==original && next->image(4).pixelColor(5,6)==Qt::red);
    CHECK(next->image(4).pixelColor(10,10)==Qt::green);
    CHECK(host.layers.size()==1 && host.image(4)==original);
    CHECK(selectedPsdLayers(file,{2,6}).warnings.join(" ").contains("Clipping"));
    auto detached=psdDocument(file,false,"Picked",error,&host,4,false,QVector<int>{2,6});
    CHECK(detached && !detached->layers[3].stack.clipped && detached->image(4).pixelColor(10,10)==Qt::red);
    CHECK(file.layers[2].stack.clipped);
    // A lone clipped row at the root must not bind to the host's existing ink.
    file.layers={file.layers[2],file.layers[4]};
    for (auto &row:file.layers) row.stack.depth=0;
    auto single=psdDocument(file,false,"Picked",error,&host,4,false,QVector<int>{0});
    CHECK(single && single->layers.size()==2 && single->layers[0].name=="Light" && !single->layers[0].stack.clipped);
    CHECK(!psdDocument(file,false,"Picked",error,&host,4,false,QVector<int>{}));
    CHECK(!psdDocument(file,false,"Picked",error,&host,4,false,QVector<int>{-1,0}));
    CHECK(!psdDocument(file,false,"Picked",error,&host,4,false,QVector<int>{2}));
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
        {
            auto doc=Document::create(false,{24,24},24,"Ball",4);
            auto &layer=doc.layers.first();
            QImage red=solid({24,24},Qt::red);
            layer.drawings[0].artwork[0].pixels.importImage(red);
            layer.motion.tracks[PositionX].keys={{0,{0}},{3,{12}}};
            QTemporaryDir folder;
            QString error;
            for (auto mode:{PsdOutput::Frames,PsdOutput::Video,PsdOutput::LayeredZip}) {
                const auto path=folder.filePath(mode==PsdOutput::LayeredZip?"frames.zip":"animation.psd");
                CHECK(writePsdAnimation(doc,0,3,mode,path,error));
                if (mode==PsdOutput::LayeredZip) {
                    QFile zip(path);
                    CHECK(zip.open(QIODevice::ReadOnly) && zip.readAll().contains("frame-000004.psd"));
                    continue;
                }
                const auto psd=readPsd(path,error);
                CHECK(psd && psd->duration>0 && separatePsdExposures(*psd));
                const auto placed=psdDocument(*psd,false,"Animation",error,&doc,1);
                CHECK(placed && placed->layers.first().drawings.size()==4 && placed->length==5);
                CHECK(!placed->layers.first().at(0) && placed->layers.first().at(4));
            }
        }
        projectArchive();
        editableObjects();
        nativeLayers();
        placement();
        selectivePlacement();
        animation();
        masksAndArtwork();
        std::cout<<"PSD project, placement, undo, layer structure, camera, rig, opacity, mask and file checks passed\n";
    } catch (const std::exception &e) {std::cerr<<e.what()<<'\n';return 1;}
}
