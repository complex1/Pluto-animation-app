// QT_QPA_PLATFORM=offscreen build/liquify_study path/to/new-directory
#include "store.h"
#include <QColorSpace>
#include <QDir>
#include <QGuiApplication>
#include <QPainter>
#include <QPainterPath>
#include <QRandomGenerator>
#include <algorithm>
#include <array>
#include <cmath>
#include <iostream>
#include <numbers>
#include <stdexcept>

using namespace cel;
namespace {
const QSize page{1280,720};
const QColor ink("#112947"),blue("#12446a"),ocean("#08637e"),teal("#068994"),
             aqua("#46b8b2"),mist("#91d8c8"),paper("#fff3d7"),red("#eb5034");
using Curve=std::array<double,6>;

void check(bool ok,const QString &message) {
    if (!ok) throw std::runtime_error(message.toStdString());
}
QPainterPath spline(QPointF start,std::initializer_list<Curve> curves) {
    QPainterPath path(start);
    for (auto [x,y,u,v,a,b]:curves) path.cubicTo(x,y,u,v,a,b);
    return path;
}
void band(QPainter &p,QColor color,QPointF start,std::initializer_list<Curve> curves) {
    auto line=spline(start,curves);
    line.lineTo(line.currentPosition().x(),730);
    line.lineTo(start.x(),730);
    p.fillPath(line,color);
}
void drop(QPainter &p,QColor color,double x,double y,double size,double angle=0) {
    p.save();
    p.translate(x,y);
    p.rotate(angle);
    p.scale(size,size);
    p.fillPath(spline({0,-1.6},{{-.18,-.62,-.74,-.13,-.74,.34},
                                  {-.74,1.3,.74,1.3,.74,.34},{.74,-.13,.18,-.62,0,-1.6}}),color);
    p.restore();
}
// Taper both ends of each incision to keep a print-like edge.
void cut(QPainter &p,QColor color,double width,QPointF start,std::initializer_list<Curve> curves) {
    const auto path=spline(start,curves);
    QPolygonF outline;
    constexpr int count=84;
    for (int i=0;i<=count;++i) {
        const double t=double(i)/count;
        const auto pt=path.pointAtPercent(t);
        const QLineF tangent(path.pointAtPercent(std::max(0.,t-.001)),path.pointAtPercent(std::min(1.,t+.001)));
        const auto offset=tangent.normalVector().unitVector();
        auto delta=(offset.p2()-offset.p1())*(width*.5*std::sin(t*std::numbers::pi));
        outline.append(pt+delta);
        outline.prepend(pt-delta);
    }
    p.setBrush(color);
    p.drawPolygon(outline);
}
void gull(QPainter &p,double x,double y,double scale,double angle,QColor color=ink) {
    p.save();
    p.translate(x,y);p.rotate(angle);p.scale(scale,scale);
    const auto bird=spline({-53,-21},{{-28,-21,-8,-11,1,-3},{14,-18,27,-25,53,-25},
        {29,-19,16,-12,2,10},{-10,-3,-29,-15,-53,-21}});
    p.fillPath(bird,color);
    p.restore();
}

void sunset(QPainter &p) {
    QLinearGradient air(0,0,0,340);
    air.setColorAt(0,QColor("#ffefcf"));air.setColorAt(1,QColor("#ffc58f"));
    p.fillRect(0,0,1280,340,air);
    QLinearGradient fire(0,65,0,338);
    fire.setColorAt(0,QColor("#fc703b"));fire.setColorAt(1,QColor("#ed362f"));
    p.setBrush(fire);
    p.drawEllipse(QPointF(935,252),182,182);
    // Long cloud slivers punctuate the round disk.
    const QColor light("#ffdfab");
    cut(p,paper,10,{-54,73},{{110,76,165,68,302,71}});
    cut(p,light,18,{1028,155},{{1100,156,1190,152,1380,151}});
    cut(p,paper,5,{1129,166},{{1240,164,1290,164,1330,166}});
    cut(p,light,11,{547,233},{{676,234,755,231,850,231}});
    cut(p,paper,3,{644,245},{{712,245,755,244,805,242}});
    band(p,QColor("#df8772"),{0,272},{{422,246,618,313,725,301},{799,294,832,337,974,340},
        {1162,339,1183,234,1320,254}});
    band(p,QColor("#956575"),{0,324},{{454,246,687,320,912,343},{1144,342,1171,282,1300,277}});
    p.fillRect(0,339,1280,381,QColor("#ffdc97"));
    for (const auto &[y,x1,x2]:std::initializer_list<std::array<int,3>>{
        {344,744,1121},{353,829,1078},{364,823,1037},{378,873,1009},{392,834,1049},
        {406,867,979},{427,891,958}}) {
        p.fillRect(x1,y,x2-x1,4,QColor("#f77c43"));
        p.fillRect(x1+24,y+6,x2-x1-48,2,paper);
    }
    for (const auto &[x,y,scale,angle]:std::initializer_list<std::array<double,4>>{
        {570,103,.51,10},{653,150,.81,-12},{731,88,.35,-20},{773,193,.42,9},{1172,96,.31,10}})
        gull(p,x,y,scale,angle);
}

void beyond(QPainter &p) {
    band(p,mist,{-10,320},{{520,292,758,389,993,390},{1033,388,1217,297,1290,333}});
    band(p,aqua,{-10,395},{{430,417,531,322,719,372},{925,417,1080,431,1290,337}});
    band(p,teal,{-10,402},{{416,459,514,359,685,389},{903,421,1038,501,1290,363}});
    cut(p,paper,6,{489,372},{{655,320,770,413,860,387}});
    cut(p,mist,3,{536,413},{{655,373,727,410,801,422}});
    band(p,ocean,{-10,451},{{390,454,575,382,748,427},{900,472,968,468,1290,393}});
    cut(p,aqua,10,{464,450},{{762,333,835,563,1198,404}});
    cut(p,ink,7,{531,461},{{812,356,828,576,1171,444}});
    band(p,blue,{-10,470},{{410,474,551,413,772,493},{975,568,1028,438,1290,477}});
    // A second, lower swell cuts in from the right.
    band(p,ink,{590,589},{{875,565,952,430,1082,388},{1175,358,1242,366,1290,378}});
    band(p,teal,{585,599},{{871,570,963,431,1097,410},{1183,396,1248,413,1290,429}});
    band(p,ocean,{578,608},{{905,576,972,454,1117,436},{1187,426,1259,445,1290,455}});
    band(p,blue,{573,620},{{925,589,966,492,1127,460},{1202,445,1240,476,1290,477}});
    cut(p,mist,14,{769,542},{{970,496,1043,361,1265,428}});
    cut(p,teal,8,{789,567},{{974,540,1133,409,1265,470}});
    cut(p,ink,14,{872,572},{{1088,510,1132,439,1307,492}});
    cut(p,aqua,4,{813,567},{{987,529,1231,400,1307,500}});
    cut(p,teal,5,{535,448},{{685,433,764,513,857,481}});
    cut(p,ocean,5,{564,469},{{607,456,751,519,812,506}});
    cut(p,paper,7,{944,463},{{1029,410,1094,338,1305,362}});
}

void breaker(QPainter &p) {
    band(p,mist,{-10,326},{{169,332,213,132,360,126},{518,113,567,218,569,292},
         {524,208,362,244,392,371},{434,600,767,586,975,559},{1090,545,1227,539,1290,566}});
    band(p,aqua,{-10,363},{{115,362,251,143,388,143},{484,143,539,181,557,269},
         {462,205,373,261,410,390},{464,577,785,606,979,579},{1089,566,1228,560,1290,578}});
    band(p,teal,{-10,396},{{178,353,254,139,411,165},{466,172,537,194,553,260},
         {459,201,344,269,391,394},{461,610,807,617,989,601},{1095,592,1232,572,1290,596}});
    band(p,ocean,{-10,437},{{169,377,229,228,355,193},{452,166,494,196,520,226},
         {420,183,311,260,362,407},{422,581,715,654,948,624},{1060,610,1225,587,1290,629}});
    band(p,blue,{-10,460},{{150,422,228,244,362,205},{301,252,299,348,337,429},
        {419,606,796,674,991,653},{1092,642,1202,629,1290,665}});
    band(p,ink,{-10,485},{{121,444,219,309,311,247},{283,293,276,414,353,496},
        {498,651,883,676,1083,673},{1172,671,1210,668,1290,671}});
    // Contours wrap around the hollow of the breaking wave.
    cut(p,ink,25,{507,216},{{404,168,302,242,347,393},{396,557,635,638,924,637}});
    cut(p,paper,6,{255,205},{{325,140,477,98,549,229}});
    cut(p,teal,4,{383,190},{{429,172,503,197,545,257}});
    cut(p,mist,10,{359,221},{{294,319,379,532,606,565}});
    cut(p,teal,13,{268,338},{{269,476,422,584,542,603}});
    cut(p,blue,8,{134,466},{{196,410,225,366,286,310}});
    cut(p,mist,5,{-20,407},{{126,381,238,199,326,199}});
    cut(p,paper,8,{12,468},{{85,453,215,340,301,250}});
    cut(p,aqua,3,{119,453},{{204,398,249,325,279,312}});
    cut(p,teal,7,{34,510},{{137,490,194,405,239,368}});
    cut(p,mist,7,{421,397},{{466,534,650,571,748,553}});
    cut(p,paper,4,{433,397},{{502,552,666,558,808,538}});
    cut(p,blue,5,{371,325},{{351,444,533,578,744,579}});
    cut(p,aqua,4,{282,409},{{354,600,710,681,1070,602}});

    // Curl a light border around the lip, with droplets in the spray.
    auto lip=spline({-20,341},{{142,321,213,151,352,125},{464,104,574,172,576,299},
        {564,264,545,249,520,234},{548,217,489,148,433,149},{351,121,279,179,214,240},
        {131,317,67,371,-20,373}});
    p.fillPath(lip,paper);
    const auto edge=spline({-10,344},{{145,317,222,146,353,126},{463,109,568,184,575,274}});
    QRandomGenerator random(641);
    p.setBrush(paper);
    for (int i=0;i<110;++i) {
        const double t=random.generateDouble();
        const auto point=edge.pointAtPercent(t);
        const double r=2+random.bounded(9);
        p.drawEllipse(point,r,r);
        if (i%3==0) {
            const auto offset=QPointF(random.bounded(26)-8.,-11.-random.bounded(31));
            p.drawEllipse(point+offset,r*.45,r*.45);
        }
    }
    for (const auto &[x,y,r,angle]:std::initializer_list<std::array<double,4>>{
        {289,118,10,54},{360,89,6,63},{460,105,8,124},{524,139,5,100},{559,184,7,141},
        {592,246,10,164},{603,276,5,178},{581,316,7,-12},{556,301,5,29},{510,273,10,-41},
        {490,261,4,-53},{522,310,5,-24},{456,450,7,-42},{483,468,4,-51},{507,489,6,-76},
        {534,465,4,-55},{551,501,6,-61},{579,518,5,-75},{443,424,4,-26}})
        drop(p,paper,x,y,r,angle);
    cut(p,paper,7,{418,102},{{482,96,569,136,591,210}});
    cut(p,paper,4,{327,86},{{290,93,244,131,218,159}});
    cut(p,mist,6,{471,197},{{551,221,512,236,554,266}});
    cut(p,paper,11,{395,367},{{408,426,481,545,626,538}});
}

void foreground(QPainter &p) {
    band(p,aqua,{-10,546},{{128,395,253,480,389,573},{587,708,738,603,908,565},
        {1088,525,1156,515,1290,555}});
    band(p,teal,{-10,581},{{91,448,233,487,390,598},{565,722,768,631,920,586},
        {1087,537,1192,537,1290,572}});
    band(p,ocean,{-10,605},{{186,434,227,573,490,641},{726,699,963,515,1290,615}});
    band(p,ink,{-10,642},{{165,489,229,582,442,649},{641,712,1089,554,1290,635}});
    cut(p,paper,13,{-20,558},{{211,292,324,710,686,626}});
    cut(p,mist,6,{-20,616},{{130,441,334,618,420,631}});
    cut(p,aqua,4,{104,564},{{214,485,385,673,544,652}});
    cut(p,teal,12,{-20,694},{{99,542,250,573,389,654}});
    cut(p,blue,12,{-20,719},{{101,588,185,582,396,680}});
    cut(p,paper,8,{79,636},{{155,594,288,655,375,696}});
    cut(p,aqua,3,{65,688},{{218,579,315,748,534,708}});
    cut(p,mist,8,{691,644},{{871,603,1018,498,1196,546}});
    cut(p,paper,6,{867,600},{{1091,510,1210,560,1307,577}});
    cut(p,teal,8,{763,653},{{968,625,1118,549,1307,607}});
    cut(p,blue,17,{503,693},{{728,733,1040,552,1297,664}});
    cut(p,teal,10,{665,714},{{941,698,1126,580,1301,700}});
    cut(p,mist,5,{828,724},{{1104,605,1188,684,1313,722}});
    cut(p,blue,14,{986,731},{{1107,655,1198,711,1245,732}});
}
QImage poster() {
    QImage art(page,QImage::Format_ARGB32_Premultiplied);
    art.setColorSpace(QColorSpace::SRgb);
    art.fill(paper);
    QPainter p(&art);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(Qt::NoPen);
    sunset(p);beyond(p);breaker(p);foreground(p);
    p.end();
    QRandomGenerator fibers(643);
    for (int y=0;y<art.height();++y) {
        auto *row=reinterpret_cast<QRgb *>(art.scanLine(y));
        for (int x=0;x<art.width();++x) {
            const int grain=fibers.bounded(10)-fibers.bounded(10);
            auto tone=[&](int c){return std::clamp(c+grain,0,255);};
            row[x]=qRgb(tone(qRed(row[x])),tone(qGreen(row[x])),tone(qBlue(row[x])));
        }
    }
    return art;
}

QImage grid() {
    QImage cells(page,QImage::Format_ARGB32_Premultiplied);
    cells.setColorSpace(QColorSpace::SRgb);
    cells.fill(paper);
    QPainter p(&cells);
    const std::array<QColor,8> strips{red,QColor("#f69b48"),QColor("#ffc978"),mist,aqua,teal,ocean,blue};
    for (int y=0;y<18;++y) for (int x=0;x<32;++x) {
        const auto &color=strips[x/4];
        const int left=x*40,top=y*40;
        p.fillRect(left+1,top+1,38,38,(x+y)%2 ? color : color.darker(114));
    }
    return cells;
}
}
int main(int argc,char **argv) {
    QGuiApplication app(argc,argv);
    try {
        check(argc==2,"Usage: liquify_study output-directory");
        const QDir dir(app.arguments().at(1));
        check((!dir.exists() && QDir().mkpath(dir.absolutePath())) || (dir.exists() && dir.isEmpty()),
              "Choose a fresh output folder");
        auto doc=Document::create(false,page,12,"Tidal curves",1);
        const auto image=poster(),squares=grid();
        auto &top=doc.layers.first();
        top.name="Waves";
        auto &waves=top.drawings.first().artwork.first();
        waves.name="Tidal curves";
        waves.pixels.importImage(image);
        auto drawing=doc.blankDrawing(0,1);
        drawing.artwork.first().name="Grid";
        drawing.artwork.first().pixels.importImage(squares);
        doc.layers.append(Layer{doc.nextId++,"Test grid",false,false,{drawing}});
        check(doc.valid(),"Invalid Liquify study");
        const auto folder=dir.filePath(doc.name+".celproj"),png=dir.filePath(doc.name+".png");
        QString error;
        Project project{doc,{},0};
        check(save(folder,project,error),error);
        auto saved=load(folder,error);
        check(saved && !saved->recovered && !saved->legacy && saved->doc.length==1 &&
              saved->doc.layers.size()==2 && !saved->doc.layers[0].locked && !saved->doc.layers[1].locked &&
              !saved->doc.layers[1].visible && saved->doc.image(0)==image,
              "Illustration changed on reload "+error);
        check(image.save(png) && QImage(png).convertToFormat(image.format())==saved->doc.image(0),
              "PNG differs from the reopened project");
        saved->doc.layers[0].visible=false;
        saved->doc.layers[1].visible=true;
        check(saved->doc.image(0)==squares,"Test grid changed on reload");
        std::cout<<"Verified Tidal curves, its 1280 x 720 PNG and the hidden grid after reopening.\n";
    } catch (const std::exception &e) {
        std::cerr<<e.what()<<'\n';
        return 1;
    }
}
