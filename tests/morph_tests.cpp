#include "morph_editor.h"
#include "graphic_tools.h"
#include "canvas.h"
#include <QtWidgets>
#include <iostream>

using namespace cel;
namespace {
#define CHECK(expr) do { if (!(expr)) throw std::runtime_error("Line "+std::to_string(__LINE__)+" " #expr); } while (false)
Document fixture(bool animated=true) {
    auto doc=Document::create(false,{400,240},24,"Curves",48);
    Layer row{doc.nextId++,"Vector",true,false,{}};
    VectorShape arc;
    arc.path.moveTo(60,185);
    arc.path.cubicTo(98,75,145,75,175,185);
    arc.stroke=Qt::red;
    arc.width=8;
    VectorShape line;
    line.path.moveTo(10,30);
    line.path.lineTo(385,30);
    line.width=6;
    row.vectorArt=VectorArt{{line,arc}};
    if (animated) {
        for (int i=0;i<4;++i) {
            const QPointF p=arc.path.elementAt(i);
            row.morph[{1,i}]={{0,{p,Ease::Linear}},{20,{p+QPointF(190,0),Ease::Hold}},
                              {36,{p+QPointF(10,0),Ease::Sine}}};
        }
    }
    doc.layers.prepend(row);
    return doc;
}
void animation() {
    auto doc=fixture();
    auto &row=doc.layers[0];
    CHECK(doc.valid());
    const auto keys=row.morph;
    CHECK(morphFrames(keys)==QVector<int>({0,20,36}));
    const auto track=keys.first();
    CHECK(pointAt(track,-1)==QPointF(60,185) && pointAt(track,10)==QPointF(155,185));
    CHECK(pointAt(track,35)==QPointF(250,185) && pointAt(track,99)==QPointF(70,185));
    CHECK(row.graphicBounds(20).right()>360);
    CHECK(doc.image(20).pixelColor(365,185)==Qt::red);
    CHECK(doc.image(20).pixelColor(60,185).alpha()==0);
    CHECK(doc.image(10).pixelColor(155,185)==Qt::red);
    CHECK(doc.imageAtSize(10,{800,480}).pixelColor(310,370)==Qt::red);
    auto nested=Document::create(false,doc.size,24,"Nested",48);
    nested.symbols.append({"arc",doc,doc.size,doc.fps});
    Layer placement{nested.nextId++,"Arc",true,false,{}};
    placement.instance.source="arc";
    nested.layers.prepend(placement);
    CHECK(nested.valid() && nested.image(20)==doc.image(20));
    CHECK(nested.imageAtSize(14,{800,480})==doc.imageAtSize(14,{800,480}));
    const auto encoded=encodeMorph(keys);
    CHECK(decodeMorph(*row.vectorArt,encoded)==keys);
    auto bad=encoded;
    bad.append(encoded.first());
    CHECK(!decodeMorph(*row.vectorArt,bad));
    for (auto key : {QJsonArray{-1,0,0,1},QJsonArray{1,"x",0,1},QJsonArray{1,0,0,12},QJsonArray{1,1.e7,0,0}})
        CHECK(!decodeMorph(*row.vectorArt,{{QJsonArray{0,1,QJsonArray{key}}}}));
    row.morph[{1,7}]=track;
    CHECK(!doc.valid());
    row.morph=keys;
    row.morph.first().insert(MaxFrames-1,{{30,43}});
    CHECK(doc.extent()==MaxFrames);
    row.morph.first().insert(MaxFrames,{{30,43}});
    CHECK(!doc.valid());
}
void persistence() {
    auto doc=fixture();
    auto &row=doc.layers[0];
    row.reveal={1,10,false,false};
    row.motion.tracks[PositionY].keys={{0,Key{-8}},{12,Key{12}}};
    Session s{Project{doc,{},0},{0,13,0},{},{},{},{}};
    QString why;
    CHECK(separatePaths(s,why) && s.row().morph.isEmpty());
    for (int f : {3,8,15,20,37}) CHECK(s.project.doc.image(f)==doc.image(f));
    CHECK(compactPaths(s,why) && s.row().morph==row.morph);
    CHECK(s.history(true) && s.history(true) && s.row().morph==row.morph);
    QTemporaryDir dir;
    CHECK(dir.isValid() && save(dir.path(),s.project,why));
    auto loaded=load(dir.path(),why);
    CHECK(loaded && !loaded->legacy && loaded->doc.layers[0].morph==row.morph);
    for (int f=0;f<doc.length;++f) CHECK(loaded->doc.image(f)==doc.image(f));
}
void editor() {
    Session s{Project{fixture(false),{},0},{0,10,0},{},{},{},{}};
    QString why;
    auto change=[&](bool accept,bool freeze) {
        QTimer::singleShot(0,[=]{
            auto *dlg=qobject_cast<QDialog *>(QApplication::activeModalWidget());
            auto button=[&](const QString &name){return dlg->findChild<QPushButton *>(name);};
            if (freeze) button("freezeMorph")->click();
            else {
                auto *x=dlg->findChild<QDoubleSpinBox *>("morphX");
                x->setValue(104);
                button("keyAll")->click();
                button("deletePose")->click();
                dlg->findChild<QSpinBox *>("morphFrame")->setValue(15);
                x->setValue(95);
                dlg->findChild<QSpinBox *>("morphDestination")->setValue(20);
                button("movePose")->click();
            }
            if (accept) button("accent")->click(); else dlg->reject();
        });
        return editMorph(nullptr,s,why);
    };
    CHECK(!change(false,false) && !s.dirty() && s.row().morph.isEmpty());
    CHECK(change(true,false) && s.target.frame==19 && s.before.size()==1);
    CHECK(s.row().morph.size()==4 && morphFrames(s.row().morph)==QVector<int>({0,19}));
    const auto pose=s.project.doc.image(19);
    CHECK(change(true,true) && s.row().morph.isEmpty() && s.project.doc.image(19)==pose);
    CHECK(s.history(true) && !s.row().morph.isEmpty() && s.history(true) && s.row().morph.isEmpty());
    QTimer::singleShot(0,[]{
        auto *dlg=qobject_cast<QDialog *>(QApplication::activeModalWidget());
        dlg->findChild<QDoubleSpinBox *>("morphX")->setValue(118);
        dlg->accept();
    });
    CHECK(editMorph(nullptr,s,why));
    // Only the edited endpoint and its outgoing control move.
    CHECK(s.row().morph.size()==2 && s.row().morph.contains({1,0}) && s.row().morph.contains({1,1}));
    CHECK(s.row().vectorAt(10).shapes.last().path.elementAt(0).x==118);
    CHECK(s.row().vectorAt(10).shapes.last().path.elementAt(2).x==145);
    s.project.doc.layers[0].locked=true;
    CHECK(!editMorph(nullptr,s,why) && !why.isEmpty());
}
void cut() {
    Session s{Project{fixture(),{},0},{0,20,0},{},{},{},{}};
    Canvas canvas(s);
    canvas.resize(460,300);
    canvas.tool=Tool::Eraser;
    canvas.eraserSize=24;
    canvas.changed=canvas.prepare=canvas.monitor=[]{};
    auto erase=[&](QPointF at){
        const auto pos=canvas.sceneTransform().map(at);
        for (auto type : {QEvent::MouseButtonPress,QEvent::MouseButtonRelease}) {
            QMouseEvent event(type,pos,pos,pos,Qt::LeftButton,type==QEvent::MouseButtonPress ?
                              Qt::LeftButton : Qt::NoButton,Qt::NoModifier,Qt::MouseEventNotSynthesized);
            QApplication::sendEvent(&canvas,&event);
        }
    };
    erase({175,30});
    CHECK(s.before.size()==1 && s.row().vectorArt->shapes.size()==3);
    CHECK(s.row().morph.contains({2,0}) && s.project.doc.image(20).pixelColor(365,185)==Qt::red);
    CHECK(s.project.doc.image(20).pixelColor(175,30).alpha()==0);
    const auto keys=s.row().morph;
    const auto intact=*s.row().vectorArt;
    erase({365,185});
    CHECK(s.before.size()==2 && s.row().morph==keys && s.row().vectorArt->shapes.size()==3);
    CHECK(!s.row().vectorArt->shapes.last().hiddenSegments.isEmpty());
    CHECK(s.project.doc.image(20).pixelColor(365,185).alpha()==0);
    CHECK(s.project.doc.image(0).pixelColor(175,185).alpha()==0);
    CHECK(s.history(true) && s.row().morph==keys && *s.row().vectorArt==intact);
    CHECK(s.project.doc.image(20).pixelColor(365,185)==Qt::red);
    canvas.wholePathEraser=true;
    erase({365,185});
    CHECK(s.before.size()==2 && s.row().morph.isEmpty() && s.row().vectorArt->shapes.size()==2);
    CHECK(s.history(true) && s.history(true) && s.row().morph.contains({1,0}));
}
}
int main(int argc,char **argv) {
    QApplication app(argc,argv);
    try {
        animation(); persistence(); editor(); cut();
        std::cout<<"Morph interpolation, rendering, editing, persistence, cut and undo passed\n";
    } catch(const std::exception &e) {std::cerr<<e.what()<<'\n';return 1;}
}
