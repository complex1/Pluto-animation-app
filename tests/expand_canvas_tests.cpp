#include "expand_canvas.h"
#include "store.h"
#include <QBuffer>
#include <QColorSpace>
#include <QGuiApplication>
#include <QFile>
#include <QJsonArray>
#include <QJsonObject>
#include <QJsonDocument>
#include <QTemporaryDir>
#include <iostream>
#include <limits>
#include <stdexcept>

using namespace cel;
#define CHECK(x) do { if (!(x)) throw std::runtime_error("Line "+std::to_string(__LINE__)+" " #x); } while (false)
namespace {
Surface &surface(Document &doc) {return doc.layers.first().drawings.first().artwork.first().pixels;}

QImage pattern(QSize size) {
    QImage image(size,QImage::Format_ARGB32_Premultiplied);
    image.setColorSpace(QColorSpace::SRgb);
    for (int y=0;y<size.height();++y)
        for (int x=0;x<size.width();++x)
            image.setPixel(x,y,qPremultiply(qRgba(x%256,y%256,(x+y)%256,255-(x*7+y)%127)));
    return image;
}

void sparseTilesAndScenes() {
    auto doc=Document::create(false,{519,279},24,"Wide",10);
    const auto original=pattern(doc.size);
    surface(doc).importImage(original);
    CHECK(doc.layers[0].split(4,doc.nextId++));
    CHECK(doc.addScene("Next",true));
    auto &hidden=doc.layers[0].drawings[0].artwork;
    Artwork overlay=hidden.first();
    overlay.visible=false;
    overlay.locked=true;
    hidden.append(overlay);
    const auto backup=doc;
    QString error;
    CHECK(expandCanvas(doc,{257,91,4431,208},error));
    CHECK(error.isEmpty() && doc.valid() && doc.size==QSize(5207,578));
    CHECK(doc.aperture()==QRect(257,91,519,279));
    CHECK(doc.outputSize()==original.size() && doc.activeScene==1);
    CHECK(doc.layers[0].motion.empty());
    CHECK(backup.size==original.size() && backup.image(0)==original);
    CHECK(doc.image(0)==original && doc.image(7)==original);
    const auto stage=doc.stageImage(0);
    CHECK(stage.copy(doc.aperture())==original);
    CHECK(!qAlpha(stage.pixel(256,91)) && !qAlpha(stage.pixel(776,369)));
    const auto &tiles=surface(doc).tiles;
    CHECK(tiles.size()==6);
    for (auto it=tiles.cbegin();it!=tiles.cend();++it) {
        CHECK(it->size()==surface(doc).tileRect(it.key()).size());
        for (const auto &scene:{&doc.sceneAt(0),&doc.sceneAt(1)})
            for (const auto &d:scene->layers[0].drawings)
                for (const auto &art:d.artwork)
                    CHECK(art.pixels.tiles.value(it.key()).cacheKey()==it->cacheKey());
    }
    CHECK(doc.switchScene(0) && doc.image(0)==original);
    CHECK(expandCanvas(doc,{256,0,0,256},error));
    CHECK(doc.image(0)==original && doc.aperture()==QRect(513,91,519,279));
    CHECK(expandCanvas(doc,{0,0,711,0},error));
    CHECK(doc.image(4)==original && doc.aperture()==QRect(513,91,519,279));
    CHECK(doc.addScene("Blank") && doc.valid() && surface(doc).size==doc.size);
    CHECK(surface(doc).tiles.isEmpty() && doc.image(0).size()==original.size());
}

void cameraAndHierarchy() {
    auto doc=Document::create(false,{236,180},24,"Motion",12);
    QImage ink(doc.size,QImage::Format_ARGB32_Premultiplied);
    ink.fill(Qt::transparent);
    {QPainter p(&ink);p.fillRect(95,77,32,26,Qt::green);}
    surface(doc).importImage(ink);
    auto &row=doc.layers[0];
    row.motion.tracks[PivotX].keys={{0,Key{-8}},{10,Key{3}}};
    row.motion.tracks[Rotation].keys={{0,Key{5}},{10,Key{20}}};
    row.motion.tracks[PositionY].keys={{0,Key{2}},{10,Key{-4}}};
    row.parentOffset.translate(3,-4).scale(.9,.9);
    Layer parent{doc.nextId++,"Parent",true,false,{}};
    parent.transformOnly=true;
    parent.motion.tracks[Rotation].base=12;
    row.parentId=parent.id;
    doc.layers.append(parent);
    Layer camera{doc.nextId++,"Lens",true,false,{}};
    camera.camera=true;
    camera.motion.tracks[ScaleX].base=camera.motion.tracks[ScaleY].base=90;
    camera.motion.tracks[PositionX].keys={{0,Key{7}},{10,Key{-5}}};
    camera.motion.tracks[Rotation].base=3;
    doc.layers.append(camera);
    const auto original=doc;
    QString error;
    CHECK(expandCanvas(doc,{31,60,52,91},error));
    CHECK(doc.layers.last().motion==camera.motion);
    for (int frame:{0,5,10}) {
        const QPointF a(100,85),delta(31,60);
        const auto pre=worldTransform(original,original.size,0,frame);
        const auto post=worldTransform(doc,doc.size,0,frame);
        CHECK(QLineF(pre.map(a)+delta,post.map(a+delta)).length()<1.e-7);
        CHECK(QLineF(original.cameraFrame(frame).map(a)+delta,doc.cameraFrame(frame).map(a)).length()<1.e-7);
        CHECK(doc.image(frame)==original.image(frame));
    }
}

void instancesAndVideo() {
    auto doc=Document::create(false,{200,146},12,"Inset",3);
    auto art=Document::create(false,{44,32},12,"Mark",3);
    surface(art).importImage(pattern(art.size));
    doc.symbols.append(Symbol{"source",art,art.size,art.fps});
    Layer instance{doc.nextId++,"Mark",true,false,{}};
    instance.instance.source="source";
    instance.motion.tracks[Rotation].base=20;
    doc.layers[0].parentId=instance.id;
    doc.layers.append(instance);
    const auto original=doc;
    const auto symbolFrame=doc.image(0);
    QString error;
    CHECK(expandCanvas(doc,{23,8,60,7},error));
    CHECK(doc.symbols.first().size==art.size && doc.image(0)==symbolFrame);
    const QPointF a(74,91),delta(23,8);
    const auto before=worldTransform(original,original.size,0,0);
    const auto after=worldTransform(doc,doc.size,0,0);
    CHECK(QLineF(before.map(a)+delta,after.map(a+delta)).length()<1.e-7);
    CHECK(symbolDocument(doc.symbols.first()).image(0)==art.image(0));

    auto movie=Document::create(false,{160,80},24,"Inserted footage",1);
    QByteArray bytes;
    QBuffer output(&bytes); CHECK(output.open(QIODevice::WriteOnly));
    CHECK(pattern(movie.size).save(&output,"JPEG"));
    movie.layers[0].drawings.clear();
    movie.layers[0].video=VideoTrack{movie.size,{bytes}};
    const auto originalFrame=movie.image(0);
    CHECK(expandCanvas(movie,{34,16,70,12},error));
    CHECK(movie.layers[0].video->offset==QPoint(34,16));
    CHECK(movie.layers[0].video->frames.first()==bytes && movie.image(0)==originalFrame);
    QTemporaryDir root;CHECK(root.isValid());
    Project project{movie,{},0};
    auto path=root.filePath("Movie.celproj");
    CHECK(save(path,project,error));
    const auto opened=load(path,error);
    CHECK(opened && opened->doc.aperture()==movie.aperture() && opened->doc.image(0)==originalFrame);
}

void mixedArtwork() {
    auto doc=Document::create(false,{200,146},12,"Host",4);
    auto source=Document::create(false,{44,32},12,"Mark",3);
    surface(source).importImage(pattern(source.size));
    doc.symbols.append({"source",source,source.size,source.fps});
    auto &parts=doc.layers.first().drawings.first().artwork;
    parts.resize(3);
    for (auto &part:parts) part.pixels.size=doc.size;
    parts[0].instance.source="source";
    parts[0].motion.tracks[PositionX].keys={{0,{1}},{3,{13}}};
    auto &label=parts[1].title.emplace();
    label.text="Pluto";
    label.size=14;
    label.box={5,4,50,48};
    auto &shape=parts[2].vectorArt.emplace().shapes.emplaceBack();
    shape.path.addRect(8,10,18,12);
    shape.strokeGradient=Gradient{false,{8,10},{26,22},Qt::green,Qt::red};
    parts[2].morph[{0,1}]={{0,{{26,10}}},{3,{{30,15}}}};
    CHECK(doc.valid());
    const auto original=doc;
    QString error;
    CHECK(expandCanvas(doc,{23,8,60,7},error));
    const auto &out=doc.layers.first().drawings.first().artwork;
    CHECK(out[1].title->box==QRectF(28,12,50,48));
    CHECK(out[2].morph.first()[3].value==QPointF(53,23));
    CHECK(out[2].vectorArt->shapes[0].strokeGradient->start==QPointF(31,18));
    for (int i=0;i<4;++i) CHECK(doc.image(i)==original.image(i));
}

void editableGeometry() {
    auto doc=Document::create(false,{160,120});
    VectorShape shape;
    shape.path.addRect(20,30,30,20);
    shape.gradient=Gradient{false,{20,20},{45,30},Qt::blue,Qt::red};
    Layer art{doc.nextId++,"Ribbon",true,false,{}};
    art.vectorArt=VectorArt{{shape}};
    art.morph[{0,1}]={{0,{{50,30}}},{10,{{60,40}}}};
    art.mesh=gridMesh({15,25,50,30},2,2);
    art.mesh->offsets[4]={{0,{{2,7}}}};
    Bone upper{1,0,"Upper",{20,40},{35,40}},lower{2,1,"Lower",{35,40},{50,40}};
    upper.translation={{0,{{3,4}}}};
    IK chain{2,2,{49,40},{{10,{{48,44}}}}};
    art.skeleton=Skeleton{{upper,lower},{chain}};
    doc.layers.append(art);
    Layer title{doc.nextId++,"Caption",true,false,{}};
    title.title=Title{};
    title.title->text="Sky";
    title.title->box={20,50,100,64};
    doc.layers.append(title);
    CHECK(doc.valid());
    QString error;
    CHECK(expandCanvas(doc,{17,31,0,0},error));
    const auto &moved=doc.layers[1];
    const auto &path=moved.vectorArt->shapes.first();
    const QPointF shift(17,31);
    CHECK(path.path.boundingRect()==shape.path.boundingRect().translated(shift));
    CHECK(path.gradient->start==shape.gradient->start+shift && path.gradient->end==shape.gradient->end+shift);
    CHECK(moved.morph.first()[10].value==QPointF(60,40)+shift);
    CHECK(moved.mesh->vertices[4]==art.mesh->vertices[4]+shift && moved.mesh->offsets==art.mesh->offsets);
    CHECK(moved.skeleton->bones.first().head==upper.head+shift);
    CHECK(moved.skeleton->bones.last().tail==lower.tail+shift);
    CHECK(moved.skeleton->bones.first().translation==upper.translation);
    const auto &ik=moved.skeleton->chains.first();
    CHECK(ik.target==chain.target+shift && ik.keys[10].value==chain.keys[10].value+shift);
    CHECK(doc.layers[2].title->box==title.title->box.translated(shift));
}

void storedAperture() {
    QTemporaryDir folder;
    CHECK(folder.isValid());
    Project project{Document::create(false,{320,180}),{},0};
    QString error;
    auto header=[&](QString path){
        QFile file(path+"/manifest.json");
        CHECK(file.open(QIODevice::ReadOnly));
        return QJsonDocument::fromJson(file.readAll()).object();
    };
    const auto small=folder.filePath("standard.celproj");
    CHECK(save(small,project,error));
    CHECK(header(small)["schema"].toInt()==16 && !header(small).contains("cameraRect"));
    auto expanded=Project{project.doc,{},0};
    CHECK(expandCanvas(expanded.doc,{100,25,6000,0},error));
    const auto path=folder.filePath("expanded.celproj");
    CHECK(save(path,expanded,error));
    const auto json=header(path);
    CHECK(json["schema"].toInt()==17 && json["cameraRect"].toArray()==QJsonArray({100,25,320,180}));
    const auto read=load(path,error);
    CHECK(read && !read->legacy && read->doc.aperture()==expanded.doc.aperture());
    auto rejected=[&](QJsonObject contents){
        QFile file(path+"/manifest.json");
        CHECK(file.open(QIODevice::WriteOnly|QIODevice::Truncate));
        CHECK(file.write(QJsonDocument(contents).toJson())>0);
        file.close();
        CHECK(!load(path,error));
    };
    for (const auto &rect:{QJsonArray{},QJsonArray{-1,0,320,180},QJsonArray{0,0,4097,180},
                          QJsonArray{6400,0,320,180},QJsonArray{100,26,320,180}}) {
        auto invalid=json;
        invalid["cameraRect"]=rect;
        rejected(invalid);
    }
    auto invalid=json;
    invalid.remove("cameraRect");
    rejected(invalid);
    invalid=json;
    invalid["schema"]=16;
    rejected(invalid);
}

void cropAndBackground() {
    auto doc=Document::create(false,{519,279},12,"Crop",10);
    const auto original=pattern(doc.size);
    surface(doc).importImage(original);
    CHECK(doc.addScene("Twin",true));
    QString error;
    CHECK(expandCanvas(doc,{12,18,20,30},error));
    CHECK(!cropCanvas(doc,{0,0,551,0},error));
    CHECK(!cropCanvas(doc,{0,0,540,0},error));
    CHECK(cropCanvas(doc,{12,18,20,30},error));
    CHECK(!doc.expanded() && doc.image(0)==original);
    CHECK(cropCanvas(doc,{257,5,13,24},error));
    const auto expected=original.copy(257,5,249,250);
    CHECK(doc.valid() && doc.image(0)==expected);
    CHECK(doc.switchScene(0) && doc.image(0)==expected);

    auto shot=Document::create(false,{180,100});
    shot.background=Qt::red;
    Layer camera{shot.nextId++,"Camera",true,false,{}};
    camera.camera=true;
    camera.motion.tracks[PositionX].base=65;
    shot.layers.prepend(camera);
    CHECK(shot.image(0).pixelColor(168,42)==Qt::red);
    shot.infiniteBackground=false;
    CHECK(shot.image(0).pixelColor(168,42).alpha()==0);
    shot.layers[0].motion.tracks[Rotation].keys={{0,Key{8}},{10,Key{28}}};
    const auto before=shot.cameraFrame(5);
    CHECK(cropCanvas(shot,{10,15,35,4},error));
    const auto position=shot.cameraFrame(5).map(QPointF(72,40));
    CHECK(QLineF(position,before.map(QPointF(82,55))-QPointF(10,15)).length()<1e-6);
    shot.includeBackgroundInSymbols=false;
    Project project{shot,{},0};
    QTemporaryDir temp;
    const auto path=temp.filePath("crop.celproj");
    CHECK(save(path,project,error));
    const auto copy=load(path,error);
    CHECK(copy && !copy->doc.infiniteBackground && !copy->doc.includeBackgroundInSymbols);
}

void guardrails() {
    auto doc=Document::create(false,{240,160});
    QString error;
    CHECK(!expandCanvas(doc,{},error) && !error.isEmpty());
    CHECK(!expandCanvas(doc,{-1,7,6,8},error));
    CHECK(!expandCanvas(doc,{std::numeric_limits<int>::max(),0,10,0},error));
    CHECK(!expandCanvas(doc,{0,0,10000,10000},error));
    CHECK(doc.size==QSize(240,160) && !doc.expanded());
    doc.layers[0].motion.tracks[PivotX].base=channelMax(PivotX);
    CHECK(!expandCanvas(doc,{1,0,0,0},error));
    CHECK(doc.size==QSize(240,160) && !doc.expanded());
    // Each tile becomes two distinct image objects across a tile boundary.
    // The edited revision cannot fit in the store. Keep the original intact.
    auto dense=Document::create(false,{TileEdge,1},24,"Overflow",MaxObjects/2+1);
    auto &row=dense.layers[0];
    row.drawings.clear();
    for (int f=0;f<dense.length;++f) {
        auto drawing=dense.blankDrawing(f,f+1);
        QImage strip(dense.size,QImage::Format_ARGB32_Premultiplied);
        strip.fill(qRgb(f>>8,f&255,0));
        strip.setPixel(TileEdge-1,0,qRgb(f>>8,f&255,255));
        drawing.artwork.first().pixels.tiles[0]=strip;
        row.drawings.append(drawing);
    }
    CHECK(fitsStorage(dense,error));
    CHECK(!expandCanvas(dense,{128,0,0,0},error) && error.contains("tiles"));
    CHECK(!dense.expanded() && dense.size==QSize(TileEdge,1) && dense.valid());
}
}
int main(int argc,char **argv) {
    QGuiApplication app(argc,argv);
    try {
        sparseTilesAndScenes();
        cameraAndHierarchy();
        instancesAndVideo();
        mixedArtwork();
        editableGeometry();
        storedAperture();
        cropAndBackground();
        guardrails();
        std::cout<<"Canvas expansion, tile sharing, all scenes, camera, parenting, symbols, footage, geometry and limits passed\n";
    } catch (const std::exception &e) {std::cerr<<e.what()<<'\n';return 1;}
}
