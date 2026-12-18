#include "motion_panel.h"
#include <QtWidgets>
#include <iostream>
#include <stdexcept>

using namespace cel;
namespace {
#define CHECK(expr) do { if (!(expr)) throw std::runtime_error("Line " + std::to_string(__LINE__) + " " #expr); } while (false)

template<class T>
T *find(QWidget &panel, const QString &name) {
    for (auto *widget : panel.findChildren<T *>())
        if (widget->accessibleName() == name) return widget;
    throw std::runtime_error(name.toStdString());
}

void verify() {
    Session s{Project{Document::create(false),{},0},{0,12,0},{},{},{},{}};
    MotionPanel panel(s);
    panel.resize(285,720);
    panel.show();
    QApplication::processEvents();
    CHECK(panel.width()==285);
    int active=-1;
    bool autoKey=true, anchor=true;
    panel.propertySelected = [&](int i) { active=i; };
    panel.seek = [&](int f) { s.select({s.target.row,f,0}); panel.sync(); };
    panel.options = [&](bool a,bool b){ autoKey=a; anchor=b; };
    panel.chooseRow = [&](int r){s.select({r,s.target.frame,0}); panel.sync(); };
    auto *x = find<QDoubleSpinBox>(panel,"Position X");
    auto *diamond = find<QPushButton>(panel,"Toggle Position X key");
    auto *easing = find<QComboBox>(panel,"Outgoing easing");
    auto *step = find<QSpinBox>(panel,"Frame step");
    CHECK(!diamond->isChecked() && !easing->isEnabled());
    x->setValue(144);
    CHECK(active==PositionX && diamond->isChecked() && easing->isEnabled());
    CHECK(s.before.size()==1 && s.row().motion.value(PositionX,5)==60);
    easing->activated(int(Ease::EaseIn));
    step->setValue(3);
    CHECK(s.before.size()==3);
    // The last key still edits the incoming interval on this two-key track.
    CHECK(s.row().motion.value(PositionX,5)==9);
    panel.seek(5);
    CHECK(x->value()==9 && !diamond->isChecked() && step->value()==3);
    CHECK(easing->currentIndex()==int(Ease::EaseIn));
    diamond->click();
    CHECK(diamond->isChecked() && s.row().motion.tracks[PositionX].keys.size()==3);
    diamond->click();
    CHECK(!diamond->isChecked() && s.row().motion.value(PositionX,5)==9);
    panel.jump(1);
    CHECK(s.target.frame==12 && x->value()==144);
    panel.jump(-1);
    CHECK(s.target.frame==0 && x->value()==0);
    panel.seek(9);
    auto *first = find<QPushButton>(panel,"Preserve the original value at frame 1 on the first automatic edit");
    auto *automatic = find<QPushButton>(panel,"Add a key on every changed property");
    first->click();
    CHECK(autoKey && !anchor);
    find<QDoubleSpinBox>(panel,"Rotation")->setValue(370);
    CHECK(s.row().motion.tracks[Rotation].keys.size()==1 && s.row().motion.value(Rotation,0)==370);
    automatic->click();
    CHECK(!autoKey && !first->isEnabled());
    find<QDoubleSpinBox>(panel,"Scale Y")->setValue(-50);
    CHECK(s.row().motion.tracks[ScaleY].keys.isEmpty() && s.row().motion.value(ScaleY,0)==-50);
    x->setValue(-48);
    CHECK(s.row().motion.tracks[PositionX].keys.contains(9));
    panel.keyPose();
    for (const auto &track : s.row().motion.tracks) CHECK(track.keys.contains(9));
    CHECK(s.history(true));
    panel.sync();
    CHECK(s.row().motion.tracks[Opacity].keys.isEmpty());
    s.project.doc.length=MaxFrames;
    panel.seek(MaxFrames-1);
    x->setValue(321);
    CHECK(s.target.frame==MaxFrames-1 && s.row().motion.tracks[PositionX].keys.contains(MaxFrames-1));
    step->setValue(5000);
    CHECK(step->value()==5000 && s.row().motion.tracks[PositionX].keys[12].step==5000);
    panel.jump(-1);
    CHECK(s.target.frame==12);
    panel.jump(1);
    CHECK(s.target.frame==MaxFrames-1 && x->value()==321);
    panel.seek(MaxFrames-2);
    x->setValue(111);
    CHECK(s.row().motion.pathAt(MaxFrames-2).last==MaxFrames-1);
    QApplication::processEvents();
    CHECK(panel.width()==285);
    panel.seek(9);
    CHECK(s.addRow("Other"));
    panel.sync();
    auto *rows = find<QComboBox>(panel,"Animation target");
    CHECK(rows->count()==2);
    rows->activated(rows->findText("Ink"));
    CHECK(s.row().name=="Ink" && x->value()==-48);
    s.project.doc.layers[s.target.row].locked=true;
    panel.sync();
    CHECK(!diamond->isEnabled() && !x->isEnabled() && !easing->isEnabled());
    const auto before=s.version;
    panel.toggleKey();
    panel.keyPose();
    CHECK(s.version==before);
}
void dialogTest(const std::function<void()> &open, const std::function<void(QDialog &)> &interact) {
    QObject lifetime;
    std::exception_ptr failure;
    bool shown=false;
    QTimer::singleShot(0,&lifetime,[&]{
        auto *dialog=qobject_cast<QDialog*>(QApplication::activeModalWidget());
        try {
            CHECK(dialog);
            shown=true;
            interact(*dialog);
            CHECK(!dialog->isVisible());
        } catch (...) {
            failure=std::current_exception();
            if (dialog) dialog->reject();
        }
    });
    open();
    if (failure) std::rethrow_exception(failure);
    CHECK(shown);
}

void verifyCurves() {
    Session s{Project{Document::create(false),{},0},{0,3,0},{},{},{},{}};
    s.project.doc.layers[0].motion.tracks[Rotation].keys={{0,{0}},{6,{60}},{24,{240}}};
    MotionPanel panel(s);
    panel.resize(285,660);
    panel.setProperty(Rotation);
    panel.show();
    QApplication::processEvents();
    auto *custom=find<QPushButton>(panel,"Custom easing");
    auto *combo=find<QComboBox>(panel,"Outgoing easing");
    CHECK(custom->isEnabled());
    auto open=[&]{ custom->click(); };
    dialogTest(open,[&](QDialog &d){
        auto *plot=find<QWidget>(d,"Easing graph");
        auto *x=find<QDoubleSpinBox>(d,"Outgoing time");
        auto *y=find<QDoubleSpinBox>(d,"Outgoing progress");
        auto *v=find<QDoubleSpinBox>(d,"Incoming progress");
        auto *overshoot=find<QCheckBox>(d,"Allow overshoot");
        CHECK(!overshoot->isChecked() && x->value()==.25 && y->value()==.1);
        const QRectF box=QRectF(plot->rect()).adjusted(48,18,-24,-62);
        auto drag=[&](QEvent::Type type,double time,double progress) {
            const QPointF pos(box.left()+time*box.width(),box.bottom()-progress*box.height());
            QMouseEvent event(type,pos,pos,pos,type==QEvent::MouseMove?Qt::NoButton:Qt::LeftButton,
                              type==QEvent::MouseButtonRelease?Qt::NoButton:Qt::LeftButton,Qt::NoModifier);
            QApplication::sendEvent(plot,&event);
        };
        drag(QEvent::MouseButtonPress,.25,.1);
        drag(QEvent::MouseMove,.35,.72);
        drag(QEvent::MouseButtonRelease,.35,.72);
        CHECK(x->value()==.35 && y->value()==.72);
        overshoot->click();
        v->setValue(1.8);
        y->setValue(-.3);
        overshoot->click();
        CHECK(v->value()==1 && y->value()==0 && v->maximum()==1);
        overshoot->click();
        v->setValue(1.7);
        find<QPushButton>(d,"Copy curve")->click();
        find<QPushButton>(d,"Save default")->click();
        CHECK(!d.grab().isNull());
        d.accept();
    });
    const auto curve=s.row().motion.tracks[Rotation].keys.value(0).curve;
    CHECK(curve.x1==.35 && curve.y2==1.7 && curve.overshoot);
    CHECK(combo->currentIndex()==int(Ease::Custom) && custom->isChecked() && s.before.size()==1);
    s.select({0,15});
    panel.sync();
    dialogTest([&]{combo->activated(int(Ease::Custom));},[&](QDialog &d){
        auto *x=find<QDoubleSpinBox>(d,"Outgoing time");
        CHECK(x->value()==curve.x1);
        x->setValue(.79);
        find<QPushButton>(d,"Use default")->click();
        CHECK(x->value()==curve.x1);
        x->setValue(.98);
        find<QPushButton>(d,"Paste curve")->click();
        CHECK(x->value()==curve.x1);
        d.accept();
    });
    const auto &track=s.row().motion.tracks[Rotation];
    CHECK(track.keys.value(6).curve==curve && track.keys.value(6).ease==Ease::Custom);
    CHECK(qAbs((track.value(15)-60)/180-track.value(3)/60)<1e-8);
    dialogTest(open,[](QDialog &d){
        find<QDoubleSpinBox>(d,"Incoming progress")->setValue(.56);
        d.reject();
    });
    CHECK(s.before.size()==2 && custom->isChecked());
    CHECK(s.history(true) && s.row().motion.tracks[Rotation].keys.value(6).ease==Ease::Linear);
    CHECK(s.history(false) && s.row().motion.tracks[Rotation].keys.value(6).curve==curve);
    s.project.doc.layers[0].locked=true;
    panel.sync();
    CHECK(!custom->isEnabled());
    panel.editCurve();
    CHECK(s.before.size()==2);
}

void verifyLoops() {
    Session s{Project{Document::create(false),{},0},{0,5,0},{},{},{},{}};
    auto &doc=s.project.doc;
    doc.layers[0].motion.tracks[Rotation].keys={{0,{0}},{3,{30}},{5,{50}},{19,{190}}};
    doc.layers[0].motion.tracks[ScaleX].keys={{0,{20}},{3,{50}},{4,{60}},{12,{140}}};
    MotionPanel panel(s);
    panel.resize(285,660);
    panel.show();
    panel.setProperty(Rotation);
    auto *button=find<QPushButton>(panel,"Property loop");
    CHECK(button->isEnabled());
    auto open=[&]{ button->click(); };
    dialogTest(open,[](QDialog &d){
        CHECK(find<QSpinBox>(d,"Loop end frame")->value()==6);
        CHECK(find<QSpinBox>(d,"Previous keys")->value()==1);
        CHECK(!find<QPushButton>(d,"Remove loop")->isEnabled());
        auto *other=find<QCheckBox>(d,"Loop Scale X");
        CHECK(!other->isChecked());
        other->click();
        CHECK(!d.grab().isNull());
        d.accept();
    });
    CHECK(s.before.size()==1 && button->isChecked());
    CHECK(s.row().motion.tracks[Rotation].loopStart(5)==3);
    CHECK(s.row().motion.value(Rotation,6)==30 && s.row().motion.value(Rotation,19)==190);
    CHECK(s.row().motion.tracks[ScaleX].keys.value(5).loop==2 && s.row().motion.value(ScaleX,6)==50);
    s.select({0,8});
    panel.sync();
    dialogTest(open,[](QDialog &d){
        CHECK(find<QSpinBox>(d,"Loop end frame")->value()==6);
        CHECK(find<QCheckBox>(d,"Loop Scale X")->isChecked());
        find<QPushButton>(d,"Remove loop")->click();
    });
    CHECK(s.before.size()==2 && !button->isChecked());
    CHECK(s.row().motion.value(Rotation,6)==60 && s.row().motion.value(ScaleX,6)==80);
    CHECK(s.history(true));
    panel.sync();
    dialogTest(open,[](QDialog &d){
        find<QSpinBox>(d,"Loop end frame")->setValue(9);
        find<QSpinBox>(d,"Previous keys")->setValue(2);
        d.reject();
    });
    CHECK(button->isChecked() && s.before.size()==1);
    doc.layers[0].locked=true;
    panel.sync();
    CHECK(!button->isEnabled());
    panel.editLoop();
    CHECK(s.before.size()==1);
}

void verifyTransform() {
    Session s{Project{Document::create(false),{},0},{0,0,0},{},{},{},{}};
    auto &doc=s.project.doc;
    Layer parent{doc.nextId++,QString(200,'X'),true,false,{}};
    parent.transformOnly=true;
    doc.layers[0].parentId=parent.id;
    doc.layers.append(parent);
    CHECK(doc.valid());
    MotionPanel panel(s);
    panel.resize(285,660);
    int requests=0;
    panel.editParent=[&]{++requests;};
    panel.show();
    QApplication::processEvents();
    CHECK(panel.width()==285 && !panel.grab().isNull());
    auto *link=find<QPushButton>(panel,"Transform parent");
    CHECK(link->toolTip().contains(parent.name));
    link->click();
    CHECK(requests==1);
    panel.setProperty(Opacity);
    s.select({1,0});
    panel.sync();
    CHECK(panel.property()==PositionX && find<QDoubleSpinBox>(panel,"Opacity")->isHidden());
    panel.keyPose();
    CHECK(s.row().motion.tracks[Opacity].keys.isEmpty());
    CHECK(s.row().motion.tracks[Rotation].keys.size()==1 && s.project.doc.valid());
    doc.layers[1].locked=true;
    panel.sync();
    CHECK(!link->isEnabled());
}

}

int main(int argc,char **argv) {
    QApplication app(argc,argv);
    app.setStyle(QStyleFactory::create("Fusion"));
    QTemporaryDir settings;
    QSettings::setPath(QSettings::IniFormat,QSettings::UserScope,settings.path());
    try {
        CHECK(settings.isValid());
        verify();
        verifyCurves();
        verifyLoops();
        verifyTransform();
    }
    catch (const std::exception &error) { std::cerr<<error.what()<<'\n'; return 1; }
    return 0;
}
