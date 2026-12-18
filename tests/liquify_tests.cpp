#include "liquify.h"
#include <QGuiApplication>
#include <QColorSpace>
#include <QFile>
#include <QJsonDocument>
#include <QTemporaryDir>
#include <limits>
#include <stdexcept>

using namespace cel;
#define CHECK(expr) do { if (!(expr)) throw std::runtime_error("Line "+std::to_string(__LINE__)+" " #expr); } while(false)
namespace {
constexpr QSize page{544,368};
constexpr QPoint center{256,256};
constexpr QPointF contact{256.5,256.5};

// Red and green encode local coordinates at a four-tile intersection.
// The blue checkerboard makes fractional resampling easy to detect.
Surface grid(int edge=TileEdge,bool translucent=false) {
    QImage image(page,QImage::Format_ARGB32_Premultiplied);
    for (int y=0;y<page.height();++y) {
        auto *row=reinterpret_cast<QRgb *>(image.scanLine(y));
        for (int x=0;x<page.width();++x) {
            const int alpha=translucent ? (x/16%4)*85 : 255;
            row[x]=qPremultiply(qRgba(std::clamp(x-128,0,255),std::clamp(y-128,0,255),
                                     (x/9+y/9)%2 ? 255 : 0,alpha));
        }
    }
    Surface result{edge,{},page};
    result.importImage(image);
    return result;
}
QImage flatten(const Surface &surface) {
    QImage out(surface.size,QImage::Format_ARGB32_Premultiplied);
    out.setColorSpace(QColorSpace::SRgb);
    out.fill(0);
    QPainter painter(&out);
    surface.composite(painter);
    painter.end();
    return out;
}
void push(LiquifyWarp &warp,double pressure=1,double intensity=85) {
    warp.begin(contact-QPointF(28,0),{LiquifyMode::Push,140,intensity,60},pressure);
    warp.move(contact+QPointF(26,0),pressure);
    warp.end();
}
void dab(LiquifyWarp &warp,LiquifyMode mode,double intensity=100) {
    warp.begin(contact,{mode,160,intensity,100});
    warp.end();
}

void directions() {
    auto source=grid();
    const auto original=flatten(source);
    const auto east=center+QPoint(35,0);
    for (auto mode : {LiquifyMode::Clockwise,LiquifyMode::Counterclockwise,LiquifyMode::Pinch,LiquifyMode::Expand}) {
        LiquifyWarp warp(source);
        CHECK(warp.valid());
        CHECK(!warp.changed());
        CHECK(warp.original()==original);
        dab(warp,mode);
        CHECK(warp.changed() && warp.image()!=original && warp.original()==original);
        CHECK(warp.image().pixel(70,190)==original.pixel(70,190));
        const auto old=original.pixel(east),now=warp.image().pixel(east);
        // A clockwise turn brings the pixel above the horizontal axis down
        // to the probe. A pinch pulls pixels from farther out to the probe.
        if (mode==LiquifyMode::Clockwise) CHECK(qGreen(now)<qGreen(old));
        if (mode==LiquifyMode::Counterclockwise) CHECK(qGreen(now)>qGreen(old));
        if (mode==LiquifyMode::Pinch) CHECK(qRed(now)>qRed(old));
        if (mode==LiquifyMode::Expand) CHECK(qRed(now)<qRed(old));
    }
    LiquifyWarp warp(source);
    push(warp,0);
    push(warp,1,0);
    dab(warp,LiquifyMode::Reconstruct);
    CHECK(!warp.canUndo() && !warp.changed() && warp.image()==original);
    push(warp,.25);
    const int light=qRed(warp.image().pixel(center));
    CHECK(warp.undo());
    push(warp);
    const int full=qRed(warp.image().pixel(center)),before=qRed(original.pixel(center));
    CHECK(full<light && light<before && !warp.canRedo());
    dab(warp,LiquifyMode::Reconstruct,45);
    const int partial=qRed(warp.image().pixel(center));
    CHECK(full<partial && partial<before);
    dab(warp,LiquifyMode::Reconstruct);
    CHECK(warp.image().pixel(center)==original.pixel(center));
    CHECK(warp.undo() && qRed(warp.image().pixel(center))==partial);
    CHECK(warp.redo() && warp.image().pixel(center)==original.pixel(center));
}

void sampling() {
    auto source=grid(),small=grid(37);
    LiquifyWarp warp(source),other(small);
    for (auto *w : {&warp,&other}) {
        push(*w);
        dab(*w,LiquifyMode::Clockwise,64);
        dab(*w,LiquifyMode::Pinch,48);
    }
    QVector<QImage> samples;
    for (auto filter : {LiquifyFilter::Nearest,LiquifyFilter::Bilinear,LiquifyFilter::Bicubic}) {
        warp.setFilter(filter);
        other.setFilter(filter);
        CHECK(warp.filter()==filter && warp.image()==other.image());
        CHECK(flatten(warp.result())==warp.image() && flatten(other.result())==warp.image());
        CHECK(!samples.contains(warp.image()));
        samples.append(warp.image());
    }
    warp.setFilter(LiquifyFilter::Nearest);
    CHECK(warp.image()==samples.first());
    warp.begin(contact,{LiquifyMode::Push,100,80,30});
    warp.move(contact+QPointF(0,38));
    CHECK(warp.image()!=samples.first());
    warp.cancelStroke();
    CHECK(warp.image()==samples.first());
    warp.reset();
    CHECK(!warp.changed() && warp.image()==warp.original() && warp.result().tiles==source.tiles);
    warp.reset(); // Reset twice must not consume an extra undo step.
    CHECK(warp.undo() && warp.image()==samples.first());
    CHECK(warp.redo() && !warp.changed() && warp.image()==warp.original());
}

void incremental() {
    // The workspace keeps one preview surface. Its completed snapshots
    // may still be in project history while another drag is in progress.
    for (int edge:{TileEdge,37}) {
        const auto source=grid(edge);
        LiquifyWarp warp(source);
        auto out=warp.source();
        const auto publish=[&](bool changed) {
            CHECK(warp.updateSurface(out)==changed);
            CHECK(flatten(out)==warp.image());
            CHECK(out.tiles==warp.result().tiles);
            CHECK(!warp.updateSurface(out));
        };
        publish(false);
        warp.begin(contact,{LiquifyMode::Push,140,85,60});
        CHECK(!warp.strokeModified());
        publish(false);
        warp.move(contact+QPointF(20,0));
        CHECK(warp.strokeModified());
        auto wrong=out;
        ++wrong.edge;
        CHECK(!warp.updateSurface(wrong));
        publish(true);
        const auto first=out;
        warp.move(contact+QPointF(20,20));
        publish(true);
        CHECK(first.tiles!=out.tiles && first.tiles!=source.tiles);
        CHECK(source.tiles.value(0).cacheKey()==warp.source().tiles.value(0).cacheKey());
        warp.cancelStroke();
        CHECK(!warp.strokeModified());
        publish(true);
        for (auto it=source.tiles.cbegin();it!=source.tiles.cend();++it)
            CHECK(out.tiles.value(it.key()).cacheKey()==it->cacheKey());

        push(warp);
        CHECK(!warp.strokeModified());
        publish(true);
        const auto pushed=out;
        CHECK(out.tiles.value(2).cacheKey()==source.tiles.value(2).cacheKey());
        warp.setFilter(LiquifyFilter::Bicubic);
        publish(true);
        warp.setFilter(LiquifyFilter::Bilinear);
        publish(true);
        CHECK(out.tiles==pushed.tiles);
        warp.reset();
        publish(true);
        CHECK(warp.undo());
        publish(true);
        CHECK(warp.redo());
        publish(true);

        // Multiple engine operations can happen between repaints. No
        // pixel change means no extra upload, even when the field changed.
        push(warp);
        CHECK(warp.undo());
        publish(false);
        CHECK(warp.redo());
        publish(true);
        CHECK(out.tiles==pushed.tiles);
    }
    Surface sparse{64,{},QSize(113,59)};
    QImage tile(64,59,QImage::Format_ARGB32_Premultiplied);
    tile.fill(Qt::red);
    sparse.tiles.insert(0,tile);
    LiquifyWarp warp(sparse);
    auto out=warp.source();
    warp.begin({12,12},{LiquifyMode::Pinch,12,100,100});
    CHECK(warp.strokeModified() && !warp.updateSurface(out));
    warp.cancelStroke();
    CHECK(!warp.updateSurface(out));
    warp.begin({54,32},{LiquifyMode::Push,80,100,75});
    warp.move({83,32});
    warp.end();
    CHECK(warp.updateSurface(out) && out.tiles.contains(1));
    CHECK(out.tiles[1].size()==QSize(49,59) && flatten(out)==warp.image());
    CHECK(out.tiles[0].cacheKey()==tile.cacheKey());
    CHECK(warp.undo() && warp.updateSurface(out) && out.tiles==sparse.tiles);
}

void selectionAndAlpha() {
    const auto source=grid();
    QImage mask(page,QImage::Format_Alpha8);
    mask.fill(0);
    for (int y=200;y<300;++y) std::fill_n(mask.scanLine(y)+190,130,128);
    LiquifyWarp soft(source,mask),all(source);
    push(soft);
    push(all);
    const int unmasked=qRed(all.image().pixel(center)),masked=qRed(soft.image().pixel(center));
    CHECK(unmasked<masked && masked<qRed(soft.original().pixel(center)));
    for (int y=0;y<page.height();++y) {
        for (int x=0;x<page.width();++x) {
            if (!mask.constScanLine(y)[x]) CHECK(soft.image().pixel(x,y)==soft.original().pixel(x,y));
        }
    }

    const auto transparent=grid(37,true);
    LiquifyWarp locked(transparent,{},true),unlocked(transparent);
    bool movedAlpha=false;
    for (auto *w : {&locked,&unlocked}) {
        w->setFilter(LiquifyFilter::Bicubic);
        push(*w);
        CHECK(w->changed());
    }
    for (int y=0;y<page.height();++y) {
        for (int x=0;x<page.width();++x) {
            const int alpha=qAlpha(locked.original().pixel(x,y));
            CHECK(qAlpha(locked.image().pixel(x,y))==alpha);
            auto c=unlocked.image().pixel(x,y);
            movedAlpha|=qAlpha(c)!=alpha;
            CHECK(std::max({qRed(c),qGreen(c),qBlue(c)})<=qAlpha(c));
        }
    }
    CHECK(movedAlpha);
}

void transaction() {
    Session session;
    auto &doc=session.project.doc;
    doc=Document::create(false,page);
    session.select({0,3});
    session.pixels()=grid();
    CHECK(doc.layers[0].split(7,doc.nextId++));
    const auto before=session.pixels().tiles;
    LiquifyWarp warp(session.pixels());
    QString error;
    CHECK(!warp.commit(session,error) && session.before.isEmpty());
    push(warp);
    dab(warp,LiquifyMode::Clockwise);
    CHECK(session.pixels().tiles==before && !session.dirty());
    const auto after=warp.result().tiles;
    CHECK(after!=before);
    doc.layers[0].locked=true;
    CHECK(!warp.commit(session,error));
    doc.layers[0].locked=false;
    CHECK(session.before.isEmpty() && session.pixels().tiles==before);
    error.clear();
    CHECK(warp.commit(session,error) && error.isEmpty());
    CHECK(session.before.size()==1 && session.pixels().tiles==after);
    CHECK(doc.layers[0].at(7)->artwork[0].pixels.tiles==before);
    CHECK(session.pixels().tiles.value(2).cacheKey()==before.value(2).cacheKey());
    CHECK(session.history(true) && session.pixels().tiles==before && !session.dirty());
    CHECK(session.history(false) && session.pixels().tiles==after);
    LiquifyWarp stale(session.pixels());
    push(stale);
    session.pixels().tiles[0].fill(Qt::black);
    const auto edited=session.pixels().tiles;
    CHECK(!stale.commit(session,error) && session.pixels().tiles==edited && session.before.size()==1);
}
// Replay recorded input in drawing coordinates on the smaller grid. Check
// the saved drawing as well as the in-memory preview and history.
void replay(const QString &path,const QString &device) {
    QFile file(path);
    CHECK(file.open(QIODevice::ReadOnly));
    const auto stroke=Stroke::parse(QJsonDocument::fromJson(file.readAll()).object());
    CHECK(stroke && stroke->device==device && stroke->points.size()>2);
    Session session;
    session.project.doc=Document::create(false,page);
    session.select({});
    session.pixels()=grid();
    const auto original=session.pixels().tiles;
    auto run=[&](LiquifyWarp &warp){
        const auto &points=stroke->points;
        const auto map=QTransform::fromScale(double(page.width())/Width,double(page.height())/Height);
        warp.begin(map.map(points.first().position),{LiquifyMode::Push,68,75,40},points.first().pressure);
        for (qsizetype i=1;i<points.size();++i)
            warp.move(map.map(points[i].position),points[i].pressure);
        warp.end();
        CHECK(warp.changed() && warp.canUndo());
    };
    LiquifyWarp edit(session.pixels()),other(grid(37));
    run(edit);
    run(other);
    CHECK(other.image()==edit.image());
    QString error;
    CHECK(edit.commit(session,error) && flatten(session.pixels())==edit.image());
    QTemporaryDir dir;
    CHECK(dir.isValid());
    const auto folder=dir.filePath("Replay.celproj");
    CHECK(save(folder,session.project,error));
    const auto saved=load(folder,error);
    CHECK(saved && !saved->recovered && saved->doc.image(0)==session.project.doc.image(0));
    CHECK(flatten(saved->doc.layers[0].at(0)->artwork[0].pixels)==edit.image());
    CHECK(session.history(true) && session.pixels().tiles==original);
    CHECK(session.history(false) && flatten(session.pixels())==edit.image());
    qInfo() << device << stroke->points.size() << "Liquify samples matched across tile sizes, save, reload, undo and redo";
}

void invalid() {
    const auto source=grid();
    CHECK(!LiquifyWarp(source,QImage(8,8,QImage::Format_Alpha8)).valid());
    CHECK(!LiquifyWarp(source,QImage(page,QImage::Format_RGB32)).valid());
    LiquifyWarp warp(source);
    const auto nan=std::numeric_limits<double>::quiet_NaN();
    warp.begin({nan,5},{LiquifyMode::Expand});
    warp.end();
    warp.begin(contact,{LiquifyMode::Pinch,nan,50,50});
    warp.end();
    CHECK(!warp.changed() && !warp.canUndo());
}
}

int main(int argc,char **argv) {
    QGuiApplication app(argc,argv);
    try {
        if (argc==3) {
            replay(app.arguments().at(1),"pen");
            replay(app.arguments().at(2),"mouse");
            return 0;
        }
        directions();
        sampling();
        incremental();
        selectionAndAlpha();
        transaction();
        invalid();
        qInfo("Liquify direction, reconstruction, filtering, tile seams, selections, transparency and history passed");
        return 0;
    } catch (const std::exception &e) {qCritical("%s",e.what());return 1;}
}
