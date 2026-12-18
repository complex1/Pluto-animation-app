#include "image_sequence.h"
#include "symbols.h"
#include <QCoreApplication>
#include <QDir>
#include <QTemporaryDir>
#include <iostream>
#include <stdexcept>

using namespace cel;
namespace {
#define CHECK(expr) do { if (!(expr)) throw std::runtime_error("Line "+std::to_string(__LINE__)+" " #expr); } while (false)

void cleanExport(const Document &study,const Document &original,const QString &directory) {
    CHECK(study.length==original.length && study.outputSize()==original.outputSize());
    CHECK(original.references.boards.isEmpty() && study.references.visible);
    const auto &board=study.references.boards.at(study.references.active);
    CHECK(!board.images.isEmpty() && board.images.first().visible && board.images.first().opacity>0);
    ImageOptions options;
    options.directory=directory;
    options.prefix="Clean";
    options.format=ImageFormat::Png;
    options.size=study.outputSize();
    options.last=study.length;
    const auto plan=imagePlan(study,options);
    CHECK(plan.error.isEmpty() && plan.count==study.length);
    const auto result=writeImageSequence(study,options);
    if (result.status!=SequenceStatus::Completed) throw std::runtime_error(result.message.toStdString());
    const QDir output(result.message);
    const auto files=output.entryList({"*.png"},QDir::Files,QDir::Name);
    CHECK(files.size()==study.length && files.first()==plan.firstName && files.last()==plan.lastName);
    for (int f=0;f<study.length;++f) {
        // Decode the actual exported PNG, comparing every channel (including
        // transparency) against the original shot before it had any boards.
        const auto png=QImage(output.filePath(files.at(f))).convertToFormat(QImage::Format_RGBA8888);
        const auto expected=original.image(f).convertToFormat(QImage::Format_RGBA8888);
        if (png.isNull() || png!=expected)
            throw std::runtime_error("Export differs from source at "+files.at(f).toStdString());
    }
}

void fixture(const QString &directory) {
    Session s{Project{Document::create(false,{96,64},24,"Study",3),{},0},{},{},{},{},{}};
    auto &doc=s.project.doc;
    auto &poses=doc.layers.first().drawings;
    poses.clear();
    for (int i=0;i<2;++i) {
        auto pose=doc.blankDrawing(i,i==0?1:3);
        QImage art(doc.size,QImage::Format_ARGB32_Premultiplied);
        art.fill(Qt::transparent);
        art.setPixelColor(37+i*12,29,Qt::green);
        pose.artwork.first().pixels.importImage(art);
        poses.append(pose);
    }
    const auto symbol=symbolops::convert(s,"Blink");
    CHECK(symbol && doc.symbol(symbol.id));
    const auto original=doc;
    CHECK(original.image(0).pixelColor(37,29)==Qt::green);
    CHECK(original.image(1).pixelColor(49,29)==Qt::green);
    CHECK(original.image(2).pixelColor(37,29).alpha()==0);

    QImage card(doc.size,QImage::Format_ARGB32_Premultiplied);
    card.fill(Qt::magenta);
    doc.references.boards={{"Poses",{{"Silhouette",card,{.5,.5},1.5}}}};
    CHECK(doc.valid());
    const auto before=doc.references;
    const auto version=s.version;
    {
        // Discard by closing the workspace without publishing its draft.
        auto discarded=symbolops::workspace(doc,*doc.symbol(symbol.id));
        CHECK(discarded.references==before);
        discarded.references.boards.first().images.first().pixels.fill(Qt::cyan);
        discarded.references.visible=false;
        CHECK(discarded.references!=before);
    }
    CHECK(doc.references==before && s.version==version);
    auto draft=symbolops::workspace(doc,*doc.symbol(symbol.id));
    CHECK(draft.references==before);
    draft.references.boards.append({"Details",{{"Eye",card,{.5,.5},1.25,15}}});
    draft.references.active=1;
    draft.references.boards.first().images.first().center={.22,.77};
    CHECK(draft.valid() && doc.references==before);
    CHECK(s.commit(symbolops::publish(doc,symbol.id,draft),s.target));
    CHECK(doc.references==draft.references && s.history(true));
    CHECK(doc.references==before && s.history(false));
    CHECK(doc.references==draft.references && doc.symbol(symbol.id));
    CHECK(symbolops::workspace(doc,*doc.symbol(symbol.id)).references==draft.references);
    cleanExport(doc,original,directory);
}
} // namespace

int main(int argc,char **argv) {
    QCoreApplication app(argc,argv);
    try {
        QTemporaryDir temp;
        CHECK(temp.isValid());
        if (argc==1) {
            fixture(temp.path());
            std::cout<<"Reference boards passed symbol discard, apply, undo, redo and PNG export checks.\n";
        } else if (argc==3) {
            QString error;
            const auto study=load(argv[1],error);
            if (!study) throw std::runtime_error(error.toStdString());
            const auto original=load(argv[2],error);
            if (!original) throw std::runtime_error(error.toStdString());
            CHECK(study->doc.length==24 && original->doc.length==24);
            cleanExport(study->doc,original->doc,temp.path());
            std::cout<<"All 24 Field notes PNGs match Wing beats pixel for pixel.\n";
        } else {
            std::cerr<<"Usage: reference_export_tests [<Field notes.celproj> <Wing beats.celproj>]\n";
            return 2;
        }
    } catch (const std::exception &error) {
        std::cerr<<error.what()<<'\n';
        return 1;
    }
}
