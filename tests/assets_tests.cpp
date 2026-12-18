#include "assets.h"
#include "sound.h"
#include <QtWidgets>
#include <iostream>
#include <stdexcept>

using namespace cel;

namespace {
#define CHECK(expr) do { if (!(expr)) throw std::runtime_error("Line " + std::to_string(__LINE__) + " " #expr); } while (false)
Session shot() {
    return {Project{Document::create(false,{128,80},24),{},0},{0,6,0},{},{},{},{}};
}
QString still(const QTemporaryDir &dir,const QString &file,QColor color=Qt::red) {
    QImage picture(24,14,QImage::Format_ARGB32_Premultiplied);
    picture.fill(color);
    CHECK(picture.save(dir.filePath(file)));
    return dir.filePath(file);
}
void imports() {
    QTemporaryDir dir;
    CHECK(dir.isValid());
    const auto one=still(dir,"Cloud.png"),two=still(dir,"Cloud 2.jpg",Qt::blue);
    auto s=shot();
    auto &doc=s.project.doc;
    CHECK(assetops::changeFolder(s,{},"  Sky "));
    CHECK(!assetops::changeFolder(s,{},"sky"));
    CHECK(!assetops::changeFolder(s,{},QString(97,'a')));
    CHECK(doc.assetFolders==QStringList{"Sky"});
    CHECK(!assetops::importFiles(s,{one,two},"Unknown"));
    CHECK(!assetops::importFiles(s,{one,two,dir.filePath("missing.png")},"Sky"));
    CHECK(doc.symbols.isEmpty() && s.before.size()==1);
    auto result=assetops::importFiles(s,{one,two,one},"Sky");
    CHECK(result && doc.symbols.size()==2 && s.before.size()==2);
    const auto first=doc.symbols.first().id,second=doc.symbols.last().id;
    CHECK(first==result.id && doc.symbol(first)->folder=="Sky" && doc.symbol(first)->image);
    CHECK(doc.symbol(first)->scene.length==1 && doc.symbol(first)->size==QSize(24,14));
    CHECK(assetops::importFiles(s,{one},{}).id==first && s.before.size()==2);
    CHECK(assetops::place(s,first) && s.row().instance.start==6 && s.row().instance.source==first);
    CHECK(doc.image(5).pixelColor(64,40)!=Qt::red && doc.image(6).pixelColor(64,40)==Qt::red);
    CHECK(assetops::place(s,first) && doc.symbols.size()==2);
    CHECK(!assetops::remove(s,first));
    CHECK(assetops::catalog(doc).first().uses==2);
    const auto other=assetops::duplicate(s,first);
    CHECK(other && other.id!=first && doc.symbols.size()==3 && s.row().instance.source==first);
    CHECK(assetops::rename(s,other.id,"Red cloud"));
    CHECK(!assetops::rename(s,other.id,"Cloud"));
    CHECK(assetops::remove(s,other.id) && doc.symbols.size()==2);
    CHECK(!assetops::move(s,{first,"missing"},{}) && doc.symbol(first)->folder=="Sky");
    CHECK(assetops::move(s,{first,second},{}) && doc.symbol(second)->folder.isEmpty());
    CHECK(s.history(true) && doc.symbol(second)->folder=="Sky");
    CHECK(assetops::changeFolder(s,"Sky","Weather"));
    CHECK(doc.symbol(first)->folder=="Weather" && doc.symbol(second)->folder=="Weather");
    CHECK(assetops::changeFolder(s,"Weather",{}));
    CHECK(doc.symbols.size()==2 && doc.assetFolders.isEmpty() && doc.symbol(first)->folder.isEmpty());
    CHECK(s.history(true) && doc.symbol(first)->folder=="Weather");
}

void audioReuse() {
    auto s=shot();
    auto &doc=s.project.doc;
    const QByteArray samples(2048,'\1');
    doc.audio.append({"Scene sound",samples,100,200,512,-6,true});
    doc.audio.append({"Second part",samples,612,712,312});
    const auto legacy=assetops::catalog(doc);
    CHECK(legacy.size()==1 && legacy.first().fromTimeline && legacy.first().uses==2);
    const auto id=legacy.first().id;
    CHECK(!assetops::remove(s,id));
    CHECK(assetops::place(s,id) && doc.audio.size()==3);
    CHECK(doc.audio.last().pcm.constData()==samples.constData());
    CHECK(doc.audio.last().start==frameSample(6,24) && doc.audio.last().count==1024);
    CHECK(doc.audio.last().offset==0 && !doc.audio.last().muted);
    const auto copy=assetops::duplicate(s,id);
    CHECK(copy && assetops::catalog(doc).size()==2 && doc.audioAssets.size()==2);
    CHECK(assetops::remove(s,copy.id) && doc.audioAssets.size()==1 && doc.audio.size()==3);
    CHECK(s.history(true) && s.history(true) && doc.audioAssets.isEmpty());
    CHECK(assetops::changeFolder(s,{},"Effects"));
    auto moved=assetops::move(s,{id},"Effects");
    CHECK(moved && doc.audioAssets.size()==1 && doc.audioAssets.first().folder=="Effects");
    CHECK(assetops::rename(s,moved.id,"Birdsong") && doc.audioAssets.first().name=="Birdsong");
    CHECK(doc.audio.first().name=="Scene sound" && !assetops::remove(s,moved.id));
    CHECK(assetops::changeFolder(s,"Effects","Sounds") && doc.audioAssets.first().folder=="Sounds");
    CHECK(assetops::changeFolder(s,"Sounds",{}) && doc.audioAssets.first().folder.isEmpty());
}

void saveAndReopen() {
    QTemporaryDir dir;
    auto s=shot();
    auto &doc=s.project.doc;
    const auto path=dir.filePath("Assets.celproj");
    CHECK(assetops::changeFolder(s,{},"Props"));
    const auto source=assetops::importFiles(s,{still(dir,"Clock.png")},"Props");
    CHECK(source && assetops::duplicate(s,source.id));
    CHECK(assetops::place(s,source.id));
    const QByteArray samples(8820,'\1');
    const auto wav=dir.filePath("Tick.wav");
    QFile file(wav);
    CHECK(file.open(QIODevice::WriteOnly));
    CHECK(file.write(waveHeader(samples.size())+samples)>samples.size());
    file.close();
    if (!ffmpegPath().isEmpty()) {
        CHECK(assetops::importFiles(s,{wav,wav},"Props"));
        CHECK(doc.audioAssets.size()==1 && doc.audioAssets.first().pcm==samples);
    } else {
        doc.audioAssets.append({"clock-audio","Tick","Props",samples});
    }
    const auto id=doc.audioAssets.first().id;
    CHECK(assetops::duplicate(s,id));
    CHECK(assetops::place(s,id));
    CHECK(doc.audioAssets.size()==2 && doc.audio.size()==1);
    QString error;
    CHECK(doc.valid() && save(path,s.project,error));
    QDir objects(path+"/objects");
    CHECK(objects.entryList({"*.pcm"},QDir::Files).size()==1);
    CHECK(objects.entryList({"*.png"},QDir::Files).size()==1);
    const auto saved=load(path,error);
    CHECK(saved && !saved->legacy && !saved->recovered);
    const auto &copy=saved->doc;
    CHECK(copy.audioAssets==doc.audioAssets && copy.assetFolders==doc.assetFolders);
    CHECK(copy.audio.first().pcm.constData()==copy.audioAssets.first().pcm.constData());
    CHECK(copy.symbols.size()==2 && copy.symbol(source.id)->image && copy.symbol(source.id)->folder=="Props");
    CHECK(copy.image(6)==doc.image(6) && copy.audio==doc.audio);
    auto bad=copy;
    bad.audioAssets[0].folder="Missing";
    CHECK(!bad.valid());
    bad=copy;
    bad.audioAssets[0].id=source.id;
    CHECK(!bad.valid());
    bad=copy;
    bad.assetFolders.append("prOPS");
    CHECK(!bad.valid());
    bad=copy;
    bad.symbols[0].folder="Missing";
    CHECK(!bad.valid());
}

template<class T> T *control(QDialog *d,const QString &name) {
    for (auto *element : d->findChildren<T *>()) if (element->accessibleName()==name) return element;
    throw std::runtime_error("Missing "+name.toStdString());
}
QPushButton *button(QDialog *d,const QString &text) {
    for (auto *b : d->findChildren<QPushButton *>()) if (b->text()==text) return b;
    throw std::runtime_error("Missing "+text.toStdString());
}

template<class F> QString browser(Session &s,F interact) {
    std::exception_ptr error;
    QTimer::singleShot(0,[&] {
        auto *d=qobject_cast<QDialog *>(QApplication::activeModalWidget());
        try {
            CHECK(d && d->windowTitle()=="Project assets");
            interact(d);
            if (d->isVisible()) d->reject();
        } catch (...) {
            error=std::current_exception();
            if (d) d->reject();
        }
    });
    const auto edit=assetDialog(nullptr,s);
    if (error) std::rethrow_exception(error);
    return edit;
}

void interactions() {
    auto s=shot();
    auto &doc=s.project.doc;
    QTemporaryDir dir;
    CHECK(assetops::changeFolder(s,{},"Sky"));
    auto stillPath=still(dir,"Rose.png");
    const auto id=assetops::importFiles(s,{stillPath},{}).id;
    Symbol parent{"parent",Document::create(false,{24,14},24),{24,14},24};
    parent.scene.sceneName="Rose cycle";
    auto &instance=parent.scene.layers.first();
    instance.drawings.clear();
    instance.instance.source=id;
    doc.symbols.prepend(parent);
    doc.audio.append({"Chirp",QByteArray(128,'\1'),0,0,64});
    CHECK(doc.valid() && !assetops::remove(s,id));
    auto second=still(dir,"Stars.png",Qt::blue);
    auto third=still(dir,"Sun.jpg",Qt::yellow);
    const auto edit=browser(s,[&](QDialog *d) {
        auto *list=control<QListWidget>(d,"Project assets");
        auto *folders=control<QListWidget>(d,"Asset folders");
        auto *search=control<QLineEdit>(d,"Search assets");
        auto *type=control<QComboBox>(d,"Asset type");
        auto *picture=control<QLabel>(d,"Asset preview");
        CHECK(list->count()==3 && folders->count()==3);
        auto center=[](QPixmap pix) {return pix.toImage().pixelColor(pix.width()/2,pix.height()/2);};
        CHECK(center(list->item(0)->icon().pixmap({64,42}))==Qt::red);
        CHECK(center(picture->pixmap())==Qt::red);
        type->setCurrentText("Images");
        CHECK(list->count()==1 && !button(d,"Remove")->isEnabled());
        type->setCurrentText("Audio");
        CHECK(list->count()==1 && !button(d,"Edit source")->isEnabled());
        CHECK(!picture->pixmap().isNull());
        type->setCurrentText("All types");
        search->setText("roSE");
        CHECK(list->count()==2);
        search->clear();
        QMimeData data;
        data.setUrls({QUrl::fromLocalFile(second),QUrl::fromLocalFile(third)});
        const auto pos=folders->viewport()->mapTo(d,folders->visualItemRect(folders->item(2)).center());
#if QT_VERSION >= QT_VERSION_CHECK(6,12,0)
        QDragEnterEvent enter(QPointF(pos),Qt::CopyAction,&data,Qt::LeftButton,Qt::NoModifier);
#else
        QDragEnterEvent enter(pos,Qt::CopyAction,&data,Qt::LeftButton,Qt::NoModifier);
#endif
        QApplication::sendEvent(d,&enter);
        CHECK(enter.isAccepted());
        QDropEvent drop(pos,Qt::CopyAction,&data,Qt::LeftButton,Qt::NoModifier);
        QApplication::sendEvent(d,&drop);
        CHECK(drop.isAccepted());
        folders->setCurrentRow(2);
        CHECK(list->count()==2);
        list->selectAll();
        CHECK(!button(d,"Place at frame 7")->isEnabled());
        auto *menu=button(d,"Move")->menu();
        menu->aboutToShow();
        menu->actions().first()->trigger();
        CHECK(folders->currentRow()==1 && list->count()==5);
        type->setCurrentText("Animation");
        CHECK(list->count()==1);
        button(d,"Edit source")->click();
    });
    CHECK(edit=="parent");
    CHECK(browser(s,[&](QDialog *d) {
        control<QLineEdit>(d,"Search assets")->setText("stars");
        button(d,"Duplicate")->click();
        auto *list=control<QListWidget>(d,"Project assets");
        CHECK(list->count()==6 && list->currentItem()->text().contains("Stars copy"));
        button(d,"Place at frame 7")->click();
    }).isEmpty());
    CHECK(s.row().instance.start==6 && !s.row().instance.source.isEmpty() && s.before.size()==6);
}

void videoAssets() {
    auto s=shot();
    auto &doc=s.project.doc;
    VideoTrack track{{32,18},{}};
    for (const auto color : {Qt::red,Qt::blue}) {
        QImage picture(track.size,QImage::Format_RGB32);
        picture.fill(color);
        QBuffer jpeg;
        CHECK(jpeg.open(QIODevice::WriteOnly) && picture.save(&jpeg,"JPEG"));
        track.frames.append(jpeg.data());
    }
    Symbol source{"guide",{},track.size,12};
    source.video=true;
    source.scene.sceneName="Guide";
    source.scene.length=2;
    Layer row{source.scene.nextId++,"Picture",true,false,{}};
    row.video=track;
    source.scene.layers.append(row);
    const QByteArray pcm(2048,'\1');
    source.scene.audio.append({"Guide",pcm,0,0,1024});
    doc.symbols.append(source);
    CHECK(doc.valid());
    const auto entries=assetops::catalog(doc);
    CHECK(entries.size()==2 && entries.first().kind==assetops::Video);
    CHECK(entries.last().kind==assetops::Sound && entries.last().fromTimeline && entries.last().uses==1);
    CHECK(assetops::place(s,entries.last().id) && doc.audio.first().pcm.constData()==pcm.constData());
    CHECK(s.history(true) && doc.audio.isEmpty());
    browser(s,[&](QDialog *d) {
        control<QComboBox>(d,"Asset type")->setCurrentText("Video");
        auto *list=control<QListWidget>(d,"Project assets");
        CHECK(list->count()==1 && list->currentItem()->text().contains("Guide"));
        const auto color=[&] {
            const auto pix=control<QLabel>(d,"Asset preview")->pixmap();
            return pix.toImage().pixelColor(pix.width()/2,pix.height()/2);
        };
        CHECK(color().red()>240);
        control<QSlider>(d,"Asset preview position")->setValue(1);
        CHECK(color().blue()>240);
        button(d,"Place at frame 7")->click();
    });
    CHECK(s.row().referenceOnly && s.row().opacity==.45 && s.row().instance.mode==Playback::Once);
    CHECK(doc.symbols.size()==1 && !assetops::remove(s,source.id));
    CHECK(assetops::place(s,source.id) && doc.symbols.size()==1);
    CHECK(assetops::catalog(doc).first().uses==2);
    CHECK(assetops::duplicate(s,source.id) && doc.symbols.last().video);
    CHECK(doc.symbols.last().scene.layers.first().video->frames.constData()==track.frames.constData());
}

void mixedImport() {
    if (ffmpegPath().isEmpty() || (QStandardPaths::findExecutable("ffprobe").isEmpty() &&
        QStandardPaths::findExecutable("ffprobe",{QFileInfo(ffmpegPath()).absolutePath()}).isEmpty())) return;
    QTemporaryDir dir;
    CHECK(dir.isValid());
    const auto image=still(dir,"Stills.jpg"),movie=dir.filePath("Guide.mov");
    CHECK(QProcess::execute(ffmpegPath(),{"-v","error","-nostdin","-i",image,"-c:v","copy",movie})==0);
    auto s=shot();
    auto &doc=s.project.doc;
    CHECK(assetops::changeFolder(s,{},"Footage"));
    CHECK(!assetops::importFiles(s,{image,movie,dir.filePath("missing.png")},"Footage"));
    CHECK(s.before.size()==1 && doc.symbols.isEmpty());
    auto result=assetops::importFiles(s,{image,movie},"Footage");
    CHECK(result && s.before.size()==2 && doc.symbols.size()==2 && doc.layers.size()==1);
    CHECK(doc.symbol(result.id)->video && doc.symbol(result.id)->folder=="Footage");
    CHECK(s.history(true) && doc.symbols.isEmpty());
}
}
int main(int argc,char **argv) {
    QApplication app(argc,argv);
    try {
        imports();
        audioReuse();
        saveAndReopen();
        interactions();
        videoAssets();
        mixedImport();
    } catch(const std::exception &e) {
        std::cerr<<e.what()<<'\n';
        return 1;
    }
    return 0;
}
