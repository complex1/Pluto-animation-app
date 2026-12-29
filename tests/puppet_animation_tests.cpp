#include "expand_canvas.h"
#include "frame_rate.h"
#include "store.h"
#include <QCoreApplication>
#include <QFile>
#include <QJsonDocument>
#include <QTemporaryDir>
#include <cmath>
#include <iostream>
#include <limits>

using namespace cel;
#define CHECK(expr) do { if (!(expr)) { std::cerr<<"Line "<<__LINE__<<" " #expr<<'\n'; return 1; } } while(false)

int main(int argc,char **argv) {
    QCoreApplication app(argc,argv);
    QTemporaryDir folder;
    CHECK(folder.isValid());
    Project project{Document::create(false,{163,96},12,"Wave",24),{},0};
    auto &doc=project.doc;
    auto &art=doc.layers[0].drawings[0].artwork[0];
    QImage original(doc.size,QImage::Format_ARGB32_Premultiplied);
    original.fill(Qt::red);
    art.pixels.importImage(original);
    QString why;
    const auto dir=folder.path();
    CHECK(save(dir,project,why));
    auto &rig=art.puppet.emplace();
    rig.grid=PuppetGrid::Rectangles;
    rig.density=19;
    rig.expansion=5;
    rig.mask=QImage(doc.size,QImage::Format_Alpha8);
    rig.mask.fill(0);
    for (int y=20;y<80;++y)
        for (int x=25;x<120;++x) rig.mask.scanLine(y)[x]=uchar(255-std::max(0,x-100)*10);
    PuppetPinTrack anchor{{34.5,48},{34.5,{}},{48,{}},{}};
    PuppetPinTrack wrist{{89.25,48},{89.25,{}},{48,{}},{}};
    wrist.x.keys[0]={89.25,Ease::Custom};
    wrist.x.keys[0].curve={.3,0.,.6,.12,false};
    wrist.x.keys[12]={101.25};
    wrist.y.keys[0]={48,Ease::Hold};
    wrist.y.keys[12]={24};
    wrist.rotation.keys[2]={0};
    wrist.rotation.keys[10]={270.5};
    rig.pins={anchor,wrist};
    CHECK(doc.valid() && validPuppet(rig,doc.size));
    CHECK(puppetFrames(rig)==QVector<int>({0,2,10,12}));
    const auto mid=puppetPose(rig,6);
    CHECK(mid[0].position==anchor.rest && mid[1].position.y()==48 && mid[1].angle==135.25);
    CHECK(std::abs(mid[1].position.x()-89.25-12*wrist.x.keys[0].curve.value(.5))<1.e-7);
    CHECK(mid[1].position.x()<95.25 && puppetPose(rig,23)[1].position==QPointF(101.25,24));
    auto bad=rig;
    bad.pins[0].rest=wrist.rest;
    CHECK(!validPuppet(bad,doc.size));
    bad=rig;
    bad.pins[0].rotation.base=std::numeric_limits<double>::quiet_NaN();
    CHECK(!validPuppet(bad,doc.size));
    CHECK(!validPuppet(rig,QSize(163,97)));
    bad=rig;
    bad.pins[1].x.keys[0].curve.x1=-1;
    CHECK(!validPuppet(bad,doc.size));

    CHECK(fitsStorage(doc,why) && save(dir,project,why));
    auto reopened=load(dir,why);
    CHECK(reopened && !reopened->recovered && reopened->revision==2);
    const auto &stored=reopened->doc.layers[0].drawings[0].artwork[0];
    CHECK(stored.puppet==rig && stored.pixels.tiles==art.pixels.tiles);
    CHECK(puppetPose(*stored.puppet,6)==mid);
    auto rate=changeFrameRate(doc,24,true,why);
    CHECK(rate && rate->length==48);
    const auto &retimed=*rate->layers[0].drawings[0].artwork[0].puppet;
    CHECK(puppetFrames(retimed)==QVector<int>({0,4,20,24}) && puppetPose(retimed,12)==mid);
    auto expanded=doc;
    CHECK(expandCanvas(expanded,QMargins(17,13,1,3),why));
    const auto &moved=*expanded.layers[0].drawings[0].artwork[0].puppet;
    CHECK(moved.mask.copy(QRect(QPoint(17,13),doc.size))==rig.mask);
    CHECK(puppetPose(moved,6)[1].position==mid[1].position+QPointF(17,13));
    CHECK(moved.pins[0].rest==anchor.rest+QPointF(17,13));

    // An unsupported revision cannot silently fall back to the pre-puppet drawing.
    QFile file(folder.filePath("manifest.json"));
    CHECK(file.open(QIODevice::ReadOnly));
    auto bytes=file.readAll();
    file.close();
    auto header=QJsonDocument::fromJson(bytes).object();
    CHECK(header["schema"].toInt()==22 && header["baseSchema"].toInt()==16);
    auto overwrite=[&](const QByteArray &replacement) {
        if (!file.open(QIODevice::WriteOnly|QIODevice::Truncate)) return false;
        const bool ok=file.write(replacement)==replacement.size();
        file.close();
        return ok;
    };
    header["schema"]=28;
    CHECK(overwrite(QJsonDocument(header).toJson()));
    CHECK(!load(dir,why) && why.contains("Unsupported"));
    // A bad mask, corrupt mesh or missing animation must never look like an
    // intact current revision. Only the explicitly marked backup may open.
    for (auto broken:{QByteArray(bytes).replace("\"mask\":\"","\"mask\":\"invalid"),
                     QByteArray(bytes).replace("\"density\":19","\"density\":0"),
                     QByteArray(bytes).replace("\"puppet\":","\"lost\":")}) {
        CHECK(broken!=bytes && overwrite(broken));
        auto backup=load(dir,why);
        CHECK(backup && backup->recovered && backup->revision==1);
    }
    CHECK(overwrite(bytes));
    rig.mask.fill(255);
    CHECK(save(dir,project,why));
    reopened=load(dir,why);
    CHECK(reopened && reopened->doc.layers[0].drawings[0].artwork[0].puppet==rig);
    rig.mask={};
    CHECK(save(dir,project,why));
    reopened=load(dir,why);
    CHECK(reopened && reopened->doc.layers[0].drawings[0].artwork[0].puppet==rig);
    return 0;
}
