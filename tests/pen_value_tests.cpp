#include "pen_value.h"
#include <QtWidgets>
#include <iostream>

using namespace cel;
#define REQUIRE(e) do { if (!(e)) {std::cerr<<"Pen values line "<<__LINE__<<": "<<#e<<std::endl;return 1;} } while (false)
namespace {
void point(QWidget *target,QEvent::Type type,int x=5,int y=10) {
    static QPointingDevice stylus("Value pen",754,QInputDevice::DeviceType::Stylus,
        QPointingDevice::PointerType::Pen,QInputDevice::Capability::Position|QInputDevice::Capability::Pressure,1,1);
    const bool lift=type==QEvent::TabletRelease;
    const QPoint pos(x,y);
    QTabletEvent e(type,&stylus,pos,target->mapToGlobal(pos),lift?0.:.7,0,0,0,0,0,Qt::NoModifier,
        type==QEvent::TabletMove?Qt::NoButton:Qt::LeftButton,lift?Qt::NoButton:Qt::LeftButton);
    QApplication::sendEvent(target,&e);
}
void tap(QWidget *w) {
    point(w,QEvent::TabletPress);
    point(w,QEvent::TabletRelease,7,9);
    QApplication::processEvents();
}
QPushButton *key(const QString &name) {
    auto *w=QApplication::activePopupWidget();
    return w?w->findChild<QPushButton *>("pen"+name):nullptr;
}
}
int main(int argc,char **argv) {
    QApplication app(argc,argv);
    QWidget window;
    window.resize(300,450);
    auto *v=new QVBoxLayout(&window);
    auto *size=new QSpinBox;
    size->setRange(1,4096);size->setValue(100);
    size->setSuffix(" px");
    auto *row=penRow("Size",size,nullptr,true);
    v->addWidget(row);
    auto *angle=new QDoubleSpinBox;
    angle->setRange(-360,360);angle->setDecimals(2);angle->setSingleStep(.25);
    angle->setLocale(QLocale(QLocale::German));
    v->addWidget(angle);
    penValue(angle);
    int commits=0;
    double preview=-1;
    penPreview(size,[&](double n){preview=n;},[&]{preview=-1;});
    bool clean=true;
    QObject::connect(size,&QSpinBox::valueChanged,[&]{++commits;clean&=preview==-1;});
    window.show();
    QApplication::processEvents();
    auto *track=row->findChild<QWidget *>("penTrack");
    auto *label=row->findChild<QLabel *>("penCaption");
    REQUIRE(track && label && track->height()==10 && row->height()==26);
    REQUIRE(label->geometry().right()<track->x() && track->geometry().right()<size->x());
    tap(row);
    REQUIRE(key("Apply") && !key("Sign")->isEnabled() && !key("Decimal")->isEnabled());
    key("1")->click();key("3")->click();
    REQUIRE(preview==13 && commits==0 && size->value()==100);
    key("Apply")->click();
    REQUIRE(size->value()==13 && commits==1 && clean && !key("Apply"));
    tap(size->findChild<QLineEdit *>());
    REQUIRE(key("9"));
    for(int i=0;i<4;++i)key("9")->click();
    REQUIRE(!key("Apply")->isEnabled());
    key("Cancel")->click();
    REQUIRE(preview<0 && commits==1 && size->value()==13);
    point(row,QEvent::TabletPress);
    point(row,QEvent::TabletMove,50);
    point(row,QEvent::TabletMove,75);
    REQUIRE(preview>13 && size->value()==13);
    point(row,QEvent::TabletRelease,75);
    REQUIRE(size->value()>13 && commits==2 && clean);
    point(row,QEvent::TabletPress);
    point(row,QEvent::TabletMove,7,26);
    point(row,QEvent::TabletRelease,40,35);
    REQUIRE(commits==2 && !key("Apply"));
    point(row,QEvent::TabletPress);
    point(row,QEvent::TabletMove,50);
    cancelPenEdit();
    point(row,QEvent::TabletRelease,75);
    REQUIRE(commits==2 && preview<0 && !key("Apply"));
    tap(angle);
    REQUIRE(key("Sign") && key("Sign")->isEnabled());
    for(const QString k:{"Sign","1","2","Decimal","7","5"}) key(k)->click();
    REQUIRE(key("Apply")->isEnabled() && angle->value()==0);
    key("Apply")->click();
    REQUIRE(angle->value()==-12.75);
    tap(angle);
    key("Up")->click();key("Apply")->click();
    REQUIRE(angle->value()==-12.5);
    tap(angle);
    key("7")->click();angle->hide();
    REQUIRE(!key("Apply") && angle->value()==-12.5);
    tap(row);
    key("4")->click();size->setValue(21);key("Apply")->click();
    REQUIRE(size->value()==21);
    angle->setLocale(QLocale(QLocale::German,QLocale::Germany));
    angle->show();
    QApplication::processEvents();
    tap(angle);
    REQUIRE(key("Decimal") && key("Decimal")->text()==",");
    key("Sign")->click();
    REQUIRE(!key("Apply")->isEnabled());
    for (const auto *k:{"1","Decimal","2","5"}) key(k)->click();
    REQUIRE(key("Apply")->isEnabled());
    key("Apply")->click();
    REQUIRE(angle->value()==-1.25);
    angle->setValue(0);
    point(angle,QEvent::TabletPress,5,10);
    point(angle,QEvent::TabletMove,25,10);
    point(angle,QEvent::TabletMove,45,70);
    point(angle,QEvent::TabletRelease,45,70);
    REQUIRE(angle->value()==11);
    setPenSide(&window,true);
    REQUIRE(size->alignment().testFlag(Qt::AlignLeft));
    row->layout()->activate();
    REQUIRE(size->geometry().right()<track->x() && track->geometry().right()<label->x());
    setPenSide(&window,false);
    REQUIRE(size->alignment().testFlag(Qt::AlignRight));
    auto *opacity=new QSpinBox;
    opacity->setRange(0,100);
    opacity->setSuffix("%");
    opacity->setValue(100);
    auto *levels=penRow("Opacity",opacity);
    v->addWidget(levels);
    QApplication::processEvents();
    auto *rail=levels->findChild<QWidget *>("penTrack");
    REQUIRE(rail && rail->width()>50 && rail->height()==10 && rail->isVisible());
    int edits=0;
    QObject::connect(opacity,&QSpinBox::valueChanged,[&]{++edits;});
    const int mid=rail->x()+rail->width()/2;
    point(levels,QEvent::TabletPress,mid,1);
    point(levels,QEvent::TabletRelease,mid,1);
    REQUIRE(!key("Apply") && std::abs(opacity->value()-50)<=1 && edits==1);
    point(levels,QEvent::TabletPress,mid);
    point(levels,QEvent::TabletMove,rail->x());
    REQUIRE(edits==1);
    point(levels,QEvent::TabletRelease,rail->x());
    REQUIRE(opacity->value()==0 && edits==2);
    point(levels,QEvent::TabletPress,mid);
    point(levels,QEvent::TabletMove,mid+2,25);
    point(levels,QEvent::TabletRelease,mid+2,25);
    REQUIRE(edits==2 && !key("Apply"));
    point(levels,QEvent::TabletPress,rail->geometry().right(),24);
    point(levels,QEvent::TabletRelease,rail->geometry().right(),24);
    REQUIRE(opacity->value()==100 && edits==3);
    tap(opacity);
    REQUIRE(key("Apply"));
    key("Cancel")->click();
    REQUIRE(opacity->value()==100 && edits==3);
    return 0;
}
