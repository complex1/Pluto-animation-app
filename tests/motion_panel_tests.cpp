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
    {
        Session artist;
        artist.project.doc=Document::create(false);
        artist.target={0,11,0};
        auto &row=artist.project.doc.layers[0];
        row.opacity=.5;
        row.motion.setKey(Opacity,0);
        MotionPanel test(artist);
        test.setAutoKey(false);
        test.setProperty(Opacity);
        auto *percent=find<QDoubleSpinBox>(test,"Opacity");
        CHECK(percent->value()==50.);
        CHECK(test.findChild<QPushButton *>("motionKeyIntent")->text().contains("Add key F12"));
        percent->setValue(0.);
        CHECK(artist.row().motion.value(Opacity,0)==50. && artist.row().motion.value(Opacity,11)==0.);
        CHECK(artist.row().opacity==1. && artist.row().motion.tracks[Opacity].keys.size()==2);
        CHECK(artist.history(true) && artist.row().opacity==.5);
    }
    Session s{Project{Document::create(false),{},0},{0,12,0},{},{},{},{}};
    MotionPanel panel(s);
    panel.resize(285,720);
    panel.show();
    QApplication::processEvents();
    CHECK(panel.width()==285);
    const auto originalFont=panel.font();
    auto wideFont=QFontDatabase::systemFont(QFontDatabase::FixedFont);
    wideFont.setPixelSize(16);
    panel.setFont(wideFont);
    QApplication::processEvents();
    CHECK(panel.width()==285);
    CHECK(find<QPushButton>(panel,"Custom easing")->width()>=36);
    CHECK(find<QPushButton>(panel,"Property loop")->width()>=36);
    panel.setFont(originalFont);
    int active=-1;
    bool autoKey=true, anchor=true;
    panel.propertySelected = [&](int i) { active=i; };
    panel.seek = [&](int f) { s.select({s.target.row,f,0}); panel.sync(); };
    panel.options = [&](bool a,bool b){ autoKey=a; anchor=b; };
    int axis=-1;
    bool snap=false;
    panel.constraints=[&](int n,bool on){axis=n;snap=on;};
    auto constraint=[&](QString name) {
        auto *control=panel.findChild<QPushButton *>("motion"+name);
        CHECK(control && control->isVisible());
        control->click();
    };
    constraint("AxisX");constraint("Snap");
    CHECK(axis==1 && snap);
    constraint("AxisY");
    CHECK(axis==2 && snap);
    constraint("Snap");constraint("AxisFree");
    CHECK(!axis && !snap && s.before.isEmpty());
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
    panel.setAnchorFirst(false);
    CHECK(!first->isChecked() && autoKey && !anchor);
    panel.setAnchorFirst(true);
    CHECK(first->isChecked() && anchor);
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
    panel.setManualFirst(true);
    panel.keyPose();
    for (const auto &track : s.row().motion.tracks) CHECK(track.keys.contains(9));
    CHECK(s.row().motion.tracks[Opacity].keys.contains(0));
    CHECK(!s.row().motion.tracks[Rotation].keys.contains(0));
    panel.setManualFirst(false);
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
    CHECK(custom->isEnabled() && combo->isEnabled());
    auto *x=find<QDoubleSpinBox>(panel,"Outgoing time");
    custom->click();
    CHECK(!x->isVisible());
    auto *menu=panel.findChild<QPushButton *>("motionMore");
    CHECK(menu && menu->isVisible() && menu->menu());
    auto *detail=menu->menu()->findChild<QAction *>("motionCurveDetails");
    CHECK(detail);
    detail->trigger();
    auto *v=find<QDoubleSpinBox>(panel,"Incoming progress");
    CHECK(x->isVisible() && !QApplication::activeModalWidget());
    x->setValue(.35);
    auto *inlineBox=panel.findChild<QWidget *>("motionInlineCurve");
    for (auto *b:inlineBox->findChildren<QPushButton *>()) if (b->text()=="Overshoot") b->click();
    v->setValue(1.7);
    const auto curve=s.row().motion.tracks[Rotation].keys.value(0).curve;
    CHECK(curve.x1==.35 && curve.y2==1.7 && curve.overshoot);
    panel.findChild<QPushButton *>("motionInlineCurveCopy")->click();
    s.select({0,8});
    panel.sync();
    panel.detailedCurve();
    panel.findChild<QPushButton *>("motionInlineCurvePaste")->click();
    const auto &track=s.row().motion.tracks[Rotation];
    CHECK(track.keys.value(6).curve==curve && track.keys.value(6).ease==Ease::Custom);
    CHECK(qAbs((track.value(15)-60)/180-track.value(3)/60)<1e-8);
    CHECK(s.history(true) && s.row().motion.tracks[Rotation].keys.value(6).curve!=curve);
    CHECK(s.history(false) && s.row().motion.tracks[Rotation].keys.value(6).curve==curve);
    panel.sync();
    const auto edits=s.before.size();
    custom->click();
    CHECK(panel.findChild<QWidget *>("motionInlineCurve")->isVisible() && !QApplication::activeModalWidget());
    s.project.doc.layers[0].locked=true;
    panel.sync();
    CHECK(!custom->isEnabled());
    panel.editCurve();
    CHECK(s.before.size()==edits);
}

void verifyPresets() {
    Session s{Project{Document::create(false),{},0},{0,3,0},{},{},{},{}};
    auto &motion=s.project.doc.layers[0].motion;
    motion.tracks[PositionX].keys={{0,{0}},{12,{120}}};
    CHECK(motion.setPath(3,true));
    MotionPanel panel(s);
    panel.resize(285,720);
    panel.show();
    QApplication::processEvents();
    auto *combo=find<QComboBox>(panel,"Outgoing easing");
    auto *strength=find<QDoubleSpinBox>(panel,"Strength");
    auto *amp=find<QDoubleSpinBox>(panel,"Amplitude");
    auto *period=find<QDoubleSpinBox>(panel,"Period");
    auto *clear=find<QPushButton>(panel,"Reset easing preset controls");
    CHECK(!strength->isVisible() && !amp->isVisible());
    combo->activated(int(Ease::EaseOut));
    CHECK(strength->isVisible() && !amp->isVisible() && !clear->isEnabled());
    combo->activated(int(Ease::Bounce));
    CHECK(amp->isVisible() && !period->isVisible());
    combo->activated(int(Ease::Elastic));
    CHECK(period->isVisible());
    strength->setValue(60);
    amp->setValue(175);
    period->setValue(.45);
    auto settings=[&](int channel){return s.row().motion.tracks[channel].keys.value(0).curve;};
    const auto tuned=settings(PositionX);
    CHECK(tuned.strength==.6 && tuned.amplitude==1.75 && tuned.period==.45);
    CHECK(settings(PositionY)==tuned && clear->isEnabled() && panel.width()==285);
    clear->click();
    CHECK(!settings(PositionX).tuned() && !settings(PositionY).tuned());
    CHECK(s.history(true));
    panel.sync();
    CHECK(settings(PositionX)==tuned && period->value()==.45);
    combo->activated(int(Ease::Custom));
    CHECK(!strength->isVisible() && !amp->isVisible() && !period->isVisible());
    combo->activated(int(Ease::Elastic));
    CHECK(settings(PositionX)==tuned);
    s.project.doc.layers[0].locked=true;
    panel.sync();
    CHECK(!strength->isEnabled() && !amp->isEnabled() && !period->isEnabled() && !clear->isEnabled());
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
    panel.loopSelected(5,2,{Rotation});
    auto *loop=panel.findChild<QWidget *>("inlineLoop");
    CHECK(loop->isVisible() && find<QSpinBox>(*loop,"Previous keys")->value()==2);
    CHECK(loop->findChild<QLabel *>("loopRange")->text().contains("F20"));
    CHECK(!loop->findChild<QLabel *>("loopSeam")->pixmap().isNull());
    CHECK(loop->findChild<QPushButton *>("loopPreview")->isEnabled() && s.before.isEmpty());
    loop->hide();
    auto open=[&]{ button->click(); };
    auto *action=panel.findChild<QAction *>("motionLoopSettings");
    CHECK(action);
    action->trigger();
    CHECK(!QApplication::activeModalWidget());
    {
        auto &d=*panel.findChild<QWidget *>("inlineLoop");
        CHECK(d.isVisible());
        CHECK(find<QSpinBox>(d,"Loop end frame")->value()==6);
        CHECK(find<QSpinBox>(d,"Previous keys")->value()==1);
        CHECK(!find<QPushButton>(d,"Remove loop")->isEnabled());
        auto *other=find<QCheckBox>(d,"Loop Scale X");
        CHECK(!other->isChecked());
        other->click();
        CHECK(!d.grab().isNull());
        d.findChild<QPushButton *>("loopApply")->click();
    }
    CHECK(s.before.size()==1 && button->isChecked());
    CHECK(s.row().motion.tracks[Rotation].loopStart(5)==3);
    CHECK(s.row().motion.value(Rotation,6)==30 && s.row().motion.value(Rotation,19)==190);
    CHECK(s.row().motion.tracks[ScaleX].keys.value(5).loop==2 && s.row().motion.value(ScaleX,6)==50);
    s.select({0,8});
    panel.sync();
    open();
    CHECK(!QApplication::activeModalWidget());
    {
        auto &d=*panel.findChild<QWidget *>("inlineLoop");
        CHECK(d.isVisible());
        CHECK(find<QSpinBox>(d,"Loop end frame")->value()==6);
        CHECK(find<QCheckBox>(d,"Loop Scale X")->isChecked());
        find<QPushButton>(d,"Remove loop")->click();
    }
    CHECK(s.before.size()==2 && !button->isChecked());
    CHECK(s.row().motion.value(Rotation,6)==60 && s.row().motion.value(ScaleX,6)==80);
    CHECK(s.history(true));
    panel.sync();
    open();
    CHECK(!QApplication::activeModalWidget());
    {
        auto &d=*panel.findChild<QWidget *>("inlineLoop");
        CHECK(d.isVisible());
        find<QSpinBox>(d,"Loop end frame")->setValue(9);
        find<QSpinBox>(d,"Previous keys")->setValue(2);
        button->click();
        CHECK(!d.isVisible());
    }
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
        verifyPresets();
        verifyLoops();
        verifyTransform();
    }
    catch (const std::exception &error) { std::cerr<<error.what()<<'\n'; return 1; }
    return 0;
}
