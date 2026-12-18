#include "movie.h"
#include "store.h"

#include <QDir>
#include <QFileInfo>
#include <QGuiApplication>
#include <iostream>
#include <stdexcept>

using namespace cel;
namespace {
void check(bool ok, const QString &message) {
    if (!ok) throw std::runtime_error(message.toStdString());
}

Document afterglow(Document doc) {
    check(doc.name=="Lanterns" && doc.length==96 && doc.fps==24 && doc.sceneCount()==1 &&
          doc.layers.size()>1 && doc.cameraRow()==0 && doc.layers[1].stack.group &&
          doc.layers[1].name.startsWith("Crane"), "Expected the P5.1 Lanterns sample");
    doc.name="Afterglow";
    // Open on the paper lantern. Move the camera past the whole group so
    // its stencil and clipping base stay together in the layer stack.
    doc.layers.move(0,stackEnd(doc.layers,1)-1);
    // Keep the diffuse light behind the lantern. Otherwise the stroke would
    // trace the outer circle of its glow and every floating ember.
    check(stackEnd(doc.layers,0)==5 && doc.layers[4].name=="Embers" &&
          doc.layers[4].vectorArt && doc.layers[1].name.startsWith("Flame") &&
          doc.layers[1].vectorArt,"Missing lantern artwork");
    auto &embers=doc.layers[4];
    embers.stack.depth=0;
    embers.parentId=doc.layers[0].id;
    auto &trim=doc.layers[1].vectorArt->shapes;
    for (int i=0;i<trim.size();) {
        if (trim[i].gradient) embers.vectorArt->shapes.append(trim.takeAt(i));
        else ++i;
    }
    auto &stack=doc.layers[0].effects;
    check(stack.size()==2 && stack[0].type==Fx::Adjustments && stack[1].type==Fx::Shadow,
          "Missing Firelight and Amber halo effects");

    auto rim=makeEffect(Fx::Stroke);
    rim.name="Stroke · Gilded rim";
    rim.color=QColor("#fff4b0");
    rim.params[0].keys={{0,{2.4,Ease::Sine}},{23,{5.2,Ease::Sine}},{47,{3.6,Ease::Sine}},
                        {76,{5.6,Ease::Sine}},{95,{2.4}}};
    rim.params[2].base=87;

    // One full cycle of continuous displacement over the four-second shot.
    auto air=makeEffect(Fx::Turbulence);
    air.name="Turbulent Displace · Heat shimmer";
    air.params[0].base=54;
    air.params[1].base=1.6;
    air.params[9].base=2;
    air.params[10].base=24;
    air.params[11].base=4;

    // Keep the original timing of the flame and animate the shadow's light.
    auto halo=stack[1];
    halo.name="Drop shadow · Afterglow";
    halo.color=QColor("#ff5478");
    halo.colorKeys={{0,{halo.color,Ease::Sine}},{23,{QColor("#ff8f32"),Ease::Sine}},
                    {47,{QColor("#ff582b"),Ease::Sine}},{76,{QColor("#ffbc4b"),Ease::Sine}},
                    {95,{halo.color}}};
    halo.params[2].base=38;
    halo.params[4].base=1; // Local space follows the lantern's rocking motion.
    halo.params[5].base=1; // Include the local blur scaling added in P6.2.
    stack={rim,stack[0],air,halo};
    check(doc.valid(),"Invalid Afterglow scene");
    return doc;
}

void verify(Document scene) {
    const auto poster=scene.image(47);
    for (auto &effect : scene.layers[0].effects) {
        effect.enabled=false;
        check(scene.image(47)!=poster,"No visible contribution from "+effect.name);
        effect.enabled=true;
    }
}
}

int main(int argc,char **argv) {
    QGuiApplication app(argc,argv);
    try {
        const auto args=app.arguments();
        check(args.size()==3,"Usage: afterglow Lanterns.celproj output-directory");
        QString error;
        const auto source=load(args[1],error);
        check(source && !source->recovered,"Cannot read Lanterns "+error);
        Project next{afterglow(source->doc),{},0};
        const QDir dir(args[2]);
        const auto project=dir.filePath("Afterglow.celproj");
        const auto movie=dir.filePath("Afterglow.mp4");
        check(!QFileInfo::exists(project) && !QFileInfo::exists(movie),"Destination already exists");
        check(QDir().mkpath(dir.absolutePath()),"Cannot create output directory");
        check(save(project,next,error),error);
        const auto saved=load(project,error);
        check(saved && !saved->legacy && !saved->recovered,"Cannot reopen Afterglow "+error);
        const auto &doc=saved->doc;
        check(saved->id!=source->id && saved->revision==1 && doc.name=="Afterglow" &&
              doc.layers[0].effects==next.doc.layers[0].effects,"Saved project metadata or effects changed");
        check(!doc.audio.isEmpty() && doc.mix(doc.fps)==source->doc.mix(source->doc.fps),
              "Audio changed during conversion");
        verify(doc);
        for (int f=0;f<doc.length;++f)
            check(doc.image(f)==next.doc.image(f),"Reopened frame differs at "+QString::number(f+1));
        std::cout<<"All 96 frames and audio verified after reopening."<<std::endl;
        const auto result=writeMovie(doc,{movie,false,1,doc.length,doc.size,36,true});
        check(result.status==SequenceStatus::Completed,result.message);
        std::cout<<"Exported Afterglow at 36 fps."<<std::endl;
    } catch (const std::exception &e) {
        std::cerr<<e.what()<<'\n';
        return 1;
    }
}
