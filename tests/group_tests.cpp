#include "group.h"
#include "motion_handles.h"
#include <QtWidgets>
#include <iostream>
#include <stdexcept>

using namespace cel;
namespace {
#define CHECK(expr) do { if (!(expr)) throw std::runtime_error("Line " + std::to_string(__LINE__) + " " #expr); } while (false)

Document shot() {
    auto d=Document::create(false,{96,64},12);
    d.layers[0].drawings.clear();
    for (int i=0;i<3;++i) {
        auto drawing=d.blankDrawing(i,i+1);
        QImage sheet(d.size,QImage::Format_ARGB32_Premultiplied);
        sheet.fill(Qt::transparent);
        QPainter p(&sheet);
        p.fillRect(8,12,9,9,QColor::fromHsv(i*110,220,245));
        p.end();
        drawing.artwork.first().pixels.importImage(sheet);
        d.layers[0].drawings.append(drawing);
    }
    d.layers[0].motion.tracks[PositionX].keys={{0,{0}},{2,{10}}};
    d.layers[0].motion.tracks[Opacity].keys={{0,{100}},{2,{50}}};
    CHECK(d.valid());
    return d;
}
QSet<int> ids(const Document &d) {
    QSet<int> result;
    for (const auto &x : d.layers[0].drawings) result.insert(x.id);
    return result;
}
void playback() {
    auto original=shot();
    const auto plan=loopDrawings(original,ids(original));
    CHECK(plan.doc && plan.row==0);
    auto d=*plan.doc;
    CHECK(d.layers[0].stack.group && d.layers[1].stack.depth==1);
    CHECK(groupRange(d,0)==*d.layers[0].playback);
    for (int f=0;f<d.length;++f) {
        CHECK(layerFrame(d,0,f)==f && layerFrame(d,1,f)==f%3);
        CHECK(d.image(f)==original.image(f%3));
        CHECK(evaluate(d,f)==evaluate(original,f%3));
        CHECK(worldTransform(d,d.size,1,f).dx()==5*(f%3));
    }
    CHECK(layerFrame(d,1,d.length)<0);
    d.layers[0].playback->mode=Playback::PingPong;
    for (int f=0;f<24;++f) CHECK(d.image(f)==original.image(2-std::abs(2-f%4)));
    d.layers[0].motion.tracks[PositionY].keys={{0,{0}},{20,{20}}};
    CHECK(worldTransform(d,d.size,1,11).dy()==11 && worldTransform(d,d.size,1,11).dx()==5);
    d.layers[0].motion={};
    d.layers[0].playback->until=5;
    CHECK(d.image(4)==original.image(0) && d.image(5)==original.image(5));
    d.layers[0].playback->until=0;
    CHECK(d.image(5)==original.image(1));
    d.layers[0].playback->mode=Playback::Once;
    CHECK(d.image(3)==original.image(3) && evaluate(d,3).isEmpty());
    d.layers[0].playback=GroupPlayback{1,2,0,Playback::PingPong};
    CHECK(evaluate(d,0).isEmpty() && d.image(30)==original.image(1));
    d.layers[0].playback.reset();
    CHECK(groupRange(d,0).begin==0 && groupRange(d,0).end==3);
    for (int f=0;f<10;++f) CHECK(d.image(f)==original.image(f));
    d.layers[1].playback=GroupPlayback{};
    CHECK(!d.valid());
    d.layers[1].playback.reset();
    for (auto bad : {GroupPlayback{2,2},GroupPlayback{1,3,1},GroupPlayback{-1,3},
                     GroupPlayback{1,MaxFrames+1},GroupPlayback{0,2,0,Playback::Freeze}}) {
        d.layers[0].playback=bad;
        CHECK(!d.valid());
    }
}

void selection() {
    auto d=shot();
    auto &drawings=d.layers[0].drawings;
    drawings[2].begin=10;
    drawings[2].end=12;
    const auto plan=loopDrawings(d,{drawings[1].id});
    CHECK(plan.doc && plan.doc->layers.size()==3);
    CHECK(plan.doc->layers[0].playback->until==10);
    CHECK(plan.doc->layers[2].id==d.layers[0].id);
    for (int f=0;f<12;++f)
        CHECK(plan.doc->image(f)==d.image(f>0 && f<10 ? 1 : f));
    CHECK(!loopDrawings(d,{drawings[0].id,drawings[2].id}).doc);
    CHECK(!loopDrawings(d,{999}).doc && !loopDrawings(d,{}).doc);
    d.layers[0].locked=true;
    CHECK(!loopDrawings(d,ids(d)).doc);
    d.layers[0].locked=false;
    d.layers[0].stack.clipped=true;
    CHECK(!loopDrawings(d,ids(d)).doc);
}

void nested() {
    auto original=shot();
    auto d=*loopDrawings(original,ids(original)).doc;
    Layer outer{d.nextId++,"Outer",true,false,{}};
    outer.stack.group=true;
    outer.playback=GroupPlayback{0,7,0,Playback::PingPong};
    for (auto &layer : d.layers) ++layer.stack.depth;
    d.layers.prepend(outer);
    CHECK(d.valid());
    for (int f=0;f<36;++f) {
        const int local=(6-std::abs(6-f%12))%3;
        CHECK(layerFrame(d,2,f)==local && d.image(f)==original.image(local));
    }
    // Nested group clocks drive linked instances before symbol timing.
    Symbol linked{"linked",original,original.size,original.fps};
    linked.scene.length=3;
    d.symbols.append(linked);
    auto &child=d.layers[2];
    child.drawings.clear();
    child.motion={};
    child.instance.source="linked";
    child.instance.mode=Playback::Once;
    CHECK(d.valid());
    for (int f=0;f<36;++f)
        CHECK(d.image(f)==original.image(layerFrame(d,2,f)));
    QTemporaryDir dir;
    Project project{d,{},0};
    QString error;
    CHECK(save(dir.path(),project,error));
    const auto reopened=load(dir.path(),error);
    CHECK(reopened && !reopened->legacy && !reopened->recovered);
    for (int f=0;f<36;++f) CHECK(d.image(f)==reopened->doc.image(f));
    QFile file(dir.filePath("manifest.json"));
    CHECK(file.open(QIODevice::ReadOnly));
    auto data=QJsonDocument::fromJson(file.readAll()).object();
    file.close();
    auto scene=data["scenes"].toArray().first().toObject();
    auto layers=scene["layers"].toArray();
    auto row=layers[0].toObject();
    auto bad=row["playback"].toObject();
    bad["mode"]=999;
    row["playback"]=bad;
    layers[0]=row;
    scene["layers"]=layers;
    data["scenes"]=QJsonArray{scene};
    CHECK(file.open(QIODevice::WriteOnly) && file.write(QJsonDocument(data).toJson())>0);
    file.close();
    CHECK(!load(dir.path(),error));
}

void editing() {
    Session s{Project{shot(),{},0},{0,1,0},{},{},{},{}};
    auto apply=[](Playback mode,bool automatic,int end) {
        QTimer::singleShot(0,[=] {
            auto *d=qobject_cast<QDialog *>(QApplication::activeModalWidget());
            if (!d) return;
            d->findChild<QComboBox *>()->setCurrentIndex(int(mode));
            d->findChild<QCheckBox *>()->setChecked(automatic);
            for (auto *field : d->findChildren<QSpinBox *>())
                if (field->accessibleName()=="Play through" && !automatic) field->setValue(end);
            d->findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Ok)->click();
        });
    };
    apply(Playback::PingPong,false,15);
    CHECK(groupDialog(nullptr,s,ids(s.project.doc)) && s.row().playback->until==15);
    apply(Playback::Loop,true,0);
    CHECK(groupDialog(nullptr,s) && s.row().playback->until==0);
    s.select({1,8,0});
    MotionHandles h;
    CHECK(s.sourceFrame()==2 && !s.atSource() && !s.blocked().isEmpty());
    CHECK(!s.startStroke() && !s.edit(ExposureEdit::Add) && !h.begin(s,{},QPointF(2,3)));
    s.select({1,2,0});
    CHECK(s.atSource() && s.blocked().isEmpty() && s.drawing());
    CHECK(s.history(true) && s.row().playback->until==15);
    CHECK(s.history(true) && s.project.doc.layers.size()==1);
    CHECK(s.history(false) && s.history(false));
    s.select({0,2,0});
    QTimer::singleShot(0,[]{
        auto *d=qobject_cast<QDialog *>(QApplication::activeModalWidget());
        if (!d) return;
        for (auto *b : d->findChildren<QPushButton *>())
            if (b->text()=="Remove playback") return b->click();
        d->reject();
    });
    CHECK(groupDialog(nullptr,s) && !s.row().playback && s.project.doc.layers[1].drawings.size()==3);
}
}
int main(int argc,char **argv) {
    QApplication app(argc,argv);
    try {
        playback(); selection(); nested(); editing();
    } catch (const std::exception &error) {
        std::cerr<<error.what()<<'\n';
        return 1;
    }
    return 0;
}
