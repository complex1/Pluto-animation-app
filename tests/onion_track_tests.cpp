#include "timeline.h"
#include <QApplication>
#include <QMouseEvent>
#include <QScrollArea>
#include <QScrollBar>
#include <iostream>
#include <stdexcept>

using namespace cel;
namespace {
#define CHECK(test) do {if (!(test)) throw std::runtime_error("Line "+std::to_string(__LINE__)+" " #test);} while(false)
const QColor before("#ff9378"),after("#52c3fc");

void send(Timeline &t,QEvent::Type type,QPointF at,Qt::KeyboardModifiers mods=Qt::NoModifier) {
    QMouseEvent event(type,at,at,at,type==QEvent::MouseMove ? Qt::NoButton : Qt::LeftButton,
        type==QEvent::MouseButtonRelease ? Qt::NoButton : Qt::LeftButton,mods);
    QApplication::sendEvent(&t,&event);
}

QPointF center(const Timeline &t,int frame,int y=13,int extent=36) {
    const auto width=t.trackLabelWidth();
    const auto w=(t.width()-width-12)/double(extent);
    return {width+(frame+.5)*w,y-double(t.y())};
}

void click(Timeline &t,QPointF at) {
    send(t,QEvent::MouseButtonPress,at,Qt::AltModifier);
    send(t,QEvent::MouseButtonRelease,at,Qt::AltModifier);
}

QColor sample(const QImage &image,QPointF at) {
    return image.pixelColor((at*image.devicePixelRatio()).toPoint());
}

void interactions(bool motion) {
    auto doc=Document::create(false,{120,90},24,"Reference",36);
    doc.spacing.paths.append({1,29,{{5,5},{90,70}},{{1,0},{20,1}}});
    doc.audio.append({"Voice",QByteArray(4800,0),0,0,2400});
    doc.markers.append({"Jump",2,5});
    CHECK(doc.valid());
    Timeline t(doc);
    t.resize(156+36*20+12,190);
    t.setMotionMode(motion);
    t.setPlaybackRange(2,19);
    t.sync(0,12);
    QVector<int> pins;
    int playhead=12,start=2,end=19,edits=0;
    t.pinOnion=[&](int frame){pins.append(frame);};
    t.select=[&](int row,int frame){playhead=frame;t.sync(row,frame);};
    t.rangeChanged=[&](int a,int b){start=a;end=b;t.setPlaybackRange(a,b);};
    t.commit=[&](Document,int,int){++edits;};
    click(t,center(t,3));
    click(t,center(t,21));
    click(t,center(t,12));
    click(t,center(t,3));
    // The second press of a quick double-click can unpin a frame.
    send(t,QEvent::MouseButtonDblClick,center(t,3),Qt::AltModifier);
    send(t,QEvent::MouseButtonRelease,center(t,3),Qt::AltModifier);
    // Prioritize Option-click even over the edge of the loop grip.
    click(t,{156.+2*20,24});
    // The blank area after the scene must not pin the last frame.
    click(t,{t.width()-3.,12});
    CHECK(pins==QVector<int>({3,21,12,3,3,2}) && playhead==12 && start==2 && end==19);
    for (int y:{40,70,100}) {
        click(t,center(t,y/5,y));
        CHECK(pins.size()==6 && playhead==y/5);
    }
    send(t,QEvent::MouseButtonPress,center(t,4));
    send(t,QEvent::MouseMove,center(t,22));
    send(t,QEvent::MouseButtonRelease,center(t,22));
    CHECK(playhead==22 && pins.size()==6);
    send(t,QEvent::MouseButtonPress,center(t,6),Qt::ShiftModifier);
    send(t,QEvent::MouseMove,center(t,25),Qt::ShiftModifier);
    send(t,QEvent::MouseButtonRelease,center(t,25),Qt::ShiftModifier);
    CHECK(start==6 && end==25 && playhead==22);
    send(t,QEvent::MouseButtonDblClick,center(t,6));
    CHECK(start==0 && end==35 && pins.size()==6 && !edits);

    t.setTrackLabelWidth(218);
    t.setPlaybackRange(8,24);
    const auto empty=t.grab().toImage();
    t.setOnionFrames({8,7,6},{24,25},before,after,true,false);
    const auto marks=t.grab().toImage();
    const auto ratio=marks.devicePixelRatio();
    CHECK(sample(marks,center(t,7,23))==before);
    CHECK(sample(marks,center(t,24,23))==after);
    CHECK(sample(marks,center(t,8,20))==Qt::white);
    // A pinned frame now gets a number above its tick. Only this caption
    // may cover the original ruler numbers.
    const int left=qRound((center(t,8).x()-48)*ratio);
    const int right=qRound((center(t,8).x()+6)*ratio);
    const int height=int(20*ratio);
    CHECK(marks.copy(left,0,right-left,height)!=empty.copy(left,0,right-left,height));
    CHECK(marks.copy(0,0,left,height)==empty.copy(0,0,left,height));
    CHECK(marks.copy(right,0,marks.width()-right,height)==empty.copy(right,0,marks.width()-right,height));
    const auto lower=marks.rect().adjusted(0,int(25*ratio),0,0);
    CHECK(marks.copy(lower)==empty.copy(lower));
    t.setOnionFrames({8,7,6},{24,25},before,after,false,true);
    const auto reversed=t.grab().toImage();
    CHECK(sample(reversed,center(t,8,23))==before);
    CHECK(sample(reversed,center(t,24,20))==Qt::white);
    t.setOnionFrames({-1,22},{36},before,after,false,false);
    CHECK(t.grab().toImage()==empty);
    t.setOnionFrames({},{},before,after,false,false);
    CHECK(t.grab().toImage()==empty);
}

void scrolled() {
    auto doc=Document::create(false,{120,90},24,"Long",MaxFrames);
    for (int i=1;i<15;++i) doc.layers.append({doc.nextId++,"Ink",true,false,{}});
    QScrollArea area;
    auto *t=new Timeline(doc);
    area.resize(560,160);
    area.setWidgetResizable(true);
    area.setWidget(t);
    t->sync(14,MaxFrames-1);
    area.show();
    QApplication::processEvents();
    t->setZoom(250);
    t->revealSelectedRow();
    t->revealPlayhead();
    const int target=MaxFrames-5;
    int pinned=-1;
    t->pinOnion=[&](int frame){pinned=frame;};
    t->setOnionFrames({target,0},{},before,after,false,false);
    QApplication::processEvents();
    CHECK(t->x()<0 && t->y()<0);
    const auto mark=center(*t,target,23,MaxFrames);
    const auto image=area.viewport()->grab().toImage();
    CHECK(sample(image,mark+t->pos())==before);
    click(*t,mark);
    CHECK(pinned==target);
}
}

int main(int argc,char **argv) {
    QApplication app(argc,argv);
    try {
        interactions(false);
        interactions(true);
        scrolled();
        std::cout<<"Onion references, pinning, loop controls and scrolling passed\n";
        return 0;
    } catch (const std::exception &e) {
        std::cerr<<e.what()<<"\n";
        return 1;
    }
}
