#include "live_liquify.h"
#include "liquify.h"
#include <QtWidgets>
#include <algorithm>
#include <iostream>
#include <stdexcept>

using namespace cel;
#define CHECK(expr) do {if (!(expr)) throw std::runtime_error("Line "+std::to_string(__LINE__)+" " #expr);} while (false)

namespace {
constexpr QSize page{240,160};
constexpr QPointF from{98,80},to{133,80};

struct Studio {
    Session s;
    QWidget host;
    LiveLiquify ui{s,&host};
    QTransform view;
    std::optional<Document> preview;
    QImage mask;
    bool rest=false,editable=true;

    explicit Studio(bool alphaLocked=false) {
        auto d=Document::create(false,page,24,"Ripples",24);
        auto &row=d.layers[0];
        auto &art=row.drawings[0].artwork[0];
        // Local color coordinates plus a high-frequency pattern make both
        // reversed drag directions and resampling differences observable.
        QImage image(page,QImage::Format_ARGB32_Premultiplied);
        for (int y=0;y<page.height();++y)
            for (int x=0;x<page.width();++x)
                image.setPixel(x,y,qPremultiply(qRgba(x,y,(x/4+y/4)%2*255,alphaLocked?x:255)));
        art.pixels.importImage(image);
        art.alphaLocked=alphaLocked;
        CHECK(row.split(12,d.nextId++));
        row.motion.tracks[Rotation].base=90;
        row.motion.tracks[PositionX].base=9;
        row.motion.tracks[ScaleY].base=75;
        CHECK(d.valid());
        s.project.doc=std::move(d);
        s.select({0,3,0});
        view.translate(560,100);
        view.scale(-2.,2.);
        ui.selectionMask=[this]{return mask;};
        ui.editingRest=[this]{return rest;};
        ui.canEditAt=[this](QPointF){return editable;};
        ui.artworkTransform=[this]{
            const auto &doc=s.project.doc;
            return worldTransform(doc,page,s.target.row,s.target.frame)*view;
        };
        ui.prepare=[]{};
        ui.preview=[this](const Document *doc){if (doc) preview=*doc;else preview.reset();};
        ui.commit=[this](Document next){
            CHECK(!preview);
            CHECK(s.commit(std::move(next),s.target));
            ui.sync();
            return true;
        };
        ui.open();
        ui.resize(270,615);
        host.resize(ui.size());
        host.show();
        QApplication::processEvents();
        CHECK(!ui.isWindow() && !QApplication::activeModalWidget());
        click("Push");
        get<QSpinBox>("Size")->setValue(100);
        get<QSpinBox>("Hardness")->setValue(45);
        get<QSpinBox>("Intensity")->setValue(75);
    }

    template<class T> T *get(const char *control) {
        auto *widget=ui.findChild<T *>("liquify"+QString::fromUtf8(control));
        CHECK(widget);
        return widget;
    }
    void click(const char *id) {
        auto *button=get<QAbstractButton>(id);
        CHECK(button->isVisible() && button->isEnabled());
        button->click();
        CHECK(!QApplication::activeModalWidget());
    }
    QImage pixels() const {return s.artwork()->pixels.tiles.value(0);}
    QPointF screen(QPointF p) const {return ui.artworkTransform().map(p);}
    bool start(QPointF p=from,double pressure=1) {
        ui.pointer(screen(p),pressure);
        return ui.press(screen(p),view,{});
    }
    void move(QPointF p,bool final=false,double pressure=1) {
        ui.pointer(screen(p),pressure);
        ui.move(screen(p),view,{},final);
    }
    void push(double pressure=1) {
        CHECK(start(from,pressure));
        move(to,false,pressure);
        move(to,true,0);
        CHECK(!preview);
    }
    void seek(int frame) {
        s.select({0,frame,0});
        ui.sync();
    }
    void history(bool undo=true) {
        CHECK(s.history(undo));
        ui.sync();
    }
    QImage overlay() {
        QImage image(640,560,QImage::Format_ARGB32_Premultiplied);
        image.fill(Qt::transparent);
        QPainter p(&image);
        ui.overlay(p,view);
        return image;
    }
};

void splitHold() {
    Studio a;
    const auto initial=a.s.project.doc.image(0);
    a.click("Split");
    CHECK(a.s.drawing()->begin==3 && a.s.drawing()->end==12 && !a.get<QAbstractButton>("Split")->isVisible());
    a.push();
    CHECK(a.s.project.doc.image(0)==initial && a.s.project.doc.image(3)!=initial);
    a.history();
    CHECK(a.s.drawing()->begin==3 && a.s.project.doc.image(3)==initial);
    a.history();
    CHECK(a.s.drawing()->begin==0 && !a.s.dirty());
}

void gestures() {
    Studio a;
    CHECK(!a.get<QSlider>("SizeSlider")->isVisible());
    CHECK(a.get<QSpinBox>("Intensity")->accessibleName()=="Strength");
    CHECK(a.get<QWidget>("SizePenRow")->isVisible());
    const auto original=a.pixels();
    const auto frame=a.s.project.doc.image(3);
    const auto empty=a.overlay();
    a.click("Grid");
    CHECK(a.overlay()!=empty && a.s.project.doc.image(3)==frame);
    a.click("Grid");
    a.ui.pointer(a.screen(from),1);
    CHECK(a.overlay()!=empty);
    a.ui.pointer(std::nullopt,0);
    CHECK(a.overlay()==empty);
    CHECK(a.start());
    a.move(from,true);
    CHECK(!a.preview && a.s.before.isEmpty());
    CHECK(a.start());
    a.move(to);
    CHECK(a.preview && a.preview->image(3)!=frame && a.s.project.doc.image(3)==frame);
    a.click("Cancel");
    CHECK(!a.preview && !a.s.dirty() && a.pixels()==original);
    a.push();
    const auto bent=a.pixels();
    CHECK(a.s.before.size()==1 && a.s.target.frame==3 && a.s.dirty());
    CHECK(qRed(bent.pixel(116,80))<qRed(original.pixel(116,80)));
    CHECK(a.s.project.doc.image(3)!=frame && a.s.project.doc.image(12)==frame);
    a.history();
    CHECK(a.pixels()==original && !a.s.dirty());
    a.history(false);
    CHECK(a.pixels()==bent);
    a.seek(9);
    auto *compare=a.get<QAbstractButton>("Original");
    CHECK(compare->isEnabled());
    compare->pressed();
    CHECK(a.preview && a.preview->image(9)==frame && a.pixels()==bent);
    compare->released();
    CHECK(!a.preview && a.s.before.size()==1);
    a.click("Reset");
    CHECK(a.pixels()==original && a.s.before.size()==2);
    a.history();
    CHECK(a.pixels()==bent);
    // Reconstruct depends on the original displacement field surviving
    // project undo, not just the snapshot of the deformed pixels.
    a.click("Reconstruct");
    a.get<QSpinBox>("Size")->setValue(210);
    a.get<QSpinBox>("Hardness")->setValue(100);
    a.get<QSpinBox>("Intensity")->setValue(100);
    CHECK(a.start({116,80}));
    a.move({116,80},true);
    CHECK(a.pixels()==original && a.s.before.size()==2 && a.s.after.isEmpty());
}

void sampling() {
    Studio a;
    auto *filter=a.get<QComboBox>("Filter");
    filter->setCurrentIndex(int(LiquifyFilter::Nearest));
    CHECK(a.s.before.isEmpty());
    auto *pressure=a.get<QAbstractButton>("Pressure");
    if (!pressure->isChecked()) pressure->click();
    a.push(.25);
    const int light=qRed(a.pixels().pixel(116,80));
    a.history();
    a.click("Pressure");
    a.push(.25);
    const auto nearest=a.pixels();
    CHECK(qRed(nearest.pixel(116,80))<light && light<116);
    filter->setCurrentIndex(int(LiquifyFilter::Bicubic));
    const auto smooth=a.pixels();
    CHECK(smooth!=nearest && a.s.before.size()==2);
    a.history();
    CHECK(a.pixels()==nearest && filter->currentIndex()==int(LiquifyFilter::Nearest));
    a.history(false);
    CHECK(a.pixels()==smooth && filter->currentIndex()==int(LiquifyFilter::Bicubic));
    a.click("Reset");
    CHECK(!a.get<QAbstractButton>("Reset")->isEnabled());
}

void selection() {
    Studio a(true);
    a.mask=QImage(page,QImage::Format_Alpha8);
    a.mask.fill(0);
    for (int y=0;y<page.height();++y) std::fill_n(a.mask.scanLine(y),120,255);
    const auto mask=a.mask.copy(),original=a.pixels();
    a.ui.sync();
    a.push();
    const auto first=a.pixels();
    CHECK(first!=original && a.mask==mask);
    for (int y=0;y<page.height();++y)
        for (int x=0;x<page.width();++x) {
            CHECK(qAlpha(first.pixel(x,y))==qAlpha(original.pixel(x,y)));
            if (x>=120) CHECK(first.pixel(x,y)==original.pixel(x,y));
        }
    a.mask.invertPixels(QImage::InvertRgba);
    a.ui.sync();
    a.click("Clockwise");
    CHECK(a.start({140,80}));
    a.move({140,80},true);
    CHECK(a.pixels()!=first);
    a.click("Reset");
    CHECK(a.pixels()==first);
}

void stationary() {
    Studio a;
    a.click("Clockwise");
    const auto original=a.pixels();
    CHECK(a.start() && a.preview);
    const auto tap=a.preview->image(3);
    QEventLoop wait;
    QTimer::singleShot(160,&wait,&QEventLoop::quit);
    wait.exec();
    CHECK(a.preview && a.preview->image(3)!=tap && a.pixels()==original);
    CHECK(a.ui.cancel() && !a.preview && !a.s.dirty());
    a.click("Pinch");
    CHECK(a.start() && a.preview);
    a.move(from,true);
    CHECK(!a.preview && a.s.before.size()==1 && a.pixels()!=original);
    a.click("Expand");
    CHECK(a.start());
    a.move(from,true);
    CHECK(a.s.before.size()==2);
}

void guards() {
    Studio a;
    const auto original=a.pixels();
    a.editable=false;
    CHECK(!a.start());
    a.editable=true;
    auto &doc=a.s.project.doc;
    doc.layers[0].locked=true;
    a.ui.sync();
    CHECK(!a.start());
    doc.layers[0].locked=false;
    doc.layers[0].mesh=gridMesh(QRectF({},page),2,2);
    a.ui.sync();
    CHECK(!a.start());
    a.rest=true;
    a.ui.sync();
    CHECK(a.start());
    a.move(to);
    CHECK(a.preview);
    a.seek(14);
    CHECK(!a.preview && a.s.before.isEmpty() && a.pixels()==original);
    const auto commit=a.ui.commit;
    a.ui.commit=[](Document){return false;};
    a.push();
    CHECK(!a.s.dirty() && a.pixels()==original);
    a.ui.commit=commit;
    a.push();
    const auto changed=a.pixels();
    CHECK(changed!=original && a.s.before.size()==1);
    a.seek(0);
    CHECK(a.pixels()==original);
    a.push();
    CHECK(a.pixels()==changed && a.s.before.size()==2);
    a.click("Reset");
    CHECK(a.pixels()==original);
    a.seek(14);
    CHECK(a.pixels()==changed);
    CHECK(a.start());
    a.move(to);
    a.ui.closeTool();
    CHECK(!a.preview && a.pixels()==changed && a.s.before.size()==3);
}
}

int main(int argc,char **argv) {
    QApplication app(argc,argv);
    QStandardPaths::setTestModeEnabled(true);
    try {
        splitHold();
        gestures();
        sampling();
        stationary();
        selection();
        guards();
        return 0;
    } catch (const std::exception &e) {
        std::cerr<<e.what()<<'\n';
        return 1;
    }
}
