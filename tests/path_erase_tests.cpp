#include "path_erase.h"
#include "model.h"
#include <iostream>
#include <stdexcept>

using namespace cel;
namespace {
#define CHECK(expr) do { if (!(expr)) throw std::runtime_error("Line "+std::to_string(__LINE__)+" " #expr); } while (false)

Stroke erase(double width,std::initializer_list<QPointF> points) {
    Stroke e;
    e.width=width;
    e.erase=true;
    for (auto p : points) e.points.append(Sample{quint64(e.points.size()),p,1,0,0,{}});
    return e;
}
VectorShape lineAt(double y) {
    QPainterPath path({10,y});
    path.lineTo(190,y);
    return {path,Qt::transparent,QColor("#9342ba"),8,Qt::RoundCap,Qt::BevelJoin};
}
QImage paint(const VectorArt &art) {
    QImage image(200,200,QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    QPainter p(&image);
    drawVector(p,art);
    p.end();
    return image;
}
void roundTrip(const VectorArt &art) {
    CHECK(validVector(art));
    const auto other=decodeVector(encodeVector(art));
    CHECK(other && *other==art);
    CHECK(paint(*other)==paint(art));
}

void strokeCuts() {
    const auto line=lineAt(100),other=lineAt(175);
    VectorArt art{{line,other}};
    CHECK(erasePaths(art,erase(12,{{100,50},{100,150}}),false)==EraseResult::Changed);
    CHECK(art.shapes.size()==3 && art.shapes[2]==other);
    for (auto index : {0,1}) {
        auto fragment=art.shapes[index];
        fragment.path=line.path;
        CHECK(fragment==line);
    }
    CHECK(std::abs(art.shapes[0].path.currentPosition().x()-90)<.02);
    CHECK(std::abs(art.shapes[1].path.elementAt(0).x-110)<.02);
    const auto after=paint(art);
    CHECK(after.pixelColor(25,100)==line.stroke && after.pixelColor(170,100)==line.stroke);
    CHECK(!after.pixelColor(95,100).alpha() && !after.pixelColor(104,100).alpha());
    roundTrip(art);
    const auto copy=art;
    CHECK(erasePaths(art,erase(12,{{100,100}}),false)==EraseResult::Unchanged);
    CHECK(art==copy);
    CHECK(erasePaths(art,erase(10,{{100,100}}),true)==EraseResult::Unchanged);
    CHECK(erasePaths(art,erase(5,{{30,100}}),true)==EraseResult::Changed);
    CHECK(art.shapes.size()==2 && art.shapes[0]==copy.shapes[1] && art.shapes[1]==other);

    auto flat=line;
    flat.cap=Qt::FlatCap;
    VectorArt caps{{flat}};
    CHECK(erasePaths(caps,erase(4,{{6,100}}),false)==EraseResult::Unchanged);
    CHECK(caps.shapes[0]==flat);
    CHECK(erasePaths(caps,erase(4,{{95,100}}),false)==EraseResult::Changed);
    CHECK(caps.shapes.size()==2 && caps.shapes[0].cap==Qt::FlatCap && caps.shapes[1].cap==Qt::FlatCap);

    auto square=line;
    square.cap=Qt::SquareCap;
    VectorArt corner{{square}};
    CHECK(erasePaths(corner,erase(1,{{193.5,103.5}}),false)==EraseResult::Changed);
    CHECK(corner.shapes.size()==1 && corner.shapes[0].cap==Qt::SquareCap);
    CHECK(corner.shapes[0].path.currentPosition().x()<189.5);

    // A smoothed reversal can run past both endpoints of a curve segment.
    auto thin=lineAt(115);
    thin.width=1;
    VectorArt reversal{{thin}};
    CHECK(erasePaths(reversal,erase(4,{{80,50},{80,150},{80,50}}),false)==EraseResult::Changed);
    CHECK(reversal.shapes.size()==2);

    // Several passes in one continuous sweep, returning over a prior cut.
    art={{line}};
    CHECK(erasePaths(art,erase(8,{{50,0},{50,160},{50,195},{125,195},{125,160},{125,0},
                                 {125,0},{50,0},{50,30},{50,180}}),false)==EraseResult::Changed);
    CHECK(art.shapes.size()==3);
    const auto holes=paint(art);
    for (int x : {50,125}) CHECK(!holes.pixelColor(x,100).alpha());
    for (int x : {20,80,165}) CHECK(holes.pixelColor(x,100)==line.stroke);
    roundTrip(art);
    CHECK(erasePaths(art,erase(40,{{0,100},{200,100}}),false)==EraseResult::Changed);
    CHECK(art.shapes.isEmpty());
    art={{line}};
    CHECK(erasePaths(art,erase(MaxBrushSize+1,{{100,100}}),false)==EraseResult::TooComplex);
    CHECK(erasePaths(art,erase(MaxBrushSize,{{100,100}}),false)==EraseResult::Changed);
    CHECK(art.shapes.isEmpty());
}

void curves() {
    QPainterPath path({10,165});
    path.cubicTo(10,5,190,5,190,165);
    VectorShape arch{path,Qt::transparent,Qt::blue,6};
    VectorArt art{{arch}};
    CHECK(erasePaths(art,erase(18,{{100,45},{100,45}}),false)==EraseResult::Changed);
    CHECK(art.shapes.size()==2);
    for (const auto &piece : art.shapes) {
        CHECK(piece.path.elementCount()==4 && piece.path.elementAt(1).isCurveTo());
        CHECK(std::abs(piece.path.elementAt(1).x-piece.path.elementAt(0).x)<1.e-7 ||
              std::abs(piece.path.elementAt(2).x-piece.path.elementAt(3).x)<1.e-7);
    }
    // de Casteljau subdivision retains the original curve at every scale.
    const auto &left=art.shapes.first().path;
    const auto t=(165.-left.elementAt(1).y)/160.;
    for (double fraction : {.1,.4,.9,1.})
        CHECK(QLineF(left.pointAtPercent(fraction),path.pointAtPercent(t*fraction)).length()<1.e-7);
    roundTrip(art);

    QPainterPath wave({10,100});
    wave.cubicTo(70,-140,130,340,190,100);
    art={{{wave,Qt::transparent,Qt::blue,4}}};
    CHECK(erasePaths(art,erase(8,{{0,100},{200,100}}),false)==EraseResult::Changed);
    CHECK(art.shapes.size()==2);
    CHECK(art.shapes.first().path.boundingRect().bottom()<95 && art.shapes.last().path.boundingRect().top()>105);
    for (const auto &part : art.shapes) CHECK(part.path.elementCount()==4 && part.path.elementAt(1).isCurveTo());
    roundTrip(art);

    QPainterPath box;
    box.addRect(10,10,180,180);
    box.addRect(40,40,120,120);
    art={{{box,Qt::transparent,Qt::red,4}}};
    CHECK(erasePaths(art,erase(10,{{100,10}}),false)==EraseResult::Changed);
    CHECK(art.shapes.size()==2); // One open outer path and one intact inner contour.
    CHECK(art.shapes[0].path.elementCount()==6 && art.shapes[1].path.elementCount()==5);
    CHECK(art.shapes[0].path.elementAt(0).x>100 && art.shapes[0].path.currentPosition().x()<100);
    roundTrip(art);
}

// Gradient sampling can round one channel differently across an extra span.
bool similar(QColor a,QColor b) {
    return std::abs(a.red()-b.red())<=1 && std::abs(a.green()-b.green())<=1 &&
           std::abs(a.blue()-b.blue())<=1 && a.alpha()==b.alpha();
}
void cutFills() {
    QPainterPath path;
    path.addRoundedRect({10,10,180,180},18,18);
    path.addEllipse(QPointF(45,45),15,15);
    VectorShape shape{path,Qt::transparent,Qt::blue,5};
    shape.gradient=Gradient{false,{10,10},{190,10},Qt::yellow,Qt::red};
    shape.gradient->stops={{.4,QColor("#cb80bd")}};
    VectorArt art{{shape}};
    const auto original=paint(art);
    CHECK(erasePaths(art,erase(12,{{45,45}}),false)==EraseResult::Unchanged);
    CHECK(art.shapes[0]==shape);
    CHECK(erasePaths(art,erase(40,{{125,90}}),false)==EraseResult::Changed);
    CHECK(art.shapes.size()==2 && art.shapes[0].gradient==shape.gradient && !art.shapes[1].gradient);
    CHECK(art.shapes[1].path==shape.path);
    CHECK(art.shapes[0].path.elementAt(1).isCurveTo());
    const auto hole=paint(art);
    CHECK(!hole.pixelColor(125,90).alpha() && !hole.pixelColor(45,45).alpha());
    CHECK(similar(hole.pixelColor(146,90),original.pixelColor(146,90)));
    CHECK(hole.pixelColor(10,100)==Qt::blue);
    roundTrip(art);
    CHECK(erasePaths(art,erase(40,{{125,90}}),false)==EraseResult::Unchanged);
    auto larger=art;
    CHECK(erasePaths(larger,erase(50,{{125,90}}),false)==EraseResult::Changed);
    CHECK(!paint(larger).pixelColor(125,90).alpha());
    CHECK(erasePaths(art,erase(26,{{100,0},{100,200}}),false)==EraseResult::Changed);
    const auto cut=paint(art);
    for (int y : {10,50,100,190}) CHECK(!cut.pixelColor(100,y).alpha());
    CHECK(similar(cut.pixelColor(32,100),original.pixelColor(32,100)));
    CHECK(cut.pixelColor(120,10)==Qt::blue && similar(cut.pixelColor(175,150),original.pixelColor(175,150)));
    CHECK(!cut.pixelColor(45,45).alpha());
    roundTrip(art);

    auto ink=erase(20,{{10,80},{40,80},{140,80},{190,80}});
    ink.color=Qt::red;
    ink.points.first().pressure=.15;
    art={{vectorStroke(ink,true)}};
    CHECK(erasePaths(art,erase(20,{{100,40},{100,120}}),false)==EraseResult::Changed);
    CHECK(art.shapes.size()==1 && art.shapes.first().fill==Qt::red);
    const auto &pressure=art.shapes.first().path;
    CHECK(!pressure.contains({100,80}) && pressure.contains({28,80}) && pressure.contains({170,86}));
    roundTrip(art);
    CHECK(erasePaths(art,erase(220,{{100,80}}),false)==EraseResult::Changed);
    CHECK(art.shapes.isEmpty());
}

void limits() {
    VectorArt many;
    many.shapes.fill(lineAt(100),MaxVectorShapes);
    const auto before=many;
    CHECK(erasePaths(many,erase(12,{{100,100}}),false)==EraseResult::TooComplex);
    CHECK(many==before);
    CHECK(erasePaths(many,erase(12,{}),false)==EraseResult::Unchanged);
    CHECK(erasePaths(many,erase(0,{{100,100}}),false)==EraseResult::TooComplex);
    CHECK(erasePaths(many,erase(10,{{qQNaN(),100}}),true)==EraseResult::TooComplex);
    CHECK(erasePaths(many,erase(qInf(),{{100,100}}),false)==EraseResult::TooComplex);
    CHECK(many==before);
    CHECK(erasePaths(many,erase(12,{{100,100}}),true)==EraseResult::Changed);
    CHECK(many.shapes.isEmpty());
}
}

int main() {
    try { strokeCuts(); curves(); cutFills(); limits(); }
    catch (const std::exception &error) { std::cerr<<error.what()<<'\n';return 1; }
    std::cout<<"Vector erasing, curve subdivision, fills, holes, gradients and atomic limits passed\n";
}
