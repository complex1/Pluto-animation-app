#include "path_editor.h"
#include <QtWidgets>
#include <iostream>
#include <stdexcept>

using namespace cel;
namespace {
#define CHECK(expr) do { if (!(expr)) throw std::runtime_error("Line "+std::to_string(__LINE__)+" " #expr); } while (false)
const QSize page(400,280);
struct UI {
    QDialog *dialog;
    QWidget *canvas;
    explicit UI(QDialog *d) : dialog(d),canvas(d->findChild<QWidget *>("pathCanvas")) { CHECK(canvas); }
    template<class T> T field(QString id) const {
        auto *w=dialog->findChild<T>(id);
        CHECK(w);
        return w;
    }
    void click(QString id) const {
        auto *b=field<QPushButton *>(id);
        if (!b->isEnabled() || !b->isVisible()) throw std::runtime_error("Unavailable button "+id.toStdString());
        b->click();
        QApplication::processEvents();
    }
    QPointF screen(QPointF p) const {
        const auto factor=std::min((canvas->width()-36.)/page.width(),(canvas->height()-36.)/page.height());
        return QPointF(canvas->width()*.5,canvas->height()*.5)+(p-QPointF(200,140))*factor;
    }
    void send(QEvent::Type type,QPointF pagePoint,Qt::KeyboardModifiers mods={}) const {
        auto local=screen(pagePoint);
        QMouseEvent event(type,local,canvas->mapToGlobal(local),
            type==QEvent::MouseMove ? Qt::NoButton : Qt::LeftButton,
            type==QEvent::MouseButtonRelease ? Qt::NoButton : Qt::LeftButton,mods);
        QApplication::sendEvent(canvas,&event);
    }
    void drag(QPointF a,QPointF b,Qt::KeyboardModifiers mods={}) const {
        send(QEvent::MouseButtonPress,a,mods);
        send(QEvent::MouseMove,b,mods);
        send(QEvent::MouseButtonRelease,b,mods);
    }
    void tap(QPointF p,Qt::KeyboardModifiers mods={}) const {
        send(QEvent::MouseButtonPress,p,mods);
        send(QEvent::MouseButtonRelease,p,mods);
    }
};
bool run(VectorArt &art,std::function<void(const UI &)> act) {
    QString failure;
    QTimer poll;
    QObject::connect(&poll,&QTimer::timeout,[&]{
        auto *dialog=qobject_cast<QDialog *>(QApplication::activeModalWidget());
        if (!dialog || dialog->objectName()!="editPaths" || !dialog->isVisible()) return;
        poll.stop();
        try {
            act(UI(dialog));
            if (dialog->isVisible()) { failure="Test left editor open";dialog->reject(); }
        } catch (const std::exception &e) {
            failure=e.what();
            dialog->reject();
        }
    });
    poll.start(10);
    const bool accepted=editPaths(nullptr,art,page,{});
    if (!failure.isEmpty()) throw std::runtime_error(failure.toStdString());
    return accepted;
}
bool same(QPointF a,QPointF b) { return QLineF(a,b).length()<1.e-6; }
void pen() {
    VectorArt art;
    CHECK(run(art,[](const UI &ui){
        CHECK(!ui.field<QPushButton *>("accent")->isEnabled());
        ui.tap({50,100});
        ui.drag({120,80},{150,90});
        ui.tap({200,130});
        ui.click("pathUndo");
        ui.click("pathRedo");
        ui.click("pathFinish");
        ui.click("accent");
    }));
    auto &path=art.shapes.first().path;
    CHECK(path.elementCount()==7);
    CHECK(same(path.elementAt(2),{90,70}));
    CHECK(same(path.elementAt(4),{150,90}));
    CHECK(run(art,[](const UI &ui){
        ui.tap({120,80});
        ui.field<QComboBox *>("pathHandles")->setCurrentIndex(2);
        ui.drag({150,90},{140,60});
        ui.click("accent");
    }));
    CHECK(same(art.shapes[0].path.elementAt(2),{100,100}));
    CHECK(same(art.shapes[0].path.elementAt(4),{140,60}));
    CHECK(run(art,[](const UI &ui){
        ui.tap({120,80});
        ui.tap({50,100},Qt::ShiftModifier);
        ui.drag({120,80},{140,90});
        ui.click("accent");
    }));
    CHECK(same(art.shapes[0].path.elementAt(0),{70,110}));
    CHECK(same(art.shapes[0].path.elementAt(2),{120,110}));
    CHECK(same(art.shapes[0].path.elementAt(6),{200,130}));
}
void insertAndSplit() {
    VectorShape wave;
    wave.path.moveTo(40,160);
    wave.path.cubicTo(40,40,360,40,360,160);
    VectorArt art{{wave}};
    CHECK(run(art,[](const UI &ui){
        ui.send(QEvent::MouseButtonDblClick,{200,70});
        ui.click("accent");
    }));
    const auto &curve=art.shapes[0].path;
    CHECK(curve.elementCount()==7 && same(curve.elementAt(3),{200,70}));
    for (int i=0;i<=100;++i)
        CHECK(QLineF(curve.pointAtPercent(i*.01),wave.path.pointAtPercent(i*.01)).length()<.01);
    CHECK(run(art,[](const UI &ui){
        ui.tap({200,70});
        ui.click("pathCorner");
        ui.click("pathSmooth");
        ui.click("pathCut");
        ui.click("accent");
    }));
    CHECK(art.shapes[0].path.elementCount()==4);
}
void primitives() {
    VectorArt art;
    CHECK(run(art,[](const UI &ui){
        ui.click("pathBox");
        ui.field<QDoubleSpinBox *>("pathRadius")->setValue(9);
        ui.drag({60,40},{260,190});
        ui.field<QDoubleSpinBox *>("pathWidth")->setValue(8.5);
        ui.field<QComboBox *>("pathJoin")->setCurrentIndex(1);
        ui.field<QComboBox *>("pathCap")->setCurrentIndex(2);
        ui.field<QComboBox *>("fillType")->setCurrentIndex(2);
        ui.drag({100,60},{180,160});
        ui.click("pathSelect");
        ui.drag({150,100},{155,110});
        ui.click("pathEllipse");
        ui.drag({255,60},{320,90},Qt::ShiftModifier);
        ui.click("pathStar");
        ui.drag({30,80},{210,150});
        ui.click("pathLower");
        ui.click("pathCopy");
        ui.click("pathDelete");
        ui.click("pathUndo");
        ui.click("pathRedo");
        ui.click("pathZoomIn");
        ui.click("pathZoomOut");
        ui.click("pathFit");
        ui.click("accent");
    }));
    CHECK(validVector(art) && art.shapes.size()==3);
    const auto &box=art.shapes.at(0);
    CHECK(same(box.path.boundingRect().topLeft(),{65,50}));
    CHECK(box.path.elementCount()>5 && box.width==8.5 && box.join==Qt::BevelJoin && box.cap==Qt::SquareCap);
    CHECK(box.gradient && same(box.gradient->start,{105,70}) && same(box.gradient->end,{185,170}));
    CHECK(art.shapes[1].path.elementCount()==11);
    CHECK(same(art.shapes[2].path.boundingRect().bottomRight(),{320,125}));
    const auto backup=art;
    CHECK(!run(art,[](const UI &ui){ui.click("pathDelete");ui.click("pathCancel");}));
    CHECK(art==backup);
}
void gradientControls() {
    VectorShape s;
    s.path.addRect(20,20,350,240);
    s.gradient=Gradient{false,{20,120},{370,120},Qt::red,Qt::blue};
    VectorArt art{{s}};
    CHECK(run(art,[](const UI &ui){
        ui.dialog->resize(930,580);
        ui.click("pathGradient");
        auto *ramp=ui.field<QWidget *>("gradientStops");
        CHECK(ramp->isVisible() && ramp->width()>150);
        auto *position=ui.field<QDoubleSpinBox *>("gradientPosition");
        auto *opacity=ui.field<QDoubleSpinBox *>("gradientOpacity");
        auto *spread=ui.field<QComboBox *>("gradientSpread");
        CHECK(!position->isEnabled() && !ui.field<QPushButton *>("gradientRemove")->isEnabled());
        ui.click("gradientAdd");
        CHECK(position->value()==50 && position->isEnabled());
        position->setValue(35.);
        opacity->setValue(40.);
        spread->setCurrentIndex(1);
        ui.click("gradientReverse");
        CHECK(position->value()==65.);
        auto send=[&](QEvent::Type type,double t) {
            const QPointF point(9+t*(ramp->width()-18),28);
            QMouseEvent event(type,point,ramp->mapToGlobal(point),
                type==QEvent::MouseMove ? Qt::NoButton : Qt::LeftButton,
                type==QEvent::MouseButtonRelease ? Qt::NoButton : Qt::LeftButton,{});
            QApplication::sendEvent(ramp,&event);
        };
        send(QEvent::MouseButtonPress,.65);
        send(QEvent::MouseMove,.61);
        send(QEvent::MouseMove,.58);
        send(QEvent::MouseButtonRelease,.58);
        CHECK(position->value()==58.);
        ui.click("pathUndo");
        CHECK(position->value()==65.);
        ui.click("pathRedo");
        CHECK(position->value()==58.);
        send(QEvent::MouseButtonPress,.24);
        send(QEvent::MouseButtonRelease,.24);
        CHECK(position->value()==24.);
        ui.click("gradientRemove");
        ui.click("accent");
    }));
    const auto &g=*art.shapes[0].gradient;
    CHECK(g.first==Qt::blue && g.last==Qt::red && g.stops.size()==1);
    CHECK(g.stops.first().first==.58 && g.stops.first().second.alpha()==102);
    CHECK(g.spread==QGradient::ReflectSpread);
    const auto backup=art;
    CHECK(!run(art,[](const UI &ui){
        ui.click("gradientAdd");
        ui.click("gradientReverse");
        ui.click("pathCancel");
    }));
    CHECK(art==backup);
    CHECK(run(art,[](const UI &ui){
        ui.field<QComboBox *>("fillType")->setCurrentIndex(4);
        CHECK(!ui.field<QComboBox *>("gradientSpread")->isVisible());
        ui.drag({180,130},{300,160});
        ui.click("accent");
    }));
    const auto &sweep=*art.shapes[0].gradient;
    CHECK(sweep.conical && !sweep.radial && sweep.spread==QGradient::PadSpread);
    CHECK(same(sweep.start,{180,130}) && same(sweep.end,{300,160}));
    CHECK(sweep.stops==backup.shapes[0].gradient->stops);
}
void contoursAndPencil() {
    VectorArt art;
    CHECK(run(art,[](const UI &ui){
        ui.click("pathBox");
        ui.drag({30,30},{250,230});
        ui.field<QComboBox *>("fillType")->setCurrentIndex(1);
        ui.click("pathSubpath");
        ui.tap({70,60});ui.tap({160,60});ui.tap({140,180});ui.tap({70,60});
        ui.click("pathPencil");
        ui.send(QEvent::MouseButtonPress,{30,240});
        for (int i=1;i<=15;++i) ui.send(QEvent::MouseMove,{30.+i*20,245.+10*std::sin(i*.5)});
        ui.send(QEvent::MouseButtonRelease,{375,240});
        ui.click("accent");
    }));
    CHECK(art.shapes.size()==2 && validVector(art));
    CHECK(art.shapes[0].path.contains({40,40}));
    CHECK(!art.shapes[0].path.contains({120,85}));
    CHECK(art.shapes[1].path.elementCount()>40);
    CHECK(same(art.shapes[1].path.currentPosition(),{375,240}));
}
}
int main(int argc,char **argv) {
    QApplication app(argc,argv);
    try {
        pen();
        insertAndSplit();
        primitives();
        gradientControls();
        contoursAndPencil();
        std::cout<<"Vector drawing, handles, subpaths, styles, gradients and history passed\n";
    } catch (const std::exception &e) {
        std::cerr<<e.what()<<'\n';
        return 1;
    }
    return 0;
}
