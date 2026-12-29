#include "canvas.h"
#include "playback_clock.h"
#include <QApplication>
#include <QColorSpace>
#include <QMouseEvent>
#include <iostream>
#include <stdexcept>

using namespace cel;
namespace {
#define CHECK(expr) do { if (!(expr)) throw std::runtime_error("Line " + std::to_string(__LINE__) + " " #expr); } while (false)

void deadlines() {
    const int bounce[]={3,4,5,4,3,2,3,4};
    for (int i=0;i<8;++i) {
        const auto step=silentPlayback(i*100,10,3,2,5,PreviewMode::Boomerang);
        CHECK(!step.finished && step.frame==bounce[i]);
        const auto once=silentPlayback(i*100,10,3,2,5,PreviewMode::Once);
        CHECK(once.finished==(i>=3) && once.frame==std::min(5,3+i));
        CHECK(silentPlayback(i*100,10,3,3,3,PreviewMode::Boomerang).frame==3);
    }
    for (int fps=1;fps<=MaxFps;++fps) {
        qint64 clock=0;
        for (int i=0;i<fps*60;++i) {
            const auto step=silentPlayback(clock,fps,10,3,19);
            CHECK(step.frame==3+(7+i)%17);
            CHECK(step.delayMs>0 && step.delayMs<=1000);
            clock+=step.delayMs;
        }
        CHECK(clock==60000);
        for (auto elapsed:{9LL,978LL,1234567LL,256000000000LL}) {
            const auto step=silentPlayback(elapsed,fps,17,12,32);
            CHECK(step.frame==12+(5+elapsed*fps/1000)%21);
            CHECK((elapsed+step.delayMs)*fps/1000==elapsed*fps/1000+1);
            CHECK((elapsed+step.delayMs-1)*fps/1000==elapsed*fps/1000);
            CHECK(silentPlayback(elapsed,fps,6,6,6).frame==6);
        }
    }
}

Document example(QSize size={320,180}) {
    auto d=Document::create(false,size,24,"Preview loop",MaxFrames);
    d.background=Qt::white;
    QImage ink(size,QImage::Format_ARGB32_Premultiplied);
    ink.fill(Qt::transparent);
    QPainter(&ink).fillRect(QRect({},size/2),QColor(21,40,164,178));
    d.layers[0].drawings[0].artwork[0].pixels.importImage(ink);
    auto &x=d.layers[0].motion.tracks[PositionX];
    x.keys={{0,{.25}},{20,{8.5}}};
    CHECK(d.valid());
    return d;
}

QImage render(PreviewCache &cache,const Document &doc,int f,quint64 rev=0,bool through=true,
              bool references=true,bool playing=true,int brush=-1,QRect clip={}) {
    QImage image(through ? doc.outputSize() : doc.size,QImage::Format_ARGB32_Premultiplied);
    image.setColorSpace(QColorSpace::SRgb);
    image.fill(Qt::transparent);
    QPainter p(&image);
    if (!clip.isEmpty()) p.setClipRect(clip);
    cache.render(p,doc,f,rev,through,references,playing,brush);
    p.end();
    return image;
}

void bounded() {
    const auto doc=example({32,16});
    const int cost=32*16*4;
    PreviewCache cache(cost*3);
    for (int f=0;f<1000;++f) {
        CHECK(render(cache,doc,f)==doc.image(f));
        CHECK(cache.bytes()<=cost*3 && cache.pages()<=3);
    }
    CHECK(cache.pages()==3 && cache.bytes()==cost*3);
    QImage image(doc.size,QImage::Format_ARGB32_Premultiplied);
    image.setColorSpace(QColorSpace::SRgb);
    QPainter p(&image);
    CHECK(cache.replay(p,0,doc.size,image.rect()));
    CHECK(cache.replay(p,999,doc.size,image.rect()));
    CHECK(!cache.replay(p,998,doc.size,image.rect()));
    p.end();
    CHECK(image==doc.image(999));
    cache.clear();
    CHECK(cache.bytes()==0 && cache.pages()==0);
    PreviewCache tiny(cost-1);
    CHECK(render(tiny,doc,1)==doc.image(1) && tiny.bytes()==0);
    PreviewCache hardLimit;
    for (int f=0;f<300;++f) render(hardLimit,doc,f);
    CHECK(hardLimit.pages()==256);
}

void invalidate() {
    auto doc=example();
    PreviewCache cache;
    const QRect dirty(80,33,90,40);
    CHECK(render(cache,doc,0,0,true,true,true,-1,dirty).copy(dirty)==doc.image(0).copy(dirty));
    CHECK(cache.pages()==0);
    const auto start=render(cache,doc,0);
    CHECK(start==doc.image(0) && cache.pages()==1);
    CHECK(render(cache,doc,1)==doc.image(1) && cache.pages()==2);
    CHECK(render(cache,doc,0)==start && cache.pages()==2);
    CHECK(render(cache,doc,2,2)==doc.image(2) && cache.pages()==1);
    // An install or undo can restore the same revision and dimensions.
    doc.layers[0].opacity=.3;
    CHECK(render(cache,doc,2,2)==doc.image(2));
    doc.background=Qt::blue;
    CHECK(render(cache,doc,2,2)==doc.image(2));
    doc.frameRect={45,21,240,150};
    CHECK(render(cache,doc,2,2)==doc.image(2));
    CHECK(render(cache,doc,2,2,false)==doc.stageImage(2));
    CHECK(doc.addScene("Other",true));
    doc.layers[0].visible=false;
    CHECK(render(cache,doc,2,2)==doc.image(2));
    CHECK(doc.switchScene(0));
    CHECK(render(cache,doc,2,2)==doc.image(2));
    const auto simple=Document::create(false,{320,180},24,"Flat",2);
    CHECK(render(cache,simple,0)==simple.image(0) && cache.bytes()==0);
}

void referenceIsolation() {
    auto doc=example();
    auto source=Document::create(false,doc.size,24,"Reference",12);
    source.background=Qt::yellow;
    doc.symbols.append({"guide",source,doc.size,24});
    Layer instance{doc.nextId++,"Guide",true,false,{}};
    instance.instance.source="guide";
    instance.referenceOnly=true;
    doc.layers.prepend(instance);
    CHECK(doc.valid());
    const auto clean=doc.image(0),editor=doc.image(0,true);
    CHECK(clean!=editor);
    PreviewCache cache;
    CHECK(render(cache,doc,0)==editor);
    CHECK(render(cache,doc,0,0,true,false)==clean);
    CHECK(render(cache,doc,0)==editor && cache.pages()==1);
    doc.symbols.first().scene.background=Qt::green;
    CHECK(render(cache,doc,0)==doc.image(0,true));
}

void liveStroke() {
    auto doc=example();
    doc.layers.first().effects.append(makeEffect(Fx::Blur));
    Layer top{doc.nextId++,"Wet ink",true,false,{doc.blankDrawing(0,doc.length)}};
    top.effects.append(makeEffect(Fx::Shadow));
    doc.layers.prepend(top);
    CHECK(doc.valid());
    PreviewCache cache;
    auto last=render(cache,doc,0,1,false,true,false,0);
    CHECK(cache.filters()==1 && cache.pages()==0);
    for (int i=0;i<5;++i) {
        QImage ink(doc.size,QImage::Format_ARGB32_Premultiplied);
        ink.fill(Qt::transparent);
        QPainter(&ink).fillRect(QRect(165,65,20+5*i,14),Qt::red);
        doc.layers[0].drawings[0].artwork[0].pixels.importImage(ink);
        const auto next=render(cache,doc,0,1,false,true,false,0);
        CHECK(next!=last && next==doc.stageImage(0));
        last=next;
    }
    CHECK(render(cache,doc,0,1,false,true,false)==last && cache.pages()==1);
    CHECK(render(cache,doc,0,1,false,true,true)==last && cache.filters()==0);
}

void filteredBackdrop() {
    auto doc=example();
    auto &base=doc.layers.first();
    base.motion={};
    base.effects={makeEffect(Fx::Blur),makeEffect(Fx::Shadow)};
    doc.layers.prepend(Layer{doc.nextId++,"Ink",true,false,{doc.blankDrawing(0,doc.length)}});
    CHECK(doc.valid());

    // Reuse the exact filtered image, never the finished canvas. Other
    // transitions must invalidate even with identical output dimensions.
    PreviewCache cache;
    auto paint=[&](int frame,quint64 revision,int row) {
        CHECK(render(cache,doc,frame,revision,false,true,false,row)==doc.stageImage(frame));
    };
    paint(0,0,0);
    MeshPatch patch;
    CHECK(cache.filter(1,doc.size,patch) && !patch.image.isNull());
    const auto key=patch.image.cacheKey();
    cache.advanceStroke(0,1,0);
    QImage ink(doc.size,QImage::Format_ARGB32_Premultiplied);
    ink.fill(Qt::transparent);
    QPainter(&ink).fillRect(QRect(220,90,40,12),Qt::red);
    doc.layers[0].drawings[0].artwork[0].pixels.importImage(ink);
    paint(0,1,0);
    CHECK(cache.pages()==0 && cache.filter(1,doc.size,patch) && patch.image.cacheKey()==key);
    cache.seekBackdrop(doc,1,1,0);
    paint(1,1,0);
    CHECK(cache.filter(1,doc.size,patch) && patch.image.cacheKey()==key);
    // Frame changes outside a verified manual seek still invalidate.
    paint(2,1,0);
    CHECK(cache.filter(1,doc.size,patch) && patch.image.cacheKey()!=key);
    cache.advanceStroke(1,2,1);
    CHECK(!cache.bytes());
    paint(1,2,0);
    cache.advanceStroke(3,4,0);
    CHECK(!cache.bytes());
    paint(0,2,0);
    paint(0,2,1);
    CHECK(cache.filters()==0);
    CHECK(render(cache,doc,0,2)==doc.image(0) && cache.pages()==1);
    cache.advanceStroke(2,3,0);
    CHECK(!cache.bytes());

    auto rejectSeek=[&](auto change) {
        auto changed=doc;
        change(changed.layers[1]);
        PreviewCache check;
        CHECK(render(check,changed,0,0,false,true,false,0)==changed.stageImage(0));
        CHECK(check.filters()==1);
        check.seekBackdrop(changed,1,0,0);
        CHECK(!check.filters() && !check.bytes());
        CHECK(render(check,changed,1,0,false,true,false,0)==changed.stageImage(1));
    };
    rejectSeek([](Layer &layer) {
        CHECK(layer.split(1,1000));
        layer.drawings.last().artwork.first().pixels.tiles.clear();
    });
    rejectSeek([](Layer &layer) {
        layer.effects.first().params.first().keys={{0,{1.}},{1,{14.}}};
    });
    rejectSeek([](Layer &layer) {
        layer.effects.last().colorKeys={{0,{Qt::red}},{1,{Qt::blue}}};
    });
    rejectSeek([](Layer &layer) {layer.effects={makeEffect(Fx::LineBoil)};});

    Session s{Project{doc,{},0},{},{},{},{},{}};
    Canvas c(s);
    c.resize(500,350);
    int partial=0,full=0;
    c.prepare=c.monitor=[]{};
    c.changed=[&] {++full;c.releasePreviews();};
    c.pixelsChanged=[&] {++partial;};
    auto checkPreview=[&] {
        auto preview=c.navigatorPreview(doc.size);
        preview.setColorSpace(QColorSpace::SRgb);
        CHECK(preview==s.project.doc.stageImage(0));
        CHECK(c.previewBytes()>0 && c.previewBytes()<=PreviewCache::EditLimit);
    };
    checkPreview();
    c.brush=defaultBrush(1);
    CHECK(c.brush.active());
    const auto point=c.sceneTransform().map(QPointF(85,110));
    for (auto type:{QEvent::MouseButtonPress,QEvent::MouseButtonRelease}) {
        QMouseEvent event(type,point,point,point,Qt::LeftButton,
                          type==QEvent::MouseButtonPress ? Qt::LeftButton : Qt::NoButton,Qt::NoModifier);
        QApplication::sendEvent(&c,&event);
        checkPreview();
    }
    CHECK(partial==2 && !full && s.dirty());
    CHECK(s.history(true));
    checkPreview();
    CHECK(s.history(false));
    checkPreview();
    auto draft=s.project.doc;
    draft.layers[1].effects.clear();
    c.previewInspector(&draft);
    auto preview=c.navigatorPreview(doc.size);
    preview.setColorSpace(QColorSpace::SRgb);
    CHECK(preview==draft.stageImage(0) && c.previewBytes()==0);
    c.previewInspector(nullptr);
    checkPreview();
    s.project.doc.layers[0].effects.append(makeEffect(Fx::Shadow));
    c.releasePreviews();
    c.navigatorPreview(doc.size);
    CHECK(!c.previewBytes());
}

void canvasPreview() {
    Session s{Project{example(),{},0},{},{},{},{},{}};
    Canvas c(s);
    c.resize(500,350);
    c.playing=true;
    auto thumbnail=[&]{
        auto image=c.navigatorPreview(s.project.doc.size);
        // The widget draws an untagged image. Exports carry sRGB metadata.
        image.setColorSpace(QColorSpace::SRgb);
        return image;
    };
    const auto old=thumbnail();
    CHECK(old==s.project.doc.image(0) && c.previewBytes()>0);
    auto draft=s.project.doc;
    draft.background=Qt::magenta;
    c.previewInspector(&draft);
    CHECK(thumbnail()==draft.image(0));
    c.previewInspector(nullptr);
    CHECK(thumbnail()==old);
    c.releasePreviews();
    CHECK(c.previewBytes()==0);
    c.playing=false;
    CHECK(s.commit(draft,{0,0,0}));
    CHECK(thumbnail()==draft.image(0));
    CHECK(s.history(true));
    CHECK(thumbnail()==old);
    CHECK(!s.dirty() && s.before.isEmpty() && s.after.size()==1);
}
} // namespace

int main(int argc,char **argv) {
    QApplication app(argc,argv);
    try {
        deadlines();
        bounded();
        invalidate();
        referenceIsolation();
        liveStroke();
        filteredBackdrop();
        canvasPreview();
    } catch (const std::exception &e) {
        std::cerr<<e.what()<<'\n';
        return 1;
    }
    std::cout<<"Playback clock, bounds, filter updates, revision and reference isolation passed\n";
}
