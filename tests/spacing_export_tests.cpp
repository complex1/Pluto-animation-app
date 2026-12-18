#include "image_sequence.h"
#include "store.h"
#include "expand_canvas.h"
#include <QCoreApplication>
#include <QDir>
#include <QTemporaryDir>
#include <iostream>
using namespace cel;
#define REQUIRE(x) do { if (!(x)) {std::cerr<<"Failed at line "<<__LINE__<<" "<<#x<<"\n";return 1;} }while(false)

int main(int argc,char **argv) {
    QCoreApplication app(argc,argv);
    QTemporaryDir temp;
    REQUIRE(temp.isValid());
    QString error;
    Project project{Document::create(false,{180,92},24,"Arc",24),{},0};
    auto &doc=project.doc;
    QImage art(doc.size,QImage::Format_ARGB32_Premultiplied);
    art.fill(Qt::transparent);
    {QPainter painter(&art);painter.fillRect(25,12,78,52,QColor("#30A080"));}
    doc.layers.first().drawings.first().artwork.first().pixels.importImage(art);
    REQUIRE(doc.valid());
    const auto initial=doc.image(0);
    doc.spacing.paths.append({0,MaxFrames-1,{{0,92},{90,0},{180,92}},
                              {{0,0,SpacingKind::Key},{5,.5,SpacingKind::Inbetween},{22,1,SpacingKind::Key}}});
    REQUIRE(doc.extent()==MaxFrames && doc.length==24);
    REQUIRE(expandCanvas(doc,{20,30,11,7},error));
    const auto path=temp.filePath("clean.celproj");
    REQUIRE(save(path,project,error));
    const auto loaded=load(path,error);
    REQUIRE(loaded && loaded->doc.spacing==doc.spacing);
    ImageOptions opt;
    opt.directory=temp.path();opt.prefix="Clean";opt.first=1;opt.last=loaded->doc.length;opt.size=loaded->doc.outputSize();
    REQUIRE(imagePlan(loaded->doc,opt).count==24);
    REQUIRE(writeImageSequence(loaded->doc,opt).status==SequenceStatus::Completed);
    const QDir folder(temp.filePath("Clean"));
    const auto files=folder.entryList({"*.png"},QDir::Files);
    REQUIRE(files.size()==24);
    for (const auto &file:files) {
        const auto rendered=QImage(folder.filePath(file));
        REQUIRE(rendered.convertToFormat(QImage::Format_RGBA8888)==initial.convertToFormat(QImage::Format_RGBA8888));
    }
    opt.last=MaxFrames;
    REQUIRE(imagePlan(loaded->doc,opt).count==0 || !imagePlan(loaded->doc,opt).error.isEmpty());
    std::cout<<"Timing guide at 100,000 frames on a 24-frame shot with extended canvas: saved and reopened, exported only 24 PNG frames. All matched the artwork before the guide pixel for pixel.\n";
}
