#include "mesh_editor.h"
#include "store.h"
#include <QtWidgets>
#include <iostream>
#include <stdexcept>

using namespace cel;
namespace {
#define CHECK(expr) do { if (!(expr)) throw std::runtime_error("Line "+std::to_string(__LINE__)+" " #expr); } while (false)
QImage artwork(QSize size) {
    QImage source(size,QImage::Format_ARGB32_Premultiplied);
    source.fill(Qt::transparent);
    QPainter p(&source);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(Qt::NoPen);
    QLinearGradient g(0,0,size.width(),size.height());
    g.setColorAt(0,QColor("#fe7341"));
    g.setColorAt(1,QColor(220,67,135,152));
    p.setBrush(g);
    p.drawEllipse(source.rect().adjusted(2,2,-2,-2));
    p.setBrush(Qt::white);
    p.drawEllipse(27,39,18,12);
    return source;
}
void regeneration() {
    auto mesh=gridMesh({0,0,100,100},2,2);
    mesh.offsets[4]={{0,{{0,0},Ease::Custom,{.21,.4,.7,1.2,true}}},{15,{{16,8}}}};
    CHECK(validMesh(mesh));
    const auto dense=regenerateMesh(mesh,{0,0,100,100},4,4);
    CHECK(dense && dense->offsets.value(12)==mesh.offsets.value(4));
    CHECK(dense->offsets.value(11).first().curve==mesh.offsets.value(4).first().curve);
    for (int frame:{0,6,15}) {
        const auto delta=pointAt(mesh.offsets.value(4),frame);
        CHECK(QLineF(meshPose(*dense,frame).at(11),QPointF(25,50)+delta*.5).length()<1.e-6);
    }
    const auto sparse=regenerateMesh(mesh,{0,0,100,100},1,1);
    CHECK(sparse && sparse->vertices.size()==5 && sparse->triangles.size()==4);
    CHECK(sparse->offsets.value(4)==mesh.offsets.value(4));
    mesh.vertices[4]={55,48};
    const auto shifted=regenerateMesh(mesh,{0,0,100,100},3,3);
    CHECK(shifted && shifted->vertices.last()==mesh.vertices.at(4));
    CHECK(shifted->offsets.value(16)==mesh.offsets.value(4));
    CHECK(decodeMesh(encodeMesh(*shifted))==shifted);
    CHECK(!regenerateMesh(mesh,{0,0,100,100},63,63));
}
void raster() {
    const QSize size(192,144);
    auto source=artwork(size);
    const auto mesh=gridMesh(source.rect(),7,11);
    CHECK(validMesh(mesh) && mesh.vertices.size()==8*12 && mesh.triangles.size()==7*11*2);
    CHECK(warpMesh(source,mesh,mesh.vertices,size)==source);
    CHECK(warpMesh(source,mesh,{},size).isNull());
    // Mesh textures use the drawing canvas limit even if the final camera
    // output still fits into the smaller video size.
    CHECK(warpMesh(source,mesh,mesh.vertices,{MaxCanvasDimension+1,12}).isNull());
    CHECK(warpMesh(source,mesh,mesh.vertices,{MaxCanvasDimension,2049}).isNull());
    auto distant=mesh.vertices;
    for (auto &point:distant) point+=QPointF(MaxDimension+1,0);
    const auto wide=warpMesh(source,mesh,distant,{MaxCanvasDimension,size.height()});
    CHECK(wide.copy(MaxDimension+1,0,size.width(),size.height())==source);
    auto degenerate=mesh.vertices;
    degenerate.fill(QPointF(2,2));
    CHECK(warpMesh(source,mesh,degenerate,size).pixel(2,2)==0);
    degenerate[1].setX(qQNaN());
    CHECK(warpMesh(source,mesh,degenerate,size).isNull());
    auto shifted=mesh.vertices;
    for (auto &p : shifted) p+=QPointF(25,19);
    const auto translated=warpMesh(source,mesh,shifted,{300,220});
    CHECK(translated.copy(25,19,size.width(),size.height())==source);
    CHECK(translated.pixel(8,3)==0);
    auto mirrored=mesh.vertices;
    for (auto &p : mirrored) p.setX(size.width()-p.x());
    auto reflected=warpMesh(source,mesh,mirrored,size);
    for (int x=0;x<size.width();++x) for (int y=0;y<size.height();++y)
        CHECK(source.pixel(x,y)==reflected.pixel(size.width()-x-1,y));
    // Internal edges pass through pixel centers. Every shared sample is
    // covered once even after moving points in both directions.
    source.fill(QColor(41,174,231,98));
    const auto square=gridMesh(source.rect(),6,4);
    auto points=square.vertices;
    for (int j=1;j<4;++j) for (int i=1;i<6;++i)
        points[j*7+i]+=QPointF(7.5*(j%2 ? 1:-1),4.5*(i%2 ? 1:-1));
    CHECK(warpMesh(source,square,points,size)==source);
    auto upsample=square.vertices;
    for (auto &p : upsample) p*=2;
    QImage expected(size*2,source.format());
    expected.fill(source.pixel(0,0));
    CHECK(warpMesh(source,square,upsample,size*2)==expected);
    auto half=gridMesh(source.rect(),1,1);
    half.triangles.removeFirst();
    auto cut=warpMesh(source,half,half.vertices,size);
    CHECK(cut.pixel(9,120)==source.pixel(9,120) && cut.pixel(185,10)==0);
    // Interpolation takes place in premultiplied space. The middle pixel
    // must stay red when filtered against transparent black.
    QImage tiny(2,1,source.format());
    tiny.fill(Qt::transparent);tiny.setPixelColor(0,0,Qt::red);
    auto pair=gridMesh(tiny.rect(),1,1);
    auto stretch=gridMesh({0,0,3,1},1,1);
    const auto smoothed=warpMesh(tiny,pair,stretch.vertices,{3,1});
    CHECK(smoothed.pixel(1,0)==qRgba(128,0,0,128));
}

void data() {
    CHECK(!validMesh(gridMesh({0,0,20,20},0,3)));
    CHECK(!validMesh(gridMesh({0,0,20,20},90,90)));
    CHECK(!validMesh(gridMesh({0,0,0,20},3,3)));
    auto mesh=gridMesh({7,4,160,90},6,2);
    mesh.offsets[10]={{0,{{0,0},Ease::Linear}},{16,{{24,-30},Ease::Hold}},{30,{{-9,12},Ease::Sine}}};
    mesh.offsets[2].insert(40,{{-.3125,3.125}});
    CHECK(validMesh(mesh));
    CHECK(meshFrames(mesh)==QVector<int>({0,16,30,40}));
    CHECK(meshPose(mesh,8).at(10)==mesh.vertices.at(10)+QPointF(12,-15));
    CHECK(meshPose(mesh,24).at(10)==mesh.vertices.at(10)+QPointF(24,-30));
    const auto encoded=encodeMesh(mesh);
    const auto reloaded=decodeMesh(QJsonDocument::fromJson(QJsonDocument(encoded).toJson()).object());
    CHECK(reloaded && *reloaded==mesh);
    const auto original=artwork({190,120});
    for (int frame : {12,30,2,15,4,11,0,40}) {
        auto warped=warpMesh(original,mesh,meshPose(mesh,frame),original.size());
        CHECK(warped==warpMesh(original,*reloaded,meshPose(*reloaded,frame),original.size()));
    }
    auto invalid=encoded;
    invalid["triangles"]=QJsonArray{QJsonArray{0,1,2}};
    CHECK(!decodeMesh(invalid)); // collinear
    invalid["triangles"]=QJsonArray{QJsonArray{0,1,7},QJsonArray{7,1,0}};
    CHECK(!decodeMesh(invalid)); // same triangle twice
    invalid["triangles"]=QJsonArray{QJsonArray{0,1,1000}};
    CHECK(!decodeMesh(invalid));
    invalid=encoded;
    auto keys=invalid["offsets"].toArray();
    keys.append(keys.at(0));
    invalid["offsets"]=keys;
    CHECK(!decodeMesh(invalid));
    for (const auto &key : {QJsonArray{MaxFrames,0,0,0},QJsonArray{0,1,2,17},QJsonArray{0,1,"x",0},
                          QJsonArray{-2,0,0,0},QJsonArray{0,5.e8,0,0}}) {
        invalid["offsets"]=QJsonArray{QJsonArray{0,QJsonArray{key}}};
        CHECK(!decodeMesh(invalid));
    }
    mesh.vertices[0].setX(qQNaN());
    CHECK(!validMesh(mesh));
}

void compositing() {
    for (bool vector : {false,true}) {
        auto doc=Document::create(false,{400,290},24,"Sleeve",36);
        auto &layer=doc.layers[0];
        if (vector) {
            VectorShape shape;
            shape.path.addRoundedRect(101,68,205,126,23,23);
            shape.fill=QColor("#9951dbea");
            shape.stroke=QColor("#fff4a8");
            layer.vectorArt=VectorArt{{shape}};
            layer.drawings.clear();
        } else {
            QImage ink(doc.size,QImage::Format_ARGB32_Premultiplied);
            ink.fill(Qt::transparent);
            QPainter p(&ink);
            p.drawImage(99,69,artwork({214,134}));
            p.end();
            layer.drawings[0].artwork[0].pixels.importImage(ink);
        }
        CHECK(doc.valid());
        const auto original=doc.image(0);
        CHECK(original.pixelColor(208,105).alpha()>0);
        // The mesh covers part of two rendering tiles. The compositor
        // translates its occupied patch back into stage coordinates.
        layer.mesh=gridMesh({81,49,241,173},4,3);
        auto &mesh=*layer.mesh;
        mesh.offsets[7]={{0,{{},Ease::Linear}},{18,{{24,36},Ease::Hold}}};
        mesh.offsets[12]={{0,{{},Ease::Sine}},{20,{{-8,16},Ease::Hold}}};
        layer.motion.tracks[PositionX].keys={{0,Key{0}},{20,Key{20}}};
        CHECK(doc.valid() && doc.image(0)==original);
        QTemporaryDir dir;
        Project project{doc,{},0};
        QString error;
        CHECK(dir.isValid() && save(dir.path(),project,error));
        auto reopened=load(dir.path(),error);
        CHECK(reopened && reopened->doc.layers[0].mesh==layer.mesh);
        for (int f : {10,19,2,0,18,34,5}) {
            auto placed=meshPose(mesh,f);
            for (auto &p : placed) p+=QPointF(std::min(f,20),0);
            auto expected=warpMesh(original,mesh,placed,doc.size);
            const auto actual=doc.image(f);
            CHECK(actual==expected);
            CHECK(reopened->doc.image(f)==actual);
        }
    }
}

void drag(QWidget *w,QPointF a,QPointF b) {
    auto send=[&](QEvent::Type type, QPointF position) {
        QMouseEvent event(type,position,w->mapToGlobal(position),
            type==QEvent::MouseMove?Qt::NoButton:Qt::LeftButton,
            type==QEvent::MouseButtonRelease?Qt::NoButton:Qt::LeftButton,Qt::NoModifier);
        QApplication::sendEvent(w,&event);
    };
    send(QEvent::MouseButtonPress,a);
    send(QEvent::MouseMove,b);
    send(QEvent::MouseButtonRelease,b);
}
void dialog() {
    std::optional<Mesh> m;
    const auto image=artwork({300,210});
    auto edit=[&](const std::function<void(QDialog *)> &fn) {
        std::exception_ptr failure;
        QTimer::singleShot(4,[&]{
            auto *dlg=qobject_cast<QDialog *>(QApplication::activeModalWidget());
            try {
                CHECK(dlg);
                fn(dlg);
            } catch (...) {
                failure=std::current_exception();
                if (dlg) dlg->reject();
            }
        });
        const bool result=editMesh(nullptr,m,image,10,48,24);
        if (failure) std::rethrow_exception(failure);
        return result;
    };
    auto click=[](QDialog *dlg,const QString &name){
        auto *b=dlg->findChild<QPushButton *>(name);
        CHECK(b && b->isVisible() && b->isEnabled());
        b->click();
    };
    auto save=[](QDialog *d,const QString &file){
        if (auto path=qEnvironmentVariable("CEL_MESH_SCREENSHOT");!path.isEmpty())
            CHECK(d->grab().save(QDir(path).filePath(file+".png")));
    };
    CHECK(!edit([](QDialog *dlg){dlg->reject();}) && !m);
    CHECK(edit([&](QDialog *dlg){
        dlg->findChild<QSpinBox *>("meshColumns")->setValue(2);
        dlg->findChild<QSpinBox *>("meshRows")->setValue(2);
        click(dlg,"meshGenerate");
        auto *w=dlg->findChild<QWidget *>("meshBoard");
        const auto c=QPointF(w->width()/2.,w->height()/2.);
        click(dlg,"meshMove");
        drag(w,c,c+QPointF(2,6));
        const auto *x=dlg->findChild<QDoubleSpinBox *>("meshX");
        const auto before=x->value();
        QKeyEvent step(QEvent::KeyPress,Qt::Key_Right,Qt::ShiftModifier);
        QApplication::sendEvent(w,&step);
        CHECK(qAbs(x->value()-before-10)<.01);
        save(dlg,"rest");
        click(dlg,"accent");
    }));
    CHECK(m && m->vertices.size()==9 && m->triangles.size()==8 && m->offsets.isEmpty());
    CHECK(m->vertices.at(4).x()>150 && m->vertices.at(4).y()>105);
    const Mesh rest=*m;
    CHECK(!edit([&](QDialog *dlg){
        auto *w=dlg->findChild<QWidget *>("meshBoard");
        const auto c=QPointF(w->width()/2.,w->height()/2.);
        click(dlg,"meshCut");
        auto at=c+QPointF(78,11);
        drag(w,at,at);
        CHECK(dlg->findChild<QLabel *>("meshCoverage")->text().contains("outside"));
        click(dlg,"meshUndo");
        CHECK(dlg->findChild<QLabel *>("meshCoverage")->text().contains("100%"));
        click(dlg,"meshRedo");
        click(dlg,"meshCancel");
    }));
    CHECK(*m==rest);
    CHECK(edit([&](QDialog *dlg){
        auto *w=dlg->findChild<QWidget *>("meshBoard");
        const auto scale=std::min((w->width()-68.)/300.,(w->height()-68.)/210.);
        auto c=QPointF(w->width()/2.+2+10*scale,w->height()/2.+6);
        click(dlg,"meshAnimate");
        drag(w,c,c+QPointF(20,-14));
        click(dlg,"accent");
    }));
    CHECK(m->offsets.size()==1 && m->offsets.contains(4) && m->vertices==rest.vertices);
    CHECK(meshFrames(*m)==QVector<int>({0,10}) && meshPose(*m,0)==rest.vertices);
    const auto first=*m;
    CHECK(edit([&](QDialog *dlg){
        auto *w=dlg->findChild<QWidget *>("meshBoard");
        auto c=QPointF(w->width()/2.,w->height()/2.);
        click(dlg,"meshPush");
        dlg->findChild<QSpinBox *>("meshFrame")->setValue(25);
        dlg->findChild<QSpinBox *>("meshRadius")->setValue(180);
        drag(w,c,c+QPointF(32,-14));
        save(dlg,"push");
        click(dlg,"meshUndo");
        click(dlg,"meshRedo");
        click(dlg,"accent");
    }));
    CHECK(m->offsets.size()>1 && meshPose(*m,10).at(4)==meshPose(first,10).at(4));
    CHECK(meshFrames(*m)==QVector<int>({0,10,24}));
    CHECK(edit([&](QDialog *dlg){
        auto *w=dlg->findChild<QWidget *>("meshBoard");
        auto c=QPointF(w->width()/2.,w->height()/2.);
        click(dlg,"meshSetup");
        click(dlg,"meshInsert");
        auto point=c+QPointF(49,13);
        drag(w,point,point);
        click(dlg,"accent");
    }));
    CHECK(m->vertices.size()==10 && m->triangles.size()==10 && validMesh(*m));
    CHECK(edit([&](QDialog *dlg){click(dlg,"meshRemove");}) && !m);
}
}
int main(int argc,char **argv) {
    QApplication app(argc,argv);
    app.setStyle(QStyleFactory::create("Fusion"));
    try {
        regeneration();raster();data();compositing();dialog();
        std::cout<<"Mesh topology, warp, sampling, pose, schema, editing and history passed\n";
        return 0;
    } catch (const std::exception &e) {std::cerr<<e.what()<<'\n';return 1;}
}
