#include "puppet_mesh.h"
#include <iostream>
#include <stdexcept>

using namespace cel;
namespace {
#define CHECK(expr) do { if (!(expr)) throw std::runtime_error("Line "+std::to_string(__LINE__)+" " #expr); } while (false)
constexpr auto triangles=PuppetGrid::Triangles;
constexpr auto rectangles=PuppetGrid::Rectangles;

QImage solid(int width=160,int height=120) {
    QImage pixels(width,height,QImage::Format_ARGB32_Premultiplied);
    pixels.fill(QColor(14,52,98,193));
    return pixels;
}

void topology() {
    const auto pixels=solid();
    const auto low=solvePuppet(pixels,{},rectangles,8,0,{});
    const auto high=solvePuppet(pixels,{},rectangles,24,0,{});
    const auto stagger=solvePuppet(pixels,{},triangles,8,0,{});
    CHECK(validMesh(low.mesh) && validMesh(high.mesh) && validMesh(stagger.mesh));
    CHECK(low.mesh.vertices.size()<high.mesh.vertices.size());
    CHECK(low.mesh.vertices.size()==9*7 && low.mesh.triangles.size()==2*8*6);
    CHECK(low.edges.size()==9*6+8*7 && stagger.edges.size()>low.edges.size());
    for (auto [a,b]:low.edges) {
        const auto v=low.mesh.vertices[a]-low.mesh.vertices[b];
        CHECK(v.x()==0 || v.y()==0);
    }
    CHECK(puppetRestAt(low,{43.25,10.125})==QPointF(43.25,10.125));
    CHECK(!puppetRestAt(low,{-5,0}));
    CHECK(puppetRestAt(solvePuppet(pixels,{},triangles,16,10,{}),{-5,0}));
    CHECK(warpMesh(pixels,stagger.mesh,stagger.posed,pixels.size())==pixels);
    CHECK(warpMesh(pixels,high.mesh,high.posed,pixels.size())==pixels);
    const auto tiny=solvePuppet(solid(1,1),{-1,-1},triangles,48,0,{});
    CHECK(validMesh(tiny.mesh));
}

void coverageAndIslands() {
    QImage ink(160,100,QImage::Format_Alpha8);
    ink.fill(0);
    for (int y=10;y<80;++y) for (int x=10;x<70;++x)
        if (y==10 || y==79 || x==10 || x==69) ink.scanLine(y)[x]=255;
    ink.scanLine(50)[135]=1;
    const QPoint origin(83,21);
    const QPointF center=QPointF(40,45)+origin,dot=QPointF(135.5,50.5)+origin;
    const QPointF shift(-9,14);
    for (auto grid:{triangles,rectangles}) {
        auto m=solvePuppet(ink,origin,grid,32,0,{{center,center+shift}});
        CHECK(validMesh(m.mesh));
        CHECK(puppetRestAt(m,center+shift)==center);
        CHECK(puppetRestAt(m,dot)==dot);
        CHECK(!puppetRestAt(m,QPointF(97,45)+origin));
        for (int i=0;i<m.mesh.vertices.size();++i) {
            const auto v=m.mesh.vertices[i];
            if (v.x()>origin.x()+105) CHECK(m.posed[i]==v);
            else CHECK(m.posed[i]==v+shift);
        }
        const auto expanded=solvePuppet(ink,origin,grid,32,40,{});
        CHECK(puppetRestAt(expanded,QPointF(97,45)+origin).has_value());
    }
    ink.fill(0);
    CHECK(solvePuppet(ink,{},triangles,8,1,{}).posed.isEmpty());
}

void pins() {
    const auto pixels=solid();
    for (auto shape:{triangles,rectangles}) {
        QVector<PuppetPin> pins={{{20,20},{20,20}},{{80,60},{80,60}},{{105.5,31.25},{105.5,31.25}},
                                 {{10,10},{10,10}},{{0,0},{0,0}},{{160,80},{160,80}}};
        auto m=solvePuppet(pixels,{},shape,8,0,pins);
        CHECK(validMesh(m.mesh) && m.posed==m.mesh.vertices);
        CHECK(warpMesh(pixels,m.mesh,m.posed,pixels.size())==pixels);
        const auto rest=m.mesh.vertices;
        pins[2].position+=QPointF(-3.25,8.5);
        CHECK(posePuppet(m,pins));
        CHECK(m.mesh.vertices==rest && m.posed!=rest);
        for (int i=0;i<pins.size();++i) {
            CHECK(m.mesh.vertices[m.anchors[i]]==pins[i].rest);
            CHECK(m.posed[m.anchors[i]]==pins[i].position);
        }
        // Insert a pin in already deformed space.
        const auto old=puppetRestAt(m,{143.25,85.5});
        CHECK(old);
        pins.append({*old,{143.25,85.5}});
        const auto next=solvePuppet(pixels,{},shape,8,0,pins,puppetBasis(m,pins));
        CHECK(validMesh(next.mesh) && next.posed[next.anchors.back()]==pins.back().position);
        CHECK(next.posed.mid(0,m.posed.size())==m.posed);
        CHECK(!posePuppet(m,pins));
        pins.removeLast();
        pins[2].position=pins[2].rest;
        CHECK(posePuppet(m,pins) && m.posed==rest);

        // A whole rigid pose is reproduced exactly for arbitrary pin positions.
        const auto rotate=[](QPointF p) {return QPointF(130-p.y(),p.x()+20);};
        for (auto &pin:pins) pin.position=rotate(pin.rest);
        CHECK(posePuppet(m,pins));
        for (int i=0;i<rest.size();++i)
            CHECK((m.posed[i]-rotate(rest[i])).manhattanLength()<1.e-8);

        m=solvePuppet(pixels,{},shape,16,0,{{{50,60},{70,70},90}});
        CHECK(validMesh(m.mesh));
        for (int i=0;i<m.posed.size();++i)
            CHECK((m.posed[i]-rotate(m.mesh.vertices[i])).manhattanLength()<1.e-8);
        CHECK(puppetRestAt(m,rotate({1.25,10.25}))==QPointF(1.25,10.25));
    }
}

void pinAfterRotation() {
    const auto pixels=solid();
    for (auto shape:{triangles,rectangles}) {
        const QVector<PuppetPin> initial={{{50,60},{70,70},90}};
        const auto original=solvePuppet(pixels,{},shape,8,0,initial);
        CHECK(validMesh(original.mesh));
        // Exercise both an existing vertex and a new subpixel point.
        for (QPointF click:{original.posed.front(),QPointF(89.75,51.125)}) {
            const auto rest=puppetRestAt(original,click);
            CHECK(rest);
            auto pins=initial;
            pins.append({*rest,click});
            const auto basis=puppetBasis(original,pins);
            auto inserted=solvePuppet(pixels,{},shape,8,0,pins,basis);
            CHECK(validMesh(inserted.mesh));
            CHECK(inserted.posed.mid(0,original.posed.size())==original.posed);
            CHECK(inserted.posed[inserted.anchors[1]]==click);
            CHECK(warpMesh(pixels,inserted.mesh,inserted.posed,pixels.size())==
                  warpMesh(pixels,original.mesh,original.posed,pixels.size()));
            pins.back().position+=QPointF(5,10);
            CHECK(posePuppet(inserted,pins));
            CHECK(inserted.posed[inserted.anchors[0]]==initial.first().position);
            CHECK(inserted.posed[inserted.anchors[1]]==pins.last().position);
            const auto restored=solvePuppet(pixels,{},shape,8,0,pins,basis);
            CHECK(restored.posed==inserted.posed);
            for (auto &pin:pins) {pin.position=pin.rest;pin.angle=0.;}
            CHECK(posePuppet(inserted,pins) && inserted.posed==inserted.mesh.vertices);
        }
    }
}

void limits() {
    const auto pixels=solid(512,512);
    QVector<PuppetPin> pins;
    for (int i=0;i<MaxPuppetPins;++i) {
        const QPointF p(10+(i%8)*64.,15+(i/8)*64.);
        pins.append({p,p});
    }
    auto dense=solvePuppet(pixels,{},triangles,48,64,pins);
    CHECK(validMesh(dense.mesh) && dense.anchors.size()==pins.size());
    pins.first().position.setX(qQNaN());
    CHECK(!posePuppet(dense,pins) && dense.posed==dense.mesh.vertices);
    pins.first().position=pins.first().rest;
    pins.append({{2,2},{2,2}});
    CHECK(solvePuppet(pixels,{},triangles,8,0,pins).posed.isEmpty());
    CHECK(solvePuppet(pixels,{},triangles,8,0,{{{4,4},{4,4}},{{4,4},{5,4}}}).posed.isEmpty());
    CHECK(solvePuppet(pixels,{},triangles,8,0,{{{-99,10},{10,10}}}).posed.isEmpty());
    CHECK(solvePuppet(pixels,{},triangles,0,0,{}).posed.isEmpty());
    CHECK(solvePuppet(pixels,{},triangles,10,-1,{}).posed.isEmpty());
    CHECK(!puppetRestAt({},{}));
}
}

int main() {
    try {
        topology();
        coverageAndIslands();
        pins();
        pinAfterRotation();
        limits();
        std::cout<<"Puppet Warp meshes, pin constraints, rotations and inverse mapping passed.\n";
    } catch (const std::exception &e) {
        std::cerr<<e.what()<<'\n';
        return 1;
    }
}
