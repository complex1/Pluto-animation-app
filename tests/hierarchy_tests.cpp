#include "hierarchy.h"
#include "layer_ops.h"
#include "motion_handles.h"
#include "symbols.h"
#include <QtWidgets>
#include <iostream>
#include <stdexcept>

using namespace cel;
using namespace cel::layerops;
namespace {
#define CHECK(expr) do { if (!(expr)) throw std::runtime_error("Line " + std::to_string(__LINE__) + " " #expr); } while (false)

Document drawing() {
    auto d=Document::create(false,{128,96},24);
    QImage pixels(d.size,QImage::Format_ARGB32_Premultiplied);
    pixels.fill(Qt::transparent);
    QPainter p(&pixels);
    p.fillRect(30,32,8,6,Qt::red);
    p.end();
    d.layers.first().drawings.first().artwork.first().pixels.importImage(pixels);
    d.layers.append({d.nextId++,"Backdrop",true,false,{}});
    d.layers.append({d.nextId++,"Face",true,false,{}});
    CHECK(d.valid());
    return d;
}

Document rig() {
    auto source=drawing();
    auto planned=planParent(source,0,{{0,2},0,true,true,"Body"});
    CHECK(planned.doc && planned.row==0);
    auto result=*planned.doc;
    CHECK(result.layers[0].transformOnly && result.layers[0].drawings.isEmpty());
    CHECK(transformParent(result,1)==0 && transformParent(result,2)<0 && transformParent(result,3)==0);
    CHECK(result.image(0)==source.image(0));
    auto &m=result.layers[0].motion;
    Key key{0,Ease::Custom};
    key.curve={.15,-.4,.67,1.3,true};
    m.tracks[PositionX].keys={{0,key},{4,{20}}};
    CHECK(m.setLoop(PositionX,4,1));
    CHECK(result.valid());
    return result;
}

void inheritance() {
    auto d=rig();
    CHECK(d.image(0)!=d.image(4) && d.image(4)==d.image(9));
    CHECK(d.image(4).pixelColor(51,33)==Qt::red);
    CHECK(worldTransform(d,d.size,2,4).isIdentity());
    MotionHandles handles;
    CHECK(handles.bounds(d,0,4)==QRectF(30,32,8,6));
    const auto painted=d.image(4);
    d.layers[0].visible=false;
    CHECK(d.image(4)==painted);
    d.layers[0].visible=true;
    d.layers[0].motion.tracks[ScaleX].base=120;
    d.layers[0].motion.tracks[Rotation].base=25;
    d.layers[2].motion.tracks[Rotation].base=-35;
    d.layers[2].motion.tracks[ScaleY].base=-64;
    d.layers[1].motion.tracks[PositionY].base=2;
    auto world=[&](const Document &scene,int f){return worldTransform(scene,d.size,1,f);};
    const auto old=world(d,4);
    auto bind=planParent(d,4,{{1},d.layers[2].id});
    CHECK(bind.doc && qFuzzyCompare(old,world(*bind.doc,4)));
    CHECK(!qFuzzyCompare(world(d,1),world(*bind.doc,1)));
    auto detach=planParent(*bind.doc,4,{{1},-1});
    CHECK(detach.doc && qFuzzyCompare(old,world(*detach.doc,4)));
    auto reset=planParent(*detach.doc,4,{{1},-1,false});
    CHECK(reset.doc && reset.doc->layers[1].parentOffset.isIdentity());
    auto control=planParent(d,4,{{1,3},0,true,true,"Neck"});
    CHECK(control.doc && transformParent(*control.doc,0)==1);
    for (int f=0;f<15;++f) CHECK(control.doc->image(f)==d.image(f));
    auto grouped=drawing();
    grouped.layers[0].stack.group=true;
    grouped.layers[0].drawings.clear();
    grouped.layers[0].motion.tracks[PositionY].base=20;
    grouped.layers[1].stack.depth=1;
    CHECK(grouped.valid() && transformParent(grouped,1)==0 && world(grouped,0).dy()==20);
    CHECK(!planParent(grouped,0,{{0},grouped.layers[1].id}).doc);
    auto stage=planParent(grouped,0,{{1},-1,false});
    CHECK(stage.doc && world(*stage.doc,0).isIdentity());
    auto restore=planParent(*stage.doc,0,{{1},0,false});
    CHECK(restore.doc && world(*restore.doc,0).dy()==20);

    Session s{Project{*bind.doc,{},0},{1,4,0},{},{},{},{}};
    const QPointF start(-15,-22), delta(8,3);
    CHECK(handles.begin(s,{},start));
    handles.move(s,start+delta,false,false,false);
    CHECK(handles.preview(s));
    const auto point=QPointF(30,32);
    CHECK(QLineF(world(*handles.preview(s),4).map(point),old.map(point)+delta).length()<1.e-6);
    QString error;
    CHECK(handles.commit(s,error) && s.history(true) && qFuzzyCompare(old,world(s.project.doc,4)));
}

void guards() {
    auto d=rig();
    CHECK(!planParent(d,0,{{0},d.layers[3].id}).doc);
    CHECK(!planParent(d,0,{{0},d.layers[0].id}).doc);
    CHECK(!planParent(d,0,{{1},9000}).doc);
    CHECK(!planParent(d,0,{{1,1},-1}).doc);
    d.layers[1].locked=true;
    CHECK(!planParent(d,0,{{1},-1}).doc);
    d.layers[1].locked=false;
    d.layers[2].camera=true;
    CHECK(d.valid() && !planParent(d,0,{{1},d.layers[2].id}).doc && !planParent(d,0,{{2},-1}).doc);
    d.layers[2].camera=false;
    d.layers[2].motion.tracks[ScaleX].base=0;
    CHECK(!planParent(d,0,{{1},d.layers[2].id}).doc);
    CHECK(planParent(d,0,{{1},d.layers[2].id,false}).doc);
    d.layers[0].motion.tracks[Opacity].base=50;
    CHECK(!d.valid());
    d.layers[0].motion=Motion{};
    d.layers[0].drawings.append(d.blankDrawing(0,1));
    CHECK(!d.valid());
    d.layers.removeAt(0);
    CHECK(!validHierarchy(d) && !d.valid());
}

void stacks() {
    auto d=rig();
    Batch batch(d.layers,{0,1,3},0,false,false);
    CHECK(!batch.can(Edit::Clip) && !batch.can(Edit::Opacity));
    const int dest=batch.restructure(Edit::Duplicate,d.layers,d,{});
    CHECK(d.valid() && d.layers[dest].transformOnly);
    CHECK(transformParent(d,dest+1)==dest && transformParent(d,dest+2)==dest);
    CHECK(transformParent(d,dest+4)==dest+3);
    d=rig();
    d.layers.move(0,1);
    CHECK(transformParent(d,0)==1 && d.image(4).pixelColor(51,33)==Qt::red);
    CHECK(Batch(d.layers,{0},0,false,false).can(Edit::Clip));
    d.layers[0].stack.clipped=true;
    CHECK(Batch(d.layers,{2},0,false,false).can(Edit::MaskHide));
    CHECK(stackInsertionPoint(d.layers,2)==0 && d.image(4).pixelColor(51,33)!=Qt::red);
    d.layers.removeLast();
    Batch remove(d.layers,{2},0,false,false);
    CHECK(remove.can(Edit::Remove));
    remove.restructure(Edit::Remove,d.layers,d,{});
    CHECK(!d.layers[0].stack.clipped && !Batch(d.layers,{0},0,false,false).can(Edit::Clip));
    CHECK(Batch(d.layers,{1},0,false,false).can(Edit::Remove));
    CHECK(!Batch(d.layers,{0},0,false,false).can(Edit::Remove));
    CHECK(d.valid() && d.image(4).pixelColor(51,33)==Qt::red);
}

void storage() {
    auto d=rig();
    auto b=planParent(d,4,{{1},d.layers[2].id});
    CHECK(b.doc && !b.doc->layers[1].parentOffset.isIdentity());
    Session s{Project{*b.doc,{},0},{1,4,0},{},{},{},{}};
    CHECK(symbolops::convert(s,"Helmet"));
    const auto &source=s.project.doc.symbols.first().scene.layers.first();
    CHECK(!source.parentId && source.parentOffset.isIdentity());
    CHECK(s.row().parentId==d.layers[2].id && s.row().parentOffset==b.doc->layers[1].parentOffset);
    CHECK(s.project.doc.image(4)==b.doc->image(4));
    CHECK(s.history(true));
    QTemporaryDir dir;
    QString error;
    CHECK(dir.isValid() && save(dir.path(),s.project,error));
    const auto copy=load(dir.path(),error);
    CHECK(copy && !copy->legacy && !copy->recovered && copy->doc.valid());
    CHECK(copy->doc.layers[0].motion==d.layers[0].motion);
    CHECK(copy->doc.layers[1].parentOffset==s.row().parentOffset);
    for (int f=0;f<d.length;++f) CHECK(copy->doc.image(f)==s.project.doc.image(f));
    QFile file(dir.filePath("manifest.json"));
    CHECK(file.open(QIODevice::ReadOnly));
    auto root=QJsonDocument::fromJson(file.readAll()).object();
    file.close();
    auto scene=root["scenes"].toArray().first().toObject();
    auto rows=scene["layers"].toArray();
    const auto original=rows.first().toObject();
    auto invalid=[&](QString field,QJsonValue value) {
        auto row=original;
        row[field]=value;
        rows[0]=row;
        scene["layers"]=rows;
        root["scenes"]=QJsonArray{scene};
        CHECK(file.open(QIODevice::WriteOnly) && file.write(QJsonDocument(root).toJson())>0);
        file.close();
        CHECK(!load(dir.path(),error));
    };
    invalid("parent",d.layers[3].id);
    invalid("parent",999);
    invalid("transformOnly",1);
    invalid("parentOffset",QJsonArray{1,0,0,1});
    invalid("parentOffset",QJsonArray{1,"x",0,1,0,0});
}

void inspector() {
    Session s{Project{drawing(),{},0},{0,3,0},{},{},{},{}};
    QWidget editor;
    editor.resize(285,450);
    HierarchyPanel panel(s,&editor);
    panel.setGeometry(editor.rect());
    int commits=0, cancellations=0;
    panel.applied=[&]{++commits;};
    panel.closeRequested=[&]{++cancellations;};
    editor.show();
    panel.open({0},true);
    QApplication::processEvents();
    auto *name=panel.findChild<QLineEdit *>("hierarchyName");
    auto *table=panel.findChild<QTreeWidget *>("hierarchyLayers");
    auto *apply=panel.findChild<QPushButton *>("hierarchyApply");
    auto *cancel=panel.findChild<QPushButton *>("hierarchyCancel");
    auto *choices=panel.findChild<QComboBox *>("hierarchyParent");
    auto *keep=panel.findChild<QCheckBox *>("hierarchyKeepPose");
    CHECK(name && table && apply && cancel && choices && keep);
    CHECK(!panel.isWindow() && !QApplication::activeModalWidget() && panel.isVisible());
    CHECK(panel.minimumSizeHint().width()<=285 && panel.minimumSizeHint().height()<=450);
    CHECK(name->isVisible() && !choices->isVisible() && keep->isChecked());
    CHECK(table->topLevelItemCount()==3 && table->topLevelItem(0)->checkState(0)==Qt::Checked);
    name->clear();
    CHECK(!apply->isEnabled() && !panel.apply() && s.before.isEmpty());
    name->setText("Rig");
    table->topLevelItem(2)->setCheckState(0,Qt::Checked);
    CHECK(apply->isEnabled() && !s.dirty());
    QKeyEvent enter(QEvent::KeyPress,Qt::Key_Return,Qt::NoModifier);
    QApplication::sendEvent(name,&enter);
    CHECK(commits==1 && !panel.apply());
    CHECK(s.row().transformOnly && s.row().name=="Rig" && !s.blocked().isEmpty());
    CHECK(s.project.doc.layers[3].parentId==s.row().id && s.before.size()==1);
    CHECK(s.history(true) && s.project.doc.layers.size()==3 && s.history(false));

    s.select({1,3,0});
    panel.open({1},false);
    CHECK(choices->isVisible() && !name->isVisible() && choices->currentData().toInt()==s.row().parentId);
    choices->setCurrentIndex(choices->findData(s.row().id));
    CHECK(!apply->isEnabled() && !panel.apply() && commits==1);
    choices->setCurrentIndex(choices->findData(-1));
    CHECK(apply->isEnabled());
    auto *compare=panel.findChild<QComboBox *>("hierarchyCompare");
    auto *poses=panel.findChild<QLabel *>("hierarchyPoses");
    CHECK(compare && poses && compare->isEnabled());
    for (int endpoint:{0,s.project.doc.length-1}) {
        compare->setCurrentIndex(compare->findData(endpoint));
        CHECK(poses->isVisible() && !poses->pixmap().isNull());
        CHECK(s.target.frame==3 && s.row().parentId>0 && s.before.size()==1);
    }
    apply->click();
    CHECK(commits==2 && s.row().parentId==-1 && s.history(true) && s.row().parentId>0);

    panel.open({1},true);
    cancel->click();
    CHECK(cancellations==1 && !panel.apply());
    panel.open({1},true);
    s.select({1,4,0});
    panel.sync();
    CHECK(cancellations==2 && !panel.apply());
    panel.open({1},true);
    s.select({2,4,0});
    CHECK(!panel.apply() && cancellations==3);
    s.project.doc.layers[1].locked=true;
    panel.open({1},true);
    CHECK(table->topLevelItem(1)->isDisabled() && table->topLevelItem(1)->checkState(0)==Qt::Unchecked);
    CHECK(s.history(true));
    CHECK(!panel.apply() && cancellations==4 && commits==2 && !s.dirty());
}
}
int main(int argc,char **argv) {
    QApplication app(argc,argv);
    try {
        inheritance();
        guards();
        stacks();
        storage();
        inspector();
    } catch (const std::exception &error) {
        std::cerr<<error.what()<<'\n';
        return 1;
    }
    return 0;
}
