#include "key_edit.h"
#include "motion_handles.h"
#include "motion_panel.h"
#include <QtWidgets>
#include <algorithm>
#include <cmath>
#include <iostream>
#include <stdexcept>

using namespace cel;
namespace {
#define CHECK(expr) do { if (!(expr)) throw std::runtime_error("Line " + std::to_string(__LINE__) + " " #expr); } while (false)
QPointF point(const Motion &m, int f) {
    return {m.value(PositionX,f),m.value(PositionY,f)};
}

Motion arch() {
    Motion m;
    CHECK(!m.canPath(0));
    m.tracks[PositionX].keys={{0,{0}},{12,{120}}};
    CHECK(m.canPath(6) && !m.hasPath(6));
    CHECK(m.setPath(6,true));
    CHECK(m.setPathHandle(6,false,{40,-40}));
    CHECK(m.setPathHandle(6,true,{-40,-40}));
    return m;
}

void evaluation() {
    const auto m=arch();
    CHECK(m.valid() && m.linkedPosition(0) && m.linkedPosition(12));
    CHECK(m.hasPath(0) && m.hasPath(12) && m.hasPath(35));
    CHECK(point(m,0)==QPointF(0,0) && point(m,12)==QPointF(120,0));
    CHECK(point(m,3)==QPointF(30,-22.5) && point(m,6)==QPointF(60,-30));
    auto split=m;
    CHECK(split.setKey(PositionX,6) && split.linkedPosition(6));
    CHECK(split.pathAt(6).first==6 && split.pathAt(6).last==12);
    for (int i=0;i<=12;++i) CHECK(QLineF(point(m,i),point(split,i)).length()<1.e-8);
    CHECK(split.setPath(0,false) && !split.hasPath(0) && split.hasPath(6));
    CHECK(split.setPath(6,false) && !split.linkedPosition(6));
    CHECK(split.deleteKey(PositionY,6) && split.tracks[PositionX].keys.contains(6));

    auto mismatched=m;
    CHECK(mismatched.setPath(5,false));
    mismatched.tracks[PositionY].keys[8]={45,Ease::Sine};
    CHECK(mismatched.setPath(3,true) && mismatched.linkedPosition(8));
    CHECK(point(mismatched,8)==QPointF(80,45));
    CHECK(mismatched.pathAt(3).last==8 && !mismatched.hasPath(9));
    CHECK(!mismatched.setPathHandle(1,true,{HandleLimit+1,0}));
    mismatched.tracks[Rotation].keys[2].incoming=1;
    CHECK(!mismatched.valid());

    Motion staggered;
    staggered.tracks[PositionX].keys={{0,{0,Ease::EaseIn}},{24,{240}}};
    staggered.tracks[PositionY].keys={{4,{20}},{17,{160}}};
    const auto a=point(staggered,4), b=point(staggered,17);
    CHECK(staggered.setPath(11,true));
    CHECK(point(staggered,4)==a && point(staggered,17)==b);

    Motion wide;
    wide.tracks[PositionX].keys={{12345,{0}},{MaxFrames-1,{240}}};
    wide.tracks[PositionY].keys={{24680,{20}},{75000,{160}}};
    CHECK(!wide.pathAt(MaxFrames).valid());
    CHECK(wide.pathAt(0).first==12345 && wide.pathAt(0).last==24680);
    CHECK(wide.pathAt(24680).first==24680 && wide.pathAt(24680).last==75000);
    CHECK(wide.setPath(50000,true));
    CHECK(wide.setPathHandle(50000,false,{75,-80}));
    CHECK(wide.pathAt(50000).outgoing==QPointF(75,-80));
    CHECK(wide.pathAt(MaxFrames-1).first==75000 && wide.pathAt(MaxFrames-1).last==MaxFrames-1);

    auto stepped=m;
    for (int c : {PositionX,PositionY}) stepped.tracks[c].keys[0].step=3;
    CHECK(point(stepped,5)==point(m,3));
    for (int c : {PositionX,PositionY}) stepped.tracks[c].keys[0].ease=Ease::Hold;
    CHECK(point(stepped,11)==point(m,0) && point(stepped,12)==point(m,12));
}

void timing() {
    auto doc=Document::create(false,{480,320});
    auto &m=doc.layers[0].motion;
    m=arch();
    m.setPathHandle(5,false,{20,-10});
    const KeySet pair={{0,PositionX,0},{0,PositionX,12}};
    const auto moved=editKeys(doc,pair,{KeyEdit::Move,5});
    CHECK(moved.next && moved.selected.size()==4);
    CHECK(point(moved.next->layers[0].motion,11)==point(m,6));
    const auto flipped=editKeys(doc,pair,{KeyEdit::Reverse});
    CHECK(flipped.next);
    for (int i=0;i<=12;++i)
        CHECK(QLineF(point(m,i),point(flipped.next->layers[0].motion,12-i)).length()<1.e-8);
    const auto stretch=editKeys(doc,pair,{KeyEdit::Stretch,25});
    CHECK(stretch.next && point(stretch.next->layers[0].motion,12)==point(m,6));
    const auto clipboard=KeyClip::capture(doc,pair);
    CHECK(clipboard.items.size()==4);
    // A selection's hash order must never affect its pasted control points.
    std::array<int,4> order{0,1,2,3};
    do {
        KeyClip permuted;
        for (int i : order) permuted.items.append(clipboard.items[i]);
        const auto pasted=editKeys(doc,{},{KeyEdit::Paste,20,0},permuted);
        CHECK(pasted.next);
        for (int f=0; f<=12; ++f)
            CHECK(point(pasted.next->layers[0].motion,20+f)==point(m,f));
    } while (std::next_permutation(order.begin(),order.end()));
    const auto knot=editKeys(doc,{},{KeyEdit::Paste,6,0},KeyClip{{{0,PositionX,0,{77}}}});
    CHECK(knot.next && knot.selected.size()==2 && knot.next->layers[0].motion.linkedPosition(6));
    const auto cut=editKeys(doc,{{0,PositionY,12}},{KeyEdit::Delete,6});
    CHECK(cut.next && !cut.next->layers[0].motion.linkedPosition(0));
}

void controls() {
    auto doc=Document::create(false,{480,320});
    Layer camera{doc.nextId++,"Camera",true,false,{}};
    camera.camera=true;
    camera.motion=arch();
    doc.layers.prepend(camera);
    Session session{Project{doc,{},0},{0,6,0},{},{},{},{}};
    CHECK(doc.valid());
    MotionPanel panel(session);
    panel.resize(285,670);
    panel.show();
    QApplication::processEvents();
    CHECK(panel.width()==285 && panel.height()<=700);
    const auto fields=panel.findChildren<QDoubleSpinBox*>();
    CHECK(!fields[Opacity]->isVisible() && fields[ScaleX]->minimum()==1);
    panel.keyPose();
    CHECK(!session.row().motion.tracks[Opacity].keys.size());
    CHECK(session.history(true));
    panel.sync();
    QPushButton *bend=nullptr;
    for (auto *b : panel.findChildren<QPushButton*>())
        if (b->text().startsWith("Bézier")) bend=b;
    CHECK(bend && bend->isChecked() && bend->isEnabled());
    bend->click();
    CHECK(!session.row().motion.hasPath(6));
    CHECK(session.history(true));
    panel.sync();
    for (auto *box : panel.findChildren<QComboBox*>())
        if (box->accessibleName()=="Outgoing easing") box->activated(int(Ease::Sine));
    CHECK(session.row().motion.tracks[PositionY].keys.value(0).ease==Ease::Sine);
    CHECK(session.history(true));
    panel.sync();

    MotionHandles handles;
    const QPointF freePoint(125,65);
    CHECK(handles.cursor(session,{},freePoint)==Qt::SizeAllCursor);
    for (int axis:{1,2}) {
        CHECK(handles.begin(session,{},freePoint));
        handles.move(session,freePoint+QPointF(12,24),true,true,true,axis);
        const auto *preview=handles.preview(session);
        CHECK(preview);
        auto delta=point(preview->layers[0].motion,6)-point(session.row().motion,6);
        CHECK(delta==(axis==1?QPointF(12,0):QPointF(0,24)));
        handles.cancel();
        CHECK(session.row().motion==camera.motion);
    }
    // The start control is relative to the first pivot, not the current one.
    const auto original=session.project.doc;
    const QPointF start(280,120), end(320,120);
    CHECK(handles.begin(session,{},start));
    handles.move(session,start-QPointF(0,20),false,true,true);
    CHECK(session.row().motion==camera.motion);
    CHECK(handles.preview(session) && handles.preview(session)->cameraFrame(6)!=original.cameraFrame(6));
    QString error;
    CHECK(handles.commit(session,error));
    CHECK(session.row().motion.pathAt(6).outgoing==QPointF(40,-60));
    CHECK(session.history(true));
    CHECK(handles.begin(session,{},end));
    handles.move(session,end+QPointF(0,40),false,true,true);
    CHECK(handles.commit(session,error));
    CHECK(session.row().motion.pathAt(6).incoming==QPointF(-40,0));
    CHECK(session.history(true));
    session.project.doc.layers[0].locked=true;
    CHECK(!handles.begin(session,{},start));
    session.project.doc.layers[0].locked=false;
    session.select({1,6,0});
    panel.sync();
    CHECK(fields[Opacity]->isVisible() && fields[ScaleX]->minimum()<0);
}
}
int main(int argc,char **argv) {
    QApplication app(argc,argv);
    app.setStyle(QStyleFactory::create("Fusion"));
    try { evaluation(); timing(); controls(); }
    catch (const std::exception &error) { std::cerr<<error.what()<<'\n'; return 1; }
    return 0;
}
