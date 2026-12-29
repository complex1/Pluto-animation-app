#include "puppet_keys.h"
#include <QtWidgets>
#include <iostream>
#include <stdexcept>

using namespace cel;
namespace {
#define CHECK(expr) do { if (!(expr)) throw std::runtime_error("Line " + std::to_string(__LINE__) + " " #expr); } while (false)

void mouse(QWidget *w,QEvent::Type type,QPointF pt) {
    const bool release=type==QEvent::MouseButtonRelease;
    QMouseEvent event(type,pt,pt,pt,type==QEvent::MouseMove?Qt::NoButton:Qt::LeftButton,
                      release?Qt::NoButton:Qt::LeftButton,Qt::NoModifier);
    QApplication::sendEvent(w,&event);
}

void verify() {
    PuppetKeys ui;
    auto button=[&](QString name) {
        auto *b=ui.findChild<QPushButton *>("puppet"+name);
        CHECK(b);
        return b;
    };
    auto *ease=ui.findChild<QComboBox *>("puppetEase");
    auto *pins=ui.findChild<QComboBox *>("puppetPin");
    auto *px=ui.findChild<QDoubleSpinBox *>("puppetX");
    auto *py=ui.findChild<QDoubleSpinBox *>("puppetY");
    auto *angle=ui.findChild<QDoubleSpinBox *>("puppetRotation");
    auto *graph=ui.findChild<QWidget *>("puppetCurve");
    auto *x=ui.findChild<QDoubleSpinBox *>("puppetCurveX1");
    auto *y=ui.findChild<QDoubleSpinBox *>("puppetCurveY2");
    CHECK(ease && pins && px && py && angle && graph && x && y);
    CHECK(!ui.findChild<QSlider *>("puppetKeyStrip") && !ui.findChild<QPushButton *>("puppetPlay"));
    CHECK(ui.findChild<QHBoxLayout *>("puppetPinRow"));
    auto *position=button("XKey"),*vertical=button("YKey"),*rotation=button("RotationKey");
    auto *automatic=button("Auto"),*all=button("KeyAll");
    CHECK(!position->isEnabled() && !ease->isEnabled() && !all->isEnabled());
    PuppetAnimation anim;
    PuppetPinTrack a,b;
    a.rest={20,20};
    a.x.base=a.y.base=20;
    a.x.keys={{4,Key{20}},{16,Key{80}}};
    a.y.keys={{4,Key{20}},{16,Key{40}}};
    b.rest={100,90};
    b.x.base=100;b.y.base=90;
    b.rotation.keys={{0,Key{30}},{9,Key{60}},{24,Key{90}}};
    anim.pins={a,b};
    QSet<int> selected{0};
    int frame=4,edits=0;
    bool playing=false;
    auto sync=[&]{ui.sync(anim,selected,frame,4,20,playing);};
    ui.seek=[&](int f){frame=f;sync();};
    ui.pinSelected=[&](int i){selected={i};sync();};
    int focused=-1,changedChannel=-1,allCount=0;
    double changedValue=0;
    ui.propertySelected=[&](int i){focused=i;};
    ui.valueChanged=[&](int i,double v){changedChannel=i;changedValue=v;};
    ui.keyAll=[&]{++allCount;};
    int autoCount=0;
    ui.autoKeyChanged=[&](bool){++autoCount;};
    ui.changed=[&](PuppetAnimation updated){
        CHECK(validPuppet(updated,{200,200}));
        anim=std::move(updated);
        ++edits;
        sync();
    };
    ui.resize(256,345);
    ui.show();
    sync();
    QApplication::processEvents();
    CHECK(ui.width()==256 && position->isChecked() && !rotation->isChecked());
    CHECK(px->value()==20 && py->value()==20 && angle->value()==0);
    CHECK(pins->count()==2 && pins->currentIndex()==0);
    mouse(angle,QEvent::MouseButtonPress,{24,12});
    mouse(angle,QEvent::MouseMove,{42,12});
    CHECK(changedChannel==-1 && !edits);
    mouse(angle,QEvent::MouseButtonRelease,{64,12});
    CHECK(changedChannel==Rotation && changedValue>0 && !edits);
    changedChannel=-1;
    ui.setProperty(PositionX);
    sync();
    ui.showPose(PuppetPin{{20,20},{10.5,30.25},27});
    CHECK(px->value()==10.5 && py->value()==30.25 && angle->value()==27);
    CHECK(changedChannel==-1 && anim.pins[0]==a && edits==0);
    sync();
    CHECK(px->value()==20 && py->value()==20 && angle->value()==0);
    pins->setCurrentIndex(1);
    CHECK(selected==QSet<int>{1} && px->value()==100 && py->value()==90);
    CHECK(!position->isChecked() && !rotation->isChecked() && angle->value()>30);
    pins->setCurrentIndex(0);
    button("LabelRotation")->click();
    CHECK(focused==Rotation && ui.property()==Rotation && !ease->isEnabled());
    py->setValue(23);
    CHECK(changedChannel==PositionY && changedValue==23 && focused==PositionY);
    ui.setProperty(PositionX);
    CHECK(focused==PositionY && ui.property()==PositionX && button("LabelX")->isChecked());
    ui.setAutoKey(false);
    CHECK(autoCount==0 && !automatic->isChecked());
    automatic->click();
    CHECK(autoCount==1 && automatic->isChecked());
    all->click();
    CHECK(allCount==1);
    CHECK(!ui.jumpKey(-1));
    button("NextKey")->click();
    CHECK(frame==16 && !ui.jumpKey(1));
    // As in Motion, the final key edits the interval to its left.
    ease->setCurrentIndex(int(Ease::Hold));
    CHECK(edits==1 && anim.pins[0].x.value(10)==20 && anim.pins[0].y.value(10)==30);
    CHECK(anim.pins[1]==b);
    ui.seek(10);
    ease->setCurrentIndex(int(Ease::Custom));
    QApplication::processEvents();
    CHECK(graph->isVisible() && ui.width()==256);
    x->setValue(.6);
    CHECK(anim.pins[0].x.keys[4].curve.x1==.6 && anim.pins[0].y==a.y);
    CHECK(anim.pins[0].x.value(10)>20 && anim.pins[0].x.value(10)<80);
    std::optional<PuppetAnimation> draft;
    ui.preview=[&](const PuppetAnimation &value){draft=value;};
    auto before=edits;
    const QPointF p1(9+.6*(graph->width()-18),9+.9*(graph->height()-18));
    const auto original=anim;
    mouse(graph,QEvent::MouseButtonPress,p1);
    mouse(graph,QEvent::MouseMove,p1+QPointF(-30,-10));
    CHECK(draft && anim==original && edits==before);
    CHECK(x->value()==draft->pins[0].x.keys[4].curve.x1 && x->value()<.6);
    CHECK(puppetPose(*draft,frame)!=puppetPose(anim,frame));
    CHECK(ui.cancelPreview() && !ui.cancelPreview());
    CHECK(x->value()==.6);
    mouse(graph,QEvent::MouseButtonRelease,p1+QPointF(-30,-10));
    CHECK(anim==original && edits==before);
    // Releasing back at the start ends the temporary canvas preview even
    // though the owner should discard the unchanged edit.
    mouse(graph,QEvent::MouseButtonPress,p1);
    mouse(graph,QEvent::MouseMove,p1+QPointF(-30,-10));
    mouse(graph,QEvent::MouseButtonRelease,p1);
    CHECK(anim==original && edits==before+1 && x->value()==.6);
    before=edits;
    mouse(graph,QEvent::MouseButtonPress,p1);
    mouse(graph,QEvent::MouseMove,p1+QPointF(-30,-10));
    ui.seek(11);
    mouse(graph,QEvent::MouseButtonRelease,p1+QPointF(-30,-10));
    CHECK(!ui.cancelPreview() && anim==original && edits==before && x->value()==.6);
    ui.seek(10);
    mouse(graph,QEvent::MouseButtonPress,p1);
    mouse(graph,QEvent::MouseMove,p1+QPointF(-30,-10));
    mouse(graph,QEvent::MouseButtonRelease,p1+QPointF(-35,-22));
    CHECK(edits==before+1 && x->value()<.6 && x->value()==anim.pins[0].x.keys[4].curve.x1);
    CHECK(anim.pins[0].y==a.y);
    button("CurveOvershoot")->click();
    y->setValue(1.35);
    CHECK(anim.pins[0].x.keys[4].curve.y2==1.35);
    button("CurveOvershoot")->click();
    CHECK(anim.pins[0].x.keys[4].curve.y2==1.);
    const auto current=puppetPose(anim,frame)[0].position;
    position->click();
    CHECK(position->isChecked() && puppetPose(anim,frame)[0].position==current);
    CHECK(anim.pins[0].x.keys[frame].ease==Ease::Custom);
    position->click();
    CHECK(!position->isChecked() && anim.pins[0].x.keys.size()==2);
    rotation->click();
    CHECK(rotation->isChecked() && anim.pins[0].rotation.keys.contains(10));
    CHECK(ui.property()==Rotation && anim.pins[0].rotation.keys.contains(4));
    ui.seek(4);
    ease->setCurrentIndex(int(Ease::EaseIn));
    CHECK(anim.pins[0].rotation.keys[4].ease==Ease::EaseIn);
    CHECK(anim.pins[0].x.keys[4].ease==Ease::Custom && anim.pins[1]==b);
    CHECK(ui.toggleKey() && ui.jumpKey(1) && frame==10);
    CHECK(ui.toggleKey() && anim.pins[0].rotation.keys.isEmpty());
    ui.setAnchorFirst(false);
    CHECK(ui.toggleKey() && anim.pins[0].rotation.keys.size()==1);
    CHECK(ui.toggleKey() && anim.pins[0].rotation.keys.isEmpty());
    // Empty selection edits the chosen property on all pins. Multi-select
    // keeps the other pin positions intact and supports grouped key edits.
    selected.clear();
    sync();
    CHECK(!px->isEnabled() && !angle->isEnabled() && !py->isEnabled());
    CHECK(ui.jumpKey(-1) && frame==9 && !ui.jumpKey(-1));
    ui.setProperty(PositionX);
    CHECK(ui.jumpKey(-1) && frame==4 && !ui.jumpKey(-1));
    CHECK(ui.toggleKey());
    CHECK(position->isChecked() && !rotation->isChecked() && !vertical->isChecked());
    CHECK(anim.pins[1].x.keys[4].value==100 && anim.pins[0].x.keys[4].value==20);
    ease->setCurrentIndex(int(Ease::Custom));
    CHECK(anim.pins[1].x.keys[4].ease==Ease::Custom);
    CHECK(graph->isVisible() && anim.pins[1].x.keys[4].curve==anim.pins[0].x.keys[4].curve);
    CHECK(ui.jumpKey(1) && frame==16 && !ui.jumpKey(1));
    selected={0,1};
    sync();
    CHECK(!px->isEnabled() && !vertical->isChecked());
    vertical->click();
    CHECK(vertical->isChecked() && anim.pins[1].y.keys.contains(16));
    playing=true;
    sync();
    CHECK(!position->isEnabled() && !ui.toggleKey() && !all->isEnabled());
    CHECK(!ease->isEnabled() && !pins->isEnabled() && !ui.jumpKey(-1));
    playing=false;
    sync();
    CHECK(position->isEnabled() && pins->isEnabled());

}
}

int main(int argc,char **argv) {
    QApplication app(argc,argv);
    try {verify();}
    catch (const std::exception &e) {std::cerr<<e.what()<<'\n';return 1;}
    return 0;
}
