#include "exposure_edit.h"
#include "image_sequence.h"
#include "store.h"
#include <QCoreApplication>
#include <QDir>
#include <QTemporaryDir>
#include <iostream>

using namespace cel;
#define REQUIRE(test) do {if (!(test)) {std::cerr<<"Failed line "<<__LINE__<<" "<<#test<<"\n";return 1;}} while (false)

namespace {
// A moving foreground and an independently timed reference column. The
// expected picture samples only the foreground at its new source time.
Project fixture() {
    auto d=Document::create(false,{96,64},24,"Holds",24);
    d.layers.first().drawings.clear();
    d.layers.append({d.nextId++,"Foreground",true,false,{}});
    for (int row=0;row<2;++row) {
        const int step=row==0?2:6;
        for (int f=0;f<24;f+=step) {
            auto drawing=d.blankDrawing(f,f+step);
            QImage pixels(d.size,QImage::Format_ARGB32_Premultiplied);
            pixels.fill(Qt::transparent);
            QPainter(&pixels).fillRect(f*3,4+row*26,20,20,row?Qt::red:Qt::blue);
            drawing.artwork[0].pixels.importImage(pixels);
            d.layers[row].drawings.append(drawing);
        }
    }
    d.spacing.paths.append({0,23,{{0,0},{90,60}},{{0,0},{3,.2},{12,.6},{20,1}}});
    return {d,{},0};
}
}

int main(int argc,char **argv) {
    QCoreApplication app(argc,argv);
    QString error;
    const auto project=argc==2?load(argv[1],error):std::optional<Project>(fixture());
    REQUIRE(project && project->doc.valid());
    const auto &original=project->doc;
    REQUIRE(original.layers.size()>=2 && original.length==24 && original.spacing.paths.size()==1);
    const auto &marks=original.spacing.paths.first().points;
    const auto &drawings=original.layers.at(1).drawings;
    REQUIRE(marks.size()==drawings.size());
    const auto change=editSheet(original,{SheetAction::MatchSpacing,1,23,0});
    REQUIRE(change.next && change.next->length==24 && change.next->spacing==original.spacing);
    QTemporaryDir temp;
    REQUIRE(temp.isValid());
    Project edited{*change.next,{},0};
    const auto path=temp.filePath("Edited.celproj");
    REQUIRE(save(path,edited,error));
    const auto reopened=load(path,error);
    REQUIRE(reopened);
    ImageOptions options;
    options.directory=temp.path();options.prefix="Frames";options.size=original.outputSize();
    options.first=1;options.last=24;
    REQUIRE(writeImageSequence(reopened->doc,options).status==SequenceStatus::Completed);
    QDir folder(temp.filePath(options.prefix));
    const auto files=folder.entryList({"*.png"},QDir::Files,QDir::Name);
    REQUIRE(files.size()==24);
    int changed=0,index=0;
    for (int f=0;f<24;++f) {
        if (index+1<marks.size() && marks.at(index+1).frame<=f) ++index;
        auto expected=original;
        auto drawing=drawings.at(index);
        drawing.begin=f;drawing.end=f+1;
        expected.layers[1].drawings={drawing};
        const auto actual=QImage(folder.filePath(files.at(f))).convertToFormat(QImage::Format_RGBA8888);
        REQUIRE(actual==expected.image(f).convertToFormat(QImage::Format_RGBA8888));
        if (actual!=original.image(f).convertToFormat(QImage::Format_RGBA8888)) ++changed;
    }
    REQUIRE(changed>0 && changed<24);
    std::cout<<"Matched all 24 PNGs after retiming column 2, saving and reopening. "
             <<changed<<" frames changed. Other columns kept their original timing.\n";
}
