#include "live_guides.h"
#include "inline_color.h"
#include <QtWidgets>
#include <iostream>
using namespace cel;

#define CHECK(test) do {if (!(test)) throw std::runtime_error("Line "+std::to_string(__LINE__)+" " #test);} while (false)

namespace {
struct Studio {
    Session s;
    LiveGuides panel{s};
    std::optional<Document> preview;
    QTransform view;
    Studio() {
        s.project.doc=Document::create(false,{400,300},24,"Station",48);
        s.select({0,11,0});
        panel.commit=[this](Document next){
            auto ok=s.commit(std::move(next),s.target);
            panel.sync();
            return ok;
        };
        panel.preview=[this](const Document *draft){if (draft) preview=*draft;else preview.reset();};
        view.translate(35,30).scale(1.5,1.5);
        panel.resize(272,635);
        panel.show();
        panel.open(false);
        QApplication::processEvents();
    }
    template<class Widget> Widget *get(QString name) {
        auto *control=panel.findChild<Widget *>(name);
        CHECK(control);
        return control;
    }
    void click(QString name) {
        auto *b=get<QPushButton>(name);
        CHECK(b->isEnabled() && b->isVisible());
        b->click();
        CHECK(!QApplication::activeModalWidget());
    }
    QImage render() {
        QImage image(670,510,QImage::Format_ARGB32_Premultiplied);
        image.fill(QColor("#171923"));
        QPainter p(&image);
        panel.overlay(p,view);
        p.end();
        return image;
    }
};

void liveGrid() {
    Studio a;
    auto &doc=a.s.project.doc;
    auto exported=doc.image(11);
    auto initial=a.render();
    CHECK(!a.s.dirty() && !doc.guide.visible && !a.panel.allowsDrawing());
    auto *slider=a.get<QSlider>("guideOpacity");
    auto *readout=a.get<QSpinBox>("guideOpacityValue");
    CHECK(slider->height()==26 && readout->height()==24 && slider->width()>=38);
    CHECK(slider->geometry().center().y()==readout->geometry().center().y() &&
          slider->geometry().right()<readout->geometry().left());
    auto pointer=[slider](QEvent::Type type,double ratio) {
        const QPointF pos(ratio*slider->width(),slider->height()*.5);
        QMouseEvent event(type,pos,pos,pos,type==QEvent::MouseMove ? Qt::NoButton : Qt::LeftButton,
                         type==QEvent::MouseButtonRelease ? Qt::NoButton : Qt::LeftButton,Qt::NoModifier);
        QApplication::sendEvent(slider,&event);
    };
    pointer(QEvent::MouseButtonPress,.65);
    pointer(QEvent::MouseMove,.85);
    CHECK(a.preview && a.preview->guide.visible && a.preview->guide.opacity>.8 && !a.s.dirty());
    CHECK(a.panel.cancel() && !a.preview && !slider->isSliderDown());
    pointer(QEvent::MouseButtonRelease,.85);
    CHECK(!a.s.dirty() && initial==a.render());
    slider->setSliderDown(true);
    slider->setValue(70);
    slider->setValue(80);
    slider->setSliderDown(false);
    CHECK(!a.preview && a.s.before.size()==1 && doc.guide.visible && doc.guide.opacity==.8);
    CHECK(a.s.history(true));
    a.panel.sync();
    CHECK(!a.s.dirty() && !doc.guide.visible);
    CHECK(a.s.history(false));
    a.panel.sync();
    CHECK(a.panel.press(a.view.map(QPointF(200,150)),a.view,{}));
    a.panel.move(a.view.map(QPointF(230,180)),a.view,{},false);
    CHECK(a.preview && a.preview->guide.origin.y()==.6 && doc.guide.origin.y()==.5);
    a.panel.move(a.view.map(QPointF(240,180)),a.view,{},true);
    CHECK(!a.preview && a.s.before.size()==2 && doc.guide.origin==QPointF(.6,.6));
    a.get<QComboBox>("guideMode")->setCurrentIndex(int(GuideMode::Isometric));
    a.get<QSpinBox>("guideSpacing")->setValue(20);
    a.click("guideAssist");
    a.click("showGuide");
    CHECK(!doc.guide.visible && doc.guide.assist && doc.guide.spacing==20./300);
    a.click("guideDraw");
    CHECK(a.panel.allowsDrawing() && !doc.guide.visible);
    CHECK(!a.panel.press(a.view.map(QPointF(240,180)),a.view,{}));
    CHECK(doc.image(11)==exported && a.s.target.frame==11);
}

void perspective() {
    Studio a;
    auto &g=a.s.project.doc.guide;
    auto *mode=a.get<QComboBox>("guideMode");
    mode->setCurrentIndex(int(GuideMode::OnePoint));
    CHECK(g.first.x()==.5);
    mode->setCurrentIndex(int(GuideMode::TwoPoint));
    CHECK(g.first.x()==.16);
    mode->setCurrentIndex(int(GuideMode::ThreePoint));
    a.click("guidePrecision1");
    CHECK(a.get<QDoubleSpinBox>("guide1X")->isVisible() && !a.get<QDoubleSpinBox>("guide0X")->isVisible());
    a.render();
    CHECK(a.panel.press({335,17},a.view,{})); // Point C is offscreen.
    a.panel.move({335,62},a.view,{},true);
    CHECK(qAbs(g.third.y()+.18)<1.e-8);
    CHECK(!a.get<QDoubleSpinBox>("guide1X")->isVisible() && a.get<QDoubleSpinBox>("guide2Y")->isVisible());
    a.click("guideColor2");
    a.panel.pick=[](auto receive){receive(QColor("#ffc674"));};
    a.click("inlinePick");
    CHECK(g.thirdColor==QColor("#ffc674"));
    a.panel.open(false,true);
    CHECK(g.mode==GuideMode::Fisheye && g.assist && g.visible);
    const auto before=a.s.before.size();
    CHECK(a.panel.press(a.view.map(QPointF(344,150)),a.view,{}));
    a.panel.move(a.view.map(QPointF(320,214)),a.view,Qt::ShiftModifier,false);
    CHECK(a.preview && a.preview->guide.angle==30 && !g.angle);
    a.panel.move(a.view.map(QPointF(290,240)),a.view,Qt::ShiftModifier,true);
    CHECK(g.angle==45 && g.radius<.48 && a.s.before.size()==before+1);
    DrawingTools t;
    CHECK(decodeTools(encodeTools(a.s.project.doc),t) && t.guide==g);
}

void mirrors() {
    Studio a;
    auto &s=a.s.project.doc.symmetry;
    a.panel.open(true);
    CHECK(!a.get<QDoubleSpinBox>("symmetryX")->isVisible());
    CHECK(!a.s.dirty() && a.panel.symmetryPage());
    const auto axes=a.render();
    a.click("symmetryExample");
    CHECK(a.render()!=axes && !a.s.dirty());
    a.click("symmetryExample");
    CHECK(a.panel.press(a.view.map(QPointF(200,150)),a.view,{}));
    a.panel.move(a.view.map(QPointF(180,120)),a.view,{},true);
    CHECK(s.enabled && s.center==QPointF(.45,.4));
    CHECK(a.get<QDoubleSpinBox>("symmetryX")->isVisible());
    a.click("symmetryRecenter");
    CHECK(a.panel.press(a.view.map(QPointF(200,70)),a.view,{}));
    a.panel.move(a.view.map(QPointF(274,76)),a.view,Qt::ShiftModifier,true);
    CHECK(s.mode==SymmetryMode::Mirror && s.angle==45);
    auto *modes=a.get<QComboBox>("symmetryMode");
    for (int i=0;i<=int(SymmetryMode::Octagon);++i) {
        modes->setCurrentIndex(i);
        CHECK(int(s.mode)==i && s.enabled);
    }
    modes->setCurrentIndex(int(SymmetryMode::Kaleidoscope));
    a.get<QSpinBox>("symmetrySectors")->setValue(9);
    a.click("symmetryVisible");
    a.click("guideDraw");
    CHECK(a.panel.allowsDrawing() && !s.visible && symmetryTransforms(s,{400,300}).size()==18);
    a.panel.open(false);
    CHECK(!a.panel.symmetryPage() && s.enabled);
    DrawingTools t;
    CHECK(decodeTools(encodeTools(a.s.project.doc),t) && t.symmetry==s);
}
}

int main(int argc,char **argv) {
    QApplication app(argc,argv);
    try {
        liveGrid();
        perspective();
        mirrors();
    } catch (const std::exception &e) {
        std::cerr<<e.what()<<std::endl;
        return 1;
    }
}
