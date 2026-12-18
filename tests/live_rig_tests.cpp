#include "live_rig.h"
#include "rig.h"
#include <QtWidgets>
#include <iostream>
using namespace cel;
#define CHECK(test) do {if (!(test)) throw std::runtime_error("Line "+std::to_string(__LINE__)+" " #test);} while (false)

namespace {
struct Studio {
    Session s;
    LiveRig ui{s};
    std::optional<Document> preview;
    QTransform view;
    QString message;
    Studio() {
        auto doc=Document::create(false,{320,200},24,"Rig",48);
        doc.layers[0].motion.tracks[Rotation].base=27;
        doc.layers[0].motion.tracks[PositionX].base=20;
        doc.layers[0].motion.tracks[ScaleY].base=86;
        s.project.doc=std::move(doc);
        s.select({0,11,0});
        ui.commit=[this](Document doc){
            const bool ok=s.commit(std::move(doc),s.target);
            ui.sync();
            return ok;
        };
        ui.preview=[this](const Document *doc){if (doc) preview=*doc;else preview.reset();};
        ui.notice=[this](QString value){message=std::move(value);};
        ui.seek=[this](int frame){s.select({s.target.row,frame,0});ui.sync();};
        ui.open(RigPage::Setup);
        ui.resize(268,612);
        ui.show();
        QApplication::processEvents();
        view.translate(677,44);
        view.scale(-1.9,1.9);
    }
    const Skeleton &rig() const {return *s.project.doc.layers.at(0).skeleton;}
    QPointF screen(QPointF p) const {
        const auto &doc=s.project.doc;
        return (worldTransform(doc,doc.size,0,s.target.frame)*view).map(p);
    }
    bool press(QPointF p,Qt::KeyboardModifiers mods={}) {return ui.press(screen(p),view,mods);}
    void move(QPointF p,bool final=false) {ui.move(screen(p),view,{},final);}
    void drag(QPointF a,QPointF b,Qt::KeyboardModifiers mods={}) {
        CHECK(press(a,mods));
        move((a+b)*.5);
        move(b,true);
        CHECK(!preview);
    }
    template<class T> T *get(QString id) {
        auto *w=ui.findChild<T *>(id);
        CHECK(w);
        return w;
    }
    void click(QString id) {
        auto *b=get<QAbstractButton>(id);
        CHECK(b->isEnabled());
        b->click();
        CHECK(!QApplication::activeModalWidget());
    }
    void checkCanvas() {
        QImage image(700,540,QImage::Format_ARGB32_Premultiplied);
        image.fill(Qt::transparent);
        auto old=image;
        QPainter p(&image);
        ui.overlay(p,view);
        p.end();
        CHECK(image!=old);
    }
};

void edit() {
    Studio a;
    CHECK(!a.s.dirty() && a.ui.page()==RigPage::Setup);
    CHECK(a.press({50,90}));
    a.move({140,111});
    CHECK(a.preview && a.ui.cancel() && !a.preview && !a.s.dirty());
    a.drag({50,90},{100,90});
    a.drag({102,91},{142,108});
    CHECK(a.rig().bones.size()==2 && a.s.before.size()==2);
    CHECK(a.rig().bones.last().parent==a.rig().bones.first().id);
    CHECK(a.rig().bones.last().head==a.rig().bones.first().tail);
    CHECK(a.ui.restRig()==0);
    a.drag({142,108},{142,108});
    CHECK(!a.get<QPushButton>("rigDraw")->isChecked() && a.s.before.size()==2);
    a.drag({100,90},{92,83});
    CHECK(a.rig().bones.last().head==a.rig().bones.first().tail);
    CHECK(QLineF(a.rig().bones.last().head,{92,83}).length()<.001);
    a.get<QDoubleSpinBox>("rigRadius")->setValue(34.);
    CHECK(a.rig().bones.last().radius==34);
    CHECK(a.s.history(true));
    a.ui.sync();
    CHECK(a.rig().bones.last().radius!=34);
    CHECK(skeletonFrames(a.rig()).isEmpty());
    a.click("rigAnimate");
    CHECK(a.ui.restRig()==-1 && a.ui.page()==RigPage::Animate);
    a.ui.open(RigPage::Animate);
    CHECK(a.get<QComboBox>("rigBone")->currentData().toInt()==a.rig().bones.last().id);
    const auto initial=a.rig();
    CHECK(a.press({142,108}));
    a.move({125,125});
    CHECK(a.preview && a.preview->layers.at(0).skeleton!=a.s.row().skeleton && initial==a.rig());
    CHECK(a.ui.cancel() && !a.preview && initial==a.rig());
    a.drag({142,108},{125,125});
    CHECK(a.rig().bones.last().rotation.keys.keys()==QList<int>({0,11}));
    CHECK(QLineF(solve(a.rig(),11).last().tail,QPointF(125,125)).length()<3);
    auto *ease=a.get<QComboBox>("rigTiming");
    ease->activated(int(Ease::Sine));
    CHECK(a.rig().bones.last().rotation.keys.value(11).ease==Ease::Sine);
    CHECK(a.ui.toggleKey() && a.rig().bones.last().rotation.keys.size()==1);
    CHECK(a.ui.toggleKey() && a.rig().bones.last().rotation.keys.size()==2);
    CHECK(a.ui.jumpKey(-1) && a.s.target.frame==0);
    CHECK(a.ui.jumpKey(1) && a.s.target.frame==11);
    a.drag({125,100},{124,127},Qt::ShiftModifier);
    CHECK(a.rig().bones.last().translation.contains(11));
    a.click("removeJointKeys");
    CHECK(!a.rig().bones.last().translation.contains(11));
    CHECK(!a.rig().bones.last().rotation.keys.contains(11));
    a.click("rigSetup");
    a.click("rigIK");
    a.click("rigPin");
    CHECK(a.rig().chains.size()==1 && a.rig().chains.first().count==2);
    a.drag({142,108},{130,116});
    CHECK(QLineF(a.rig().chains.first().target,{130,116}).length()<.01);
    CHECK(a.rig().chains.first().keys.isEmpty());
    a.get<QDoubleSpinBox>("stretch")->setValue(122.);
    CHECK(a.rig().chains.first().stretch==1.22);
    a.click("rigAnimate");
    a.drag({130,116},{104,146});
    CHECK(a.rig().chains.first().keys.keys()==QList<int>({0,11}));
    CHECK(QLineF(solve(a.rig(),11).last().tail,{104,146}).length()<.05);
    CHECK(a.ui.page()==RigPage::IK);
    a.checkCanvas();
    CHECK(a.ui.toggleKey() && a.rig().chains.first().keys.size()==1);
    a.click("keyTarget");
    CHECK(a.rig().chains.first().keys.size()==2);
    a.click("rigSetup");
    a.click("rigJoint");
    a.click("rigRoot");
    a.drag({32,23},{54,33});
    CHECK(a.rig().bones.size()==3 && !a.rig().bones.last().parent);
    a.click("rigDelete");
    CHECK(a.rig().bones.size()==2 && a.rig().chains.size()==1);
    a.click("rigDelete");
    CHECK(a.rig().bones.size()==1 && a.rig().chains.isEmpty());
    a.click("rigClear");
    CHECK(!a.s.row().skeleton && a.s.row().binding==Binding{});
    CHECK(a.s.history(true));
    a.ui.sync();
    CHECK(a.s.row().skeleton.has_value());
}

void binding() {
    Studio a;
    auto &doc=a.s.project.doc;
    Layer arm{doc.nextId++,"Arm",true,false,{}};
    arm.stack.group=true;
    arm.motion.tracks[Rotation].base=-11;
    arm.playback=GroupPlayback{3,8,20,Playback::Loop};
    doc.layers.first().stack.depth=1;
    Layer sleeve{doc.nextId++,"Sleeve",true,false,{}};
    sleeve.stack.depth=1;
    VectorShape cloth;
    cloth.path.addRect(64,68,80,12);
    cloth.fill=QColor("#941440");
    sleeve.vectorArt=VectorArt{{cloth}};
    doc.layers.prepend(sleeve);doc.layers.prepend(arm);
    CHECK(doc.valid());
    a.s.select({0,6,0});a.ui.open(RigPage::Setup);
    a.drag({64,75},{144,75});
    a.click("rigBind");
    CHECK(a.ui.page()==RigPage::Bind);
    CHECK(a.ui.restRig()==-1);
    a.click("bindOnly");
    a.get<QComboBox>("bindMode")->setCurrentIndex(int(BindMode::Smooth));
    CHECK(doc.layers[1].binding.bones==QVector<int>{1} && doc.layers[1].binding.mode==BindMode::Smooth);
    CHECK(doc.layers[2].binding==Binding{});
    a.get<QListWidget>("bindBones")->item(0)->setCheckState(Qt::Unchecked);
    CHECK(doc.layers[1].binding.bones.isEmpty());
    a.click("bindOnly");
    a.ui.open(RigPage::Animate);
    const auto start=doc.image(6);
    a.get<QDoubleSpinBox>("rigAngle")->setValue(48.);
    CHECK(a.rig().bones[0].rotation.keys.keys()==QList<int>({3,6}));
    CHECK(doc.image(6)!=start);
    a.s.select({1,11,0});
    a.ui.sync();
    CHECK(!a.get<QDoubleSpinBox>("rigAngle")->isEnabled());
    CHECK(!a.press({64,75}));
    a.click("rigSource");
    CHECK(a.s.target.frame==6);
    CHECK(a.get<QDoubleSpinBox>("rigAngle")->isEnabled());
    CHECK(a.press({64,75}));
    a.move({66,73});
    CHECK(a.preview);
    a.s.select({0,3,0});
    a.ui.sync();
    CHECK(!a.preview && !a.ui.cancel());
    const auto version=a.s.version;
    doc.layers[1].locked=true;
    a.ui.open(RigPage::Bind);
    CHECK(!a.get<QPushButton>("bindOnly")->isEnabled());
    a.ui.open(RigPage::Setup);
    a.click("rigClear");
    CHECK(a.s.version==version && !a.message.isEmpty() && a.rig().bones.size()==1);
    doc.layers[1].locked=false;
    a.click("rigClear");
    CHECK(!doc.layers[0].skeleton && doc.layers[1].binding==Binding{});
    CHECK(a.s.history(true));a.ui.sync();
    doc.layers[0].locked=true;
    a.ui.sync();
    CHECK(!a.get<QPushButton>("rigDelete")->isEnabled());
    CHECK(!a.press({64,75}));
    doc.layers[0].locked=false;
    a.s.select({1,1,0});
    a.ui.open(RigPage::Animate);
    CHECK(!a.press({64,75}));
    CHECK(!a.get<QDoubleSpinBox>("rigAngle")->isEnabled());
}
}
int main(int argc,char **argv) {
    QApplication app(argc,argv);
    try {
        edit();binding();
        std::cout<<"Live skeleton, keyframes, IK, group binding and edit guards passed\n";
    } catch (const std::exception &e) {
        std::cerr<<e.what()<<'\n';
        return 1;
    }
}
