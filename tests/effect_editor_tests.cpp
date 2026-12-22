#include "effect_editor.h"
#include "rig_editor.h"
#include <QtWidgets>
#include <iostream>

using namespace cel;
#define CHECK(expr) do { if (!(expr)) throw std::runtime_error("Line "+std::to_string(__LINE__)+" " #expr); } while (false)
namespace {
struct Controls {
    QDialog *dialog;
    template<class T> T *get(const QString &name) {
        auto *widget=dialog->findChild<T *>(name);
        CHECK(widget);
        return widget;
    }
    void click(const QString &name) {
        auto *button=get<QPushButton>(name);
        if (!button->isEnabled()) throw std::runtime_error("Disabled "+name.toStdString());
        button->click();
    }
    void add(const QString &text) {
        get<QComboBox>("fxSearch")->setEditText(text);
        click("fxAdd");
    }
    void capture(const QString &name) {
        const auto folder=qEnvironmentVariable("CELSTUDIO_FX_CAPTURE");
        if (!folder.isEmpty()) {
            QApplication::processEvents();
            CHECK(dialog->grab().save(folder+"/"+name+".png"));
        }
    }
    void dragCorner(bool edge=false) {
        auto *board=get<QWidget>("fxPreview");
        const double scale=std::min((board->width()-36.)/320,(board->height()-36.)/200);
        const QPointF start((board->width()-320*scale)/2.+(edge ? 160*scale : 0.),(board->height()-200*scale)/2.);
        auto send=[&](QPointF p,QEvent::Type type) {
            auto buttons=type==QEvent::MouseButtonRelease ? Qt::NoButton : Qt::LeftButton;
            QMouseEvent event(type,p,p,p,Qt::LeftButton,buttons,Qt::NoModifier,Qt::MouseEventNotSynthesized);
            QApplication::sendEvent(board,&event);
        };
        send(start,QEvent::MouseButtonPress);
        send(start+QPointF(16,5)*scale,QEvent::MouseMove);
        send(start+QPointF(32,10)*scale,QEvent::MouseButtonRelease);
    }
};
bool visit(Session &s,std::function<void(Controls)> action,bool accept=true) {
    QString error;
    std::exception_ptr failure;
    bool called=false;
    QTimer::singleShot(0,[&]{
        auto *dlg=qobject_cast<QDialog *>(QApplication::activeModalWidget());
        called=true;
        try {
            CHECK(dlg);
            Controls ui{dlg};
            action(ui);
            if (accept) ui.click("accent"); else dlg->reject();
        } catch (...) {
            failure=std::current_exception();
            if (dlg) dlg->reject();
        }
    });
    bool edited=editEffects(nullptr,s,error,[](QWidget *parent,Session &draft,bool mesh,QString &why){
        return mesh ? editLayerMesh(parent,draft,why) : editRig(parent,draft,RigPage::Setup,why);
    });
    if (failure) std::rethrow_exception(failure);
    CHECK(called && error.isEmpty());
    return edited;
}
Session fixture() {
    auto doc=Document::create(false,{320,200},24,"Lantern",48);
    doc.background=QColor("#344553");
    Layer layer{doc.nextId++,"Lantern",true,false,{}};
    VectorShape disc;
    disc.path.addEllipse(QPointF(145,85),48.,48.);
    disc.fill=QColor("#feac74");disc.stroke=Qt::transparent;
    layer.vectorArt=VectorArt{{disc}};
    doc.layers.prepend(layer);
    CHECK(doc.valid());
    return {Project{doc,{},0},{0,10,0},{},{},{},{}};
}
void stackAndKeys() {
    auto s=fixture();
    const auto before=s.project.doc.image(10);
    CHECK(!visit(s,[](Controls ui){ui.add("blur");},false) && !s.dirty());
    CHECK(visit(s,[](Controls ui){
        ui.add("Blur");
        auto *num=ui.get<QDoubleSpinBox>("fxValue0");
        num->setValue(6);
        ui.get<QCheckBox>("fxAuto")->click();
        num->setValue(19);
        ui.click("fxPrevious");
        CHECK(num->value()==6);
        ui.click("fxNext");
        CHECK(num->value()==19);
        auto *timing=ui.get<QComboBox>("fxEase");
        timing->setCurrentIndex(int(Ease::Sine));timing->activated(int(Ease::Sine));
        auto *name=ui.get<QLineEdit>("fxName");
        name->setText("Fog");name->editingFinished();
        ui.add("pixel");
        ui.click("fxUp");
        ui.click("fxCopy");
        ui.click("fxPaste");
        ui.click("fxDelete");
        ui.click("fxUndo");
        CHECK(ui.get<QListWidget>("fxStack")->count()==3);
        ui.click("fxRedo");
        auto *list=ui.get<QListWidget>("fxStack");
        CHECK(list->count()==2 && list->item(1)->text()=="Fog");
        list->item(0)->setCheckState(Qt::Unchecked);
        ui.add("shadow");
        ui.capture("shadow");
        ui.get<QComboBox>("fxQuality")->setCurrentIndex(1);
        ui.get<QComboBox>("fxCompare")->setCurrentIndex(1);
        CHECK(!ui.get<QWidget>("fxPreview")->grab().isNull());
        ui.capture("split");
    }));
    CHECK(s.before.size()==1 && s.row().effects.size()==3 && s.project.doc.image(10)!=before);
    const auto fx=s.row().effects;
    CHECK(fx[0].type==Fx::Pixelate && !fx[0].enabled);
    CHECK(fx[1].name=="Fog" && fx[1].params[0].keys.keys()==QList<int>({0,10}));
    CHECK(fx[1].value(0,0)==6 && fx[1].value(0,10)==19 && fx[1].params[0].keys[10].ease==Ease::Sine);
    CHECK(s.history(true) && s.row().effects.isEmpty() && s.project.doc.image(10)==before);
    CHECK(s.history(false) && s.row().effects==fx);
    s.select({1,10,0});
    CHECK(visit(s,[](Controls ui){ui.click("fxPaste");}));
    CHECK(s.row().effects.size()==1 && s.row().effects.first().type==Fx::Pixelate);
}
void geometry() {
    for (const auto kind : {Fx::Perspective,Fx::Warp}) {
        auto s=fixture();
        s.project.doc.layers[0].effects.append(makeEffect(kind));
        CHECK(visit(s,[](Controls ui) {
            ui.get<QCheckBox>("fxAuto")->click();
            ui.dragCorner();
            ui.click("fxUndo");
            CHECK(ui.get<QDoubleSpinBox>("fxValue0")->value()==0);
            ui.click("fxRedo");
            ui.capture("handles");
        }));
        const auto &fx=s.row().effects.first();
        CHECK(fx.params[0].keys.size()==2 && fx.params[1].keys.size()==2);
        CHECK(fx.params[2].keys.isEmpty());
        CHECK(std::abs(fx.value(0,10)-10)<.01 && std::abs(fx.value(1,10)-5)<.01);
    }
}
void gallery() {
    auto s=fixture();
    CHECK(visit(s,[](Controls ui){
        CHECK(ui.get<QLabel>("fxLibraryCount")->text().toInt()==int(Fx::Count)+2);
        ui.click("fxTileStroke");
        CHECK(ui.get<QComboBox>("fxChoice3")->currentIndex()==1);
        ui.click("fxColorKey");
        ui.click("fxPick");
        auto *canvas=ui.get<QWidget>("fxPreview");
        const auto p=QPointF(canvas->rect().center());
        QMouseEvent event(QEvent::MouseButtonPress,p,p,p,Qt::LeftButton,Qt::LeftButton,Qt::NoModifier);
        QApplication::sendEvent(canvas,&event);
        CHECK(ui.get<QPushButton>("fxColor")->text()=="#FEAC74");
        CHECK(!ui.get<QPushButton>("fxPick")->isChecked());
        ui.click("fxPrevious");
        CHECK(ui.get<QPushButton>("fxColor")->text()=="#000000");
        ui.click("fxNext");
        ui.click("fxTileShadow");
        auto *list=ui.get<QListWidget>("fxStack");
        list->item(0)->setSelected(true);
        CHECK(list->selectedItems().size()==2);
        ui.click("fxCopy");
        ui.click("fxDelete");
        CHECK(!list->count());
        ui.click("fxPaste");
        CHECK(list->count()==2);
        ui.click("fxTileTurbulence");
        CHECK(ui.get<QComboBox>("fxChoice9")->currentIndex()==1);
        ui.get<QComboBox>("fxChoice9")->setCurrentIndex(2);
        ui.get<QDoubleSpinBox>("fxValue1")->setValue(-9);
        ui.click("fxTilePixelate");
        CHECK(ui.get<QDoubleSpinBox>("fxValue1")->value()==50);
        ui.click("fxTileParallax");
    }));
    CHECK(s.project.doc.cameraRow()==0 && s.target.row==1 && s.row().effects.size()==5);
    const auto list=s.row().effects;
    CHECK(list[0].type==Fx::Stroke && list[1].type==Fx::Shadow && list[2].type==Fx::Turbulence);
    CHECK(list[0].colorAt(10)==QColor("#feac74") && list[0].colorAt(0)==Qt::black);
    CHECK(list[2].params[1].base==-9 && list[2].params[9].base==2);
    CHECK(s.history(true) && s.project.doc.cameraRow()<0 && s.row().effects.isEmpty());
    CHECK(!visit(s,[](Controls ui){ui.click("fxTileParallax");},false));
    CHECK(s.project.doc.cameraRow()<0);
    CHECK(visit(s,[](Controls ui){
        ui.click("fxTilePerspective");
        ui.dragCorner(true);
        ui.click("fxUndo");
        CHECK(ui.get<QDoubleSpinBox>("fxValue2")->value()==0);
        ui.click("fxRedo");
    }));
    const auto edge=s.row().effects.first();
    for (int i:{0,2}) {
        CHECK(std::abs(edge.value(i,10)-10)<.01);
        CHECK(std::abs(edge.value(i+1,10)-5)<.01);
    }
    CHECK(edge.value(5,10)==0);
}
void rigGallery() {
    auto edit=[](Controls ui){
        ui.click("fxTileBlur");
        for (bool mesh:{false,true}) {
            bool visited=false;
            std::exception_ptr failure;
            QTimer::singleShot(0,ui.dialog,[&]{
                auto *dlg=qobject_cast<QDialog *>(QApplication::activeModalWidget());
                try {
                    CHECK(dlg && dlg!=ui.dialog);
                    Controls inside{dlg};
                    if (mesh) inside.click("meshGenerate");
                    else {
                        auto *board=inside.get<QWidget>("rigBoard");
                        auto draw=[&](QEvent::Type type,QPointF at) {
                            QMouseEvent event(type,at,at,at,Qt::LeftButton,
                                type==QEvent::MouseButtonPress ? Qt::LeftButton : Qt::NoButton,Qt::NoModifier);
                            QApplication::sendEvent(board,&event);
                        };
                        const auto center=QPointF(board->rect().center());
                        draw(QEvent::MouseButtonPress,center);
                        draw(QEvent::MouseButtonRelease,center+QPointF(70,10));
                    }
                    inside.click("accent");
                    visited=true;
                } catch (...) {
                    failure=std::current_exception();
                    if (dlg) dlg->reject();
                }
            });
            ui.click(mesh ? "fxTileMesh" : "fxTileBones");
            if (failure) std::rethrow_exception(failure);
            CHECK(visited);
        }
        ui.click("fxUndo");
        ui.click("fxRedo");
    };
    auto s=fixture();
    CHECK(!visit(s,edit,false) && !s.dirty() && !s.row().skeleton && !s.row().mesh);
    CHECK(visit(s,edit));
    CHECK(s.before.size()==1 && s.row().skeleton && s.row().mesh && s.row().effects.size()==1);
    CHECK(s.history(true) && !s.row().skeleton && !s.row().mesh && s.row().effects.isEmpty());
}
void group() {
    auto s=fixture();
    auto &doc=s.project.doc;
    Layer group{doc.nextId++,"Loop",true,false,{}};
    doc.layers[0].stack.depth=1;
    doc.layers[0].effects.append(makeEffect(Fx::Parallax));
    group.stack.group=true;
    group.playback=GroupPlayback{3,8,19,Playback::Loop};
    doc.layers.prepend(group);
    s.select({1,1,0});
    CHECK(visit(s,[](Controls ui) {
        CHECK(!ui.get<QDoubleSpinBox>("fxValue0")->isEnabled());
        ui.get<QSpinBox>("fxFrame")->setValue(12);
        ui.click("fxOrigin");
        ui.click("fxKey0");
        ui.click("fxNext");
        CHECK(ui.get<QSpinBox>("fxFrame")->value()==14);
    }));
    const auto &fx=s.row().effects.first();
    CHECK(fx.params[1].base==12 && fx.params[0].keys.keys()==QList<int>({3,6}));
    doc.layers[0].locked=true;
    QString error;
    CHECK(!editEffects(nullptr,s,error) && !error.isEmpty());
}
}
int main(int argc,char **argv) {
    QApplication app(argc,argv);
    try {
        stackAndKeys();
        geometry();
        gallery();
        rigGallery();
        group();
        std::cout<<"Gallery, multi-edit, color sampling, keyframes, distortion handles, rigging, parallax and group clocks passed\n";
    } catch (const std::exception &e) {
        std::cerr<<e.what()<<"\n";
        return 1;
    }
}
