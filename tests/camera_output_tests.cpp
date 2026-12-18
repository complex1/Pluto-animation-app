#include "expand_canvas.h"
#include "export_dialog.h"
#include "psd_document.h"
#include <QtWidgets>
#include <iostream>
#include <stdexcept>

using namespace cel;
#define CHECK(x) do { if (!(x)) throw std::runtime_error("Line "+std::to_string(__LINE__)+" " #x); } while (false)

namespace {
const QSize frameSize(160,90);
const QPoint pan(256,41);

QImage chart(int frame) {
    QImage image(frameSize,QImage::Format_ARGB32_Premultiplied);
    image.fill(frame?Qt::cyan:Qt::red);
    QPainter p(&image);
    p.fillRect(17,22,23,16,frame?Qt::blue:Qt::yellow);
    return image;
}

bool samePixels(const QImage &a,const QImage &b) {
    return a.size()==b.size() && !a.isNull() && comparePsd(a,b).maximum==0;
}

Document panorama() {
    auto doc=Document::create(false,frameSize,12,"Pan",2);
    QString error;
    CHECK(expandCanvas(doc,{23,17,298,73},error));
    CHECK(doc.size==QSize(481,180) && doc.aperture()==QRect(QPoint(23,17),frameSize));
    // Magenta surrounds both camera views. The second chart is entirely
    // outside the initial shot and shares the same held drawing.
    QImage stage(doc.size,QImage::Format_ARGB32_Premultiplied);
    stage.fill(Qt::magenta);
    QPainter p(&stage);
    p.drawImage(doc.aperture().topLeft(),chart(0));
    p.drawImage(doc.aperture().topLeft()+pan,chart(1));
    p.end();
    doc.layers[0].drawings[0].artwork[0].pixels.importImage(stage);
    CHECK(samePixels(doc.image(0),chart(0)) && samePixels(doc.stageImage(0),stage));
    const auto still=psdFrame(doc,0);
    CHECK(still.layers.size()==1 && samePixels(still.layers[0].image,chart(0)));
    Layer camera{doc.nextId++,"Camera",true,false,{}};
    camera.camera=true;
    camera.motion.tracks[PositionX].keys={{0,Key{0}},{1,Key{double(pan.x())}}};
    camera.motion.tracks[PositionY].keys={{0,Key{0}},{1,Key{double(pan.y())}}};
    doc.layers.prepend(camera);
    CHECK(doc.valid() && samePixels(doc.stageImage(1),stage));
    return doc;
}

void rendering(Document doc) {
    for (int f:{0,1}) {
        const auto expected=chart(f);
        CHECK(samePixels(doc.imageAtSize(f,frameSize),expected));
        CHECK(samePixels(doc.imageAtSize(f,doc.size),expected.scaled(doc.size,Qt::IgnoreAspectRatio,Qt::SmoothTransformation)));
        const auto psd=psdFrame(doc,f);
        CHECK(psd.layersError.isEmpty() && psd.size==frameSize && samePixels(psd.composite,expected));
        CHECK(psd.layers.size()==1 && psd.layers[0].offset.isNull() && samePixels(psd.layers[0].image,expected));
    }
    // A graphic forces the compositor to render directly at output resolution.
    VectorShape shape;
    shape.fill=Qt::green;
    shape.stroke=Qt::transparent;
    shape.path.addRect(QRectF(doc.aperture().topLeft()+pan+QPoint(60,30),QSize(12,8)));
    Layer overlay{doc.nextId++,"Mark",true,false,{}};
    overlay.vectorArt=VectorArt{{shape}};
    doc.layers.prepend(overlay);
    QString error;
    CHECK(expandCanvas(doc,{0,0,4096,0},error));
    for (int f:{0,1}) {
        const auto image=doc.imageAtSize(f,{320,270});
        CHECK(image.size()==QSize(320,270));
        CHECK(image.pixelColor(48,78)==(f?Qt::blue:Qt::yellow));
        CHECK(image.pixelColor(130,100)==(f?Qt::green:Qt::red));
        CHECK(image.pixelColor(150,100)==(f?Qt::cyan:Qt::red));
    }
}

std::optional<OutputSettings> defaults(const Document &doc,const QDir &root,ExportKind type) {
    QSize initial,locked;
    QTimer::singleShot(0,[&] {
        auto *dialog=qobject_cast<QDialog *>(QApplication::activeModalWidget());
        if (!dialog) return;
        auto *width=dialog->findChild<QSpinBox *>("outputWidth");
        auto *height=dialog->findChild<QSpinBox *>("outputHeight");
        auto *reset=dialog->findChild<QPushButton *>("outputReset");
        auto *folder=dialog->findChild<QLineEdit *>("outputDirectory");
        if (!width || !height || !reset || !folder) {dialog->reject();return;}
        initial={width->value(),height->value()};
        width->setValue(320);
        locked={width->value(),height->value()};
        reset->click();
        folder->setText(root.path());
        dialog->accept();
    });
    auto settings=chooseOutput(nullptr,doc,"Pan",type,0);
    CHECK(initial==frameSize && locked==QSize(320,180));
    // Transparent MOV can be unavailable on machines without ProRes support.
    if (settings) CHECK(std::visit([](const auto &o){return o.size==frameSize;},*settings));
    else CHECK(type==ExportKind::AlphaMovie && !alphaMovieError().isEmpty());
    return settings;
}

void files(const Document &doc,const QDir &root) {
    defaults(doc,root,ExportKind::AlphaMovie);
    const auto gif=std::get<GifOptions>(*defaults(doc,root,ExportKind::Gif));
    CHECK(writeGif(doc,gif).status==SequenceStatus::Completed);
    QImageReader reader(gif.path,"gif");
    CHECK(reader.canRead() && reader.imageCount()==2);
    for (int f:{0,1})
        CHECK(samePixels(reader.read(),chart(f)));

    auto png=std::get<ImageOptions>(*defaults(doc,root,ExportKind::Images));
    for (bool nearest:{false,true}) {
        png.nearest=nearest;
        png.prefix=nearest?"Nearest":"Smooth";
        // Match the stage dimensions deliberately. Sampling must still scale
        // the camera crop, never substitute the whole stage or skip resizing.
        png.size=doc.size;
        const auto plan=imagePlan(doc,png);
        CHECK(plan.count==2 && plan.error.isEmpty());
        CHECK(writeImageSequence(doc,png).status==SequenceStatus::Completed);
        for (int f:{0,1}) {
            const auto expected=chart(f).scaled(png.size,Qt::IgnoreAspectRatio,
                nearest?Qt::FastTransformation:Qt::SmoothTransformation);
            const QImage saved(root.filePath(png.prefix+"/"+(f?plan.lastName:plan.firstName)));
            CHECK(samePixels(saved,expected));
        }
    }
}
}

int main(int argc,char **argv) {
    QApplication app(argc,argv);
    try {
        QTemporaryDir root;
        CHECK(root.isValid());
        const auto doc=panorama();
        rendering(doc);
        files(doc,QDir(root.path()));
        std::cout<<"Camera framing in scaled renders, PSD layers, PNG sequences, GIF frames and export settings passed\n";
    } catch (const std::exception &e) {std::cerr<<e.what()<<'\n';return 1;}
}
