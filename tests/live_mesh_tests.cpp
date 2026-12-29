#include "live_mesh.h"
#include "rig.h"
#include <QtWidgets>
#include <iostream>

using namespace cel;
#define CHECK(test) do {if (!(test)) throw std::runtime_error("Line "+std::to_string(__LINE__)+" " #test);} while (false)

namespace {
struct Studio {
    Session s;
    QWidget host;
    LiveMesh ui{s,&host};
    std::optional<Document> preview;
    QTransform view;
    int prepared=0;
    Studio() {
        auto d=Document::create(false,{320,200},24,"Scarf",48);
        auto &row=d.layers[0];
        row.name="Red scarf";
        row.drawings.clear();
        VectorShape shape;
        shape.path.addRoundedRect(45,34,225,144,24,24);
        shape.fill=Qt::red;
        shape.gradient=Gradient{false,{40,75},{272,120},Qt::red,Qt::yellow};
        row.vectorArt=VectorArt{{shape}};
        row.motion.tracks[Rotation].base=18;
        row.motion.tracks[PositionX].base=11;
        row.motion.tracks[ScaleY].base=84;
        CHECK(d.valid());
        s.project.doc=std::move(d);
        s.select({0,11,0});
        ui.prepare=[this]{++prepared;};
        ui.commit=[this](Document next){
            CHECK(!preview);
            CHECK(s.commit(std::move(next),s.target));
            ui.sync();
            return true;
        };
        ui.preview=[this](const Document *doc){if (doc) preview=*doc;else preview.reset();};
        ui.seek=[this](int frame){seek(frame);};
        ui.open();
        ui.resize(270,590);
        host.resize(ui.size());
        host.show();
        QApplication::processEvents();
        view.translate(710,55);
        view.scale(-2.,2.);
        CHECK(!ui.isWindow() && !QApplication::activeModalWidget() && ui.width()<=270);
    }
    void seek(int frame) {
        s.select({s.target.row,frame,0});
        ui.sync();
    }
    void history(bool undo=true) {
        CHECK(s.history(undo));
        ui.sync();
    }
    const Mesh &mesh() const {CHECK(s.row().mesh);return *s.row().mesh;}
    template<typename T> T *get(const char *name) {
        auto *w=ui.findChild<T *>("mesh"+QString::fromUtf8(name));
        CHECK(w);
        return w;
    }
    void click(const char *name) {
        auto *b=get<QPushButton>(name);
        CHECK(b->isEnabled() && b->isVisible());
        b->click();
        QApplication::processEvents();
        CHECK(!QApplication::activeModalWidget());
    }
    void grid() {
        get<QSpinBox>("Columns")->setValue(2);
        get<QSpinBox>("Rows")->setValue(2);
        get<QComboBox>("Scope")->setCurrentIndex(1);
        click("Generate");
        CHECK(mesh().vertices.size()==9 && mesh().triangles.size()==8);
    }
    QPointF screen(QPointF at) const {
        const auto &doc=s.project.doc;
        return (worldTransform(doc,doc.size,s.target.row,s.target.frame)*view).map(at);
    }
    void start(QPointF p,Qt::KeyboardModifiers mods={}) {CHECK(ui.press(screen(p),view,mods));}
    void drag(QPointF p,bool end=true) {ui.move(screen(p),view,{},end);}
    void select(QPointF p,Qt::KeyboardModifiers mods={}) {start(p,mods);drag(p);}
    QImage overlay() {
        QImage image({830,600},QImage::Format_ARGB32_Premultiplied);
        image.fill(Qt::transparent);
        QPainter p(&image);
        ui.overlay(p,view);
        return image;
    }
};

void setup() {
    Studio a;
    CHECK(!a.s.dirty() && !a.s.row().mesh);
    a.grid();
    const auto m=a.mesh();
    const auto count=a.s.before.size();
    const auto overlay=a.overlay();
    a.click("Wire");
    CHECK(a.overlay()!=overlay && !a.ui.press(a.screen({160,100}),a.view,{}));
    a.click("Wire");
    a.start({160,100});a.drag({184,112},false);
    CHECK(a.preview && a.mesh()==m && a.overlay()!=overlay);
    CHECK(a.ui.cancel() && !a.preview && a.s.before.size()==count && a.overlay()==overlay);
    a.start({160,100});a.drag({171,102},false);a.drag({180,104});
    CHECK(!a.preview && a.s.before.size()==count+1 && a.mesh().offsets.isEmpty());
    CHECK(QLineF(a.mesh().vertices[4],{180,104}).length()<.001);
    CHECK(a.ui.keyPress(Qt::Key_Left,Qt::ShiftModifier));
    CHECK(std::abs(a.mesh().vertices[4].x()-170)<.001);
    a.get<QDoubleSpinBox>("X")->setValue(160.);
    CHECK(a.mesh().vertices[4].x()==160);
    const auto before=a.s.version;
    a.start({160,104});a.drag({160,-80});
    CHECK(a.s.version==before);
    a.click("Insert");
    const auto commit=a.ui.commit;
    a.ui.commit=[](Document){return false;};
    a.start({80,52});a.drag({80,52});
    CHECK(!a.preview && a.mesh().vertices.size()==9 && !a.get<QDoubleSpinBox>("X")->isEnabled());
    a.ui.commit=commit;
    a.start({80,52});a.drag({80,52});
    CHECK(a.mesh().vertices.size()==10 && a.mesh().triangles.size()==10);
    CHECK(a.get<QDoubleSpinBox>("X")->value()==80);
    a.history();
    CHECK(a.mesh().vertices.size()==9);
    a.click("Cut");
    a.start({110,42});a.drag({110,42});
    CHECK(a.mesh().triangles.size()==7 && validMesh(a.mesh()));
    a.click("Check");
    CHECK(a.get<QLabel>("Coverage")->text().contains("outside"));
    a.click("Remove");
    CHECK(!a.s.row().mesh);
    a.history();
    CHECK(a.mesh().triangles.size()==7);
}

void animation() {
    Studio a;
    a.grid();
    a.click("Animate");
    const auto m=a.mesh();
    const auto old=a.s.project.doc.image(11);
    const auto count=a.s.before.size();
    const auto prepared=a.prepared;
    a.start({160,100});a.drag({136,90},false);a.drag({144,76},false);
    CHECK(a.s.before.size()==count && a.mesh()==m && a.preview && a.preview->image(11)!=old);
    a.drag({182,130});
    CHECK(!a.preview && a.s.before.size()==count+1 && a.prepared==prepared+1);
    CHECK(meshFrames(a.mesh())==QVector<int>({0,11}));
    CHECK(QLineF(meshPose(a.mesh(),11)[4],{182,130}).length()<.001);
    CHECK(a.s.project.doc.image(11)!=old && a.s.project.doc.image(0)==old);
    auto *ease=a.get<QComboBox>("Ease");
    ease->activated(int(Ease::Sine));
    CHECK(a.mesh().offsets.value(4).value(11).ease==Ease::Sine);
    CHECK(a.ui.jumpKey(-1) && a.s.target.frame==0);
    a.click("Next");
    CHECK(a.s.target.frame==11);
    CHECK(a.ui.toggleKey() && !a.mesh().offsets.value(4).contains(11));
    a.history();
    a.click("Pin");
    a.click("Push");
    a.get<QSpinBox>("Radius")->setValue(300);
    a.start({182,130});a.drag({188,140},false);a.drag({205,153});
    CHECK(a.mesh().offsets.size()>1);
    CHECK(QLineF(meshPose(a.mesh(),11)[4],{182,130}).length()<.001);
    a.click("Move");
    a.click("SelectAll");a.click("Reset");
    CHECK(meshPose(a.mesh(),11)==m.vertices);
    a.click("Clear");
    CHECK(meshFrames(a.mesh())==QVector<int>({0}));
    a.seek(21);
    a.click("KeyAll");
    CHECK(meshFrames(a.mesh())==QVector<int>({0,21}));
    a.click("Setup");a.click("Insert");
    a.start({80,50});a.drag({80,50});
    CHECK(a.mesh().offsets.value(9).keys()==QList<int>({0,21}));
    const auto before=a.mesh();
    a.get<QSpinBox>("Columns")->setValue(3);
    a.get<QSpinBox>("Rows")->setValue(3);
    a.click("Generate");
    CHECK(a.mesh().vertices.size()>16 && meshFrames(a.mesh())==meshFrames(before));
    for (auto it=before.offsets.cbegin();it!=before.offsets.cend();++it) {
        const int i=a.mesh().vertices.indexOf(before.vertices.at(it.key()));
        CHECK(i>=0 && a.mesh().offsets.value(i)==*it);
    }
    a.history();
    CHECK(a.mesh()==before);
}

void boxSelection() {
    Studio a;
    a.grid();
    a.click("Animate");
    a.click("Box");
    const auto version=a.s.version;
    auto *label=a.get<QLabel>("Selection");
    // At low zoom several vertices are within the same pen target.
    const auto originalView=a.view;
    a.view=QTransform().translate(200,120).scale(-.05,.05);
    a.select({160,100});
    a.select({0,0});
    CHECK(label->text().contains("2 selected") && a.s.version==version && !a.preview);
    a.select({0,0});
    CHECK(label->text().contains("1 selected") && a.get<QDoubleSpinBox>("X")->value()==160.);
    a.select({160,100});
    CHECK(label->text().contains("0 selected") && a.mesh().offsets.isEmpty());
    a.view=originalView;
    const auto p=a.screen({160,100});
    const auto q=a.screen({160,0});
    const auto box=QRectF(p,q).normalized().adjusted(-10,-10,10,10);
    CHECK(a.ui.press(box.bottomRight(),a.view,{}));
    a.ui.move(box.topLeft(),a.view,{},false);
    CHECK(label->text().contains("2 selected") && a.s.version==version && !a.preview);
    CHECK(a.ui.cancel() && label->text().contains("0 selected"));
    CHECK(a.ui.press(box.topLeft(),a.view,{}));
    a.ui.move(box.bottomRight(),a.view,{},true);
    a.click("Pin");
    CHECK(label->text().contains("2 pinned") && a.s.version==version);
    a.click("Key");
    CHECK(a.mesh().offsets.size()==2 && a.mesh().offsets.contains(4) && a.mesh().offsets.contains(1));
    a.select({40,50});
    CHECK(label->text().contains("0 selected") && label->text().contains("2 pinned"));
    CHECK(!a.get<QPushButton>("Pin")->isEnabled() && !a.get<QPushButton>("Key")->isEnabled());
    const auto keyed=a.s.version;
    a.ui.toggleKey();
    CHECK(a.s.version==keyed && label->text().contains("2 pinned"));
    a.click("ClearPins");
    CHECK(!label->text().contains("pinned") && a.s.version==keyed);
    a.click("KeyAll");
    CHECK(a.mesh().offsets.size()==9);
}

void guards() {
    Studio a;
    a.grid();
    a.click("Animate");
    a.start({160,100});a.drag({140,70},false);
    a.seek(15);
    CHECK(!a.preview && a.mesh().offsets.isEmpty());
    auto &d=a.s.project.doc;
    d.layers[0].locked=true;
    a.ui.sync();
    CHECK(!a.ui.press(a.screen({160,100}),a.view,{}));
    CHECK(!a.get<QPushButton>("Key")->isEnabled());
    d.layers[0].locked=false;
    Layer group{d.nextId++,"Coat",true,false,{}};
    group.stack.group=true;
    group.playback=GroupPlayback{3,8,29,Playback::Loop};
    d.layers[0].stack.depth=1;
    d.layers.prepend(group);
    a.s.select({1,10,0});
    a.ui.sync();
    CHECK(!a.s.atSource());
    CHECK(!a.ui.press(a.screen({160,100}),a.view,{}));
    a.seek(4);
    CHECK(a.s.atSource());
    a.click("Animate");
    a.select({160,100});
    a.select({0,0},Qt::ShiftModifier);
    CHECK(a.ui.keyPress(Qt::Key_Right,Qt::NoModifier));
    CHECK(a.mesh().offsets.size()==2);
    CHECK(meshFrames(a.mesh())==QVector<int>({3,4}));
    d.layers[0].locked=true;
    a.ui.sync();
    CHECK(!a.get<QPushButton>("Key")->isEnabled());
}

void bones() {
    for (auto mode:{BindMode::Auto,BindMode::Local,BindMode::Rigid}) {
        Studio a;
        a.grid();
        auto &d=a.s.project.doc;
        Layer group{d.nextId++,"Character",true,false,{}};
        group.stack.group=true;
        Bone bone{1,0,"Shoulder",{120,110},{230,70}};
        bone.rotation.keys={{0,Key{23}}};
        group.skeleton=Skeleton{{bone},{}};
        group.motion.tracks[Rotation].base=-17;
        d.layers[0].stack.depth=1;
        d.layers[0].binding.mode=mode;
        d.layers.prepend(group);
        CHECK(d.valid());
        a.s.select({1,11,0});
        a.ui.open();
        a.click("Animate");
        const auto posed=solve(*group.skeleton,11).first().matrix;
        const auto rig=worldTransform(d,d.size,0,11);
        const auto toScreen=worldTransform(d,d.size,1,11)*rig.inverted()*posed*rig*a.view;
        const auto p=toScreen.map(QPointF(160,100));
        CHECK(a.ui.press(p,a.view,{}));
        a.ui.move(p+QPointF(8,-4),a.view,{},false);
        CHECK(a.preview);
        const auto q=p+QPointF(19,-13);
        a.ui.move(q,a.view,{},true);
        CHECK(QLineF(toScreen.map(meshPose(a.mesh(),11)[4]),q).length()<.001);
    }
}
}
int main(int argc,char **argv) {
    QApplication app(argc,argv);
    try {
        setup();animation();boxSelection();guards();bones();
        return 0;
    } catch (const std::exception &e) {
        std::cerr<<e.what()<<std::endl;
        return 1;
    }
}
