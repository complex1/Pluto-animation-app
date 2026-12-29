#include "timeline_inputs.h"
#include <QtWidgets>
#include <iostream>
#include <stdexcept>

using namespace cel;
using Mode=TimelineInputs::Mode;
namespace {
#define CHECK(value) do {if (!(value)) throw std::runtime_error("Line "+std::to_string(__LINE__)+" " #value);} while(false)
struct Studio {
    QStackedWidget host;
    TimelineInputs inputs{&host};
    int submissions=0,frames=0,cancelled=0,loops=0,shortcuts=0;
    bool continued=false;
    Loop range;

    Studio() {
        host.addWidget(new QWidget);
        host.addWidget(&inputs);
        host.setCurrentWidget(&inputs);
        host.resize(730,40);
        for (int key:{Qt::Key_Escape,Qt::Key_Return}) {
            auto *action=host.addAction("Editor shortcut");
            action->setShortcut(QKeySequence(key));
            QObject::connect(action,&QAction::triggered,&host,[this]{++shortcuts;});
        }
        inputs.accepted=[this](int n,bool extend){frames=n;continued=extend;++submissions;};
        inputs.cancelRequested=[this]{++cancelled;};
        inputs.rangeAccepted=[this](Loop value){range=value;++loops;};
        host.show();
        QApplication::processEvents();
    }
    template<class T> T *get(QString id) {
        auto *w=inputs.findChild<T *>("timeline"+id);
        CHECK(w);
        return w;
    }
    QSpinBox *first() {return get<QSpinBox>("Frame");}
    void click(QString id) {
        auto *b=get<QPushButton>(id);
        CHECK(b->isEnabled() && b->isVisible());
        b->click();
    }
    void key(QWidget *widget,int code,QString text={}) {
        QKeyEvent e(QEvent::KeyPress,code,Qt::NoModifier,text);
        QApplication::sendEvent(widget,&e);
        CHECK(!shortcuts);
    }
    void type(QAbstractSpinBox *box,QString value) {
        box->setFocus();
        box->selectAll();
        for (const auto ch:value) key(box,ch.unicode(),QString(ch));
    }
    void checkLayout() {
        QApplication::processEvents();
        CHECK(!inputs.isWindow() && inputs.isVisible() && !QApplication::activeModalWidget());
        CHECK(inputs.height()==40 && inputs.width()<=730);
        for (auto *w:inputs.findChildren<QWidget *>(QString{},Qt::FindDirectChildrenOnly))
            if (w->isVisible()) CHECK(inputs.rect().contains(w->geometry()));
    }
};

void jump() {
    Studio a;
    a.inputs.open(Mode::Jump,23,96,48,24,{});
    a.checkLayout();
    auto *holds=a.get<QCheckBox>("Holds");
    CHECK(a.first()->value()==24 && a.first()->maximum()==MaxFrames && !holds->isVisible());
    a.first()->setValue(96);
    CHECK(!holds->isVisible()); // already editable, beyond the playback end
    a.first()->setValue(97);
    a.checkLayout();
    CHECK(holds->isVisible() && !holds->isChecked());
    holds->setChecked(true);
    a.key(a.first(),Qt::Key_Return);
    CHECK(a.frames==97 && a.continued && a.submissions==1);
    a.inputs.open(Mode::Jump,0,24,24,24,{});
    a.type(a.first(),"100000");
    CHECK(!holds->isChecked());
    a.click("Apply");
    CHECK(a.frames==MaxFrames && !a.continued && a.submissions==2);
    a.key(a.first(),Qt::Key_Escape);
    CHECK(a.cancelled==1 && a.submissions==2);
}

void duration() {
    Studio a;
    a.inputs.open(Mode::Duration,3,96,48,24,{});
    a.checkLayout();
    auto *time=a.get<QDoubleSpinBox>("Seconds");
    auto *holds=a.get<QCheckBox>("Holds");
    CHECK(a.first()->value()==48 && time->value()==2 && holds->isChecked() && !holds->isEnabled());
    a.type(time,"2.52");
    CHECK(!a.submissions);
    a.key(time,Qt::Key_Enter);
    CHECK(a.frames==60 && a.continued && a.submissions==1);
    CHECK(time->value()==2.5 && holds->isEnabled());
    holds->setChecked(false);
    a.first()->setValue(90);
    CHECK(time->value()==3.75);
    a.click("Apply");
    CHECK(a.frames==90 && !a.continued && a.submissions==2);
    a.first()->setValue(1);
    CHECK(!holds->isEnabled());
    a.inputs.open(Mode::Duration,0,240,240,24,{});
    CHECK(time->value()==10 && a.first()->maximum()==MaxFrames);
    a.first()->setValue(90);
    CHECK(!holds->isEnabled() && time->value()==3.75);
    time->setValue(60);
    CHECK(holds->isEnabled() && holds->isChecked());
    holds->click();
    a.click("Apply");
    CHECK(a.frames==1440 && !a.continued);
    a.inputs.open(Mode::Duration,0,1,1,1,{});
    a.first()->setValue(MaxFrames);
    CHECK(time->value()==MaxFrames && holds->isEnabled());
    a.checkLayout();
}

void rate() {
    Studio a;
    auto *keep=a.get<QCheckBox>("KeepDuration");
    auto *summary=a.get<QLabel>("Summary");
    auto *apply=a.get<QPushButton>("Apply");
    a.inputs.open(Mode::Duration,0,48,48,24,{});
    CHECK(!keep->isVisible());
    a.inputs.openRate(48,24,true,3);
    a.checkLayout();
    CHECK(a.inputs.mode()==Mode::Rate && a.first()->value()==24 && a.first()->suffix()==" fps");
    CHECK(a.first()->minimum()==1 && a.first()->maximum()==MaxFps);
    CHECK(keep->isChecked() && keep->isVisible() && !a.get<QCheckBox>("Holds")->isVisible());
    CHECK(!a.get<QDoubleSpinBox>("Seconds")->isVisible() && a.get<QLabel>("Title")->text()=="All 3 scenes");
    a.type(a.first(),"12");
    CHECK(!a.submissions && summary->text().contains("24 f") && summary->text().contains("2.000 s"));
    a.key(a.first(),Qt::Key_Return);
    CHECK(a.frames==12 && a.continued && a.submissions==1);
    keep->click();
    CHECK(summary->text().contains("48 f") && summary->text().contains("4.000 s"));
    CHECK(summary->text().contains("Audio may drift"));
    a.click("Apply");
    CHECK(a.frames==12 && !a.continued && a.submissions==2);
    a.inputs.openRate(49,24,false,1);
    a.first()->setValue(12);
    CHECK(keep->isChecked() && summary->text().contains("25 f") && summary->text().contains("Rounded"));
    CHECK(!summary->text().contains("Audio") && !summary->text().contains("This scene"));
    a.key(a.first(),Qt::Key_Escape);
    CHECK(a.cancelled==1 && a.submissions==2);
    a.inputs.openRate(1,MaxFps,false,1);
    a.first()->setValue(1);
    CHECK(summary->text().contains("1 f") && summary->text().contains("1.000 s"));
    a.inputs.openRate(MaxFrames,1,true,MaxScenes);
    a.first()->setValue(MaxFps);
    a.checkLayout();
    CHECK(!apply->isEnabled() && summary->text().contains(QString::number(MaxFrames)));
    a.key(a.first(),Qt::Key_Return);
    CHECK(a.submissions==2);
    keep->click();
    CHECK(apply->isEnabled());
    keep->click();
    a.inputs.open(Mode::Jump,9,48,48,24,{});
    a.checkLayout();
    CHECK(apply->isEnabled() && !keep->isVisible() && a.first()->suffix().isEmpty());
    a.click("Apply");
    CHECK(a.submissions==3 && a.frames==10 && !a.continued);
}

void loop() {
    Studio a;
    a.inputs.drawingRange=[] {return QPair{3,7};};
    a.inputs.open(Mode::Loop,19,100,72,24,{9,60,true});
    a.checkLayout();
    auto *last=a.get<QSpinBox>("Last");
    auto *rewind=a.get<QCheckBox>("Rewind");
    auto *mode=a.get<QComboBox>("Playback");
    CHECK(mode->currentIndex()==int(PreviewMode::Loop));
    mode->setCurrentIndex(int(PreviewMode::Boomerang));
    CHECK(a.first()->value()==10 && last->value()==61 && last->maximum()==72 && rewind->isChecked());
    a.type(last,"25");
    a.key(last,Qt::Key_Return);
    CHECK(a.range.mode==PreviewMode::Boomerang);
    CHECK(a.loops==1 && a.range.first==9 && a.range.last==24 && a.range.returnToStart);
    a.first()->setValue(50);
    CHECK(last->value()==50);
    last->setValue(9);
    CHECK(a.first()->value()==9);
    a.click("Selection");
    CHECK(a.first()->value()==4 && last->value()==8 && mode->currentIndex()==int(PreviewMode::Loop));
    a.click("Full");
    CHECK(a.first()->value()==1 && last->value()==72);
    a.click("In");
    CHECK(a.first()->value()==20);
    a.inputs.playhead=[] {return 35;};
    a.click("Out");
    rewind->setChecked(false);
    a.click("Apply");
    CHECK(a.loops==2 && a.range.first==19 && a.range.last==35 && !a.range.returnToStart);
    a.inputs.playhead=[] {return MaxFrames-1;};
    a.click("In");
    CHECK(a.first()->value()==72 && last->value()==72);
    a.inputs.open(Mode::Loop,0,MaxFrames,MaxFrames,1,{0,MaxFrames-1,true});
    a.checkLayout();
    a.type(a.first(),"7500");
    a.inputs.playhead=[] {return 499;};
    a.click("Out");
    CHECK(a.first()->value()==500 && last->value()==500);
    a.click("Cancel");
    CHECK(!a.submissions && a.loops==2 && a.cancelled==1);
}

void offsets() {
    Studio a;
    a.inputs.open(Mode::Duration,0,24,24,24,{});
    a.inputs.openNumber("Move keys",0,-19,40);
    a.checkLayout();
    CHECK(a.inputs.mode()==Mode::Number && a.first()->suffix().isEmpty());
    CHECK(a.first()->minimum()==-19 && a.first()->maximum()==40);
    a.type(a.first(),"-16");
    a.key(a.first(),Qt::Key_Return);
    CHECK(a.submissions==1 && a.frames==-16 && !a.continued);
    a.inputs.openNumber("Retime selection",5,1,MaxFrames);
    a.first()->setValue(900);
    a.click("Apply");
    CHECK(a.submissions==2 && a.frames==900 && !a.continued);
}
}

int main(int argc,char **argv) {
    QApplication app(argc,argv);
    QLocale::setDefault(QLocale::c());
    try {
        jump();
        duration();
        rate();
        loop();
        offsets();
        return 0;
    } catch (const std::exception &e) {
        std::cerr<<e.what()<<'\n';
        return 1;
    }
}
