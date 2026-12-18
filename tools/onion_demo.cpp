// Prepare a missing pose in Paper arc without touching the source project.
#include "store.h"
#include <QFileInfo>
#include <QGuiApplication>
#include <QDebug>

int main(int argc,char **argv) {
    using namespace cel;
    QGuiApplication app(argc,argv);
    if (argc!=3 || QFileInfo::exists(argv[2])) return 2;
    QString error;
    auto source=load(argv[1],error);
    if (!source || source->doc.layers.size()!=3 || source->doc.spacing.paths.size()!=1 ||
        source->doc.layers[1].drawings.size()!=9) return 3;
    Project study{source->doc,{},0};
    auto &doc=study.doc;
    doc.name="Between flights";
    doc.sceneName="Glide";
    doc.spacing.opacity=62;
    doc.layers[1].name="Plane poses";
    doc.layers[1].drawings.removeAt(4);
    if (!save(argv[2],study,error)) {qWarning()<<error;return 1;}
    const auto check=load(argv[2],error);
    if (!check || check->doc.layers[1].at(10) || !check->doc.layers[0].at(10) ||
        check->doc.image(7)!=source->doc.image(7) || check->doc.image(14)!=source->doc.image(14)) return 1;
    qInfo()<<"Between flights · Ink exposure on frames 11–14, previous and next poses unchanged.";
}
