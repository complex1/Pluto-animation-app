#include "live_effects.h"
#include <QtWidgets>
#include <iostream>

using namespace cel;
#define CHECK(test) do {if (!(test)) throw std::runtime_error("Line "+std::to_string(__LINE__)+" " #test);} while (false)

namespace {
struct Studio {
    Session s;
    LiveEffects panel{s};
    std::optional<Document> preview;
    int commits=0,focused=-1,param=-1;
    Studio() {
        s.project.doc=Document::create(false,{320,200},24,"Valley",48);
        s.select({0,11,0});
        panel.commit=[this](Document next,int row){
            ++commits;
            const bool ok=s.commit(std::move(next),{row,s.target.frame,0});
            panel.sync(); // Editor refreshes the workspace during commit.
            return ok;
        };
        panel.preview=[this](const Document *doc){if (doc) preview=*doc;else preview.reset();};
        panel.propertySelected=[this](int i,int p){focused=i;param=p;};
        panel.seek=[this](int f){seek(f);};
        panel.chooseRow=[this](int row){s.select({row,s.target.frame,0});panel.sync();};
        panel.sync();
        panel.resize(285,630);
        panel.show();
        QApplication::processEvents();
    }
    void seek(int frame) {s.select({s.target.row,frame,0});panel.sync();}
    template<class Widget> Widget *get(const QString &id) {
        auto *w=panel.findChild<Widget *>(id);
        CHECK(w);
        return w;
    }
    void click(const QString &id) {
        auto *button=get<QPushButton>(id);
        CHECK(button->isEnabled());
        button->click();
        CHECK(!QApplication::activeModalWidget());
    }
    void add(const QString &name) {panel.showLibrary(true);click("fxTile"+name);}
    const Effect &fx() const {return s.row().effects.at(panel.index());}
    void capture(const QString &name) {
        const auto path=qEnvironmentVariable("PLUTO_INSPECTOR_CAPTURE");
        if (!path.isEmpty()) {
            QApplication::processEvents();
            CHECK(panel.grab().save(path+"/"+name+".png"));
        }
    }
};

void previewAndKeys() {
    Studio a;
    a.capture("library");
    a.get<QLineEdit>("fxLibrarySearch")->setText("gaussian");
    a.click("fxTileBlur");
    CHECK(a.s.row().effects.size()==1 && a.focused==0 && a.param==0);
    a.capture("radius");
    auto *slider=a.get<QSlider>("fxSlider0");
    const int start=a.commits;
    slider->setSliderDown(true);
    slider->setValue(250);
    slider->setValue(500);
    CHECK(a.preview && a.panel.dragging() && a.commits==start);
    CHECK(a.preview->layers[0].effects[0].value(0,11)==60);
    CHECK(a.fx().value(0,11)==8);
    slider->setSliderDown(false);
    CHECK(!a.preview && !a.panel.dragging() && a.commits==start+1);
    CHECK(a.fx().value(0,11)==60 && a.fx().value(0,0)==8 && a.fx().params[0].keys.size()==2);
    slider->setSliderDown(true);
    slider->setValue(800);
    CHECK(a.panel.cancel());
    slider->setSliderDown(false);
    CHECK(a.fx().value(0,11)==60 && !a.preview && !a.panel.dragging() && a.commits==start+1);
    a.panel.jump(-1);
    CHECK(a.s.target.frame==0);
    auto *curve=a.get<QComboBox>("fxEase");
    curve->setCurrentIndex(int(Ease::Sine));
    curve->activated(int(Ease::Sine));
    CHECK(a.fx().params[0].keys[0].ease==Ease::Sine);
    a.seek(5);
    CHECK(a.get<QDoubleSpinBox>("fxValue0")->value()>8);
    a.click("fxKey0");
    CHECK(a.fx().params[0].keys.contains(5));
    a.panel.toggleKey();
    CHECK(!a.fx().params[0].keys.contains(5));
    a.panel.jump(1);
    CHECK(a.s.target.frame==11);
    a.panel.setAutoKey(false);
    a.get<QComboBox>("fxChoice1")->setCurrentIndex(1);
    CHECK(a.fx().params[1].keys.isEmpty() && a.fx().value(1,0)==1);
    a.seek(23);
    a.get<QDoubleSpinBox>("fxValue0")->setValue(18);
    CHECK(a.fx().params[0].keys[23].value==18);
    a.panel.keyAll();
    CHECK(a.fx().params[1].keys[23].ease==Ease::Hold);
}

void lineBoil() {
    Studio a;
    const auto &doc=a.s.project.doc;
    QImage ink(doc.size,QImage::Format_ARGB32_Premultiplied);
    ink.fill(Qt::transparent);
    QPainter p(&ink);
    p.setPen(QPen(Qt::black,4));
    p.drawEllipse(40,30,240,140);
    p.end();
    a.s.pixels().importImage(ink);
    const auto tiles=a.s.pixels().tiles;
    const auto original=doc.image(11);
    a.add("LineBoil");
    CHECK(a.fx().type==Fx::LineBoil && a.fx().name=="Line Boil");
    CHECK(a.get<QDoubleSpinBox>("fxValue2")->value()==2 && a.get<QDoubleSpinBox>("fxValue3")->value()==3);
    a.capture("line-boil");

    // A single held drawing animates immediately, without effect keys.
    const auto first=doc.image(0),second=doc.image(2),third=doc.image(4);
    CHECK(effectFrames(a.s.row().effects).isEmpty() && first!=original);
    CHECK(first!=second && first!=third && second!=third);
    CHECK(doc.image(1)==first && doc.image(3)==second && doc.image(5)==third);
    CHECK(doc.image(6)==first && doc.image(11)==third);

    auto *amount=a.get<QSlider>("fxSlider0");
    const int start=a.commits;
    amount->setSliderDown(true);
    amount->setValue(0);
    CHECK(a.preview && a.preview->image(11)==original && doc.image(11)==third);
    amount->setSliderDown(false);
    CHECK(!a.preview && a.commits==start+1 && doc.image(11)==original);
    CHECK(a.fx().params[0].keys.contains(11) && doc.image(0)==first);
    CHECK(a.s.history(true));
    a.panel.sync();
    CHECK(a.fx().params[0].keys.isEmpty() && doc.image(11)==third);

    a.panel.setAutoKey(false);
    a.get<QDoubleSpinBox>("fxValue2")->setValue(3);
    a.get<QDoubleSpinBox>("fxValue3")->setValue(2);
    CHECK(doc.image(2)==doc.image(0) && doc.image(3)!=doc.image(0) && doc.image(6)==doc.image(0));
    CHECK(a.s.row().drawings.size()==1 && a.s.pixels().tiles==tiles);
}

void stackAndColor() {
    Studio a;
    a.add("Blur");
    a.add("Shadow");
    QFocusEvent tab(QEvent::FocusIn,Qt::TabFocusReason);
    QApplication::sendEvent(a.get<QDoubleSpinBox>("fxValue2"),&tab);
    CHECK(a.panel.property()==2 && a.param==2);
    a.panel.toggleKey();
    CHECK(a.fx().params[2].keys.contains(11) && a.fx().params[0].keys.isEmpty());
    a.click("fxColor");
    a.get<QSpinBox>("fxColorValue0")->setValue(180);
    a.get<QSpinBox>("fxColorValue3")->setValue(129);
    CHECK(a.fx().colorAt(11)==QColor(180,0,0,129) && a.param==-1);
    a.capture("shadow");
    a.click("fxPick");
    CHECK(a.panel.picking());
    a.panel.setPickedColor(QColor(24,75,193));
    CHECK(!a.panel.picking() && a.fx().colorAt(11)==QColor(24,75,193));
    a.click("fxUp");
    CHECK(a.panel.index()==0 && a.fx().type==Fx::Shadow);
    a.click("fxRename");
    auto *name=a.get<QLineEdit>("fxName");
    CHECK(!name->isHidden());
    name->setText("Warmth");name->setModified(true);name->editingFinished();
    CHECK(a.fx().name=="Warmth" && name->isHidden());
    a.click("fxDuplicate");
    CHECK(a.s.row().effects.size()==3 && a.panel.index()==2);
    a.get<QListWidget>("fxStack")->item(2)->setCheckState(Qt::Unchecked);
    CHECK(!a.fx().enabled && a.s.row().effects[0].enabled);
    a.click("fxCopy");
    a.click("fxDelete");
    CHECK(a.s.row().effects.size()==2);
    a.click("fxPaste");
    CHECK(a.s.row().effects.size()==3 && !a.fx().enabled && a.fx().colorAt(11)==QColor(24,75,193));
    a.panel.setProperty(0,-1);
    a.click("fxReset");
    CHECK(a.fx().colorKeys.isEmpty() && a.fx().enabled);
    a.add("Parallax");
    CHECK(a.s.target.row==1 && a.s.project.doc.cameraRow()==0 && a.fx().type==Fx::Parallax);
    CHECK(a.s.history(true));
    a.panel.sync();
    CHECK(a.s.target.row==0 && a.s.project.doc.cameraRow()<0);
}

void sourceFrames() {
    Studio a;
    a.add("Perspective");
    auto &doc=a.s.project.doc;
    Layer group{doc.nextId++,"Cycle",true,false,{}};
    group.stack.group=true;
    group.playback=GroupPlayback{0,3,30,Playback::Loop};
    doc.layers[0].stack.depth=1;
    doc.layers.prepend(group);
    CHECK(doc.valid());
    a.s.select({1,11,0});
    a.panel.sync();
    const int start=a.commits;
    a.panel.keyAll();
    CHECK(a.commits==start && !a.get<QPushButton>("fxBrowse")->isEnabled());
    a.click("fxSource");
    CHECK(a.s.atSource() && a.s.target.frame==2);
    a.panel.setHandle(0,{10,15},false,1,{2,9});
    a.panel.setHandle(0,{12,18},true,1,{4,12});
    CHECK(a.commits==start+1 && a.fx().value(0,2)==12 && a.fx().value(3,2)==12);
    doc.layers[0].locked=true;
    a.panel.sync();
    a.panel.toggleKey();
    CHECK(a.commits==start+1 && !a.get<QPushButton>("fxKey0")->isEnabled());
}

void catalog() {
    Studio a;
    const QStringList entries{"Blur","Adjustments","Pixelate","Chroma","Sharpness",
        "Halftone","Turbulence","Stroke","Shadow","Perspective","Warp","Noise",
        "Orient","Spin","Parallax","LineBoil"};
    CHECK(entries.size()==int(Fx::Count));
    for (int i=0;i<entries.size();++i) {
        a.add(entries[i]);
        CHECK(a.panel.index()==i && int(a.fx().type)==i);
        a.panel.keyAll();
        CHECK(!effectFrames({a.fx()}).isEmpty());
        a.seek(0);
        a.seek(11);
    }
    CHECK(a.s.project.doc.valid());
    CHECK(!a.get<QPushButton>("fxDuplicate")->isEnabled());
    a.click("fxDelete");
    a.click("fxDuplicate");
    CHECK(a.s.row().effects.size()==MaxEffects && !a.get<QPushButton>("fxDuplicate")->isEnabled());
}
}
int main(int argc,char **argv) {
    QApplication app(argc,argv);
    app.setStyle("Fusion");
    try {
        previewAndKeys();
        lineBoil();
        stackAndColor();
        sourceFrames();
        catalog();
        return 0;
    } catch (const std::exception &e) {std::cerr<<e.what()<<'\n';return 1;}
}
