#include "live_paths.h"
#include <QtWidgets>
#include <iostream>

using namespace cel;
#define CHECK(test) do {if (!(test)) throw std::runtime_error("Line "+std::to_string(__LINE__)+" " #test);} while (false)

namespace {
bool near(QPointF a,QPointF b) {return QLineF(a,b).length()<.001;}
struct Studio {
    Session s;
    LivePaths ui{s};
    std::optional<Document> preview;
    QTransform view;
    int gradient=-1;
    Studio(bool blank=false) {
        auto doc=Document::create(false,{320,200},24,"Paths",48);
        Layer art{doc.nextId++,"Flower",true,false,{}};
        VectorShape petal,disc;
        petal.path.moveTo(30,80);
        petal.path.cubicTo(60,10,120,10,170,80);
        petal.path.lineTo(130,140);
        petal.path.lineTo(35,150);
        petal.path.closeSubpath();
        petal.fill=Qt::green;
        petal.gradient=Gradient{false,{30,80},{170,80},Qt::green,Qt::blue};
        disc.path.addEllipse(QPointF(230,95),35,35);
        disc.fill=Qt::red;
        art.vectorArt=blank ? VectorArt{}:VectorArt{{disc,petal}};
        art.motion.tracks[Rotation].base=23;
        art.motion.tracks[PositionX].base=18;
        art.motion.tracks[ScaleY].base=121;
        doc.layers.prepend(art);
        s.project.doc=std::move(doc);
        s.select({0,11,0});
        ui.commit=[this](Document next){
            CHECK(!preview);
            const bool ok=s.commit(std::move(next),s.target);
            ui.sync();
            return ok;
        };
        ui.preview=[this](const Document *doc){if (doc) preview=*doc;else preview.reset();};
        ui.seek=[this](int f){s.select({0,f,0});ui.sync();};
        ui.gradientRequested=[this](int i){gradient=i;};
        ui.setInk(QColor("#c74a7e"));
        ui.open(false,blank);
        ui.resize(270,612);
        ui.show();
        QApplication::processEvents();
        view.translate(725,35);
        view.scale(-2.2,2.2);
    }
    const VectorShape &item(int i=1) const {return s.row().vectorArt->shapes[i];}
    const QPainterPath &path(int i=1) const {return item(i).path;}
    QPointF screen(QPointF pt) const {
        const auto &doc=s.project.doc;
        return (worldTransform(doc,doc.size,s.target.row,s.target.frame)*view).map(pt);
    }
    bool press(QPointF p,Qt::KeyboardModifiers mods={}) {return ui.press(screen(p),view,mods);}
    void move(QPointF p,bool final=false,Qt::KeyboardModifiers mods={}) {ui.move(screen(p),view,mods,final);}
    void drag(QPointF from,QPointF to,Qt::KeyboardModifiers mods={}) {
        CHECK(press(from,mods));
        move((from+to)/2,false,mods);
        move(to,true,mods);
    }
    template<class T> T *get(const char *name) {
        auto *w=ui.findChild<T *>(name);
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
    void paint() {
        QImage surface(802,552,QImage::Format_ARGB32_Premultiplied);
        surface.fill(Qt::transparent);
        QPainter p(&surface);
        ui.overlay(p,view);
    }
    void barAction(bool last) {
        paint();
        QRectF bar;
        for (int y=0;y<552;y+=6) for (int x=0;x<802;x+=6)
            if (ui.cursorAt({double(x),double(y)},view)==Qt::PointingHandCursor)
                bar|=QRectF(x,y,1,1);
        CHECK(bar.width()>75);
        const QPointF at(last?bar.right()-10:bar.left()+10,bar.center().y());
        CHECK(ui.press(at,view,{}));
        ui.move(at,view,{},true);
    }
    void undo() {CHECK(s.history(true));ui.sync();}
};

void editNodes() {
    Studio t;
    t.paint();
    const auto old=t.path();
    CHECK(t.press({30,80}));
    t.move({40,85});
    CHECK(t.preview && t.path()==old && !t.s.dirty());
    t.paint();
    CHECK(t.ui.cancel() && !t.preview && !t.s.dirty());
    t.drag({30,80},{40,90});
    CHECK(t.s.before.size()==1);
    CHECK(near(t.path().elementAt(0),{40,90}) && near(t.path().elementAt(t.path().elementCount()-1),{40,90}));
    CHECK(near(t.path().elementAt(1),{70,20}));
    t.drag({70,20},{67,41});
    CHECK(near(t.path().elementAt(1),{67,41}) && near(t.path().elementAt(0),{40,90}));
    t.undo();t.undo();
    CHECK(t.path()==old);
    t.drag({81,92},{93,109});
    CHECK(near(t.path().elementAt(0),{42,97}));
    CHECK(near(t.item().gradient->start,{42,97}));
    t.undo();
    t.click("pathAddNode");
    t.drag({92.5,27.5},{92.5,27.5});
    CHECK(t.path().elementCount()==old.elementCount()+3);
    CHECK(near(t.path().elementAt(3),{92.5,27.5}));
    t.click("pathCorner");
    t.click("pathSmooth");
    t.click("pathDeleteNode");
    CHECK(t.path().elementCount()==old.elementCount());
    t.click("pathStyle");
    CHECK(t.gradient==1);
    t.click("pathDuplicate");
    CHECK(t.s.row().vectorArt->shapes.size()==3);
    t.click("pathDown");
    t.click("pathUp");
    t.click("pathRemove");
    CHECK(t.s.row().vectorArt->shapes.size()==2);
    auto *slider=t.get<QSlider>("pathWeight");
    auto *readout=t.get<QDoubleSpinBox>("pathWidth");
    CHECK(slider->height()==26 && readout->height()==24 && slider->width()>=38);
    CHECK(slider->geometry().center().y()==readout->geometry().center().y() &&
          slider->geometry().right()<readout->geometry().left());
    readout->setValue(MaxBrushSize);
    CHECK(t.item().width==MaxBrushSize && slider->value()==MaxBrushSize*10);
    t.undo();
    const auto before=t.s.before.size();
    slider->setSliderDown(true);slider->setValue(73);slider->setValue(86);
    CHECK(t.preview && t.item().width!=8.6);
    slider->setSliderDown(false);
    CHECK(t.item().width==8.6 && t.s.before.size()==before+1);
    t.get<QComboBox>("pathCap")->setCurrentIndex(1);
    t.get<QComboBox>("pathJoin")->setCurrentIndex(1);
    CHECK(t.item().cap==Qt::FlatCap && t.item().join==Qt::BevelJoin);
    t.s.project.doc.layers[0].locked=true;
    t.ui.sync();
    CHECK(!t.press({30,80}) && !t.get<QDoubleSpinBox>("pathWidth")->isEnabled());
    t.s.select({1,0,0});
    t.ui.sync();
    CHECK(!t.press({30,80}));
}

void draw() {
    Studio t(true);
    CHECK(t.get<QPushButton>("pathPen")->isChecked());
    CHECK(!t.get<QPushButton>("pathClose")->isEnabled());
    t.drag({40,60},{72,54});
    CHECK(t.s.before.empty() && !t.preview);
    t.drag({155,75},{173,80});
    CHECK(t.s.before.size()==1 && t.path(0).elementCount()==4);
    CHECK(near(t.path(0).elementAt(1),{72,54}) && near(t.path(0).elementAt(2),{137,70}));
    CHECK(t.item(0).stroke==QColor("#c74a7e"));
    t.drag({93,120},{93,120});
    t.barAction(true);
    CHECK(near(t.path(0).currentPosition(),{40,60}));
    t.click("pathPen");
    t.click("pathCompound");
    t.drag({62,70},{62,70});t.drag({76,74},{76,74});t.drag({65,79},{65,79});
    t.drag({62,70},{62,70});
    CHECK(t.s.row().vectorArt->shapes.size()==1 && t.path(0).fillRule()==Qt::OddEvenFill);
    CHECK(t.path(0).toSubpathPolygons().size()==2);
    t.click("pathBox");
    t.drag({35,40},{95,135},Qt::ShiftModifier);
    CHECK(near(t.path().boundingRect().bottomRight(),{130,135}));
    t.click("pathEllipse");t.drag({45,60},{110,122});
    t.click("pathStar");t.drag({140,53},{285,164});t.paint();
    t.click("pathPencil");t.drag({85,148},{140,162});
    CHECK(t.s.row().vectorArt->shapes.size()==5);
    t.click("pathPen");t.drag({16,80},{16,80});t.drag({40,90},{40,90});
    CHECK(t.ui.keyPress(Qt::Key_Return,{}));
    CHECK(t.s.row().vectorArt->shapes.size()==6);
    t.undo();
    CHECK(t.s.row().vectorArt->shapes.size()==5);
}

void penSelection() {
    Studio t;
    auto *x=t.get<QDoubleSpinBox>("pathX");
    CHECK(!x->isVisible());
    t.click("pointPrecision");
    CHECK(x->isVisible() && x->value()==30);
    t.click("pointAdd");
    t.drag({170,80},{170,80});
    CHECK(!x->isVisible() && !t.s.dirty());
    t.drag({170,80},{180,85});
    CHECK(near(t.path().elementAt(0),{40,85}) && near(t.path().elementAt(3),{180,85}));
    CHECK(near(t.path().elementAt(4),{130,140}) && t.s.before.size()==1);
    t.click("pointSubtract");
    t.drag({180,85},{180,85});
    CHECK(x->isVisible() && x->value()==40);
    t.click("pointReplace");
    t.drag({130,140},{130,140});
    CHECK(x->value()==130 && t.s.before.size()==1);
    CHECK(!t.get<QDoubleSpinBox>("pathTrimStart")->isVisible());
    t.click("pathTrimDetails");
    CHECK(t.get<QDoubleSpinBox>("pathTrimStart")->isVisible());
}
void selectionAndInterruption() {
    Studio t;
    t.drag({170,80},{170,80},Qt::ShiftModifier);
    CHECK(t.ui.keyPress(Qt::Key_Right,Qt::ShiftModifier));
    CHECK(near(t.path().elementAt(0),{40,80}) && near(t.path().elementAt(3),{180,80}));
    CHECK(near(t.path().elementAt(1),{70,10}) && near(t.path().elementAt(2),{130,10}));
    CHECK(near(t.path().elementAt(4),{130,140}));
    t.undo();
    t.click("pathPrevious");
    const auto circle=t.path(0);
    t.get<QComboBox>("pathHandles")->setCurrentIndex(2);
    t.drag(circle.elementAt(1),{274,119});
    CHECK(near(t.path(0).elementAt(circle.elementCount()-2),{256,71}));
    t.undo();
    CHECK(t.press(circle.elementAt(0)));
    t.move({245,110});
    CHECK(t.preview);
    t.ui.seek(17);
    t.move({240,125},true);
    CHECK(!t.preview && t.path(0)==circle && t.s.before.empty());
    t.click("pathRemove");
    t.click("pathRemove");
    CHECK(t.s.row().vectorArt->shapes.isEmpty());
    t.paint();
    t.undo();
    CHECK(t.s.row().vectorArt->shapes.size()==1);
}

void animate() {
    Studio t;
    t.click("pathMorph");
    CHECK(t.ui.morphing());
    const auto before=t.path();
    t.drag({30,80},{55,85});
    CHECK(t.s.row().morph.size()==3 && t.path()==before && t.s.before.size()==1);

    CHECK(morphFrames(t.s.row().morph)==QVector<int>({0,11}));
    CHECK(near(t.s.row().morph.value({1,0})[11].value,{55,85}));
    CHECK(near(t.s.row().morph.value({1,1})[11].value,{85,15}));
    CHECK(near(t.s.row().morph.value({1,before.elementCount()-1})[11].value,{55,85}));
    t.paint();
    CHECK(!t.get<QPushButton>("pathEdit")->isEnabled());
    CHECK(t.ui.jumpKey(-1) && t.s.target.frame==0);
    t.get<QComboBox>("morphEase")->setCurrentIndex(int(Ease::Linear));
    CHECK(t.s.row().morph.value({1,0})[0].ease==Ease::Linear);
    CHECK(t.ui.jumpKey(1) && t.s.target.frame==11);
    t.get<QSpinBox>("morphDestination")->setValue(21);
    t.click("morphMove");
    CHECK(morphFrames(t.s.row().morph)==QVector<int>({0,20}) && t.s.target.frame==20);
    t.ui.seek(10);
    CHECK(near(t.s.row().vectorAt(10).shapes[1].path.elementAt(0),{42.5,82.5}));
    t.barAction(false);
    CHECK(t.s.row().morph.value({1,0}).contains(10) && !t.s.row().morph.contains({0,0}));
    CHECK(t.ui.toggleKey() && !t.s.row().morph.value({1,0}).contains(10));
    t.click("morphAll");
    CHECK(t.s.row().morph.size()==before.elementCount());
    t.click("morphScope");
    t.click("morphDelete");
    CHECK(!morphFrames(t.s.row().morph).contains(10));
    auto &art=*t.s.project.doc.layers[0].vectorArt;
    art.shapes[1].hiddenSegments={{.2,.8}};
    const auto tracks=t.s.row().morph;
    t.ui.sync();
    t.click("pathRestoreCuts");
    CHECK(t.s.row().vectorArt->shapes[1].hiddenSegments.isEmpty() && t.s.row().morph==tracks);
    t.undo();
    CHECK(t.s.row().vectorArt->shapes[1].hiddenSegments.size()==1 && t.s.row().morph==tracks);
    const auto posed=t.s.row().vectorAt(10);
    t.click("morphScope");
    t.click("morphCancelScope");
    CHECK(t.ui.morphing() && t.s.row().morph==tracks);
    t.click("morphScope");
    t.click("morphFreeze");
    CHECK(!t.ui.morphing() && t.s.row().morph.isEmpty() && *t.s.row().vectorArt==posed);
    t.undo();
    CHECK(t.ui.morphing() && !t.s.row().morph.isEmpty());
    t.s.project.doc.layers[0].locked=true;
    t.ui.sync();
    const auto locked=t.s.row().morph;
    t.ui.toggleKey();
    CHECK(t.s.row().morph==locked);
}
}
int main(int argc,char **argv) {
    QApplication app(argc,argv);
    try {editNodes();draw();penSelection();selectionAndInterruption();animate();}
    catch (const std::exception &e) {std::cerr<<e.what()<<'\n';return 1;}
    return 0;
}
