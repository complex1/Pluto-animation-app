#include "live_gradient.h"
#include "color_studio.h"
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

void sharedPalette(const QString &folder) {
    ColorStudio library;
    Studio a;
    a.ui.setLibrary(&library);
    auto *paints=a.get<QComboBox>("gradientLibrary");
    CHECK(paints->iconSize()==QSize(10,10));
    auto *palettes=a.get<QComboBox>("gradientPalette");
    const auto old=library.paints().size();
    CHECK(paints->count()==old && old>0 && library.paletteNames().size()==3);
    const auto axis=a.g();
    const Gradient pair{false,{0,.5},{1,.5},Qt::yellow,Qt::black};
    CHECK(a.ui.useGradient(pair,true));
    CHECK(a.g().first==pair.first && a.g().last==pair.last && a.g().start==axis.start && a.g().end==axis.end);
    Gradient gradient{true,{68,73},{143,91},QColor("#cc215ebe"),QColor("#40f4986c")};
    gradient.stops={{.16,QColor(201,45,92,212)},{.62,QColor(27,143,177,92)}};
    gradient.spread=QGradient::ReflectSpread;
    CHECK(a.ui.useGradient(gradient));
    a.click("gradientSave");
    CHECK(library.paints().size()==old+1 && library.paints().last().gradient==gradient);
    CHECK(paints->currentIndex()==old && a.g()==gradient);
    const auto path=folder+"/Full.celpalette";
    QString error;
    CHECK(library.exportPalette(path,error));
    a.get<QComboBox>("fillType")->setCurrentIndex(1);
    CHECK(!a.path().gradient && paints->isVisible());
    a.click("gradientUse");
    CHECK(a.g()==gradient);
    CHECK(a.s.history(true) && !a.path().gradient);
    CHECK(a.s.history(false) && a.g()==gradient);
    a.ui.sync();
    paints->setCurrentIndex(0);
    a.click("gradientUse");
    CHECK(a.g().first==library.paints().first().color && a.g().stops==gradient.stops);
    paints->setCurrentIndex(old);
    a.click("gradientDelete");
    CHECK(library.paints().size()==old);
    CHECK(library.importPalette(path,error));
    a.ui.open();
    CHECK(palettes->currentIndex()==library.activePalette() && paints->count()==old+1);
    paints->setCurrentIndex(old);
    a.click("gradientStroke");
    a.click("gradientUse");
    CHECK(a.path().strokeGradient==gradient);
    ColorStudio reopened;
    CHECK(reopened.paints().last().gradient==gradient && reopened.paints().last().complete);
    palettes->setCurrentIndex(1);
    CHECK(library.activePalette()==1);
    // A full palette rolls over to a new palette without replacing any color.
    a.click("gradientSave");
    CHECK(library.paints().size()==1 && library.paints().first().gradient==gradient);

    auto &doc=a.s.project.doc;
    a.s.select({1,0,0});
    a.s.artworkScope=true;
    auto holder=doc.layers.first();
    CHECK(a.s.addArtworkContent(holder));
    a.ui.open(0);
    CHECK(a.ui.useGradient(gradient));
    CHECK(a.s.artwork()->vectorArt->shapes.first().gradient==gradient && doc.layers[1].drawings.size()==1);
}

void migratePresets() {
    QSettings colors(QSettings::IniFormat,QSettings::UserScope,"Cel Studio","colors");
    const auto old=colors.value("studio/v2");
    colors.remove("studio/v2");
    colors.setValue("studio/v1",old);
    colors.sync();
    VectorShape shape;
    shape.path.addRect(0,0,1,1);
    shape.gradient=Gradient{false,{40,20},{80,25},Qt::red,Qt::blue,{{.35,Qt::yellow}}};
    const auto bytes=QJsonDocument(encodeVector({{shape}})).toJson(QJsonDocument::Compact);
    const QVariantList raw{bytes,QByteArray("invalid")};
    QSettings().setValue("gradients/v1",raw);
    ColorStudio library;
    const int count=library.paletteNames().size();
    library.selectPalette(count-1);
    CHECK(library.paints().size()==1 && library.paints().first().gradient==shape.gradient);
    ColorStudio reopened;
    CHECK(reopened.paletteNames().size()==count && QSettings().value("gradients/v1").toList()==raw);
}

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
void moveGrip() {
    Studio a;
    a.click("gradientAdd");
    const auto original=a.g();
    const auto line=QLineF(a.screen(original.start),a.screen(original.end));
    const auto normal=line.normalVector().unitVector();
    const auto grip=line.center()+36.*(normal.p2()-normal.p1());
    CHECK(a.ui.cursorAt(grip,a.view)==Qt::OpenHandCursor);
    const QPointF d(15,-8);
    CHECK(a.ui.press(grip,a.view,{}));
    a.ui.move(grip+a.screen(d)-a.screen({}),a.view,{},true);
    CHECK(a.g().stops==original.stops && a.s.before.size()==2);
    CHECK(QLineF(a.g().start,original.start+d).length()<.001 && QLineF(a.g().end,original.end+d).length()<.001);
    CHECK(a.s.history(true) && a.g()==original);
    a.ui.sync();
    a.click("gradientEndPrecision");
    CHECK(a.get<QDoubleSpinBox>("gradientEndX")->isVisible() && !a.get<QDoubleSpinBox>("gradientStartX")->isVisible());
}
void stopBar() {
    Studio a;
    a.click("gradientAdd");
    auto find=[&] {
        QImage surface(820,600,QImage::Format_ARGB32_Premultiplied);
        QPainter p(&surface);
        a.ui.overlay(p,a.view);
        QRectF bar;
        for (int y=0;y<600;y+=6) for (int x=0;x<820;x+=6)
            if (a.ui.cursorAt({double(x),double(y)},a.view)==Qt::PointingHandCursor)
                bar|=QRectF(x,y,1,1);
        CHECK(bar.width()>130);
        return bar;
    };
    auto press=[&](QPointF point) {
        CHECK(a.ui.press(point,a.view,{}));
        a.ui.move(point,a.view,{},true);
    };
    press(find().center());
    auto *editor=dynamic_cast<InlineColor *>(a.get<QWidget>("stopColor"));
    CHECK(editor);
    editor->changed(QColor(15,61,98,92),true);
    CHECK(a.g().stops.first().second==QColor(15,61,98,92));
    editor->window()->close();
    const auto bar=find();
    press({bar.right()-10,bar.center().y()});
    CHECK(a.g().stops.isEmpty() && a.g().first==Qt::red && a.g().last==Qt::blue && !a.path().strokeGradient);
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
    QTemporaryDir folder;
    if (!folder.isValid()) return 1;
    app.setOrganizationName("Pluto tests");
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(QSettings::IniFormat,QSettings::UserScope,folder.path());
    QSettings::setPath(QSettings::IniFormat,QSettings::SystemScope,folder.path());
    try {
        sharedPalette(folder.path());
        migratePresets();
        gestures();
        moveGrip();
        stops();
        stopBar();
        std::cout<<"Live gradient controls and gestures passed\n";
    } catch (const std::exception &e) {std::cerr<<e.what()<<'\n';return 1;}
}
