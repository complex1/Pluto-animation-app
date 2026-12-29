#include "pose_panel.h"
#include <QtWidgets>
#include <iostream>
#include <stdexcept>

using namespace cel;
namespace {
#define CHECK(expr) do { if (!(expr)) throw std::runtime_error("Line " + std::to_string(__LINE__) + " " #expr); } while (false)

template <typename T=QPushButton>
T *control(QWidget &panel, const QString &name) {
    for (auto *w : panel.findChildren<T *>())
        if (w->accessibleName()==name && !w->isHidden()) return w;
    throw std::runtime_error("Missing control "+name.toStdString());
}

Document mouth() {
    auto doc=Document::create(false,{120,72},12,"Mouth",8);
    doc.sceneName="Mouth";
    doc.markers={{"Closed",0,1},{"Wide",1,2},{"Round",2,3},{"Smile",3,4},{"Sing",1,6,true},{"Laugh",3,8}};
    auto &drawings=doc.layers[0].drawings;
    drawings.clear();
    for (int i=0;i<doc.length;++i) {
        QImage image(doc.size,QImage::Format_ARGB32_Premultiplied);
        image.fill(Qt::transparent);
        QPainter p(&image);
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(QPen(QColor("#211628"),6));
        p.setBrush(QColor("#773752"));
        p.drawEllipse(QPointF(60,36),i==2 ? 12 : 35,1+(i*13)%25);
        p.end();
        auto d=doc.blankDrawing(i,i+1);
        d.artwork[0].pixels.importImage(image);
        drawings.append(d);
    }
    return doc;
}

Document host() {
    auto doc=Document::create(false,{240,140},24,"Duet",360);
    const auto clip=mouth();
    doc.symbols.append({"mouth",clip,clip.size,clip.fps});
    for (int i=0;i<2;++i) {
        Layer row{doc.nextId++,i ? "Second singer" : "First singer",true,false,{}};
        row.instance={"mouth",5,0,Playback::Freeze};
        doc.layers.append(row);
    }
    CHECK(doc.valid());
    return doc;
}

void markerDialogTest(QPushButton *launch, const std::function<void(QDialog &)> &check) {
    std::exception_ptr failed;
    bool shown=false;
    QObject guard;
    QTimer::singleShot(0,&guard,[&] {
        auto dialog=qobject_cast<QDialog *>(QApplication::activeModalWidget());
        try {
            CHECK(dialog);
            shown=true;
            check(*dialog);
            CHECK(!dialog->isVisible());
        } catch (...) {
            failed=std::current_exception();
            if (dialog) dialog->reject();
        }
    });
    launch->click();
    if (failed) std::rethrow_exception(failed);
    CHECK(shown);
}

void sourceActions() {
    Session s{Project{mouth(),{},0},{0,2,0},{},{},{},{}};
    PosePanel panel(s);
    panel.seek=[&](int f) {s.select({0,f,0}); panel.sync(true);};
    panel.sync(true);
    panel.resize(285,620);
    panel.show();
    QApplication::processEvents();
    CHECK(panel.width()==285);
    auto *add=control(panel,"Add marker");
    markerDialogTest(add,[](QDialog &dialog){ dialog.reject(); });
    CHECK(s.before.isEmpty());
    markerDialogTest(add,[](QDialog &dialog){
        auto *ok=dialog.findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Ok);
        auto *name=control<QLineEdit>(dialog,"Marker name");
        auto *loop=dialog.findChild<QCheckBox *>();
        auto *first=control<QSpinBox>(dialog,"First source frame");
        auto *last=control<QSpinBox>(dialog,"Last source frame");
        auto *preview=control<QSlider>(dialog,"Preview source frame");
        CHECK(!ok->isEnabled() && first->value()==3 && last->value()==3 && !loop->isEnabled());
        name->setText("  cLOsed  ");
        CHECK(!ok->isEnabled());
        name->setText("  Calling  ");
        last->setValue(7);
        CHECK(ok->isEnabled() && loop->isEnabled() && preview->minimum()==3 && preview->maximum()==7);
        preview->setValue(7);
        loop->click();
        ok->click();
    });
    const auto &markers=s.project.doc.markers;
    CHECK(s.before.size()==1 && markers.size()==7);
    CHECK((markers.last()==FrameMarker{"Calling",2,7,true}));
    markerDialogTest(control(panel,"Edit selected marker"),[](QDialog &dialog){
        auto *last=control<QSpinBox>(dialog,"Last source frame");
        last->setValue(1);
        CHECK(!dialog.findChild<QCheckBox *>()->isEnabled());
        control<QLineEdit>(dialog,"Marker name")->setText("Quiet");
        dialog.accept();
    });
    CHECK((markers.last()==FrameMarker{"Quiet",0,1,false}));
    CHECK(s.target.frame==0);
    control<QAbstractButton>(panel,"Go to marker Round")->click();
    CHECK(s.target.frame==2 && s.before.size()==2);
    control(panel,"Remove selected marker")->click();
    CHECK(markers.size()==6 && markers[2].name=="Smile");
    CHECK(s.history(true) && markers[2].name=="Round");
    panel.sync(true);
    s.project.doc.length=3;
    panel.seek(7);
    CHECK(!add->isEnabled());
    control<QAbstractButton>(panel,"Go to marker Laugh")->click();
    CHECK(s.target.frame==3);
}

void hostActions() {
    Session s{Project{host(),{},0},{0,0,0},{},{},{},{}};
    PosePanel panel(s);
    auto &doc=s.project.doc;
    QString message;
    panel.notice=[&](QString text){ message=text; };
    panel.changed=[&]{ panel.sync(false); };
    panel.chooseRow=[&](int row){ s.select({row,s.target.frame,0}); panel.sync(false); };
    panel.seek=[&](int f){ s.select({s.target.row,f,0}); panel.sync(false); };
    panel.resize(285,660);
    panel.show();
    QApplication::processEvents();
    auto *instances=control<QComboBox>(panel,"Symbol instance");
    CHECK(instances->count()==2 && instances->currentIndex()==-1);
    instances->activated(0);
    CHECK(s.target.row==1 && instances->currentIndex()==0);
    auto *round=control<QAbstractButton>(panel,"Use pose Round");
    CHECK(!round->isEnabled());
    panel.applyMarker(2);
    CHECK(s.before.isEmpty());
    panel.seek(24);
    CHECK(round->isEnabled());
    round->click();
    CHECK(s.before.size()==1 && doc.layers[1].instance.time.value(24).begin==2);
    CHECK(doc.layers[2].instance.time.isEmpty() && doc.symbols[0].scene.markers.size()==6);
    round->click();
    CHECK(s.before.size()==1);
    panel.seek(16);
    auto *sing=control<QAbstractButton>(panel,"Use pose Sing");
    auto *pins=panel.favoriteBar();
    control(panel,"Pin Sing")->click();
    CHECK(!pins->isHidden() && control(*pins,"Apply Sing 10f → 8f · F25")->isEnabled());
    CHECK(doc.layers[1].instance.time.size()==1);
    sing->click();
    CHECK(message.contains("25") && doc.layers[1].instance.time.size()==2);
    CHECK(actionFrame(s.row().instance,24)==2);
    auto *prev=control(panel,"Previous Time key");
    auto *next=control(panel,"Next Time key");
    auto *remove=control(panel,"Remove the pose at this Time key");
    next->click();
    CHECK(s.target.frame==24 && !next->isEnabled() && remove->isEnabled());
    remove->click();
    CHECK(s.row().instance.time.value(25).endpoint && !remove->isEnabled());
    next->click();
    CHECK(s.target.frame==25);
    prev->click();
    CHECK(s.target.frame==16 && !prev->isEnabled());
    panel.seek(359);
    sing->click();
    CHECK(doc.length==369 && s.row().instance.time.lastKey()==368 && message.contains("369"));
    CHECK(s.history(true) && doc.length==360);
    instances->activated(1);
    CHECK(s.target.row==2 && s.row().instance.time.isEmpty());
    doc.layers[2].locked=true;
    panel.sync(false);
    panel.applyMarker(2);
    CHECK(!round->isEnabled() && s.row().instance.time.isEmpty());
    doc.layers[2].locked=false;
    doc.symbols[0].scene.length=3;
    panel.sync(false);
    panel.applyMarker(4);
    CHECK(s.row().instance.time.isEmpty());
    doc.layers[2].name=QString(120,'M');
    doc.symbols[0].scene.sceneName=QString(120,'W');
    doc.symbols[0].scene.markers[0].name=QString(64,'W');
    doc.length=MaxFrames;
    panel.seek(MaxFrames-1);
    panel.applyMarker(0);
    QApplication::processEvents();
    CHECK(s.row().instance.time.lastKey()==MaxFrames-1 && panel.width()==285);
}
void splitWindow() {
    Session s{Project{host(),{},0},{1,0,0},{},{},{},{}};
    auto &doc=s.project.doc;
    auto &inst=doc.layers[1].instance;
    const auto &markers=doc.symbols.at(0).scene.markers;
    CHECK(placeTime(inst,markers[4],8,12,24));
    CHECK(placeTime(inst,markers[1],70,12,24));
    inst.inFrame=12;
    inst.outFrame=42;
    doc.length=38;
    PosePanel panel(s);
    panel.seek=[&](int f){s.select({1,f,0});panel.sync(false);};
    panel.show();
    auto *previous=control(panel,"Previous Time key");
    auto *next=control(panel,"Next Time key");
    next->click();
    CHECK(s.target.frame==17 && !next->isEnabled() && !previous->isEnabled());
    CHECK(!control(panel,"Remove the pose at this Time key")->isEnabled());
    panel.removeTime();
    CHECK(s.before.isEmpty());
    panel.seek(37);
    panel.applyMarker(4);
    CHECK(doc.length==42);
    panel.seek(80);
    previous->click();
    CHECK(s.target.frame==37);
    panel.seek(42);
    panel.applyMarker(2);
    CHECK(s.before.size()==1);
}
}
int main(int argc,char **argv) {
    QApplication app(argc,argv);
    try {
        sourceActions();
        hostActions();
        splitWindow();
        std::cout<<"Source markers, timed poses, paired keys, split windows and undo passed.\n";
    } catch (const std::exception &error) {
        std::cerr<<error.what()<<'\n';
        return 1;
    }
}
