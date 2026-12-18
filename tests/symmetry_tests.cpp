#include "symmetry_editor.h"
#include <QtWidgets>
#include <cmath>
#include <iostream>
#include <stdexcept>

using namespace cel;
namespace {
#define CHECK(expr) do { if (!(expr)) throw std::runtime_error("Line "+std::to_string(__LINE__)+" " #expr); } while (false)
using Mode=SymmetryMode;
const QSize page(800,400);
const QPointF pivot(200,300);
bool near(QPointF a,QPointF b) { return QLineF(a,b).length()<1e-7; }

void mirrors() {
    Symmetry s;
    CHECK(symmetryTransforms(s,page)==QVector<QTransform>{QTransform()});
    s.enabled=true;
    CHECK(symmetryTransforms(s,QSize())==QVector<QTransform>{QTransform()});
    s.center={.25,.75};
    const QPointF point(232,278);
    s.angle=15; // The two fixed mirrors ignore the custom axis.
    CHECK(near(symmetryTransforms(s,page)[1].map(point),{168,278}));
    s.mode=Mode::Horizontal;
    CHECK(near(symmetryTransforms(s,page)[1].map(point),{232,322}));
    s.mode=Mode::Mirror;
    s.angle=45;
    CHECK(near(symmetryTransforms(s,page)[1].map(point),{222,268}));
    s.angle=0;
    s.mode=Mode::Dual;
    auto four=symmetryTransforms(s,page);
    CHECK(four.size()==4 && near(four[1].map(point),{168,322}));
    CHECK(near(four[2].map(point),{168,278}) && near(four[3].map(point),{232,322}));
    s.mode=Mode::Octagon;
    CHECK(symmetryTransforms(s,page).size()==8);
    s.mode=Mode::Kaleidoscope;
    s.sectors=4;
    CHECK(symmetryTransforms(s,page).size()==8);
    s.mode=Mode::Rotation;
    CHECK(near(symmetryTransforms(s,page)[1].map(point),{222,332}));
}

void groups() {
    Symmetry s;
    s.enabled=true;
    s.center={.25,.75};
    s.angle=-19.25;
    const QPointF point(197,159);
    for (const auto mode : {Mode::Rotation,Mode::Kaleidoscope,Mode::Dual,Mode::Octagon,Mode::Mirror}) {
        s.mode=mode;
        for (int sectors=1;sectors<=13;++sectors) {
            s.sectors=sectors;
            const int count=mode==Mode::Dual ? 4 : mode==Mode::Octagon ? 8 : mode==Mode::Mirror ? 2 :
                std::clamp(sectors,2,12)*(mode==Mode::Rotation ? 1 : 2);
            const auto copies=symmetryTransforms(s,page);
            CHECK(copies.size()==count && copies.front().isIdentity());
            s.visible=!s.visible;
            CHECK(copies==symmetryTransforms(s,page));
            QVector<QPointF> seen;
            for (const auto &t : copies) {
                CHECK(near(t.map(pivot),pivot));
                const auto q=t.map(point);
                CHECK(std::abs(QLineF(pivot,q).length()-QLineF(pivot,point).length())<1e-7);
                if (t.determinant()<0) CHECK(near(t.map(q),point));
                for (const auto other : seen) CHECK(!near(other,q));
                seen.append(q);
            }
            // Applying a second transform stays within the same group.
            for (const auto &t : copies) for (const auto q : seen)
                CHECK(std::any_of(seen.begin(),seen.end(),[&](QPointF hit){return near(t.map(q),hit);}));
        }
    }
}

void overlay() {
    QImage image(900,500,QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    const auto blank=image;
    Symmetry s;
    s.center={.25,.75};
    auto render=[&] {
        image.fill(Qt::transparent);
        QPainter p(&image);
        p.translate(50,50);
        p.setOpacity(.7);
        const auto initial=p.transform();
        drawSymmetry(p,s,page);
        CHECK(!p.hasClipping() && p.opacity()==.7 && p.transform()==initial);
    };
    render();
    CHECK(image==blank);
    s.enabled=true;
    s.visible=false;
    render();
    CHECK(image==blank);
    s.visible=true;
    for (auto mode : {Mode::Vertical,Mode::Horizontal,Mode::Dual,Mode::Mirror,
                      Mode::Rotation,Mode::Kaleidoscope,Mode::Octagon}) {
        s.mode=mode;
        s.angle=28;
        render();
        CHECK(image!=blank && qAlpha(image.pixel(250,350))>0);
        CHECK(image.copy(0,0,50,500)==blank.copy(0,0,50,500));
        CHECK(image.copy(850,0,50,500)==blank.copy(850,0,50,500));
        CHECK(image.copy(0,450,900,50)==blank.copy(0,450,900,50));
        CHECK(image.copy(0,0,900,50)==blank.copy(0,0,900,50));
    }
}

void editor() {
    Symmetry s;
    CHECK(!editSymmetry(nullptr,s,{}));
    auto exercise=[&](bool accept) {
        std::exception_ptr error;
        bool visited=false;
        QTimer::singleShot(20,[&] {
            auto *dialog=qobject_cast<QDialog *>(QApplication::activeModalWidget());
            if (!dialog) return;
            try {
                auto *mode=dialog->findChild<QComboBox *>("symmetryMode");
                auto *enabled=dialog->findChild<QCheckBox *>("symmetryEnabled");
                auto *visible=dialog->findChild<QCheckBox *>("symmetryVisible");
                auto *angle=dialog->findChild<QDoubleSpinBox *>("symmetryAngle");
                auto *x=dialog->findChild<QDoubleSpinBox *>("symmetryX");
                auto *y=dialog->findChild<QDoubleSpinBox *>("symmetryY");
                auto *sectors=dialog->findChild<QSpinBox *>("symmetrySectors");
                auto *example=dialog->findChild<QPushButton *>("symmetryExample");
                auto *recenter=dialog->findChild<QPushButton *>("symmetryRecenter");
                auto *preview=dialog->findChild<QWidget *>("symmetryPreview");
                auto *buttons=dialog->findChild<QDialogButtonBox *>();
                CHECK(mode && enabled && visible && angle && x && y && sectors && preview && buttons && example && recenter);
                CHECK(enabled->isChecked() && visible->isChecked() && !sectors->isVisible());
                auto drag=[&](QPointF from,QPointF to,Qt::KeyboardModifiers modifiers=Qt::NoModifier) {
                    for (const auto type : {QEvent::MouseButtonPress,QEvent::MouseMove,QEvent::MouseButtonRelease}) {
                        const auto local=type==QEvent::MouseButtonPress ? from : to;
                        QMouseEvent event(type,local,preview->mapToGlobal(local),type==QEvent::MouseMove ? Qt::NoButton : Qt::LeftButton,
                                          type==QEvent::MouseButtonRelease ? Qt::NoButton : Qt::LeftButton,modifiers);
                        QApplication::sendEvent(preview,&event);
                    }
                };
                const auto mid=QRectF(preview->rect()).center();
                const auto initial=preview->grab().toImage();
                drag(mid+QPointF(-43,7),mid+QPointF(-73,57));
                CHECK(preview->grab().toImage()!=initial);
                example->click();
                CHECK(preview->grab().toImage()==initial);
                drag(mid,mid+QPointF(-21,12));
                CHECK(x->value()<50 && y->value()>50);
                recenter->click();
                CHECK(x->value()==50 && y->value()==50);
                drag(mid+QPointF(0,-108),mid+QPointF(75,-65),Qt::ShiftModifier);
                CHECK(angle->value()==45 && mode->currentIndex()==int(Mode::Mirror));
                mode->setCurrentIndex(int(Mode::Rotation));
                CHECK(sectors->isVisible() && !angle->isVisible());
                buttons->button(QDialogButtonBox::Reset)->click();
                CHECK(visible->isChecked() && angle->value()==0 && mode->currentIndex()==0);
                enabled->click();
                CHECK(preview->grab().toImage()!=initial);
                enabled->click();
                mode->setCurrentIndex(int(Mode::Kaleidoscope));
                CHECK(sectors->isVisible() && angle->isVisible());
                sectors->setValue(7);
                angle->setValue(-25.5);
                x->setValue(30);
                y->setValue(41);
                visible->click();
                visited=true;
                buttons->button(accept ? QDialogButtonBox::Ok : QDialogButtonBox::Cancel)->click();
            } catch (...) { error=std::current_exception();dialog->reject(); }
        });
        const bool result=editSymmetry(nullptr,s,page);
        if (error) std::rethrow_exception(error);
        CHECK(visited && result==accept);
    };
    exercise(false);
    CHECK(s==Symmetry{});
    exercise(true);
    CHECK(s.enabled && !s.visible && s.mode==Mode::Kaleidoscope && s.sectors==7);
    CHECK(s.angle==-25.5 && near(s.center,{.3,.41}));
    CHECK(symmetryTransforms(s,page).size()==14);
}
} // namespace

int main(int argc,char **argv) {
    QApplication app(argc,argv);
    try {
        mirrors();groups();overlay();editor();
        std::cout<<"Symmetry geometry, guide visibility, clipping and interactive settings passed.\n";
    } catch (const std::exception &e) { std::cerr<<e.what()<<'\n';return 1; }
}
