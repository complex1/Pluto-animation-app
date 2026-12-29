#include "color_studio.h"
#include "inline_color.h"
#include <QtWidgets>
#include <iostream>
#include <stdexcept>

using namespace cel;
namespace {
#define CHECK(expr) do { if (!(expr)) throw std::runtime_error("Line "+std::to_string(__LINE__)+" " #expr); } while (false)

struct Studio {
    QWidget dock;
    ColorStudio window{&dock};
    int calls=0;
    QColor primary,secondary;
    Studio() {
        window.changed=[this](QColor p,QColor s){primary=p;secondary=s;++calls;};
        dock.resize(272,684);
        auto *box=new QVBoxLayout(&dock);
        box->setContentsMargins(0,0,0,0);
        box->addWidget(&window);
        dock.show();
        QApplication::processEvents();
    }
    template<class T> T *find(const QString &name) {
        auto *item=window.findChild<T *>(name);
        CHECK(item);return item;
    }
    void spin(const QString &name,int n) {find<QSpinBox>(name)->setValue(n);}
    void click(const QString &name) {
        auto *button=find<QPushButton>(name);
        CHECK(button->isEnabled());
        button->click();
        QApplication::processEvents();
    }
    void point(const QString &name,QPointF a,QPointF b) {
        auto *w=find<QWidget>(name);
        auto send=[&](QEvent::Type type,QPointF p) {
            const auto pos=QPointF(w->width()*p.x(),w->height()*p.y());
            QMouseEvent event(type,pos,pos,pos,type==QEvent::MouseMove ? Qt::NoButton:Qt::LeftButton,
                              type==QEvent::MouseButtonRelease ? Qt::NoButton : Qt::LeftButton,Qt::NoModifier);
            QApplication::sendEvent(w,&event);
        };
        send(QEvent::MouseButtonPress,a);
        send(QEvent::MouseMove,b);
        send(QEvent::MouseButtonRelease,b);
        QApplication::processEvents();
    }
    void swatch(int from,int to, bool recent=false) {
        const auto position=[recent](int id){
            return QPointF((id%10+.5)/10.,(id/10+.5)/(recent?1.:3.));
        };
        point(recent?"colorRecents":"colorSwatches",position(from),position(to));
    }
    void setHex(QString text) {
        auto *field=find<QLineEdit>("colorHex");
        field->setText(text);field->setModified(true);field->editingFinished();
    }
    void save(const QString &id) {
        auto path=qEnvironmentVariable("CEL_COLOR_STUDIO_TEST_DIR");
        if (!path.isEmpty()) CHECK(window.grab().save(QDir(path).filePath(id+".png")));
    }
};
QJsonObject read(const QString &name) {
    QFile file(name);CHECK(file.open(QIODevice::ReadOnly));
    return QJsonDocument::fromJson(file.readAll()).object();
}
void compactPalette() {
    Studio ui;
    ui.find<QComboBox>("colorPalette")->setCurrentIndex(0);
    ui.click("colorPaletteTab");
    auto *grid=ui.find<QWidget>("colorSwatches");
    auto *recent=ui.find<QWidget>("colorRecents");
    auto checkSquare=[](QWidget *widget,QColor expected) {
        const auto image=widget->grab().toImage();
        QRect bounds;
        for (int y=0;y<image.height();++y)
            for (int x=0;x<image.width();++x)
                if (image.pixelColor(x,y)==expected) bounds|=QRect(x,y,1,1);
        const int side=qRound(10*image.devicePixelRatio());
        CHECK(bounds.size()==QSize(side,side));
    };
    checkSquare(grid,QColor("#FFF8E9"));
    ui.swatch(9,9);
    CHECK(ui.primary==QColor("#C9E992"));
    ui.swatch(10,10);
    CHECK(ui.primary==QColor("#D6B894"));
    checkSquare(recent,ui.primary);
    checkSquare(ui.find<QPushButton>("colorPrimary"),ui.primary);
    ui.window.setColors(QColor("#C0FFEE"),Qt::black);
    ui.swatch(24,24);
    CHECK(ui.window.paints().size()==25 && ui.window.paints().last().color==QColor("#C0FFEE"));
    ui.find<QComboBox>("colorPalette")->setCurrentIndex(2);
    ui.swatch(29,29);
    CHECK(ui.primary==QColor("#111D2C"));
    ui.save("compact-palette");
}
void picker() {
    Studio ui;
    auto &dialog=ui.window;
    CHECK(!dialog.isWindow() && !dialog.isModal() && ui.find<QPushButton>("colorPrimary")->height()==28);
    CHECK(dialog.width()==272);
    CHECK(ui.find<QScrollArea>("colorScroll")->horizontalScrollBar()->maximum()==0);
    bool picked=false,closed=false;
    dialog.pickRequested=[&]{picked=true;};
    dialog.closeRequested=[&]{closed=true;};
    ui.click("colorPick");ui.click("colorClose");
    CHECK(picked && closed && !dialog.secondarySelected());
    ui.click("colorRGB");
    CHECK(ui.find<QSpinBox>("colorBlue")->isVisible() && !ui.find<QSpinBox>("colorHue")->isVisible());
    ui.click("colorHSV");
    dialog.setColors(QColor("#ff7958"),QColor("#46284a"));
    CHECK(ui.calls==0);
    ui.save("studio");
    ui.spin("colorOpacity",50);
    CHECK(ui.primary.alpha()==128 && ui.secondary==QColor("#46284a"));
    auto *bar=ui.find<QSlider>("colorOpacityBar");
    bar->setSliderDown(true);
    bar->setValue(24);
    CHECK(dialog.dragging() && ui.primary.alpha()==61);
    CHECK(dialog.cancel() && !dialog.dragging() && ui.primary.alpha()==128 && !dialog.cancel());
    ui.click("colorSecondary");
    CHECK(dialog.secondarySelected());
    ui.setHex("#12345625");
    CHECK(ui.secondary==QColor(18,52,86,37) && ui.primary==QColor(255,121,88,128));
    ui.click("colorSwap");
    CHECK(ui.primary==QColor(18,52,86,37) && ui.secondary==QColor(255,121,88,128));
    ui.click("colorPrimary");
    CHECK(ui.find<QLineEdit>("colorHex")->text()=="#12345625");
    ui.setHex("ff0000");ui.spin("colorHue",120);
    CHECK(ui.primary==Qt::green);
    ui.spin("colorValue",0);ui.spin("colorHue",240);ui.spin("colorValue",100);
    CHECK(ui.primary==Qt::blue);
    ui.spin("colorSat",0);ui.spin("colorHue",60);ui.spin("colorSat",100);
    CHECK(ui.primary==Qt::yellow);
    ui.spin("colorGreen",0);
    CHECK(ui.primary==Qt::red);
    ui.point("colorField",{.5,.5},{.5,.5});
    CHECK(std::abs(ui.primary.red()-128)<=1 && std::abs(ui.primary.blue()-64)<=1);
    ui.click("colorClassic");
    ui.point("colorField",{.2,.5},{.8,.2});
    CHECK(ui.primary.red()>150 && ui.primary.blue()<65);
    ui.save("classic");
    const int width=dialog.width();
    ui.click("colorWheel");ui.click("colorCompact");
    CHECK(dialog.width()==width && !ui.find<QLineEdit>("colorHex")->isVisible());
    ui.save("compact");
    ui.dock.resize(250,410);
    QApplication::processEvents();
    CHECK(ui.find<QScrollArea>("colorScroll")->horizontalScrollBar()->maximum()==0);
    ui.save("narrow");
    ui.click("colorCompact");
    CHECK(ui.find<QLineEdit>("colorHex")->isVisible());
    for (int i=0;i<12;++i) dialog.setColors(QColor(i,40,70,27),QColor(Qt::red),true);
    ui.swatch(9,9,true);
    CHECK(ui.primary==QColor(2,40,70,27));
}
void embedded() {
    QWidget dock;
    InlineColor ui(&dock);
    ui.resize(236,274);
    dock.show();
    QApplication::processEvents();
    int previews=0,commits=0,picks=0;
    QColor last;
    ui.changed=[&](QColor c,bool final){
        if (final) ++commits;
        else ++previews;
        last=c;
        ui.setColor(c);
    };
    ui.pickRequested=[&]{++picks;};
    ui.setColor(QColor(3,32,49,17));
    CHECK(!ui.dragging() && !ui.isWindow() && ui.color()==QColor(3,32,49,17) && !commits);
    auto *alpha=ui.findChild<QSlider *>("inlineAlphaBar");
    CHECK(alpha);
    alpha->setSliderDown(true);
    alpha->setValue(84);
    alpha->setValue(108);
    CHECK(ui.dragging() && previews==2 && !commits && last==QColor(3,32,49,108));
    ui.cancel();
    CHECK(!ui.dragging() && !alpha->isSliderDown() && !commits && ui.color()==QColor(3,32,49,17));
    alpha->setSliderDown(true);
    alpha->setValue(18);
    alpha->setValue(42);
    alpha->setSliderDown(false);
    CHECK(!ui.dragging() && previews==4 && commits==1 && last.alpha()==42);
    ui.findChild<QSpinBox *>("inlineGreen")->setValue(220);
    CHECK(commits==2 && last==QColor(3,220,49,42));
    auto *hex=ui.findChild<QLineEdit *>("inlineHex");
    hex->setText("#CC448855");hex->setModified(true);hex->editingFinished();
    CHECK(commits==3 && last==QColor(204,68,136,85));
    ui.findChild<QPushButton *>("inlinePick")->click();
    CHECK(picks==1);
    auto *spectrum=ui.findChild<QWidget *>("inlineField");
    auto mouse=[&](QEvent::Type type,double x,double y){
        QPointF p(x,y);
        QMouseEvent event(type,p,p,p,type==QEvent::MouseMove ? Qt::NoButton:Qt::LeftButton,
                          type==QEvent::MouseButtonRelease ? Qt::NoButton : Qt::LeftButton,Qt::NoModifier);
        QApplication::sendEvent(spectrum,&event);
    };
    const auto original=ui.color();
    mouse(QEvent::MouseButtonPress,80,34);
    mouse(QEvent::MouseMove,120,18);
    CHECK(ui.dragging() && ui.color()!=original && commits==3);
    ui.cancel();
    mouse(QEvent::MouseButtonRelease,145,28);
    CHECK(ui.color()==original && commits==3);
    mouse(QEvent::MouseButtonPress,30,28);
    mouse(QEvent::MouseButtonRelease,122,40);
    CHECK(!ui.dragging() && commits==4 && ui.color()!=original && ui.color().alpha()==85);
    auto path=qEnvironmentVariable("CEL_COLOR_STUDIO_TEST_DIR");
    if (!path.isEmpty()) CHECK(ui.grab().save(QDir(path).filePath("inline.png")));
}
void palettes(const QString &folder) {
    const QString path=folder+"/paint.celpalette";
    QString why;
    {
        Studio ui;
        auto *list=ui.find<QComboBox>("colorPalette");
        CHECK(list->count()>=3);
        ui.find<QAction>("paletteNew")->trigger();
        CHECK(!QApplication::activeModalWidget());
        ui.find<QLineEdit>("colorPaletteName")->setText("Water");
        ui.click("colorPaletteConfirm");
        CHECK(list->currentText()=="Water");
        ui.find<QAction>("paletteRename")->trigger();
        ui.find<QLineEdit>("colorPaletteName")->setText("Azure");
        ui.click("colorPaletteConfirm");
        CHECK(list->currentText()=="Azure");
        ui.find<QAction>("paletteDelete")->trigger();
        ui.click("colorPaletteCancel");
        CHECK(list->currentText()=="Azure");
        ui.find<QAction>("paletteDelete")->trigger();
        ui.click("colorPaletteConfirm");
        CHECK(list->count()==3);
        list->setCurrentIndex(0);
        ui.find<QAction>("paletteDuplicate")->trigger();
        CHECK(list->currentIndex()==3);
        ui.window.setColors(QColor(26,42,58,74),QColor(90,106,122,138));
        ui.click("colorAdd");ui.click("colorPair");
        ui.click("colorEditSwatch");
        ui.swatch(25,0);
        CHECK(ui.window.exportPalette(path,why));
        const auto values=read(path)["swatches"].toArray();
        CHECK(values.size()==26 && values.last()=="#1A2A3A4A");
        CHECK(values.first().toArray()==QJsonArray({"#1A2A3A4A","#5A6A7A8A"}));
        ui.window.setColors(Qt::white,Qt::black);
        ui.swatch(0,0);
        CHECK(ui.primary==QColor(26,42,58,74) && ui.secondary==QColor(90,106,122,138));
        list->setCurrentIndex(1);
        CHECK(!ui.find<QPushButton>("colorAdd")->isEnabled());
        CHECK(ui.window.importPalette(path,why));
        CHECK(list->count()==5 && list->currentIndex()==4);
        ui.save("palette");
    }
    {
        Studio next;
        auto *list=next.find<QComboBox>("colorPalette");
        CHECK(list->count()==5 && list->currentIndex()==4);
        next.swatch(0,0,true);
        CHECK(next.primary==QColor(26,42,58,74));
        CHECK(next.window.exportPalette(folder+"/roundtrip.celpalette",why));
        CHECK(read(folder+"/roundtrip.celpalette")["swatches"]==read(path)["swatches"]);
        auto valid=read(path);
        auto reject=[&](QJsonObject data) {
            QFile file(path);
            CHECK(file.open(QIODevice::WriteOnly));file.write(QJsonDocument(data).toJson());file.close();
            CHECK(!next.window.importPalette(path,why) && !why.isEmpty() && list->count()==5);
        };
        auto invalid=valid;invalid["version"]=2;reject(invalid);
        invalid=valid;invalid["name"]="";reject(invalid);
        invalid=valid;invalid["swatches"]=QJsonArray{"#abcd"};reject(invalid);
        QJsonArray huge;
        for (int i=0;i<31;++i) huge.append("#FFFFFF");
        invalid["swatches"]=huge;reject(invalid);
        invalid["swatches"]=QJsonArray{QJsonArray{"#123456","bogus"}};reject(invalid);
    }
}
void penSwatches() {
    Studio ui;
    auto *scroll=ui.find<QScrollArea>("colorScroll")->verticalScrollBar();
    auto *chips=ui.find<QWidget>("colorSwatches");
    CHECK(chips->width()>=200 && chips->height()==66);
    CHECK(ui.find<QWidget>("colorRecents")->height()==22);
    ui.dock.resize(272,390);
    QApplication::processEvents();
    CHECK(ui.find<QPushButton>("colorManage")->menu());
    CHECK(ui.find<QSpinBox>("colorOpacity")->height()==26);
    ui.find<QAction>("paletteNew")->trigger();
    ui.click("colorPaletteConfirm");
    ui.window.setColors(Qt::blue,Qt::green);
    ui.click("colorAdd");
    ui.click("colorPair");
    ui.window.setColors(Qt::red,Qt::yellow);
    scroll->setValue(scroll->maximum());
    CHECK(scroll->value()>0);
    ui.swatch(0,10);
    CHECK(scroll->value()<scroll->maximum() && !ui.calls && ui.window.paints().first().color==Qt::blue);
    ui.click("colorPaletteTab");
    CHECK(!ui.find<QWidget>("colorField")->isVisible() && scroll->value()==0);
    CHECK(chips->isVisible() && !ui.find<QSpinBox>("colorOpacity")->isVisible());
    auto select=[&](int index,QString name) {
        ui.swatch(index,index);
        auto *menu=qobject_cast<QMenu *>(QApplication::activePopupWidget());
        CHECK(menu && menu->objectName()=="swatchActions" && !QApplication::activeModalWidget());
        for (auto *action:menu->actions()) if (action->text()==name) {
            CHECK(action->isEnabled());
            action->trigger();
            menu->close();
            QApplication::processEvents();
            return;
        }
        CHECK(false);
    };
    ui.click("colorEditSwatch");
    select(0,"Replace with active color");
    CHECK(ui.window.paints().first().color==Qt::red && !ui.calls);
    std::optional<Gradient> paint;
    bool pair=false;
    ui.window.applyGradient=[&](const Gradient &g,bool p){paint=g;pair=p;};
    ui.click("colorEditSwatch");
    select(1,"Apply gradient to vector");
    CHECK(pair && paint && paint->first==Qt::blue && paint->last==Qt::green);
    const Gradient full{true,{10,20},{125,90},Qt::red,Qt::green,{{.37,Qt::yellow}}};
    CHECK(ui.window.saveGradient(full));
    select(2,"Apply gradient to vector");
    CHECK(!pair && paint==full && !ui.calls);
    select(2,"Use ink pair");
    CHECK(ui.calls==1 && ui.primary==Qt::red && ui.secondary==Qt::green);
    ui.click("colorWheel");
    CHECK(ui.find<QWidget>("colorField")->isVisible() && ui.find<QSpinBox>("colorOpacity")->isVisible());
    auto enter=[&](QString finish){
        ui.point("colorOpacity",{.5,.5},{.5,.5});
        auto *pad=QApplication::activePopupWidget();
        CHECK(pad && pad->objectName()=="penPad");
        for (const auto &name:QStringList{"pen4","pen2",finish}) {
            auto *button=pad->findChild<QPushButton *>(name);
            CHECK(button && button->isEnabled());
            button->click();
        }
        QApplication::processEvents();
    };
    enter("penCancel");
    CHECK(ui.primary.alpha()==255 && ui.calls==1);
    enter("penApply");
    CHECK(ui.primary.alpha()==107 && ui.calls==2);
}
}
int main(int argc,char **argv) {
    QApplication app(argc,argv);
    app.setStyle(QStyleFactory::create("Fusion"));
    QTemporaryDir folder;
    try {
        CHECK(folder.isValid());
        QSettings::setPath(QSettings::IniFormat,QSettings::UserScope,folder.path());
        QSettings::setPath(QSettings::IniFormat,QSettings::SystemScope,folder.path());
        embedded();picker();palettes(folder.path());penSwatches();compactPalette();
        std::cout<<"Color selection, HSV continuity, opacity, compact picker, recents, pen palette edits, gradient taps and sharing passed\n";
    } catch(const std::exception &e) {
        std::cerr<<e.what()<<"\n";return 1;
    }
}
