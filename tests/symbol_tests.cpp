#include "symbols.h"
#include <QtWidgets>
#include <iostream>
#include <stdexcept>

using namespace cel;
using namespace cel::symbolops;

namespace {
#define CHECK(expr) do { if (!(expr)) throw std::runtime_error("Line " + std::to_string(__LINE__) + " " #expr); } while (false)

Session shot() {
    return {Project{Document::create(false,{96,64},12),{},0},{},{},{},{},{}};
}
void paint(Layer &layer, QColor c) {
    auto &surface = layer.drawings.first().artwork.first().pixels;
    QImage page(surface.size,QImage::Format_ARGB32_Premultiplied);
    page.fill(Qt::transparent);
    QPainter p(&page);
    p.fillRect(12,10,10,8,c);
    p.end();
    surface.importImage(page);
}

void artworkLinks() {
    auto s=shot();
    auto &doc=s.project.doc;
    Symbol source{"star",Document::create(false,doc.size,doc.fps,"Star",4),doc.size,doc.fps};
    paint(source.scene.layers.first(),Qt::red);
    source.scene.audio.append({"Note",QByteArray(128,'\1'),0,0,64});
    doc.symbols.append(source);
    auto &hold=doc.layers.first().drawings.first();
    hold.begin=2;
    hold.end=4;
    s.select({0,2,0});
    s.artworkScope=true;
    Layer placement{0,"Star",true,false,{}};
    placement.instance.source="star";
    CHECK(s.addArtworkContent(placement) && doc.valid() && uses(doc,"star")==1);
    CHECK(doc.layers.size()==1 && s.drawing()->artwork.size()==2 && s.artwork()->instance.start==2);
    CHECK(doc.image(1).pixelColor(14,11).alpha()==0 && doc.image(2).pixelColor(14,11)==Qt::red);
    CHECK(doc.image(4).pixelColor(14,11).alpha()==0);
    const QByteArray silent(128,0);
    CHECK(doc.hasSound() && doc.mixRange(doc.fps,0,64)==silent);
    CHECK(doc.mixRange(doc.fps,frameSample(2,doc.fps),64)!=silent);
    CHECK(doc.mixRange(doc.fps,frameSample(4,doc.fps),64)==silent);
    CHECK(s.history(true) && uses(doc,"star")==0 && !doc.hasSound());
    CHECK(s.history(false) && uses(doc,"star")==1);
    CHECK(independent(s).error.isEmpty() && s.artwork()->instance.source!="star");
    CHECK(uses(doc,"star")==0 && doc.valid());
    CHECK(s.history(true) && s.artwork()->instance.source=="star");
    auto bad=doc;
    auto &nested=bad.symbols[0].scene.layers[0].drawings[0].artwork[0];
    nested.pixels.tiles.clear();
    nested.instance.source="star";
    CHECK(!bad.valid());
    nested.instance.source="unknown";
    CHECK(!bad.valid());
    bad=doc;
    s.propertyArt(bad).visible=false;
    CHECK(!bad.hasSound() && bad.image(2).pixelColor(14,11).alpha()==0);
}

void selections() {
    auto s=shot();
    auto &doc=s.project.doc;
    doc.layers.first().drawings.first().end=4;
    doc.layers.first().drawings.append(doc.blankDrawing(4,8));
    s.select({0,5,0});
    auto result=convertSelection(s,"Only this",{0},true);
    CHECK(result && doc.layers.size()==2 && doc.symbols.first().scene.length==4);
    CHECK(doc.layers.first().instance.first()==4 && doc.layers.first().instance.outFrame==8);
    CHECK(doc.layers.last().at(0) && !doc.layers.last().at(5));
    CHECK(s.history(true) && doc.layers.first().at(5));
    s=shot();
    paint(doc.layers.first(),Qt::red);
    doc.layers.first().stack.blend=Blend::Multiply;
    doc.layers.append(Layer{doc.nextId++,"Empty",true,false,{doc.blankDrawing(0,Frames)}});
    doc.layers.append(Layer{doc.nextId++,"Blue",true,false,{doc.blankDrawing(0,Frames)}});
    paint(doc.layers.last(),Qt::blue);
    const auto original=doc.image(0);
    CHECK(original.pixelColor(15,15)==Qt::black);
    CHECK(convertSelection(s,"Pair",{0,1},false));
    CHECK(doc.valid() && doc.layers.size()==2 && doc.layers.first().stack.blend==Blend::PassThrough);
    CHECK(doc.image(0)==original);
    doc.layers.first().stack.blend=Blend::Normal;
    CHECK(doc.image(0).pixelColor(15,15)==Qt::red);
}
void linked() {
    auto s=shot();
    auto &doc=s.project.doc;
    paint(doc.layers.first(),Qt::red);
    doc.layers.first().alphaLocked=true;
    doc.layers.first().motion.tracks[PositionX].keys={{0,{0}},{12,{6}}};
    const auto before=doc;
    const auto source=convert(s,"  Kite  ");
    CHECK(source && !source.id.isEmpty());
    CHECK(doc.symbols.size()==1 && doc.symbol(source.id)->scene.sceneName=="Kite");
    CHECK(doc.symbol(source.id)->scene.layers[0].alphaLocked);
    CHECK(!s.row().alphaLocked && s.row().drawings.isEmpty());
    CHECK(doc.symbol(source.id)->scene.layers[0].motion.empty());
    CHECK(s.row().motion==before.layers.first().motion);
    for (int f=0; f<Frames; ++f) CHECK(doc.image(f)==before.image(f));
    CHECK(s.history(true) && doc.symbols.isEmpty() && s.row().alphaLocked);
    CHECK(s.history(false) && s.row().instance.source==source.id);
    CHECK(!convert(s,"Nested") && !create(s,"KITE",doc.size,12,12));
    CHECK(!create(s,"Other",{40,40},37,15));
    CHECK(!place(s,"missing"));
    s.select({0,2,0});
    CHECK(place(s,source.id));
    doc.layers[0].motion.tracks[PositionX].base=28;
    s.select({0,4,0});
    CHECK(place(s,source.id));
    doc.layers[0].motion.tracks[PositionX].base=59;
    CHECK(uses(doc,source.id)==3 && doc.layers.size()==3);
    CHECK(doc.image(3).pixelColor(72,12).alpha()==0);
    CHECK(doc.image(4).pixelColor(72,12)==Qt::red);
    const auto staged=doc;
    paint(doc.symbols.first().scene.layers.first(),Qt::blue);
    const auto frame=doc.image(12);
    for (int x : {19,41,72}) {
        CHECK(frame.pixelColor(x,12)==Qt::blue);
        CHECK(staged.image(12).pixelColor(x,12)==Qt::red);
    }
    CHECK(independent(s));
    const auto copy=s.row().instance.source;
    CHECK(copy!=source.id && uses(doc,copy)==1 && uses(doc,source.id)==2);
    CHECK(s.row().instance.start==4 && s.row().motion.value(PositionX,0)==59);
    paint(doc.symbols.first().scene.layers.first(),Qt::green);
    CHECK(doc.image(12).pixelColor(19,12)==Qt::green);
    CHECK(doc.image(12).pixelColor(72,12)==Qt::blue);
    CHECK(rename(s,source.id,"Arrow"));
    CHECK(doc.symbol(source.id)->scene.sceneName=="Arrow");
    CHECK(!remove(s,copy));
    CHECK(doc.addScene("Elsewhere"));
    CHECK(!remove(s,copy));
    CHECK(uses(doc,copy)==1);
    CHECK(doc.removeScene());
    doc.layers.removeFirst();
    CHECK(remove(s,copy) && !doc.symbol(copy));
    CHECK(s.history(true) && doc.symbol(copy));
}

void group() {
    auto s=shot();
    auto &doc=s.project.doc;
    doc.length=16;
    paint(doc.layers[0],Qt::red);
    Layer parent{doc.nextId++,"Parent",true,false,{}};
    parent.stack.group=true;
    Layer group{doc.nextId++,"Body",true,false,{}};
    group.stack={1,true,false,true,Blend::PassThrough};
    group.motion.tracks[PositionX].base=2;
    doc.layers[0].stack.depth=2;
    doc.layers[0].motion.tracks[PositionY].keys={{0,{0}},{10,{4}}};
    Layer mask{doc.nextId++,"Mask",true,false,{doc.blankDrawing(0,Frames)}};
    mask.stack.depth=1;
    mask.stack.mask=Mask::Hide;
    paint(mask,Qt::white);
    doc.layers={parent,group,doc.layers.first(),mask};
    CHECK(doc.valid());
    const auto before=doc;
    s.select({1,4,0});
    doc.layers[0].locked=true;
    CHECK(!convert(s,"Locked"));
    doc.layers[0].locked=false;
    auto source=convert(s,"Shared body");
    CHECK(source && doc.valid() && doc.layers.size()==3);
    CHECK(s.row().stack.depth==1 && s.row().stack.clipped && !s.row().stack.group);
    const auto &clip=doc.symbol(source.id)->scene;
    CHECK(clip.length==doc.length && clip.layers[0].stack.group && clip.layers[1].stack.depth==1);
    CHECK(clip.layers[1].motion.keyed());
    for (int f=0; f<doc.length; ++f) {
        CHECK(before.image(f).pixelColor(15,15)==Qt::red);
        CHECK(doc.image(f)==before.image(f));
    }
    CHECK(!convert(s,"Nested"));
    s.select({0,0,0});
    auto enclosing=s;
    CHECK(convert(enclosing,"Group with symbol"));
    CHECK(enclosing.project.doc.valid() && uses(enclosing.project.doc,source.id)==1);
    CHECK(!remove(enclosing,source.id));
    CHECK(place(s,source.id) && s.target.row==1 && s.row().stack.depth==1);
    s.select({2,0,0});
    CHECK(place(s,source.id) && s.target.row==2);
    CHECK(doc.layers[3].stack.clipped && doc.layers[4].name=="Mask");
}

void settings() {
    auto s=shot();
    s.select({0,3,0});
    auto id=create(s,"Blink",{48,24},6,3).id;
    CHECK(!id.isEmpty() && s.row().instance.start==3);
    auto &doc=s.project.doc;
    CHECK(doc.symbol(id)->size==QSize(48,24));
    auto &source=doc.symbols.first();
    paint(source.scene.layers.first(),Qt::red);
    auto link=s.row().instance;
    CHECK(doc.image(2).pixelColor(37,31).alpha()==0);
    CHECK(doc.image(3).pixelColor(37,31)==Qt::red);
    CHECK(symbolFrame(source,link,3,12)==0 && symbolFrame(source,link,4,12)==0);
    CHECK(symbolFrame(source,link,5,12)==1 && symbolFrame(source,link,9,12)==0);
    link.offset=1;
    link.matchFrames=true;
    link.mode=Playback::PingPong;
    CHECK(configure(s,link));
    for (int t=0; t<4; ++t)
        CHECK(symbolFrame(*doc.symbol(id),s.row().instance,3+t,12)==(std::array{1,2,1,0})[t]);
    link.mode=Playback::Freeze;
    CHECK(configure(s,link) && symbolFrame(*doc.symbol(id),s.row().instance,35,12)==1);
    link.mode=Playback::Once;
    CHECK(configure(s,link) && symbolFrame(*doc.symbol(id),s.row().instance,35,12)==-1);
    link.mode=Playback::Hold;
    CHECK(configure(s,link) && symbolFrame(*doc.symbol(id),s.row().instance,35,12)==2);
    const auto unchanged=s.version;
    CHECK(configure(s,link) && s.version==unchanged);
    link.offset=3;
    CHECK(!configure(s,link));
    link.offset=0;
    CHECK(!s.startStroke() && !s.edit(ExposureEdit::Add));
    doc.layers[0].locked=true;
    CHECK(!configure(s,link) && !independent(s) && s.version==unchanged);
}

template <typename Interact>
QString modal(Session &s, SymbolAction action, Interact interact) {
    QObject lifetime;
    std::exception_ptr issue;
    bool opened=false;
    QTimer::singleShot(0,&lifetime,[&] {
        auto *dialog=qobject_cast<QDialog *>(QApplication::activeModalWidget());
        try {
            CHECK(dialog);
            opened=true;
            interact(*dialog);
            CHECK(!dialog->isVisible());
        } catch (...) {
            issue=std::current_exception();
            if (dialog) dialog->reject();
        }
    });
    auto result=symbolDialog(nullptr,s,action);
    if (issue) std::rethrow_exception(issue);
    CHECK(opened);
    return result;
}

template <typename T> T *field(QDialog &dialog, QString name) {
    for (auto *widget : dialog.findChildren<T*>())
        if (widget->accessibleName()==name) return widget;
    throw std::runtime_error(name.toStdString());
}
QPushButton *button(QDialog &dialog, QString name) {
    for (auto *widget : dialog.findChildren<QPushButton*>())
        if (widget->text().startsWith(name)) return widget;
    throw std::runtime_error(name.toStdString());
}

void longSources() {
    auto s=shot();
    auto &doc=s.project.doc;
    doc.length=MaxFrames;
    s.select({0,12000,0});
    auto source=modal(s,SymbolAction::New,[](QDialog &dialog){
        auto *length=field<QSpinBox>(dialog,"Source length");
        CHECK(length->maximum()==MaxFrames);
        length->setValue(60001);
        button(dialog,"Create and edit")->click();
    });
    CHECK(!source.isEmpty() && s.row().instance.start==12000);
    const auto *clip=doc.symbol(source);
    CHECK(clip && clip->scene.length==60001 && clip->scene.layers.first().at(60000));
    auto &ink=doc.symbols.first().scene.layers.first();
    paint(ink,Qt::red);
    ink.motion.tracks[PositionX].keys={{0,{0,Ease::Hold}},{60000,{20}}};
    CHECK(doc.image(72000).pixelColor(34,13)==Qt::red);
    CHECK(doc.image(72001).pixelColor(14,13)==Qt::red);
    modal(s,SymbolAction::Settings,[](QDialog &dialog){
        auto *start=field<QSpinBox>(dialog,"Scene start");
        auto *offset=field<QSpinBox>(dialog,"Source frame");
        CHECK(start->maximum()==MaxFrames && offset->maximum()==60001);
        start->setValue(15001);
        offset->setValue(60001);
        field<QComboBox>(dialog,"Playback")->setCurrentIndex(int(Playback::Freeze));
        CHECK(field<QSlider>(dialog,"Preview frame")->maximum()==MaxFrames-1);
        button(dialog,"Apply")->click();
    });
    CHECK(s.row().instance.start==15000 && s.row().instance.offset==60000);
    CHECK(doc.image(14999).pixelColor(14,13).alpha()==0);
    CHECK(doc.image(MaxFrames-1).pixelColor(34,13)==Qt::red);
    CHECK(s.history(true) && s.row().instance.start==12000 && s.row().instance.offset==0);
}

void dialogs() {
    auto s=shot();
    modal(s,SymbolAction::Library,[&](QDialog &dialog){
        CHECK(!button(dialog,"Edit source")->isEnabled() && button(dialog,"New symbol")->isEnabled());
        dialog.reject();
    });
    CHECK(!s.dirty());
    auto source=modal(s,SymbolAction::New,[](QDialog &dialog){
        auto *rate=field<QSpinBox>(dialog,"Source frame rate");
        CHECK(rate->maximum()==MaxFps);
        rate->setValue(8);
        field<QSpinBox>(dialog,"Source length")->setValue(4);
        field<QLineEdit>(dialog,"Symbol name")->setText("Wing");
        button(dialog,"Create and edit")->click();
    });
    CHECK(!source.isEmpty() && source==s.row().instance.source);
    CHECK(s.project.doc.symbol(source)->fps==8);
    CHECK(symbolDialog(nullptr,s,SymbolAction::Edit)==source);
    auto edit=modal(s,SymbolAction::Library,[&](QDialog &dialog){
        CHECK(!button(dialog,"Remove")->isEnabled());
        field<QSlider>(dialog,"Preview frame")->setValue(3);
        button(dialog,"Edit source")->click();
    });
    CHECK(edit==source);
    s.select({0,10,0});
    modal(s,SymbolAction::Insert,[](QDialog &dialog){
        button(dialog,"Insert at frame 11")->click();
    });
    CHECK(uses(s.project.doc,source)==2);
    const auto initial=s.row().instance;
    modal(s,SymbolAction::Settings,[](QDialog &dialog) {
        auto *count=dialog.findChild<QLabel *>("symbolLinkedUses");
        CHECK(count && count->text()=="2 linked placements");
        auto *frame=field<QSpinBox>(dialog,"Source frame");
        CHECK(frame->height()>=40);
        const QPointF p(frame->rect().center());
        for (auto type:{QEvent::MouseButtonPress,QEvent::MouseButtonRelease}) {
            QMouseEvent e(type,p,p,p,Qt::LeftButton,type==QEvent::MouseButtonPress?Qt::LeftButton:Qt::NoButton,Qt::NoModifier);
            QApplication::sendEvent(frame,&e);
        }
        auto *pad=QApplication::activePopupWidget();
        CHECK(pad && pad->objectName()=="penPad");
        auto *two=pad->findChild<QPushButton *>("pen2");
        auto *apply=pad->findChild<QPushButton *>("penApply");
        CHECK(two && apply);
        two->click();
        apply->click();
        CHECK(frame->value()==2);
        dialog.reject();
    });
    CHECK(s.row().instance==initial);
    modal(s,SymbolAction::Settings,[](QDialog &dialog) {
        field<QSpinBox>(dialog,"Source frame")->setValue(3);
        field<QComboBox>(dialog,"Playback")->setCurrentIndex(int(Playback::Freeze));
        CHECK(!field<QComboBox>(dialog,"Timing")->isEnabled());
        button(dialog,"Apply")->click();
    });
    CHECK(s.row().instance.mode==Playback::Freeze && s.row().instance.offset==2);
    CHECK(s.history(true) && s.row().instance==initial);
}
}

int main(int argc,char **argv) {
    QApplication app(argc,argv);
    app.setStyle(QStyleFactory::create("Fusion"));
    try { artworkLinks(); selections(); linked(); group(); settings(); dialogs(); longSources(); }
    catch (const std::exception &e) {std::cerr<<e.what()<<'\n'; return 1;}
    return 0;
}
