#include "guide_editor.h"
#include <QtWidgets>
#include <cmath>
#include <iostream>
#include <stdexcept>

using namespace cel;
namespace {
#define CHECK(expr) do { if (!(expr)) throw std::runtime_error("Line "+std::to_string(__LINE__)+" " #expr); } while (false)

void grids() {
    const QSize page{400,200};
    const QPointF start{180,70},raw{200,73};
    DrawingGuide guide;
    int axis=-1;
    guide.visible=true;
    CHECK(guidePoint(guide,page,start,raw,axis)==raw && axis==-1);
    guide.visible=false;
    guide.assist=true;
    CHECK(guidePoint(guide,page,start,{181,71},axis)==start && axis==-1);
    CHECK(guidePoint(guide,page,start,raw,axis)==QPointF(200,70) && axis==0);
    CHECK(guidePoint(guide,page,start,{168,140},axis)==QPointF(168,70) && axis==0);
    guide.angle=45;
    axis=-1;
    CHECK(QLineF(guidePoint(guide,page,start,{200,88},axis),QPointF(199,89)).length()<1e-7);
    guide.mode=GuideMode::Isometric;
    for (int i=0;i<3;++i) {
        axis=-1;
        const auto a=qDegreesToRadians(guide.angle+30+60*i);
        const QPointF expected=start+QPointF(std::cos(a),std::sin(a))*52;
        const QPointF noise(-std::sin(a),std::cos(a));
        const auto snapped=guidePoint(guide,page,start,expected+noise,axis);
        CHECK(axis==i && QLineF(snapped,expected).length()<1e-7);
    }
    guide.assist=false;
    CHECK(guidePoint(guide,page,start,raw,axis)==raw && axis==-1);
}

void perspective() {
    DrawingGuide guide;
    guide.assist=true;
    guide.mode=GuideMode::ThreePoint;
    guide.first={-.75,.24};
    guide.second={1.35,.27};
    guide.third={.52,-.9};
    const QSize page{800,400};
    const std::array<QPointF,3> vanishing{QPointF(-600,96),QPointF(1080,108),QPointF(416,-360)};
    const QPointF start(400,280);
    for (int i=0;i<3;++i) {
        int axis=-1;
        const auto ray=QLineF(start,vanishing[i]);
        const auto result=guidePoint(guide,page,start,ray.pointAt(.24)+QPointF(2,-2),axis);
        CHECK(axis==i);
        CHECK(std::abs(QPointF::dotProduct(ray.normalVector().unitVector().p2()-start,result-start))<1e-7);
        const auto back=guidePoint(guide,page,start,ray.pointAt(-.23),axis);
        CHECK(QLineF(back,ray.pointAt(-.23)).length()<1e-7);
    }
    int axis=-1;
    guide.mode=GuideMode::TwoPoint;
    const auto up=guidePoint(guide,page,start,{404,40},axis);
    CHECK(axis==2 && std::abs(QPointF::dotProduct(up-start,vanishing[1]-vanishing[0]))<1e-7);
    guide.mode=GuideMode::OnePoint;
    axis=-1;
    CHECK(guidePoint(guide,page,start,{405,20},axis)==QPointF(400,20));
    axis=-1;
    CHECK(guidePoint(guide,page,start,{700,279},axis)==QPointF(700,280));
    axis=-1;
    // A stroke beginning on the vanishing point has no radial direction.
    CHECK(guidePoint(guide,page,vanishing[0],vanishing[0]+QPointF(50,1),axis)==vanishing[0]+QPointF(50,0));
}

void fisheye() {
    DrawingGuide g;
    g.mode=GuideMode::Fisheye;
    g.origin={.87,.59};
    g.angle=29;
    g.radius=.45;
    g.assist=true;
    const QSize page(16384,600);
    QTransform map;
    map.translate(g.origin.x()*page.width(),g.origin.y()*page.height());
    map.rotate(g.angle);
    map.scale(270,270);
    auto near=[](QPointF a,QPointF b) {return QLineF(a,b).length()<.00002;};
    // Each arc has two diametrically opposite vanishing points. Test a point
    // on either side of the midpoint and add noise normal to the arc.
    for (int family:{0,1}) for (double offset:{-.9,-.42,.3,.9}) {
        auto world=[&](QPointF p){return map.map(family ? p.transposed() : p);};
        const auto start=world({0,offset});
        const QPointF center(0,(offset*offset-1)/(2*offset));
        int axis=-1;
        CHECK(guidePoint(g,page,start,start+QPointF(.5,1),axis)==start && axis==-1);
        for (double t:{.11,.58,-.54,-1.,1.}) {
            const auto point=QPointF(t*(1+offset*offset),offset*(1-t*t))/(1+offset*offset*t*t);
            const auto raw=world(point+(point-center)*.01);
            CHECK(near(guidePoint(g,page,start,raw,axis),world(point)) && axis==family);
        }
        CHECK(near(guidePoint(g,page,start,world({1.7,-1.9*offset}),axis),world({1,0})));
    }
    const auto ray=[&](double t){return map.map(QPointF(.6,.8)*t);};
    for (double t:{0.,.38}) {
        int axis=-1;
        const auto start=ray(t);
        CHECK(near(guidePoint(g,page,start,ray(.6),axis),ray(.6)) && axis>=2);
        const int locked=axis;
        CHECK(near(guidePoint(g,page,start,map.map(QPointF(-.7,.15)),axis),ray(-.3)) && axis==locked);
        CHECK(near(guidePoint(g,page,start,ray(2.),axis),ray(1.)));
    }
    int axis=-1;
    CHECK(guidePoint(g,page,ray(1.1),ray(.5),axis)==ray(.5) && axis==-1);
    const auto edge=map.map(QPointF(1,0));
    CHECK(near(guidePoint(g,page,edge,map.map(QPointF(.48,0)),axis),map.map(QPointF(.48,0))));
    g.assist=false;
    CHECK(guidePoint(g,page,ray(0),ray(1.5),axis)==ray(1.5) && axis==-1);
}

void render() {
    const QSize size(280,160);
    DrawingGuide guide;
    QImage image(360,220,QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    const auto blank=image;
    QPainter painter(&image);
    painter.translate(40,30);
    painter.setOpacity(.72);
    drawGuide(painter,guide,size);
    painter.end();
    CHECK(image==blank);
    guide.visible=true;
    guide.first={-.3,.34};
    guide.second={1.6,.34};
    guide.third={.4,1.2};
    guide.angle=30;
    for (auto mode : {GuideMode::Grid,GuideMode::Isometric,GuideMode::OnePoint,GuideMode::TwoPoint,GuideMode::ThreePoint,GuideMode::Fisheye}) {
        guide.mode=mode;
        image.fill(Qt::transparent);
        painter.begin(&image);
        painter.translate(40,30);
        painter.setOpacity(.72);
        const auto initial=painter.transform();
        drawGuide(painter,guide,size);
        CHECK(!painter.hasClipping() && painter.opacity()==.72 && painter.transform()==initial);
        painter.end();
        CHECK(image!=blank);
        CHECK(image.copy(0,0,38,220)==blank.copy(0,0,38,220));
        CHECK(image.copy(322,0,38,220)==blank.copy(322,0,38,220));
        if (mode==GuideMode::Fisheye) {
            CHECK(image.copy(40,30,58,160)==blank.copy(40,30,58,160));
            CHECK(image.copy(176,106,8,8)!=blank.copy(176,106,8,8));
        }
    }
}

void dialog() {
    DrawingGuide guide;
    bool visited=false;
    const QSize page{480,320};
    QImage backdrop(page,QImage::Format_ARGB32_Premultiplied);
    backdrop.fill(QColor("#2b3044"));
    auto show=[&](bool apply) {
        visited=false;
        QTimer::singleShot(10,[&]{
            auto *box=qobject_cast<QDialog *>(QApplication::activeModalWidget());
            if (!box) return;
            auto *modes=box->findChild<QComboBox *>("guideMode");
            auto *show=box->findChild<QCheckBox *>("showGuide");
            auto *assist=box->findChild<QCheckBox *>("guideAssist");
            auto *x=box->findChild<QDoubleSpinBox *>("guide0X");
            auto *y=box->findChild<QDoubleSpinBox *>("guide1Y");
            auto *level=box->findChild<QSlider *>("guideOpacity");
            auto *radius=box->findChild<QDoubleSpinBox *>("guideRadius");
            auto *rotation=box->findChild<QDoubleSpinBox *>("guideRotation");
            auto *buttons=box->findChild<QDialogButtonBox *>();
            auto *canvas=box->findChild<QWidget *>("guidePreview");
            if (!modes || !show || !assist || !x || !y || !level || !buttons || !canvas ||
                !radius || !rotation) {box->reject();return;}
            auto mouse=[&](QEvent::Type type,QPointF local,Qt::MouseButton button,Qt::MouseButtons held) {
                QMouseEvent event(type,local,canvas->mapToGlobal(local),button,held,Qt::NoModifier);
                QApplication::sendEvent(canvas,&event);
            };
            const auto center=QRectF(canvas->rect()).center();
            const auto moved=center-QPointF(45,21);
            mouse(QEvent::MouseButtonPress,center,Qt::LeftButton,Qt::LeftButton);
            mouse(QEvent::MouseMove,moved,Qt::NoButton,Qt::LeftButton);
            mouse(QEvent::MouseButtonRelease,moved,Qt::LeftButton,Qt::NoButton);
            if (x->value()>=49) {box->reject();return;}
            modes->setCurrentIndex(int(GuideMode::ThreePoint));
            x->setValue(-25);
            buttons->button(QDialogButtonBox::Reset)->click();
            if (!show->isChecked() || x->value()!=50 || modes->currentIndex()!=0) {box->reject();return;}
            modes->setCurrentIndex(int(GuideMode::Fisheye));
            if (!radius->isVisible() || !rotation->isVisible() || y->isVisible()) {box->reject();return;}
            radius->setValue(80);
            const auto factor=std::min((canvas->width()-50.)/page.width(),(canvas->height()-50.)/page.height());
            mouse(QEvent::MouseButtonPress,center+QPointF(80,0)*factor,Qt::LeftButton,Qt::LeftButton);
            mouse(QEvent::MouseMove,center+QPointF(60,80)*factor,Qt::NoButton,Qt::LeftButton);
            mouse(QEvent::MouseButtonRelease,center+QPointF(60,80)*factor,Qt::LeftButton,Qt::NoButton);
            if (radius->value()!=100 || rotation->value()!=53.1) {box->reject();return;}
            assist->setChecked(true);
            modes->setCurrentIndex(int(GuideMode::ThreePoint));
            x->setValue(-20);
            y->setValue(42);
            level->setValue(65);
            show->setChecked(false);
            visited=true;
            if (apply) box->accept();
            else box->reject();
        });
        return editGuide(nullptr,guide,page,backdrop);
    };
    CHECK(!show(false) && visited && guide==DrawingGuide{});
    CHECK(show(true) && visited && guide.mode==GuideMode::ThreePoint);
    CHECK(guide.assist && !guide.visible && guide.first.x()==-.2 && guide.second.y()==.42 && guide.opacity==.65);
    CHECK(std::abs(guide.radius-.3125)<1.e-7);
}
} // namespace

int main(int argc,char **argv) {
    QApplication app(argc,argv);
    try {
        grids();perspective();fisheye();render();dialog();
        std::cout<<"Rotated grids, isometric axes, perspective, fisheye arcs and rays, stage clipping and guide editor passed.\n";
    } catch (const std::exception &e) {std::cerr<<e.what()<<'\n';return 1;}
}
