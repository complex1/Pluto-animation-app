#include "puppet_render.h"
#include <QApplication>
#include <iostream>
#include <limits>
#include <stdexcept>

using namespace cel;
namespace {
void check(bool ok,const char *why) {
    if (!ok) throw std::runtime_error(why);
}

QImage flatten(const Surface &surface) {
    QImage image(surface.size,QImage::Format_ARGB32_Premultiplied);
    image.fill(0);
    QPainter painter(&image);
    surface.composite(painter);
    painter.end();
    return image;
}

QVector<QPointF> shifted(const Mesh &mesh,QPointF delta) {
    auto dest=mesh.vertices;
    for (auto &p:dest) p+=delta;
    return dest;
}

void playbackStripes() {
    Surface surface;
    surface.size={1240,1010};
    QImage image(surface.size,QImage::Format_ARGB32_Premultiplied);
    for (int y=0;y<image.height();++y) {
        auto *line=reinterpret_cast<QRgb *>(image.scanLine(y));
        for (int x=0;x<image.width();++x) line[x]=qRgb(x%256,y%256,(x+y)%256);
    }
    surface.importImage(image);
    auto lift=PixelLift::fromSurface(surface,{});
    check(bool(lift),"Lift full resolution source");
    auto mesh=gridMesh(QRectF({},image.size()),13,12);
    auto folded=mesh.vertices;
    for (auto &p:folded) if (p.x()>580 && p.y()>250) p+=QPointF(-208.7,128.25);
    const auto reference=renderPuppet(*lift,mesh,folded,false);
    const auto playback=renderPuppet(*lift,mesh,folded,false,true);
    check(reference && playback && playback->pixels.tiles==reference->pixels.tiles,
          "Parallel playback agrees with serial rasterization through folds");
}

void fullLayer() {
    Surface art;
    art.size={530,302};
    QImage drawing(art.size,QImage::Format_ARGB32_Premultiplied);
    drawing.fill(0);
    QPainter p(&drawing);
    p.fillRect(238,244,32,34,QColor(19,88,149,201));
    p.fillRect(244,251,5,5,Qt::red);
    p.end();
    art.importImage(drawing);
    const auto lift=PixelLift::fromSurface(art,{});
    check(lift.has_value(),"Lift whole drawing");
    const auto grid=gridMesh(QRectF(226,230,56,58),7,9);
    const auto rest=renderPuppet(*lift,grid,grid.vertices,true);
    check(rest && flatten(rest->pixels)==drawing && !rest->clipped &&
          rest->selection.mask.isNull(),"Rest pose must reproduce the drawing");
    const auto moved=renderPuppet(*lift,grid,shifted(grid,{260,-240}),false);
    check(moved && !moved->clipped && moved->pixels.tiles.size()==2,
          "Empty expansion outside the canvas is not clipped ink");
    const auto view=flatten(moved->pixels);
    check(view.pixelColor(505,12)==Qt::red && !view.pixel(245,252) &&
          view.pixel(515,20)==drawing.pixel(255,260),"Lifted pixels crossed tile edges incorrectly");
    const auto partial=renderPuppet(*lift,grid,shifted(grid,{269,0}),true);
    check(partial && partial->clipped && flatten(partial->pixels).pixel(529,260)==drawing.pixel(260,260),
          "Canvas clipping dropped a visible edge");
    check(!renderPuppet(*lift,grid,shifted(grid,{500,0}),true),"Entire drawing outside canvas accepted");

    auto bent=grid.vertices;
    bent[19]+=QPointF(2.5,3.25);
    const auto warped=renderPuppet(*lift,grid,bent,false);
    check(warped && flatten(warped->pixels)==warpMesh(drawing,grid,bent,art.size),
          "Tile scan conversion diverged from mesh renderer");
    check(flatten(art)==drawing,"Preview changed original drawing");
    bent[4].setX(std::numeric_limits<double>::quiet_NaN());
    check(!renderPuppet(*lift,grid,bent,false) &&
          !renderPuppet(*lift,grid,{},false),"Invalid pose accepted");
    check(!renderPuppet(*lift,grid,QVector<QPointF>(grid.vertices.size(),QPointF(0,0)),true),
          "Collapsed mesh accepted");
}

void selectionAndHolds() {
    Session session;
    auto &doc=session.project.doc;
    doc=Document::create(false,{550,284});
    session.select({0,2,0});
    QImage drawing(doc.size,QImage::Format_ARGB32_Premultiplied);
    drawing.fill(0);
    QPainter p(&drawing);
    p.fillRect(223,30,49,55,Qt::green);
    p.fillRect(519,261,7,7,Qt::red);
    p.fillRect(363,25,2,5,Qt::blue);
    p.end();
    session.pixels().importImage(drawing);
    check(doc.layers[0].split(9,doc.nextId++),"Split fixture drawing");
    const auto original=session.pixels().tiles;
    PixelSelection selection;
    selection.mask=QImage(doc.size,QImage::Format_Alpha8);
    selection.mask.fill(0);
    for (int y=40;y<75;++y) {
        auto *row=selection.mask.scanLine(y);
        for (int x=235;x<281;++x)
            if (x!=255) row[x]=255;
    }
    const auto lift=PixelLift::from(session,selection);
    check(lift.has_value(),"Lift selection");
    const auto grid=gridMesh(lift->clip.bounds.adjusted(-1,-1,1,1),6,5);
    const auto to=shifted(grid,{97,-14});
    const auto preview=renderPuppet(*lift,grid,to,false);
    const auto apply=renderPuppet(*lift,grid,to,true);
    check(preview && apply && preview->selection.mask.isNull() && preview->pixels.tiles==apply->pixels.tiles,
          "Preview and apply must agree");
    const auto &mask=apply->selection.mask;
    check(mask.format()==QImage::Format_Alpha8 && mask.size()==doc.size &&
          mask.constScanLine(29)[376]==255 && !mask.constScanLine(29)[352] && !mask.constScanLine(43)[245],
          "Mask did not carry blank areas and holes");
    const auto result=flatten(apply->pixels);
    check(!result.pixel(245,43) && result.pixelColor(255,43)==Qt::green &&
          result.pixelColor(342,29)==Qt::green && result.pixelColor(363,27)==Qt::green &&
          result.pixelColor(520,262)==Qt::red,"Cut, hole or unselected artwork was lost");
    check(apply->pixels.tiles.value(5).cacheKey()==original.value(5).cacheKey() &&
          session.before.isEmpty() && session.pixels().tiles==original,"Preview detached an unrelated tile or committed");
    auto next=doc;
    next.layers[0].drawings[0].artwork[0].pixels=apply->pixels;
    check(session.commit(std::move(next),session.target,selection),"Commit failed");
    auto mapped=apply->selection;
    check(doc.image(0)==doc.image(8) && doc.image(9)!=doc.image(8) &&
          doc.image(9).pixelColor(245,43)==Qt::green,"Held drawing or split neighbor changed incorrectly");
    check(session.history(true,&mapped) && mapped.mask==selection.mask && session.pixels().tiles==original &&
          session.history(false,&mapped) && mapped.mask==mask && session.pixels().tiles==apply->pixels.tiles,
          "Undo or redo lost the pixel selection");
}

void featherAndSubpixels() {
    Surface art;
    art.size={96,48};
    QImage image(art.size,QImage::Format_ARGB32_Premultiplied);
    image.fill(0);
    image.setPixelColor(0,7,QColor(219,113,58,190));
    image.setPixelColor(78,7,Qt::red);
    art.importImage(image);
    PixelSelection selection;
    selection.mask=QImage(art.size,QImage::Format_Alpha8);
    selection.mask.fill(0);
    selection.mask.scanLine(7)[0]=144;
    selection.mask.scanLine(7)[78]=255;
    const auto lift=PixelLift::fromSurface(art,selection);
    check(lift.has_value(),"Feathered lift");
    const auto grid=gridMesh(QRectF(-1,6,81,3),3,1);
    const auto rest=renderPuppet(*lift,grid,grid.vertices,true);
    check(rest && flatten(rest->pixels)==image && rest->selection.mask==selection.mask,
          "Recombining a feathered cut must be lossless");
    auto pose=grid.vertices;
    for (auto &vertex:pose) if (vertex.x()>45) vertex.rx()+=.5;
    const auto moved=renderPuppet(*lift,grid,pose,true);
    check(moved && !moved->clipped,"Subpixel pose failed");
    const auto raster=flatten(moved->pixels);
    check(raster.pixel(0,7)==image.pixel(0,7) && moved->selection.mask.constScanLine(7)[0]==144,
          "Stationary feather faded during a bend");
    for (int x:{78,79})
        check(qAlpha(raster.pixel(x,7))==128 && qRed(raster.pixel(x,7))==128 &&
              moved->selection.mask.constScanLine(7)[x]==128,"Half-pixel sampling shifted ink and mask apart");
}
}

int main(int argc,char **argv) {
    qputenv("QT_QPA_PLATFORM","offscreen");
    QApplication app(argc,argv);
    try {
        playbackStripes();
        fullLayer();
        selectionAndHolds();
        featherAndSubpixels();
        std::cout<<"Puppet warp raster, selection, clipping and history checks passed.\n";
    } catch (const std::exception &error) {
        std::cerr<<error.what()<<'\n';
        return 1;
    }
}
