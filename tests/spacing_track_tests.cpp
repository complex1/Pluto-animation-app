#include "timeline.h"
#include "ui_theme.h"
#include <QApplication>
#include <QMouseEvent>
#include <QScrollArea>
#include <QScrollBar>
#include <iostream>
#include <stdexcept>

using namespace cel;
namespace {
#define CHECK(test) do {if (!(test)) throw std::runtime_error("Line "+std::to_string(__LINE__)+" " #test);} while(false)
void send(Timeline &timeline,QEvent::Type type,QPointF at,Qt::KeyboardModifiers mods=Qt::NoModifier) {
    QMouseEvent e(type,at,at,at,type==QEvent::MouseMove ? Qt::NoButton : Qt::LeftButton,
                  type==QEvent::MouseButtonRelease ? Qt::NoButton : Qt::LeftButton,mods);
    QApplication::sendEvent(&timeline,&e);
}

void drag(Timeline &timeline,QPointF a,QPointF b,Qt::KeyboardModifiers mods=Qt::NoModifier) {
    send(timeline,QEvent::MouseButtonPress,a,mods);
    send(timeline,QEvent::MouseMove,b,mods);
    send(timeline,QEvent::MouseButtonRelease,b,mods);
}

struct Fixture {
    Session session{Project{Document::create(false,{120,90},24,"Spacing",36),{},0,false},{1,0,0},{},{},{},{}};
    Document &doc=session.project.doc;
    Timeline timeline{doc};
    int path=-1,point=-1,audio=0,poses=0,opened=0;

    Fixture() {
        doc.layers.append({doc.nextId++,"Ink",true,false,{doc.blankDrawing(0,doc.length)}});
        doc.spacing.paths.append({2,21,{{8,8},{102,54}},{{2,0,SpacingKind::Key},
            {6,.25,SpacingKind::Breakdown,{0,2}},{11,.75},{17,1,SpacingKind::Key}}});
        doc.spacing.paths.append({3,13,{{102,7},{10,80}},{{3,0},{5,.5},{13,1}}});
        CHECK(doc.valid());
        timeline.resize(156+20*36+12,190);
        timeline.openSpacing=[&](int i,int j){path=i;point=j;++opened;};
        timeline.editAudio=[&]{++audio;};
        timeline.showPoses=[&]{++poses;};
        timeline.select=[&](int row,int frame){
            session.select({row,frame});
            timeline.sync(row,frame);
        };
        timeline.commit=[&](Document next,int row,int frame) {
            CHECK(session.commit(std::move(next),{row,frame}));
            timeline.sync(row,frame);
        };
        timeline.sync(1,0);
    }
    void click(double x,double y=40) { drag(timeline,{x,y},{x,y}); }
    void history(bool undo) {
        CHECK(session.history(undo));
        timeline.sync(session.target.row,session.target.frame);
    }
};
QPointF cell(int frame) {return {166.+20*frame,40};}

void navigation() {
    for (bool motion:{false,true}) {
        Fixture h;
        auto &t=h.timeline;
        t.setMotionMode(motion);
        h.doc.audio.append({"Line",QByteArray(4800,0),0,0,2400});
        h.doc.markers.append({"Pose",0,5});
        t.sync(1,0);
        h.click(60);
        CHECK(h.opened==1 && h.path==0 && h.point==-1 && !h.audio && !h.poses);
        drag(t,cell(6),cell(12));
        CHECK(h.session.target.row==1 && h.session.target.frame==12 && !h.session.dirty());
        t.setSpacingFocus(1,false);
        send(t,QEvent::MouseButtonDblClick,cell(7));
        CHECK(h.opened==2 && h.path==1 && h.point==1 && h.session.target.frame==7);
        h.click(60,70);
        CHECK(t.soundSelected() && !h.audio);
        h.click(t.trackLabelWidth()-17,70); // Ellipsis opens sound settings.
        h.click(60,100);
        CHECK(h.audio==1 && h.poses==1 && !t.soundSelected() && !h.session.dirty());
        h.doc.spacing={};
        t.sync(1,7);
        h.click(60,40);
        CHECK(t.soundSelected() && h.audio==1);
        send(t,QEvent::MouseButtonDblClick,{60,40});
        h.click(60,76);
        CHECK(h.audio==2 && h.poses==2 && h.opened==2);
    }
}

void edits() {
    Fixture h;
    auto &t=h.timeline;
    auto &guide=h.doc.spacing;
    const auto original=guide;
    t.setSpacingFocus(-1,true);
    drag(t,cell(6),cell(8));
    CHECK(guide==original && h.session.before.isEmpty());
    t.setSpacingFocus(0,true);
    h.click(140);
    CHECK(guide.locked && guide.visible && !h.session.row().locked);
    h.click(16);
    CHECK(!guide.visible && guide.locked && h.session.row().visible);
    h.click(16);
    drag(t,cell(6),cell(9));
    CHECK(h.session.before.size()==3 && h.session.target.frame==9);
    h.click(140);
    CHECK(guide==original);
    drag(t,cell(6),cell(8),Qt::ShiftModifier);
    CHECK(h.session.target.frame==8 && h.session.before.size()==4);
    send(t,QEvent::MouseButtonPress,cell(6));
    const auto before=t.grab().toImage();
    send(t,QEvent::MouseMove,cell(9));
    CHECK(guide==original && before!=t.grab().toImage());
    CHECK(t.cancelInteraction());
    send(t,QEvent::MouseButtonRelease,cell(9));
    CHECK(h.session.before.size()==4 && guide==original);
    drag(t,cell(6),cell(9));
    auto changed=original;
    changed.paths[0].points[1].frame=9;
    CHECK(guide==changed && h.session.before.size()==5 && h.session.target.frame==9 && h.session.target.row==1);
    h.history(true);
    CHECK(guide==original && h.session.target.frame==6);
    h.history(false);
    CHECK(guide==changed && h.session.target.frame==9);
    // Never cross an adjacent pose or the end of the plan.
    drag(t,cell(9),cell(19));
    CHECK(guide.paths[0].points.at(1).frame==10);
    drag(t,cell(10),cell(0));
    CHECK(guide.paths[0].points.at(1).frame==3);
    drag(t,cell(17),cell(28));
    CHECK(guide.paths[0].points.last().frame==21);
    const auto count=h.session.before.size();
    drag(t,cell(2),cell(0));
    CHECK(h.session.before.size()==count);
    send(t,QEvent::MouseButtonPress,cell(11));
    send(t,QEvent::MouseMove,cell(14));
    t.setSpacingFocus(1,true);
    send(t,QEvent::MouseButtonRelease,cell(14));
    CHECK(h.session.before.size()==count && guide.paths[1]==original.paths[1]);
    drag(t,cell(5),cell(7));
    CHECK(guide.paths[1].points.at(1).frame==7 && guide.paths[0].points.at(2).frame==11);
    send(t,QEvent::MouseButtonPress,cell(7));
    send(t,QEvent::MouseMove,cell(9));
    guide.paths.removeLast();
    t.sync(1,7);
    send(t,QEvent::MouseButtonRelease,cell(9));
    CHECK(h.session.before.size()==count+1 && h.doc.valid());
    guide.paths[0].points.clear();
    t.sync(1,7);
    CHECK(!t.grab().isNull());
    drag(t,cell(7),cell(10));
    CHECK(h.session.target.frame==10 && guide.paths.first().points.isEmpty());
    drag(t,{154,40},{210,40});
    CHECK(t.trackLabelWidth()==210 && h.session.before.size()==count+1);
}

void sharedFrames() {
    Fixture h;
    auto &t=h.timeline;
    h.doc.spacing.paths[0].points.insert(2,SpacingPoint{6,.45});
    CHECK(h.doc.valid());
    t.setSpacingFocus(0,true);
    drag(t,cell(6),cell(9));
    auto together=[&](int frame) {
        const auto &points=h.doc.spacing.paths.first().points;
        CHECK(points.at(1).frame==frame && points.at(2).frame==frame && h.doc.valid());
    };
    together(9);
    h.history(true);
    together(6);
}

void pinned() {
    auto doc=Document::create(false,{120,90},24,"Long scene",MaxFrames);
    for (int i=1;i<15;++i) doc.layers.append({doc.nextId++,"Layer",true,false,{}});
    const int end=MaxFrames-1;
    doc.spacing.paths.append({0,end,{{0,0},{100,100}},{{0,0},{end-5,.9,SpacingKind::Breakdown},{end,1}}});
    QScrollArea area;
    auto *t=new Timeline(doc);
    area.resize(580,195);
    area.setWidgetResizable(true);
    area.setWidget(t);
    t->select=[&](int row,int frame){t->sync(row,frame);};
    t->commit=[&](Document next,int row,int frame){
        doc=std::move(next);
        t->sync(row,frame);
    };
    t->setSpacingFocus(0,true);
    t->sync(14,end);
    area.show();
    QApplication::processEvents();
    t->setZoom(200);
    t->revealSelectedRow();
    t->revealPlayhead();
    QApplication::processEvents();
    CHECK(t->x()<0 && t->y()<0);
    const auto center=[&](int frame){
        return QPointF(156+(frame+.5)*(t->width()-168)/MaxFrames,40-t->y());
    };
    auto image=area.viewport()->grab().toImage();
    const auto pixel=(center(end-5)+t->pos())*image.devicePixelRatio();
    CHECK(image.pixelColor(pixel.toPoint())==QColor(ui::accent));
    drag(*t,center(end-5),center(end-3));
    CHECK(doc.spacing.paths[0].points[1].frame==end-3);
    const auto eye=QPointF(16,40)-t->pos();
    drag(*t,eye,eye);
    CHECK(!doc.spacing.visible && doc.layers.last().visible);
}
} // namespace

int main(int argc,char **argv) {
    QApplication app(argc,argv);
    try {
        navigation();
        edits();
        sharedFrames();
        pinned();
        std::cout<<"Timing guide navigation, retiming, history and scrolling passed\n";
        return 0;
    } catch (const std::exception &e) {
        std::cerr<<e.what()<<"\n";
        return 1;
    }
}
