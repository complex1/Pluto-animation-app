// Build the editable, one-second spacing study from the bundled Campus flight cels.
#include "spacing_math.h"
#include "store.h"
#include <QGuiApplication>
#include <QDebug>
#include <QFileInfo>
#include <cmath>

int main(int argc,char **argv) {
    QGuiApplication app(argc,argv);
    using namespace cel;
    if (argc!=3 || QFileInfo::exists(argv[2])) return 2;
    QString error;
    auto source=load(argv[1],error);
    if (!source || source->doc.layers.size()!=3 || source->doc.layers[1].drawings.size()!=9)
        return 3;
    Project study{Document::create(false,{1920,1080},24,"Paper arc",24),{},0};
    auto &doc=study.doc;
    doc.sceneName="First flight";
    doc.layers[0].drawings.clear();
    doc.layers.append(Layer{doc.nextId++,"Paper plane",true,true,{}});
    const int starts[]={0,2,4,7,10,14,17,20,22,24};
    SpacingPath path{0,23,{},{}};
    // Match the nine original hand-timed poses in Document::create.
    for (int i=0;i<=128;++i) {
        const double u=i/128.;
        path.line.append(QPointF(180+1510*u,685-400*u-180*std::sin(5*u)));
    }
    const SpacingCurve curve(path.line);
    for (int i=0;i<9;++i) {
        const int begin=starts[i],end=starts[i+1];
        doc.layers[0].drawings.append(doc.blankDrawing(begin,end));
        auto cel=doc.blankDrawing(begin,end);
        cel.artwork=source->doc.layers[1].drawings.at(i).artwork;
        doc.layers[1].drawings.append(cel);
        const auto kind=i%4==0 ? SpacingKind::Key : i%2==0 ? SpacingKind::Breakdown : SpacingKind::Inbetween;
        path.points.append({begin,curve.nearest(path.line.at(i*16)),kind});
    }
    auto background=doc.blankDrawing(0,24);
    background.artwork=source->doc.layers[2].drawings.at(0).artwork;
    doc.layers.append(Layer{doc.nextId++,"Campus",true,true,{background}});
    doc.spacing.paths.append(path);
    doc.spacing.opacity=100;
    if (!save(argv[2],study,error)) {qWarning()<<error;return 1;}
    const auto check=load(argv[2],error);
    if (!check || check->doc.spacing!=doc.spacing || check->doc.image(10)!=doc.image(10)) return 1;
    qInfo()<<"Paper arc · 24 frames, 9 poses, one guide. Save and reopen passed.";
}
