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
    // Find the visible row of canvas actions using its actual pen hit
    // areas, including placements mirrored above or below a joint.
    void quick(QPointF location,int ordinal) {
        checkCanvas();
        const auto center=screen(location);
        for (int side:{-1,1}) {
            const double y=std::clamp(center.y()+side*39.,21.,519.);
            int number=-1;
            bool inside=false;
            for (int x=0;x<700;x+=2) {
                const QPointF p(x,y);
                const bool hot=ui.cursorAt(p,view)==Qt::PointingHandCursor;
                if (hot && ui.actionViewport) CHECK(ui.actionViewport().contains(p.toPoint()));
                if (hot && !inside && ++number==ordinal) {
                    CHECK(ui.press(p,view,{}));
                    ui.move(p,view,{},true);
                    CHECK(!preview);
                    return;
                }
                inside=hot;
            }
        }
        throw std::runtime_error("Missing canvas action "+std::to_string(ordinal));
    }
};

void penActions() {
    Studio a;
    a.view=QTransform().translate(180,120);
    a.drag({50,90},{100,90});
    // The drawer may float on either side. All actions and their hit
    // areas must move together into the exposed part of the canvas.
    a.ui.actionViewport=[]{return QRect(255,0,445,540);};
    a.quick({100,90},1); // Extend
    a.drag({100,90},{142,108});
    a.quick({142,108},0); // Finish
    CHECK(!a.get<QPushButton>("rigDraw")->isChecked() && a.s.before.size()==2);
    a.drag({142,108},{152,105});
    CHECK(QLineF(a.rig().bones[1].tail,{152,105}).length()<.01);
    a.ui.actionViewport=[]{return QRect(0,0,355,540);};
    a.quick({152,105},2); // New root
    a.ui.actionViewport={};
    a.drag({70,130},{70,172});
    CHECK(a.rig().bones.size()==3 && a.rig().bones[2].parent==0);
    a.click("rigAnimate");
    auto *list=a.get<QComboBox>("rigBone");
    list->setCurrentIndex(1);
    a.view=QTransform().translate(270,180).scale(.1,.1);
    CHECK(QLineF(a.screen({100,90}),a.screen({152,105})).length()<10.);
    const auto edits=a.s.before.size();
    a.quick({152,105},0);
    a.drag({152,105},{128,144});
    CHECK(a.rig().bones[1].rotation.keys.contains(11) && a.rig().bones[1].translation.isEmpty());
    const auto rotated=a.rig().bones[1];
    const auto wrist=solve(a.rig(),11)[1].tail;
    a.quick(wrist,1);
    a.drag(wrist,wrist+QPointF(45,6));
    CHECK(a.rig().bones[1].translation.contains(11) && a.rig().bones[1].rotation==rotated.rotation);
    CHECK(a.s.before.size()==edits+2 && a.s.history(true) && a.rig().bones[1]==rotated);
}

void smallJoint() {
    Studio a;
    a.drag({50,90},{100,90});
    a.click("rigAnimate");
    a.view=QTransform().translate(160,100).scale(.14,.14);
    CHECK(QLineF(a.screen({50,90}),a.screen({100,90})).length()<10.);
    a.drag({100,90},{84,123});
    CHECK(a.rig().bones[0].rotation.keys.contains(11));
    CHECK(a.rig().bones[0].translation.isEmpty());
    a.checkCanvas();
}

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

void sharedTargets() {
    Studio a;
    Skeleton rig;
    rig.bones={{1,0,"Root",{30,50},{80,50}},{2,1,"Arm",{80,50},{130,50}},
               {3,1,"Sleeve",{80,50},{80,100}},{4,0,"Follower",{80,90},{130,90}}};
    rig.chains={{2,2,{100,90}},{3,2,{90,100}},{4,1,{130,90}}};
    a.s.project.doc.layers[0].skeleton=rig;
    a.ui.open(RigPage::IK);
    a.click("rigSetup");
    auto *list=a.get<QComboBox>("rigBone");
    list->setCurrentIndex(list->findData(3));
    auto *priority=a.get<QSpinBox>("rigIKPriority");
    CHECK(priority->isEnabled() && priority->value()==2);
    priority->setValue(1);
    CHECK(a.rig().chains.first().tip==3);
    list->setCurrentIndex(list->findData(4));
    auto *driver=a.get<QComboBox>("rigIKDriver");
    CHECK(driver->findData(3)>0);
    driver->activated(driver->findData(3));
    CHECK(a.rig().chains.last().targetBone==3);
    CHECK(!a.get<QPushButton>("rigGoDriver")->isHidden());
    a.quick({80,100},0);
    CHECK(list->currentData().toInt()==3);
    CHECK(driver->findData(4)<0);
    CHECK(a.s.history(true));
    CHECK(a.rig().chains.last().targetBone==0);
    a.ui.sync();
    a.click("rigAnimate");
    const QPointF far(240,92);
    a.drag({90,100},far);
    const double gap=QLineF(far,solve(a.rig(),11)[2].tail).length();
    CHECK(gap>10. && a.get<QLabel>("rigReach")->text()==QString("%1 px beyond reach").arg(gap,0,'f',1));
    a.checkCanvas();
}

void elbow() {
    Studio a;
    auto &doc=a.s.project.doc;
    auto &sleeve=doc.layers[0];
    sleeve.drawings.clear();
    VectorShape cloth;
    cloth.path.addRect(100,84,50,12);
    cloth.fill=QColor("#941440");
    sleeve.vectorArt=VectorArt{{cloth}};
    CHECK(doc.valid());
    a.drag({50,90},{100,90});
    a.drag({100,90},{150,90});
    a.click("rigBind");
    auto *allowed=a.get<QListWidget>("bindBones");
    CHECK(allowed->item(0)->checkState()==Qt::Checked && allowed->item(1)->checkState()==Qt::Checked);
    allowed->item(0)->setCheckState(Qt::Unchecked);
    CHECK(a.s.row().binding.bones==QVector<int>{2});
    const auto straight=doc.image(11);
    a.ui.open(RigPage::Animate);
    a.get<QDoubleSpinBox>("rigAngle")->setValue(60.);
    const auto bent=doc.image(11);
    CHECK(bent!=straight);
    a.ui.open(RigPage::Bind);
    allowed->item(1)->setCheckState(Qt::Unchecked);
    CHECK(a.s.row().binding.bones==QVector<int>{2} && doc.image(11)==bent);
    a.click("bindOff");
    CHECK(doc.image(11)==straight && a.s.history(true) && doc.image(11)==bent);
    a.ui.sync();
    CHECK(a.get<QComboBox>("bindScope")->currentText()=="Selected bones");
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
    const auto selected=doc.layers[1].binding;
    const auto previous=a.s.version;
    a.get<QListWidget>("bindBones")->item(0)->setCheckState(Qt::Unchecked);
    CHECK(doc.layers[1].binding==selected && a.s.version==previous && !a.get<QLabel>("bindLast")->isHidden());
    a.click("bindOff");
    CHECK(doc.layers[1].binding.mode==BindMode::Off && a.get<QComboBox>("bindScope")->currentText()=="Off");
    CHECK(a.s.history(true) && doc.layers[1].binding==selected);
    a.ui.sync();
    a.get<QListWidget>("bindBones")->item(0)->setCheckState(Qt::Unchecked);
    a.click("bindAuto");
    CHECK(doc.layers[1].binding.bones.isEmpty() && doc.layers[1].binding.mode==BindMode::Smooth);
    CHECK(a.get<QComboBox>("bindScope")->currentText()=="All bones");
    a.checkCanvas();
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
        edit();binding();sharedTargets();penActions();smallJoint();elbow();
        std::cout<<"Live skeleton, keyframes, IK, group binding and edit guards passed\n";
    } catch (const std::exception &e) {
        std::cerr<<e.what()<<'\n';
        return 1;
    }
}
