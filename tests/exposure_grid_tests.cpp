#include "exposure_grid.h"
#include "ui_theme.h"
#include <QApplication>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QScrollBar>
#include <iostream>
#include <stdexcept>

using namespace cel;
namespace {
#define CHECK(test) do {if (!(test)) throw std::runtime_error("Line "+std::to_string(__LINE__)+" " #test);} while(false)
void send(ExposureGrid &g,QEvent::Type type,QPointF at,Qt::KeyboardModifiers mods=Qt::NoModifier) {
    QMouseEvent e(type,at,at,at,type==QEvent::MouseMove ? Qt::NoButton : Qt::LeftButton,
                  type==QEvent::MouseButtonRelease ? Qt::NoButton : Qt::LeftButton,mods);
    QApplication::sendEvent(g.viewport(),&e);
}

void gestures() {
    auto doc=Document::create(false,{120,90},24,"Sheet",36);
    doc.layers[0].drawings={doc.blankDrawing(0,3),doc.blankDrawing(5,9)};
    doc.layers.append({doc.nextId++,"Locked",true,true,{doc.blankDrawing(0,36)}});
    doc.spacing.paths.append({0,10,{{5,5},{60,40}},{{0,0,SpacingKind::Key},
                              {5,.5,SpacingKind::Breakdown},{10,1}}});
    ExposureGrid g(doc);
    int row=0,frame=0,anchor=-1,selected=0,pinned=-1,added=-1,preview=-1,committed=-1,cancels=0;
    g.choose=[&](int r,int f,bool extend) {
        ++selected;
        anchor=extend?(anchor<0?frame:anchor):-1;
        row=r;frame=f;
        g.sync(row,frame,anchor,0,true);
    };
    g.pin=[&](int f) {pinned=f;};
    g.split=[&](int r,int f) {CHECK(r==0);added=f;};
    g.resizeHold=[&](int r,int f,int duration,bool final) {
        CHECK(r==0 && f==0);
        (final?committed:preview)=duration;
    };
    g.canceled=[&]{++cancels;};
    g.resize(285,350);
    g.sync(0,0,-1,0,true);
    g.setOnions(1,4,Qt::red,Qt::blue);
    g.show();
    QApplication::processEvents();
    auto cell=[&](int r,int f){return g.cellRect(r,f).center();};
    const auto img=g.viewport()->grab().toImage();
    auto pixel=[&](int x,int f){return img.pixelColor((QPointF(x,cell(0,f).y())*img.devicePixelRatio()).toPoint());};
    const int marks=g.cellRect(0,0).left()-9;
    CHECK(pixel(1,1)==Qt::red && pixel(1,4)==Qt::blue);
    CHECK(pixel(marks,0)==QColor(ui::text) && pixel(marks,5)==QColor(ui::accent));
    CHECK(pixel(7,0)==QColor(ui::playhead));
    CHECK(pixel(g.cellRect(0,0).left()+5,0)==QColor(ui::selected));
    CHECK(pixel(marks,10)==doc.spacing.color);
    send(g,QEvent::MouseButtonPress,cell(0,1));
    send(g,QEvent::MouseMove,cell(1,4));
    send(g,QEvent::MouseButtonRelease,cell(1,4));
    CHECK(row==0 && frame==4 && selected==2);
    send(g,QEvent::MouseButtonPress,cell(0,7),Qt::ShiftModifier);
    send(g,QEvent::MouseButtonRelease,cell(0,7),Qt::ShiftModifier);
    CHECK(frame==7 && anchor==4);
    send(g,QEvent::MouseButtonPress,QPoint(9,cell(0,3).y()),Qt::AltModifier);
    CHECK(pinned==3 && frame==7);
    g.pickingPin=true;
    send(g,QEvent::MouseButtonPress,cell(1,5));
    send(g,QEvent::MouseButtonRelease,cell(1,5));
    CHECK(pinned==5 && frame==7);
    g.pickingPin=false;
    send(g,QEvent::MouseButtonPress,QPoint(cell(1,0).x(),10));
    CHECK(row==1 && frame==7);
    send(g,QEvent::MouseButtonDblClick,cell(1,5));
    CHECK(added==-1);
    send(g,QEvent::MouseButtonDblClick,cell(0,4));
    CHECK(added==4);

    const auto last=g.cellRect(0,2);
    const QPoint grip(last.center().x(),last.bottom()-2),end=grip+QPoint(0,2*last.height());
    g.selectingRange=true;
    send(g,QEvent::MouseButtonPress,grip);
    send(g,QEvent::MouseMove,end);
    send(g,QEvent::MouseButtonRelease,end);
    CHECK(frame==4 && preview==-1 && committed==-1);
    g.selectingRange=false;
    selected=0;
    send(g,QEvent::MouseButtonPress,grip);
    send(g,QEvent::MouseMove,end);
    CHECK(selected==1 && row==0 && frame==0 && preview==5 && committed==-1);
    const auto valid=g.viewport()->grab().toImage();
    g.setResizeValid(false);
    CHECK(valid!=g.viewport()->grab().toImage());
    g.setResizeValid(true);
    send(g,QEvent::MouseButtonRelease,end);
    CHECK(committed==5 && cancels==0 && !g.cancel());
    committed=-1;
    send(g,QEvent::MouseButtonPress,grip);
    send(g,QEvent::MouseMove,end);
    QKeyEvent esc(QEvent::KeyPress,Qt::Key_Escape,Qt::NoModifier);
    QApplication::sendEvent(&g,&esc);
    send(g,QEvent::MouseButtonRelease,end);
    CHECK(cancels==1 && committed==-1);
    send(g,QEvent::MouseButtonPress,grip);
    send(g,QEvent::MouseMove,end);
    g.hide();
    CHECK(cancels==2 && committed==-1);

    doc.layers[0].drawings={doc.blankDrawing(0,36)};
    g.sync(0,35,-1,0,true);
    g.show();
    QApplication::processEvents();
    g.reveal();
    const auto tail=g.cellRect(0,35);
    const QPoint tip(tail.center().x(),tail.bottom()-2);
    send(g,QEvent::MouseButtonPress,tip);
    send(g,QEvent::MouseButtonRelease,tip+QPoint(0,3*tail.height()));
    CHECK(committed==39);

    Layer group{doc.nextId++,"Loop",true,false,{}};
    group.stack.group=true;
    group.playback=GroupPlayback{0,3,18,Playback::Loop};
    doc.layers[0].stack.depth=1;
    doc.layers.prepend(group);
    g.sync(1,0,-1,0,true);
    CHECK(g.cellRect(0,0).isEmpty() && !g.cellRect(1,0).isEmpty());
    added=-1;
    send(g,QEvent::MouseButtonDblClick,cell(1,4));
    CHECK(added==-1);
    doc.layers[0].stack.collapsed=true;
    g.sync(2,0,-1,0,true);
    CHECK(g.cellRect(1,0).isEmpty() && !g.cellRect(2,0).isEmpty());
}

void longScene() {
    auto doc=Document::create(false,{120,90},24,"Long",100000);
    for (int n=1;n<15;++n) doc.layers.append({doc.nextId++,"Layer",true,false,{doc.blankDrawing(0,100000)}});
    ExposureGrid g(doc);
    g.resize(285,308);
    g.sync(14,99999,-1,-1,true);
    g.show();
    QApplication::processEvents();
    CHECK(g.viewport()->rect().contains(g.cellRect(14,99999)));
    CHECK(g.cellRect(14,100000).isEmpty() && g.cellRect(15,1).isEmpty());
    CHECK(!g.viewport()->grab().isNull());
    auto *h=g.horizontalScrollBar(),*v=g.verticalScrollBar();
    h->setValue(0);v->setValue(0);
    g.sync(14,99999,99993,-1,true);
    CHECK(!h->value() && !v->value());
    g.sync(13,99998,-1,-1,false);
    CHECK(!h->value() && !v->value());
    g.reveal();
    CHECK(g.viewport()->rect().contains(g.cellRect(13,99998)));
    g.sync(0,0,-1,-1,true);
    CHECK(!h->value() && !v->value());
}
} // namespace

int main(int argc,char **argv) {
    QApplication app(argc,argv);
    try {
        gestures();
        longScene();
        std::cout<<"Exposure grid checks passed\n";
    } catch (const std::exception &error) {
        std::cerr<<error.what()<<'\n';
        return 1;
    }
    return 0;
}
