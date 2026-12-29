#include "timeline.h"
#include "ui_theme.h"
#include <QApplication>
#include <QMenu>
#include <QMouseEvent>
#include <QScrollArea>
#include <QScrollBar>
#include <QWheelEvent>
#include <iostream>
#include <stdexcept>

using namespace cel;

namespace {
void check(bool ok, const char *why) {
    if (!ok) throw std::runtime_error(why);
}

Document scene() {
    auto doc = Document::create(false,{24,16});
    doc.layers.clear();
    for (int i=0; i<4; ++i)
        doc.layers.append({doc.nextId++,QString("Row %1").arg(i+1),true,false,{}});
    doc.layers[0].stack.group = true;
    doc.layers[1].stack.depth = 1;
    doc.layers[1].drawings.append(doc.blankDrawing(1,10));
    auto &group = doc.layers[0].motion;
    group.tracks[Rotation].keys = {{2,{20,Ease::Sine,2}},{5,{60}},{8,{90,Ease::Hold}}};
    group.tracks[Opacity].keys = {{2,{10}},{10,{90}}};
    doc.layers[1].motion.tracks[ScaleX].keys = {{5,{50}}};
    doc.layers[2].motion.tracks[PositionX].keys = {{4,{-50}}};
    check(doc.valid(),"Invalid fixture");
    return doc;
}

void timing() {
    auto doc = scene();
    const KeySet rotation{{0,Rotation,2},{0,Rotation,5},{0,Rotation,8}};
    const auto keys = rotation | KeySet{{1,ScaleX,5}};
    auto moved = editKeys(doc,keys,{KeyEdit::Move,3});
    check(moved.next && moved.selected.size()==4 && moved.selected.contains({1,ScaleX,8}) &&
          moved.next->layers[0].motion.tracks[Rotation].keys[5]==Key{20,Ease::Sine,2} &&
          moved.next->layers[1].at(1) && moved.next->layers[1].at(1)->end==10 &&
          moved.next->layers[0].motion.tracks[Opacity].keys.contains(2),
          "Move did not keep values, channels and exposure timing");
    auto flip = editKeys(doc,keys,{KeyEdit::Reverse});
    check(flip.next && flip.next->layers[0].motion.tracks[Rotation].keys[8]==Key{20,Ease::Sine,2} &&
          flip.next->layers[0].motion.tracks[Rotation].keys[2]==Key{90,Ease::Hold},
          "Reverse lost key data");
    auto stretch = editKeys(doc,keys,{KeyEdit::Stretch,13});
    check(stretch.next && stretch.selected.contains({0,Rotation,14}) &&
          stretch.selected.contains({1,ScaleX,8}) && stretch.selected.contains({0,Rotation,2}),
          "Stretch changed the first key or lost relative timing");
    const KeySet conflict{{0,Rotation,2},{1,ScaleX,5}};
    check(!editKeys(doc,conflict,{KeyEdit::Move,3}).next &&
          !editKeys(doc,keys,{KeyEdit::Stretch,2}).next &&
          !editKeys(doc,keys,{KeyEdit::Move,-3}).next &&
          !editKeys(doc,keys,{KeyEdit::Move,Frames-8}).next &&
          doc.layers[1].motion.tracks[ScaleX].keys.contains(5),
          "Overlap or out of bounds edit was not atomic");
    auto deleted = editKeys(doc,{{0,Opacity,2},{0,Opacity,10}},{KeyEdit::Delete,6});
    check(deleted.next && deleted.next->layers[0].motion.tracks[Opacity].keys.isEmpty() &&
          deleted.next->layers[0].motion.value(Opacity,1)==50,
          "Removing all keys should preserve the sampled value");
    doc.layers[0].locked = true;
    check(!editKeys(doc,{{1,ScaleX,5}},{KeyEdit::Move,1}).next,"Parent lock did not protect keys");
}

void clipboard() {
    auto doc = scene();
    doc.layers[0].stack.collapsed = true;
    check(!editKeys(doc,{{1,ScaleX,5}},{KeyEdit::Delete}).next,"Edited hidden child");
    const auto clip = KeyClip::capture(doc,{{0,Rotation,2},{2,PositionX,4}});
    doc.layers[2].motion.tracks[Rotation].keys[12] = {45};
    doc.layers[3].locked = true;
    check(!editKeys(doc,{},{KeyEdit::Paste,12,2},clip).next &&
          doc.layers[2].motion.tracks[Rotation].keys.value(12).value==45,"Partial paste into locked row");
    doc.layers[3].locked = false;
    auto paste = editKeys(doc,{},{KeyEdit::Paste,12,2},clip);
    check(paste.next && paste.next->layers[2].motion.tracks[Rotation].keys[12]==Key{20,Ease::Sine,2} &&
          paste.next->layers[3].motion.tracks[PositionX].keys[14].value==-50,
          "Paste lost properties or counted collapsed descendants");
    check(!editKeys(doc,{},{KeyEdit::Paste,12,3},clip).next &&
          !editKeys(doc,{},{KeyEdit::Paste,Frames-2,2},clip).next,"Paste truncated a block");
}

void effectTiming() {
    auto doc=scene();
    auto blur=makeEffect(Fx::Blur),shade=makeEffect(Fx::Shadow);
    blur.params[0].keys={{2,{1,Ease::EaseIn}},{8,{19}}};
    shade.colorKeys={{2,{QColor(200,10,20,64),Ease::Sine}},{8,{QColor(0,128,255,190)}}};
    auto &row=doc.layers[1];
    row.effects={blur,shade,blur};
    check(doc.valid(),"Invalid effect fixture");
    const KeySet group{{1,0,2,0},{1,-1,2,1},{1,0,8,2}};
    auto moved=editKeys(doc,group,{KeyEdit::Move,2});
    check(moved.next && moved.selected.size()==3 &&
          moved.next->layers[1].effects[0].params[0].keys.value(4)==Key{1,Ease::EaseIn} &&
          moved.next->layers[1].effects[1].colorKeys.value(4)==shade.colorKeys.value(2) &&
          moved.next->layers[1].effects[2].params[0].keys.contains(2) &&
          moved.next->layers[1].effects[2].params[0].keys.contains(10) &&
          moved.next->layers[1].motion==row.motion,"Move confused duplicate effects, color or motion");
    check(!editKeys(doc,group,{KeyEdit::Move,6}).next &&
          !editKeys(doc,{{1,0,2,3}},{KeyEdit::Delete}).next &&
          !editKeys(doc,{{1,-1,2,0}},{KeyEdit::Delete}).next,"Collision or stale FX reference allowed");
    auto clip=KeyClip::capture(doc,group);
    check(!editKeys(doc,{},{KeyEdit::Paste,11,2},clip).next,"FX paste into a missing stack");
    doc.layers[2].effects={blur,makeEffect(Fx::Stroke),blur};
    check(!editKeys(doc,{},{KeyEdit::Paste,11,2},clip).next,"Incompatible FX paste");
    doc.layers[2].effects=row.effects;
    auto pasted=editKeys(doc,{},{KeyEdit::Paste,11,2},clip);
    check(pasted.next && pasted.next->layers[2].effects[1].colorKeys.value(11)==shade.colorKeys.value(2) &&
          pasted.next->layers[2].effects[2].params[0].keys.value(17).value==19,"FX clip lost timing, alpha or easing");
    const KeySet all{{1,0,2,0},{1,0,8,0},{1,-1,2,1},{1,-1,8,1}};
    auto removed=editKeys(doc,all,{KeyEdit::Delete,5});
    check(removed.next && removed.next->layers[1].effects[0].params[0].keys.isEmpty() &&
          removed.next->layers[1].effects[0].params[0].base==blur.value(0,5) &&
          removed.next->layers[1].effects[1].colorKeys.isEmpty() &&
          removed.next->layers[1].effects[1].color==shade.colorAt(5),"Removing FX keys lost sampled value");
    auto reversed=editKeys(doc,all,{KeyEdit::Reverse});
    check(reversed.next && reversed.next->layers[1].effects[0].params[0].keys.value(8)==Key{1,Ease::EaseIn} &&
          reversed.next->layers[1].effects[1].colorKeys.value(8)==shade.colorKeys.value(2),"FX reversal");
    doc.layers[0].locked=true;
    check(!editKeys(doc,all,{KeyEdit::Delete}).next,"FX edit through locked parent");
    doc.layers[0].locked=false;
    doc.layers[0].playback=GroupPlayback{1,9,0,Playback::Loop};
    check(doc.valid() && !editKeys(doc,group,{KeyEdit::Move,1}).next &&
          !editKeys(doc,{},{KeyEdit::Paste,10,1},clip).next,"FX edit into a group repeat");
}

void effectWidget() {
    Session s;
    auto &doc=s.project.doc;
    doc=scene();
    doc.layers[0].effects={makeEffect(Fx::Blur),makeEffect(Fx::Blur),makeEffect(Fx::Shadow)};
    doc.layers[2].effects={makeEffect(Fx::Blur)};
    const auto original=doc.layers[0].motion;
    Timeline panel(doc);
    panel.resize(156+Frames*20+12,640);
    int effect=0,param=0;
    QString message;
    panel.notice=[&](const QString &text){message=text;};
    panel.select=[&](int row,int frame){
        if (s.target.row!=row) {effect=doc.layers.at(row).effects.isEmpty()?-2:0;param=0;}
        s.select({row,frame});
        panel.sync(row,frame);
        panel.setEffectFocus(effect,param);
    };
    panel.effectPropertySelected=[&](int e,int p){
        effect=e;param=p;
        panel.setEffectFocus(e,p);
    };
    panel.commit=[&](Document next,int row,int frame){
        check(s.commit(std::move(next),{row,frame}),"Invalid effect transaction");
        panel.sync(row,frame);
        panel.setEffectFocus(effect,param);
    };
    panel.setMotionMode(true);
    panel.select(0,0);
    auto send=[&](QEvent::Type t,QPointF p,Qt::KeyboardModifiers mods=Qt::NoModifier){
        QMouseEvent event(t,p,p,p,t==QEvent::MouseMove ? Qt::NoButton : Qt::LeftButton,
                          t==QEvent::MouseButtonRelease ? Qt::NoButton : Qt::LeftButton,mods);
        QApplication::sendEvent(&panel,&event);
    };
    auto cell=[](int lane,int frame){return QPointF(166+20*frame,40+24*lane);};
    auto drag=[&](QPointF a,QPointF b) {
        send(QEvent::MouseButtonPress,a);
        send(QEvent::MouseMove,b);
        send(QEvent::MouseButtonRelease,b);
    };
    // Layer, Gaussian blur, Radius, Bounds, followed by three layer summaries.
    send(QEvent::MouseButtonDblClick,cell(2,5));
    check(s.target.frame==5 && param==0 && effect==0 && s.before.size()==1 &&
          doc.layers[0].effects[0].params[0].keys.contains(0) &&
          doc.layers[0].effects[0].params[0].keys.contains(5),"FX double click missed the active track");
    auto draft=doc;
    draft.layers[0].effects[0].params[0].keys[5].value=23;
    const auto before=panel.grab().toImage();
    panel.setEffectPreview(&draft);
    check(before!=panel.grab().toImage() && doc.layers[0].effects[0].value(0,5)!=23,"FX draft isolation");
    panel.setEffectPreview(nullptr);
    check(before==panel.grab().toImage(),"FX preview survived cancellation");
    drag(cell(2,5),cell(2,9));
    check(s.target.frame==9 && s.before.size()==2 && doc.layers[0].effects[0].params[0].keys.contains(9),
          "FX drag missed main playhead");
    auto *menu=panel.keyMenu();
    menu->aboutToShow();
    bool eased=false;
    for (auto *item:menu->actions()) if (item->text()=="Easing") {
        for (auto *action:item->menu()->actions()) if (action->text()==easeName(Ease::Sine)) {
            action->trigger();eased=true;
        }
    }
    check(eased && doc.layers[0].effects[0].params[0].keys.value(9).ease==Ease::Sine,"FX context easing");
    panel.copySelectedKeys();
    effect=1;
    panel.select(0,13);
    panel.pasteKeys();
    check(doc.layers[0].effects[1].params[0].keys.value(13).ease==Ease::Sine &&
          !doc.layers[0].effects[0].params[0].keys.contains(13),"Pasting into a duplicate hit wrong effect");
    panel.deleteSelectedKeys();
    check(doc.layers[0].effects[1].params[0].keys.isEmpty(),"FX delete missed pasted selection");
    // Inactive blur now contributes only its heading and keyed radius.
    effect=2;param=-1;
    panel.select(0,2);
    panel.effectAnchorFirst=false;
    send(QEvent::MouseButtonDblClick,cell(4,4));
    check(effect==2 && param==-1 && doc.layers[0].effects[2].colorKeys.keys()==QList<int>{4},"FX color lane");
    drag(cell(4,4),cell(4,7));
    check(doc.layers[0].effects[2].colorKeys.keys()==QList<int>{7},"RGBA diamond drag");
    drag({14,cell(4,0).y()},{14,cell(4,0).y()});
    check(doc.layers[0].effects[2].colorKeys.isEmpty() && doc.layers[0].motion==original,
          "Color diamond changed transform keys");
    panel.select(1,6);
    check(panel.minimumHeight()==28+24*4+4,"Empty stack hid other layer summaries");
    drag({60,cell(2,0).y()},{60,cell(2,0).y()});
    check(s.target.row==2 && effect==0 && panel.minimumHeight()==28+24*7+4,"Summary did not switch FX layers");
    doc.layers[2].locked=true;
    send(QEvent::MouseButtonDblClick,cell(4,6));
    check(doc.layers[2].effects[0].params[0].keys.isEmpty() && !message.isEmpty(),"FX insertion bypassed lock");
    doc.layers[2].locked=false;
    panel.setEffectFocus(-1,0);
    panel.effectPropertySelected={};
    panel.select={};
    panel.commit=[&](Document next,int row,int frame){
        check(s.commit(std::move(next),{row,frame}),"Motion commit failed after FX");
        panel.sync(row,frame);
    };
    send(QEvent::MouseButtonDblClick,cell(Rotation+1,4));
    check(doc.layers[2].motion.tracks[Rotation].keys.contains(4),"FX focus leaked into motion");
}

void puppetWidget() {
    Session s;
    auto &doc=s.project.doc;
    doc=scene();
    doc.layers[1].drawings.append(doc.blankDrawing(10,16));
    const auto id=doc.layers[1].drawings[0].id;
    const auto original=doc.layers[1].motion;
    PuppetPinTrack anchor,handle;
    anchor.rest={2,2};
    anchor.x.base=anchor.y.base=2;
    handle.rest={12,10};
    handle.x.base=12;
    handle.y.base=10;
    handle.x.keys={{2,{12,Ease::Custom}},{6,{17}}};
    handle.y.keys={{2,{10}},{6,{7}}};
    doc.layers[1].drawings[0].artwork[0].puppet.emplace().pins={anchor,handle};
    auto current=[&]{return doc.layers.at(1).drawings[0].artwork[0].puppet->pins[1];};
    check(doc.valid(),"Invalid puppet fixture");
    Timeline panel(doc);
    panel.resize(156+Frames*20+12,700);
    int channel=PositionX;
    panel.select=[&](int row,int frame){
        s.select({row,frame});
        panel.sync(row,frame);
        panel.setPuppetFocus(id,0,1,channel);
    };
    panel.puppetPropertySelected=[&](int p,int c){
        check(p==1,"Selected a different pin");
        channel=c;
        panel.setPuppetFocus(id,0,p,c);
    };
    panel.commit=[&](Document next,int row,int frame){
        check(s.commit(std::move(next),{row,frame}),"Invalid puppet transaction");
        panel.sync(row,frame);
        panel.setPuppetFocus(id,0,1,channel);
    };
    panel.setMotionMode(true);
    panel.select(1,2);
    auto send=[&](QEvent::Type t,int lane,int frame){
        QPointF p(166+20*frame,40+24*lane);
        QMouseEvent event(t,p,p,p,t==QEvent::MouseMove ? Qt::NoButton : Qt::LeftButton,
                          t==QEvent::MouseButtonRelease ? Qt::NoButton : Qt::LeftButton,Qt::NoModifier);
        QApplication::sendEvent(&panel,&event);
    };
    auto drag=[&](int lane,int from,int to){
        send(QEvent::MouseButtonPress,lane,from);
        send(QEvent::MouseMove,lane,to);
        panel.grab();
        send(QEvent::MouseButtonRelease,lane,to);
    };
    send(QEvent::MouseButtonDblClick,3,5);
    check(channel==Rotation && current().rotation.keys.keys()==QList<int>{1,5},"Puppet anchor or lane mismatch");
    drag(1,2,4);
    check(channel==PositionX && current().x.keys.value(4).ease==Ease::Custom && current().y==handle.y &&
          panel.hasSelectedKeys(),"Puppet single key drag");
    panel.copySelectedKeys();
    panel.select(1,7);
    panel.pasteKeys();
    check(current().x.keys.value(7).ease==Ease::Custom,"Puppet paste");
    panel.deleteSelectedKeys();
    check(!current().x.keys.contains(7),"Puppet delete");
    drag(0,6,8);
    check(current().x.keys.contains(8) && current().y.keys.contains(8),"Puppet summary drag");
    auto *menu=panel.keyMenu();
    menu->aboutToShow();
    for (auto *item:menu->actions()) if (item->text()=="Easing")
        for (auto *action:item->menu()->actions()) if (action->text()==easeName(Ease::Hold))
            action->trigger();
    check(current().x.keys.value(8).ease==Ease::Hold && current().y.keys.value(8).ease==Ease::Hold &&
          current().x.keys.value(4).ease==Ease::Custom,"Puppet context easing");
    const auto before=current();
    drag(1,4,8);
    drag(1,4,10);
    check(current()==before,"Puppet drag collision or adjacent drawing");
    send(QEvent::MouseButtonPress,1,4);
    send(QEvent::MouseMove,1,7);
    panel.setPuppetFocus(id,0,0,PositionX);
    send(QEvent::MouseButtonRelease,1,7);
    panel.setPuppetFocus(id,0,1,PositionX);
    doc.layers[1].drawings[0].artwork[0].locked=true;
    drag(1,4,7);
    check(current()==before && doc.layers[1].motion==original &&
          doc.layers[1].drawings[0].artwork[0].puppet->pins[0]==anchor,"Puppet edit escaped its target");
    panel.setPuppetFocus(id,0,-1,0);
    check(!panel.hasSelectedKeys(),"Missing pin retained key selection");
    panel.select(1,12);
    panel.pasteKeys();
    check(!doc.layers[1].drawings[1].artwork[0].puppet && doc.layers[1].motion==original,
          "Pasted on a different drawing");
    panel.setPuppetFocus(-1,-1,-1,0);
    panel.pasteKeys();
    check(doc.layers[1].motion==original,"Puppet clipboard leaked into layer motion");
}

void widget() {
    Session s;
    auto &doc = s.project.doc;
    doc = scene();
    Timeline panel(doc);
    panel.resize(156 + Frames*20 + 12,700);
    int property = -1;
    QString message;
    panel.propertySelected = [&](int channel){ property = channel; };
    panel.notice = [&](const QString &text){ message = text; };
    panel.select = [&](int row, int frame) {
        s.select({row,frame});
        panel.sync(row,frame);
    };
    panel.commit = [&](Document next, int row, int frame) {
        check(s.commit(std::move(next),{row,frame}),"Invalid commit");
        panel.sync(row,frame);
    };
    panel.select(0,0);
    panel.setMotionMode(true);
    auto send = [&](QEvent::Type type, QPointF p, Qt::KeyboardModifiers mods = Qt::NoModifier) {
        QMouseEvent event(type,p,p,p,type==QEvent::MouseMove ? Qt::NoButton : Qt::LeftButton,
                          type==QEvent::MouseButtonRelease ? Qt::NoButton : Qt::LeftButton,mods);
        QApplication::sendEvent(&panel,&event);
    };
    auto cell = [](int lane, int frame) { return QPointF(166+20*frame,40+24*lane); };
    auto drag = [&](QPointF from, QPointF to, Qt::KeyboardModifiers mods = Qt::NoModifier) {
        send(QEvent::MouseButtonPress,from,mods);
        send(QEvent::MouseMove,to,mods);
        send(QEvent::MouseButtonRelease,to,mods);
    };
    auto menu = panel.keyMenu();
    auto action = [&](const QString &name) -> QAction * {
        for (auto *a : menu->actions()) if (a->text()==name) return a;
        throw std::runtime_error("Missing key menu action");
    };
    const int rotation = Rotation+1;
    panel.setPenSelect(true);
    drag(cell(rotation,2),cell(rotation,2));
    drag(cell(Opacity+1,10),cell(Opacity+1,10));
    check(panel.penSelectCount()==2 && s.before.isEmpty(),"Pen taps lost disjoint key lanes");
    drag(cell(rotation,2),cell(rotation,2));
    check(panel.penSelectCount()==1,"Pen tap failed to deselect an occupied key");
    send(QEvent::MouseButtonDblClick,cell(rotation,4));
    send(QEvent::MouseButtonRelease,cell(rotation,4));
    check(!doc.layers[0].motion.tracks[Rotation].keys.contains(4),"Selection double tap wrote a key");
    drag(cell(rotation,2),cell(Opacity+1,5));
    check(panel.penSelectCount()==4 && s.before.isEmpty(),"Occupied sweep moved keys or lost previous selection");
    panel.setPenSelect(false);
    check(panel.penSelectCount()==4,"Leaving Select discarded the key block");
    panel.resetSelection();
    panel.select(0,0);
    drag(cell(0,2),cell(0,5));
    check(s.before.isEmpty() && !message.isEmpty(),"Conflicting summary drag committed");
    send(QEvent::MouseButtonPress,cell(0,2));
    send(QEvent::MouseMove,cell(0,3));
    check(!panel.grab().isNull() && doc.layers[0].motion.tracks[Opacity].keys.contains(2),"Preview changed keys");
    panel.cancelDrag();
    send(QEvent::MouseButtonRelease,cell(0,3));
    check(s.before.isEmpty(),"Cancelled drag committed");
    drag(cell(0,2),cell(0,3));
    check(s.before.size()==1 && doc.layers[0].motion.tracks[Rotation].keys.contains(3) &&
          doc.layers[0].motion.tracks[Opacity].keys.contains(3),"Summary did not move all properties together");
    drag(cell(rotation,5),cell(rotation,5),Qt::ControlModifier);
    panel.copySelectedKeys();
    drag(cell(rotation,14),cell(rotation,14));
    panel.pasteKeys();
    check(s.before.size()==2 && doc.layers[0].motion.tracks[Rotation].keys.contains(16) &&
          doc.layers[0].motion.tracks[Opacity].keys.contains(14),"Modifier selection or paste failed");
    action("Reverse keys")->trigger();
    check(doc.layers[0].motion.tracks[Rotation].keys.value(14).value==60 &&
          doc.layers[0].motion.tracks[Opacity].keys.contains(16),"Paste selection did not survive reverse");
    panel.deleteSelectedKeys();
    check(!doc.layers[0].motion.tracks[Rotation].keys.contains(16) &&
          !doc.layers[0].motion.tracks[Opacity].keys.contains(16),"Delete missed keys");
    panel.resetSelection();
    check(s.history(true) && doc.layers[0].motion.tracks[Opacity].keys.contains(16),"Undo failed");
    panel.sync(s.target.row,s.target.frame);
    send(QEvent::MouseButtonDblClick,cell(PositionY+1,7));
    check(property==PositionY && doc.layers[0].motion.tracks[PositionY].keys.contains(7),
          "Double click missed the property or did not focus it");
    drag({30,12},{30,12});
    drag({110,12},{110,12});
    check(action("Show all layers")->isChecked() && action("Only keyed properties")->isChecked(),
          "Header did not update menu filters");
    drag({12,40},{12,40});
    drag(cell(1,5),cell(3,4),Qt::ShiftModifier);
    drag(cell(2,5),cell(2,9));
    check(s.target.row==1 && property==ScaleX && doc.layers[1].motion.tracks[ScaleX].keys.contains(9) &&
          doc.layers[2].motion.tracks[PositionX].keys.contains(8),"Folded lanes or multi-layer box drag failed");
    drag({166,13},{286,13});
    check(s.target.frame==6,"Motion ruler did not scrub");
    panel.setMotionMode(false);
    check(!panel.motionMode() && doc.layers[1].at(1),"Timeline mode switch changed an exposure");
}

void spanActions() {
    Session s;
    auto &doc=s.project.doc;
    doc=scene();
    Timeline panel(doc);
    panel.resize(156+Frames*20+12,600);
    panel.select=[&](int r,int f){s.select({r,f});panel.sync(r,f);};
    panel.commit=[&](Document next,int row,int f){
        check(s.commit(std::move(next),{row,f}),"Invalid span edit");
        panel.sync(row,f);
    };
    panel.setMotionMode(true);
    panel.select(0,2);
    auto click=[&](int frame,Qt::KeyboardModifiers mods=Qt::NoModifier) {
        const QPointF pos(166+20*frame,40+24*(Rotation+1));
        for (auto type:{QEvent::MouseButtonPress,QEvent::MouseButtonRelease}) {
            QMouseEvent event(type,pos,pos,pos,Qt::LeftButton,
                type==QEvent::MouseButtonPress?Qt::LeftButton:Qt::NoButton,mods);
            QApplication::sendEvent(&panel,&event);
        }
    };
    auto action=[](QMenu *menu,QString name){
        for (auto *a:menu->actions()) if (a->text().startsWith(name)) return a;
        throw std::runtime_error("Missing interval action");
    };
    auto paste=[&](QString command){
        const auto before=panel.grab().toImage();
        panel.pasteKeys(true);
        auto *menu=qobject_cast<QMenu *>(QApplication::activePopupWidget());
        check(menu && menu->objectName()=="keyPastePreview" && panel.grab().toImage()!=before,
              "Missing ghost diamonds or conflict options");
        auto *a=action(menu,command);
        check(a->isEnabled(),"Unavailable conflict resolution");
        a->trigger();
        menu->close();
    };
    auto track=[&]{return doc.layers.at(0).motion.tracks[Rotation];};
    const auto original=track();
    click(2);
    panel.copySelectedKeys();
    panel.select(0,5);
    paste("Cancel");
    check(s.before.isEmpty() && track()==original,"Cancel overwrote a key");
    paste("Replace 1");
    check(track().keys.value(5).value==20 && s.before.size()==1 && s.history(true) &&
          track()==original,"Replacement lost keys or undo");
    panel.sync(0,5);
    paste("Move to empty");
    check(track().keys.value(6).value==20 && track().keys.value(5).value==60 && s.history(true),
          "Move to empty overwrote an occupied property");
    panel.sync(0,5);
    auto *menu=panel.keyMenu();
    click(5);
    menu->aboutToShow();
    action(action(menu,"Easing")->menu(),easeName(Ease::EaseIn))->trigger();
    action(action(menu,"Frame step")->menu(),"2f")->trigger();
    check(track().keys.value(5).step==2 && track().keys.value(5).ease==Ease::EaseIn &&
          track().keys.value(2)==original.keys.value(2) && track().value(8)==90,
          "Outgoing interval edit changed its neighbor or final value");
    click(2,Qt::ControlModifier);
    click(8,Qt::ControlModifier);
    bool loop=false;
    panel.editKeyLoop=[&](int end,int previous,QVector<int> channels){
        loop=end==8 && previous==2 && channels==QVector<int>{Rotation};
    };
    menu->aboutToShow();
    action(menu,"Loop selected")->trigger();
    check(loop,"Selected key range did not reach loop drawer");
    click(5,Qt::ControlModifier);
    menu->aboutToShow();
    check(!action(menu,"Loop selected")->isEnabled(),"Disjoint loop selection was accepted");
    panel.resetSelection();
    doc.layers[0].motion.tracks[PositionX].keys={{0,{10}},{4,{42}},{12,{60}}};
    const auto straight=doc.layers.at(0).motion;
    panel.select(0,4);
    panel.setProperty(PositionX);
    menu->aboutToShow();
    action(menu,"Curve  ·  X + Y")->trigger();
    const auto bent=doc.layers.at(0).motion;
    check(bent.pathAt(4).curved && bent.linkedPosition(4) && bent.linkedPosition(12) &&
          !bent.pathAt(0).curved && s.history(true) && doc.layers.at(0).motion==straight,
          "Curve action did not isolate and pair the active interval");
}

void keyVisibility() {
    auto doc=Document::create(false);
    Timeline panel(doc);
    panel.resize(156+Frames*20+12,420);
    panel.select=[&](int row,int f){panel.sync(row,f);};
    panel.commit=[&](Document next,int row,int f){doc=std::move(next);panel.sync(row,f);};
    panel.setMotionMode(true);
    panel.select(0,0);
    const int full=panel.minimumHeight();
    int filters=0;
    panel.keyFiltersChanged=[&](bool all,bool keyed) {
        check(!all && keyed,"Unexpected filter state");
        ++filters;
    };
    panel.setKeyFilters(false,false,false,false);
    check(panel.minimumHeight()==full-24 && !filters,"Compact summary for an empty layer");
    panel.manualFirst=true;
    const QPointF point(166+20*6,40);
    QMouseEvent click(QEvent::MouseButtonDblClick,point,point,point,Qt::LeftButton,Qt::LeftButton,Qt::NoModifier);
    QApplication::sendEvent(&panel,&click);
    const auto &keys=doc.layers.first().motion.tracks[PositionX].keys;
    check(keys.contains(0) && keys.contains(6) && panel.minimumHeight()==full,"Manual anchor and automatic summary");
    auto *menu=panel.keyMenu();
    for (auto *a:menu->actions()) if (a->text()=="Only keyed properties") a->trigger();
    check(filters==1 && panel.minimumHeight()==full-(ChannelCount-1)*24,"Filter callback and keyed lanes");
    doc.layers[0].effects={makeEffect(Fx::Blur),makeEffect(Fx::Blur)};
    for (auto &effect:doc.layers[0].effects) effect.params[0].keys.insert(3,{5});
    panel.setEffectFocus(0,0);
    const int both=panel.minimumHeight();
    panel.setKeyFilters(false,true,false,true);
    check(panel.minimumHeight()==both-48 && filters==1,"Selected effect hides unrelated keyed lanes");
    panel.setKeyFilters(false,true,false,false);
    check(panel.minimumHeight()==both,"Restoring other effects");
}

void longTracks() {
    auto doc = scene();
    QScrollArea area;
    auto *panel = new Timeline(doc);
    area.resize(540,300);
    area.setWidgetResizable(true);
    area.setWidget(panel);
    area.show();
    QApplication::processEvents();

    doc.length = MaxFrames;
    doc.fps = 1;
    const int last = MaxFrames-1;
    doc.audio.append({"End cue",QByteArray(2*SampleRate,0x60),frameSample(last,doc.fps),0,SampleRate});
    doc.layers[0].motion.tracks[Rotation].keys[last-3] = {270};
    const KeySet late{{0,Rotation,last-3}};
    auto moved = editKeys(doc,late,{KeyEdit::Move,3});
    check(moved.next && moved.selected.contains({0,Rotation,last}) &&
          !editKeys(doc,late,{KeyEdit::Move,4}).next,"Key did not respect the long scene end");
    const KeySet span = late | KeySet{{0,Rotation,8}};
    auto stretched = editKeys(doc,span,{KeyEdit::Stretch,MaxFrames-8});
    check(stretched.next && stretched.selected.contains({0,Rotation,last}),
          "Stretch overflowed on a wide interval");
    auto pasted = editKeys(doc,{},{KeyEdit::Paste,last,0},KeyClip::capture(doc,late));
    check(pasted.next && pasted.next->layers[0].motion.tracks[Rotation].keys[last].value==270,
          "Late key copy or paste lost its value");

    int target = 0;
    panel->select = [&](int row, int frame) {
        target = frame;
        panel->sync(row,frame);
    };
    panel->commit = [&](Document next, int row, int frame) {
        doc = std::move(next);
        panel->select(row,frame);
    };
    panel->setMotionMode(true);
    panel->select(0,last);
    QApplication::processEvents();
    auto x = [&](int f) { return 156+(f+.5)*(panel->width()-168)/double(doc.extent()); };
    auto visible = [&]{
        const auto local = panel->x()+x(target);
        return local >= 156 && local < area.viewport()->width();
    };
    check(visible(),"Seeking to the last frame did not scroll the timeline");
    panel->select(0,49999);
    const int middle = (area.viewport()->width()+156)/2;
    check(std::abs(x(target)+panel->x()-middle)<=1,"Large seek pinned the playhead to a viewport edge");
    const int previous = panel->x();
    panel->select(0,50000);
    check(previous==panel->x(),"Single-frame navigation recentered the viewport");
    panel->select(0,last);
    panel->setZoom(400);
    QApplication::processEvents();
    check(visible(),"Zoom lost the late playhead");
    const auto image = area.viewport()->grab().toImage();
    auto pixel = [&](int dx,int y) {
        const auto ratio = image.devicePixelRatio();
        return image.pixelColor(qRound((x(last)+panel->x()+dx)*ratio),qRound(y*ratio));
    };
    check(pixel(-4,46)==QColor(ui::waveform),"Waveform beyond sample 2^31 is missing");
    check(pixel(-10,5)==QColor(ui::playhead),"Six digit playhead badge is missing");

    auto send = [&](QEvent::Type type, int frame, int y) {
        const QPointF p(x(frame),y-panel->y());
        QMouseEvent event(type,p,p,p,type==QEvent::MouseMove ? Qt::NoButton : Qt::LeftButton,
                          type==QEvent::MouseButtonRelease ? Qt::NoButton : Qt::LeftButton,Qt::NoModifier);
        QApplication::sendEvent(panel,&event);
    };
    send(QEvent::MouseButtonPress,last-3,76);
    send(QEvent::MouseMove,last,76);
    send(QEvent::MouseButtonRelease,last,76);
    check(doc.layers[0].motion.tracks[Rotation].keys.contains(last) &&
          !doc.layers[0].motion.tracks[Rotation].keys.contains(last-3),"Late summary drag missed its cell");
    send(QEvent::MouseButtonPress,last-2,10);
    send(QEvent::MouseButtonRelease,last-2,10);
    check(target==last-2,"Late ruler scrub missed its cell");
    send(QEvent::MouseButtonDblClick,last-1,100);
    check(doc.layers[0].motion.tracks[PositionX].keys.contains(last-1),"Double-click omitted a late key");
    area.horizontalScrollBar()->setValue(0);
    panel->revealPlayhead();
    check(visible(),"Manual scrolling prevented playhead reveal");
    doc.length = 15;
    panel->select(0,last);
    check(visible() && doc.extent()==MaxFrames,"Trimming hid retained keys");
    doc = scene();
    doc.length = 12000;
    panel->select(0,6000);
    QApplication::processEvents();
    check(visible(),"Shrink from a larger scene misplaced a mid-scene playhead");
    auto *bar = area.horizontalScrollBar();
    const int before = bar->value();
    const QPointF mouse(x(target),80);
    QWheelEvent scroll(mouse,mouse,{0,-32},{0,-120},Qt::NoButton,Qt::ShiftModifier,Qt::ScrollUpdate,false);
    QApplication::sendEvent(panel,&scroll);
    check(bar->value()>before,"Shift-wheel did not pan along a long timeline");
    doc = scene();
    panel->select(0,0);
    QApplication::processEvents();
    check(visible() && panel->width()<4000,"Opening a short scene retained a long scroll range");
}

void scroll() {
    auto doc = scene();
    QScrollArea area;
    auto *panel = new Timeline(doc);
    area.resize(480,150);
    area.setWidgetResizable(true);
    area.setWidget(panel);
    area.show();
    QApplication::processEvents();
    panel->setMotionMode(true);
    panel->setProperty(Opacity);
    panel->setZoom(300);
    panel->sync(0,Frames-1);
    QApplication::processEvents();
    check(area.horizontalScrollBar()->value()>0 && area.verticalScrollBar()->value()>0 &&
          !area.grab().isNull(),"Active property or playhead was offscreen");
    panel->setProperty(PositionX);
    check(area.verticalScrollBar()->value()<=24,"Property focus remained offscreen after zoom");
}
}

int main(int argc, char **argv) {
    QApplication app(argc,argv);
    try {
        timing();
        clipboard();
        effectTiming();
        effectWidget();
        puppetWidget();
        widget();
        spanActions();
        scroll();
        keyVisibility();
        longTracks();
        std::cout << "Key timing, clipboard, track interactions and focus passed\n";
        return 0;
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
