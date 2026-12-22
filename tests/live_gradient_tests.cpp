#include "live_gradient.h"
#include "inline_color.h"
#include <QtWidgets>
#include <iostream>

using namespace cel;
#define CHECK(test) do {if (!(test)) throw std::runtime_error("Line "+std::to_string(__LINE__)+" " #test);} while (false)

namespace {
struct Studio {
    Session s;
    LiveGradient ui{s};
    std::optional<Document> preview;
    QTransform view;
    Studio() {
        auto doc=Document::create(false,{320,200},24,"Light",48);
        Layer layer{doc.nextId++,"Sky",true,false,{}};
        VectorShape a,b;
        a.path.addRect(20,20,160,110);
        a.fill=Qt::red;
        a.gradient=Gradient{false,{20,60},{160,60},Qt::red,Qt::blue};
        b.path.addEllipse(QPointF(246,95),50,50);
        b.fill=Qt::yellow;
        layer.vectorArt=VectorArt{{a,b}};
        layer.motion.tracks[Rotation].base=15;
        layer.motion.tracks[PositionX].base=8;
        layer.motion.tracks[ScaleY].base=110;
        doc.layers.prepend(layer);
        s.project.doc=std::move(doc);
        s.select({0,11,0});
        ui.commit=[this](Document next){
            bool success=s.commit(std::move(next),s.target);
            ui.sync();
            return success;
        };
        ui.preview=[this](const Document *doc){if (doc) preview=*doc;else preview.reset();};
        ui.pick=[](auto done){done(QColor("#FFE1A0"));};
        ui.chooseRow=[this](int row){s.select({row,s.target.frame,0});ui.sync();};
        ui.open();
        ui.resize(270,660);
        ui.show();
        QApplication::processEvents();
        view.translate(725,35);
        view.scale(-2.2,2.2);
    }
    const VectorShape &path(int i=0) const {return s.row().vectorArt->shapes[i];}
    const Gradient &g() const {return *path().gradient;}
    QPointF screen(QPointF p) const {
        const auto &doc=s.project.doc;
        return (worldTransform(doc,doc.size,s.target.row,s.target.frame)*view).map(p);
    }
    bool press(QPointF p) {return ui.press(screen(p),view,Qt::NoModifier);}
    void drag(QPointF p,bool final=false) {ui.move(screen(p),view,Qt::NoModifier,final);}
    template<class T> T *get(QString name) {
        auto *w=ui.findChild<T *>(name);
        CHECK(w);
        return w;
    }
    void click(QString name) {
        auto *button=get<QPushButton>(name);
        CHECK(button->isEnabled());
        button->click();
        CHECK(!QApplication::activeModalWidget());
    }
};

void gestures() {
    Studio a;
    CHECK(!a.s.dirty() && a.get<QSpinBox>("gradientShape")->value()==1);
    auto old=a.g();
    CHECK(a.press({160,60}));
    a.drag({148,83});
    CHECK(a.preview && a.g()==old && !a.s.dirty());
    CHECK(a.ui.cancel() && !a.preview && a.g()==old);
    CHECK(a.press({160,60}));
    a.drag({130,70});
    a.drag({150,65});
    a.drag({160,90},true);
    CHECK(!a.preview && a.s.before.size()==1 && QLineF(a.g().end,{160,90}).length()<.001);
    CHECK(a.s.history(true));
    a.ui.sync();
    CHECK(a.g()==old);
    CHECK(a.press({90,60}));
    a.drag({62,60},true);
    CHECK(a.g().stops.size()==1 && std::abs(a.g().stops.first().first-.3)<1e-6);
    const auto count=a.s.before.size();
    CHECK(a.press({63,61}));
    a.drag({63,61},true);
    CHECK(a.s.before.size()==count);
    CHECK(a.press({62,60}));
    a.drag({135,60});
    CHECK(a.preview && a.ui.cancel() && !a.preview);
    CHECK(a.press({246,95}));
    a.drag({263,72},true);
    CHECK(a.get<QSpinBox>("gradientShape")->value()==2);
    CHECK(a.path(1).gradient && QLineF(a.path(1).gradient->start,{246,95}).length()<.001);
    CHECK(a.press({263,72}));
    a.drag({248,106});
    a.s.select({0,12,0});
    a.ui.sync();
    CHECK(!a.preview && !a.ui.cancel());
    a.s.project.doc.layers[0].locked=true;
    a.ui.sync();
    CHECK(!a.press({263,72}) && !a.get<QPushButton>("gradientAdd")->isEnabled());
    a.s.select({1,12,0});
    a.ui.sync();
    CHECK(!a.press({20,60}));
    a.get<QComboBox>("gradientLayer")->setCurrentIndex(0);
    CHECK(a.s.target.row==0);
}
void stops() {
    Studio a;
    a.click("gradientAdd");
    CHECK(a.g().stops.size()==1 && a.g().stops[0].first==.5);
    auto *slider=a.get<QSlider>("inlineAlphaBar");
    slider->setSliderDown(true);
    slider->setValue(135);
    slider->setValue(167);
    CHECK(a.preview && a.g().stops[0].second.alpha()==255);
    slider->setSliderDown(false);
    CHECK(!a.preview && a.g().stops[0].second.alpha()==167 && a.s.before.size()==2);
    slider->setSliderDown(true);
    slider->setValue(32);
    CHECK(a.ui.cancel() && !a.preview && slider->value()==167);
    a.click("inlinePick");
    CHECK(a.g().stops[0].second==QColor("#FFE1A0"));
    a.get<QDoubleSpinBox>("gradientPosition")->setValue(27);
    a.click("gradientReverse");
    CHECK(a.g().first==Qt::blue && std::abs(a.g().stops[0].first-.73)<1e-6);
    auto *kind=a.get<QComboBox>("fillType");
    kind->setCurrentIndex(3);
    a.get<QComboBox>("gradientSpread")->setCurrentIndex(int(QGradient::RepeatSpread));
    CHECK(a.g().radial && a.g().spread==QGradient::RepeatSpread);
    kind->setCurrentIndex(4);
    CHECK(a.g().conical && !a.g().radial && a.g().spread==QGradient::PadSpread);
    a.click("gradientRemove");
    CHECK(a.g().stops.isEmpty());
    a.get<QDoubleSpinBox>("gradientEndX")->setValue(95);
    CHECK(a.g().end.x()==95);
    a.click("gradientStroke");
    a.get<QDoubleSpinBox>("gradientStrokeWidth")->setValue(MaxBrushSize);
    CHECK(a.path().width==MaxBrushSize);
    a.get<QDoubleSpinBox>("gradientStrokeWidth")->setValue(18);
    CHECK(a.path().width==18);
    a.click("gradientFill");
    kind->setCurrentIndex(1);
    CHECK(!a.path().gradient && a.path().fill==Qt::blue);
    kind->setCurrentIndex(2);
    for (int i=2;i<MaxGradientStops;++i) a.click("gradientAdd");
    CHECK(a.g().colors().size()==MaxGradientStops && !a.get<QPushButton>("gradientAdd")->isEnabled());
    CHECK(validVector(*a.s.row().vectorArt));
}
}

int main(int argc,char **argv) {
    QApplication app(argc,argv);
    try {
        gestures();
        stops();
        std::cout<<"Live gradient controls and gestures passed\n";
    } catch (const std::exception &e) {std::cerr<<e.what()<<'\n';return 1;}
}
