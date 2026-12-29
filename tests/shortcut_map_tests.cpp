#include "shortcut_map.h"

#include <QApplication>
#include <QSettings>
#include <QTemporaryDir>
#include <iostream>
#include <stdexcept>

using namespace cel;
namespace {
#define CHECK(expr) do { if (!(expr)) throw std::runtime_error("Line "+std::to_string(__LINE__)+" " #expr); } while(false)
using Keys=QList<QKeySequence>;
const QKeySequence brushKey(Qt::Key_B),eraserKey(Qt::Key_E),playKey(Qt::Key_Space);
const Keys playDefaults{playKey,Qt::Key_Return,Qt::Key_Enter};

struct Fixture {
    ShortcutMap map;
    QAction brush,eraser,play,empty;
    int changes=0;
    Fixture() {
        brush.setShortcut(brushKey);
        eraser.setShortcut(eraserKey);
        play.setShortcuts(playDefaults);
        map.add("Brush","Draw",&brush);
        map.add("Eraser","Draw",&eraser);
        map.add("Play or pause","Timeline",&play);
        map.add("Open demo","File",&empty);
        map.changed=[this]{++changes;};
    }
};

void assignments() {
    Fixture f;
    auto &map=f.map;
    CHECK(map.entries().size()==4 && map.entries().at(2).defaults==playDefaults);
    CHECK(map.indexOf("Open demo")==3 && map.indexOf("Missing")==-1);
    f.brush.setText("Contextual label");
    CHECK(map.entries().first().id=="Brush" && map.entries().first().category=="Draw");
    map.add("Brush","Other",&f.empty);
    map.add("Null","Other",nullptr);
    CHECK(map.entries().size()==4);
    CHECK(!map.assign(-1,Qt::Key_A) && !map.reset(4));
    for (const auto &key:Keys{Qt::Key_Escape,Qt::Key_1,Qt::Key_9,Qt::Key_Shift,Qt::Key_Meta,
                              Qt::Key_Alt,Qt::Key_Control,Qt::Key_unknown,QKeySequence("Ctrl+A, Ctrl+B")}) {
        CHECK(!map.problem(0,key).isEmpty() && !map.assign(0,key,true));
    }
    CHECK(map.problem(0,Qt::Key_0).isEmpty() && map.problem(0,QKeySequence("Ctrl+1")).isEmpty());
    CHECK(map.assign(0,brushKey) && f.changes==0);
    f.eraser.setEnabled(false);
    CHECK(map.conflicts(0,eraserKey)==QStringList{"Eraser"});
    CHECK(!map.assign(0,eraserKey) && f.brush.shortcut()==brushKey && f.changes==0);
    CHECK(map.assign(0,eraserKey,true) && f.changes==1 && f.eraser.shortcuts().isEmpty());
    CHECK(f.brush.shortcut()==eraserKey && !f.eraser.isEnabled());
    CHECK(!map.reset(1) && f.changes==1);
    CHECK(map.reset(1,true) && f.changes==2 && f.brush.shortcuts().isEmpty());
    CHECK(map.reset(0) && f.brush.shortcut()==brushKey);
    CHECK(map.assign(3,Qt::Key_Return,true));
    CHECK((f.play.shortcuts()==Keys{playKey,Qt::Key_Enter}));
    CHECK(map.assign(0,playKey,true));
    CHECK(f.play.shortcuts()==Keys{Qt::Key_Enter});
    CHECK(!map.reset(2) && f.empty.shortcut()==Qt::Key_Return && f.brush.shortcut()==playKey);
    CHECK(map.reset(2,true) && f.empty.shortcuts().isEmpty() && f.brush.shortcuts().isEmpty());
    CHECK(f.play.shortcuts()==playDefaults);
    CHECK(map.assign(2,{}) && f.play.shortcuts().isEmpty());
    const int before=f.changes;
    map.resetAll();
    CHECK(f.changes==before+1 && f.brush.shortcut()==brushKey && f.play.shortcuts()==playDefaults);
    map.resetAll();
    CHECK(f.changes==before+1);
}

void contexts() {
    Fixture f;
    const QStringList pixel{"Copy pixels","Paste as artwork","Delete drawing"};
    const QStringList motion{"Copy keys","Paste keys","Delete keys"};
    const Keys keys{QKeySequence::Copy,QKeySequence::Paste,Qt::Key_Backspace};
    QAction drawing[3],animation[3];
    for (int i=0;i<3;++i) {
        drawing[i].setShortcut(keys.at(i));
        animation[i].setShortcut(keys.at(i));
        f.map.add(pixel.at(i),"Edit",&drawing[i]);
        f.map.add(motion.at(i),"Animation",&animation[i]);
        CHECK(f.map.conflicts(f.map.indexOf(pixel.at(i)),keys.at(i)).isEmpty());
        CHECK(f.map.conflicts(f.map.indexOf(motion.at(i)),keys.at(i)).isEmpty());
        CHECK(f.map.conflicts(3,keys.at(i)).size()==2);
        CHECK(!f.map.assign(3,keys.at(i)));
        CHECK(f.map.assign(3,keys.at(i),true));
        CHECK(animation[i].shortcuts().isEmpty() && drawing[i].shortcuts().isEmpty());
        CHECK(f.map.reset(f.map.indexOf(pixel.at(i)),true));
        CHECK(f.map.reset(f.map.indexOf(motion.at(i))));
    }
}

void navigatorUpgrade(const QString &file) {
    QSettings prefs(file,QSettings::IniFormat);
    const QKeySequence n(Qt::Key_N);
    Fixture old;
    CHECK(old.map.assign(0,n) && old.map.assign(1,brushKey));
    old.map.save(prefs);

    Fixture f;
    QAction navigator;
    navigator.setShortcut(n);
    f.map.add("Navigator","View",&navigator);
    const int nav=f.map.indexOf("Navigator");
    f.map.load(prefs);
    CHECK(f.brush.shortcut()==n && f.eraser.shortcut()==brushKey && navigator.shortcuts().isEmpty());
    CHECK(!f.map.reset(nav));
    f.map.save(prefs);
    f.map.resetAll();
    f.map.load(prefs);
    CHECK(f.brush.shortcut()==n && f.eraser.shortcut()==brushKey && navigator.shortcuts().isEmpty());
    CHECK(f.map.reset(nav,true) && navigator.shortcut()==n && f.brush.shortcuts().isEmpty());

    constexpr auto key="shortcuts/overrides";
    prefs.setValue(key,R"({"Brush":["N"],"Eraser":["N"]})");
    f.map.load(prefs);
    CHECK(f.brush.shortcut()==brushKey && f.eraser.shortcut()==eraserKey && navigator.shortcut()==n);
    prefs.setValue(key,R"({"Missing":["N"],"Brush":["N","Esc"]})");
    f.map.load(prefs);
    CHECK(f.brush.shortcut()==brushKey && navigator.shortcut()==n);
    prefs.setValue(key,R"({"Navigator":[]})");
    f.map.load(prefs);
    CHECK(navigator.shortcuts().isEmpty());
    prefs.setValue(key,R"({"Navigator":["F8"],"Eraser":["N"]})");
    f.map.load(prefs);
    CHECK(navigator.shortcut()==QKeySequence("F8") && f.eraser.shortcut()==n);
}

void roundTrip(const QString &file) {
    {
        QSettings prefs(file,QSettings::IniFormat);
        prefs.setValue("layout/name","Studio");
        Fixture f;
        CHECK(f.map.assign(0,eraserKey,true) && f.map.assign(1,brushKey));
        CHECK(f.map.assign(3,playKey,true));
        f.map.save(prefs);
    }
    {
        QSettings prefs(file,QSettings::IniFormat);
        Fixture f;
        f.map.load(prefs);
        CHECK(f.changes==1 && f.brush.shortcut()==eraserKey && f.eraser.shortcut()==brushKey);
        CHECK((f.play.shortcuts()==Keys{Qt::Key_Return,Qt::Key_Enter}));
        CHECK(f.empty.shortcut()==playKey);
        CHECK(f.map.assign(0,{}) && f.map.assign(3,QKeySequence("Ctrl+Alt+,")));
        f.map.save(prefs);
    }
    QSettings prefs(file,QSettings::IniFormat);
    Fixture f;
    f.map.load(prefs);
    CHECK(f.brush.shortcuts().isEmpty() && f.eraser.shortcut()==brushKey);
    CHECK(f.empty.shortcut()==QKeySequence("Ctrl+Alt+,"));
    f.map.resetAll();
    f.map.save(prefs);
    CHECK(!prefs.contains("shortcuts/overrides") && prefs.value("layout/name")=="Studio");
    CHECK(f.map.assign(2,Qt::Key_F6));
    f.map.load(prefs);
    CHECK(f.play.shortcuts()==playDefaults);

    prefs.setValue("shortcuts/overrides",R"({"Missing":["B"],"Brush":["Esc"],"Open demo":["Ctrl+;"],
                     "Eraser":["not-a-key"],"Play or pause":["Z","Z"]})");
    f.map.load(prefs);
    CHECK(f.brush.shortcut()==brushKey && f.eraser.shortcut()==eraserKey);
    CHECK(f.play.shortcuts()==playDefaults && f.empty.shortcut()==QKeySequence("Ctrl+;"));
    prefs.setValue("shortcuts/overrides",R"({"Eraser":["Space"],"Brush":["E"],"Open demo":["F9"]})");
    f.map.load(prefs);
    CHECK(f.brush.shortcut()==brushKey && f.eraser.shortcut()==eraserKey);
    CHECK(f.play.shortcuts()==playDefaults && f.empty.shortcut()==QKeySequence("F9"));
    prefs.setValue("shortcuts/overrides",R"({"Brush":["A"],"Eraser":["A"]})");
    f.map.load(prefs);
    CHECK(f.brush.shortcut()==brushKey && f.eraser.shortcut()==eraserKey);
    prefs.setValue("shortcuts/overrides","broken");
    f.map.load(prefs);
    CHECK(f.empty.shortcuts().isEmpty());
    QAction transparent;
    f.map.add("Export transparent video…","File",&transparent);
    prefs.setValue("shortcuts/overrides",QByteArray(R"({"Export transparent MOV…":["F8"]})"));
    f.map.load(prefs);
    CHECK(transparent.shortcut()==QKeySequence("F8"));
    f.map.save(prefs);
    CHECK(prefs.value("shortcuts/overrides").toByteArray().contains("Export transparent video"));
}
}

int main(int argc,char **argv) {
    QApplication app(argc,argv);
    try {
        QTemporaryDir dir;
        CHECK(dir.isValid());
        assignments();
        contexts();
        navigatorUpgrade(dir.filePath("navigator.ini"));
        roundTrip(dir.filePath("keys.ini"));
        std::cout<<"Shortcut assignment, transfer, reset, context rules and persistence passed.\n";
        return 0;
    } catch (const std::exception &e) {
        std::cerr<<e.what()<<'\n';
        return 1;
    }
}
