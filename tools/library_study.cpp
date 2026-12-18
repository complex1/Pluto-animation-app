// QT_QPA_PLATFORM=offscreen build/library_study path/to/new-directory
#include "brush_pack.h"
#include "store.h"
#include <QDir>
#include <QFile>
#include <QFont>
#include <QGuiApplication>
#include <QPainter>
#include <QRandomGenerator>
#include <algorithm>
#include <array>
#include <cmath>
#include <iostream>
#include <numbers>
#include <stdexcept>

using namespace cel;
namespace {
constexpr QSize page{1280,720};
const QColor ink("#13283a"),pine("#154954"),mint("#73c3ad"),cream("#fff3cd"),gold("#ffc55d"),
             flame("#f25929"),copper("#ca3825"),peach("#ff9353"),umber("#582334");
void check(bool ok,const QString &message) {
    if (!ok) throw std::runtime_error(message.toStdString());
}
using Curve=std::array<double,6>;
QPainterPath path(QPointF start,std::initializer_list<Curve> segments) {
    QPainterPath line(start);
    for (auto [x,y,u,v,a,b]:segments) line.cubicTo(x,y,u,v,a,b);
    return line;
}
void fill(QPainter &p,QColor color,QPointF start,std::initializer_list<Curve> curves) {
    p.fillPath(path(start,curves),color);
}

// Build custom tips in white on black so that pressure, rotation and
// scatter all pass through the normal brush engine, even for the foliage.
enum Tip { Gouache, Fur, Cedar, Flower, Pollen };
QImage tip(Tip which) {
    QImage image(192,192,QImage::Format_RGB32);
    image.fill(Qt::black);
    QPainter p(&image);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(Qt::NoPen);
    p.setBrush(Qt::white);
    QRandomGenerator r(37571);
    if (which==Gouache) {
        for (int i=0;i<105;++i) {
            const double y=8+r.bounded(176);
            const auto g=r.bounded(110,256);
            p.setBrush(QColor(g,g,g));
            p.drawEllipse(QPointF(92+r.bounded(13),y),r.bounded(20,80),r.bounded(1,6));
        }
    } else if (which==Fur) {
        for (double y:{14.,39.,63.,79.,107.,140.,153.,175.}) {
            const double h=r.bounded(3,12);
            fill(p,Qt::white,{double(r.bounded(6,48)),y},{{49,y-h,152,y-h,180,y},
                 {145,y+h,49,y+h,42,y}});
        }
    } else if (which==Cedar) {
        fill(p,Qt::white,{1,92},{{42,93,130,92,188,96},{130,99,42,101,1,100}});
        for (int i=0;i<6;++i) {
            const double x=17+i*23;
            const double h=78.-i*10;
            for (int side:{-1,1}) {
                const double y=96+side*h;
                fill(p,Qt::white,{x,96},{{x+16,96+side*h*.53,x+34,y,x+55,y},
                      {x+47,y+side*15,x+36,96+side*h*.26,x,96}});
            }
        }
    } else if (which==Flower) {
        p.translate(96,96);
        for (int i=0;i<6;++i) {
            fill(p,Qt::white,{0,-13},{{-58,-43,-24,-109,0,-86},{24,-109,58,-43,0,-13}});
            p.rotate(60);
        }
        p.drawEllipse(QPointF{},10,10);
    }
    p.end();
    return image.convertToFormat(QImage::Format_Grayscale8);
}

BrushPack woodland() {
    Brush gouache;
    gouache.name="Dry gouache";
    gouache.tip=tip(Gouache);
    gouache.follow=true;
    gouache.spacing=13;
    gouache.rotationJitter=6;
    gouache.dynamics.flow.base=66;
    gouache.dynamics.size.minimum=16;
    gouache.grain=QImage(128,128,QImage::Format_Grayscale8);
    QRandomGenerator noise(1995);
    for (int y=0;y<128;++y)
        for (int x=0;x<128;++x) gouache.grain.scanLine(y)[x]=noise.bounded(256);
    gouache.scale=130;
    gouache.depth=98;
    gouache.contrast=42;
    Brush fur;
    fur.name="Fox fur";
    fur.tip=tip(Fur);
    fur.spacing=11;
    fur.follow=true;
    fur.dynamics.stretch=55;
    fur.dynamics.flow.base=64;
    fur.dynamics.size.minimum=18;
    Brush cedar;
    cedar.name="Cedar";
    cedar.tip=tip(Cedar);
    cedar.spacing=48;
    cedar.follow=true;
    cedar.rotationJitter=4;
    cedar.dynamics.size.minimum=54;
    Brush flower;
    flower.name="Wildflower";
    flower.tip=tip(Flower);
    flower.spacing=105;
    flower.rotationJitter=180;
    flower.dynamics.size={95,56,100,19,90};
    flower.dynamics.scatter=12;
    flower.perDab=true;
    flower.hue=9;
    flower.saturation=7;
    Brush pollen;
    pollen.name="Pollen";
    pollen.spacing=20;
    pollen.dynamics.count=4;
    pollen.dynamics.countJitter=40;
    pollen.dynamics.scatter=41;
    pollen.dynamics.size={12,4,24,48,70};
    pollen.dynamics.opacity={90,62,100,32};
    return {"Woodland",{{gouache,46},{fur,43},{cedar,58},{flower,38},{pollen,52}}};
}

void stroke(Surface &surface,const Preset &preset,QColor color,const QPainterPath &line,
            quint32 variant,double width=0,double light=.05) {
    Stroke s;
    s.device="pen";
    s.brush=preset.brush;
    s.width=width>0 ? width : preset.width;
    color.setAlphaF(color.alphaF()*preset.strength*.01);
    s.color=s.secondary=color;
    s.variant=variant;
    const int count=std::max(12,qRound(line.length()/2));
    for (int i=0;i<=count;++i) {
        const double t=double(i)/count;
        const double pressure=light+(1-light)*std::sin(t*std::numbers::pi);
        s.points.append({quint64(i*4),line.pointAtPercent(t),pressure,0,0,{}});
    }
    surface.replay(s);
}

void drawSamples(Surface &examples,const BrushPack &pack) {
    const std::array swatches{pine,copper,QColor("#168477"),flame,QColor("#c78016")};
    for (int i=0;i<pack.presets.size();++i) {
        const double y=174+i*74;
        const auto &preset=pack.presets[i];
        const auto line=path({932,y+7},{{992,y-53,1116,y+58,1201,y-12}});
        const auto before=examples.tiles;
        stroke(examples,preset,swatches.at(i),line,26+i);
        check(examples.tiles!=before,"Empty sample for "+preset.brush.name);
    }
}

QImage paper(const BrushPack &pack) {
    QImage image(page,QImage::Format_ARGB32_Premultiplied);
    image.fill(QColor("#faf4e4"));
    QPainter p(&image);
    p.setRenderHints(QPainter::Antialiasing|QPainter::TextAntialiasing);
    const QColor muted("#687976"),rule("#cccbbc");
    auto label=[&](int x,int y,QString text,int size,QColor color,bool title=false,double tracking=0.) {
        QFont font(title ? "Georgia" : "Avenir Next");
        font.setPixelSize(size);
        font.setWeight(title ? QFont::Normal : QFont::DemiBold);
        font.setLetterSpacing(QFont::AbsoluteSpacing,tracking);
        p.setFont(font);
        p.setPen(color);
        p.drawText(x,y,text);
    };
    label(698,101,pack.name,68,ink,true);
    label(1100,90,"BRUSH SET",16,muted,false,2.6);
    for (int i=0;i<pack.presets.size();++i) {
        const int y=174+74*i;
        label(702,y+7,"0"+QString::number(i+1),17,muted);
        label(746,y+8,pack.presets[i].brush.name,23,ink);
    }
    p.setPen(QPen(rule,1));
    for (int y:{132,507}) p.drawLine(702,y,1220,y);
    label(701,557,"Practice",31,ink,true);
    label(852,555,"Try a few strokes here.",18,muted);
    p.setPen(QPen(QColor("#c5c9be"),2.,Qt::SolidLine,Qt::RoundCap));
    for (int y=587;y<=689;y+=22)
        for (int x=706;x<=1220;x+=22) p.drawPoint(x,y);
    p.end();
    QRandomGenerator fibers(776);
    for (int y=0;y<page.height();++y) {
        auto *row=reinterpret_cast<QRgb *>(image.scanLine(y));
        for (int x=0;x<page.width();++x) {
            const int grain=fibers.bounded(5)-fibers.bounded(5);
            row[x]=qRgb(qRed(row[x])+grain,qGreen(row[x])+grain,qBlue(row[x])+grain);
        }
    }
    return image;
}

void tree(QPainter &p,QColor color,double x,double y,double size) {
    p.save();
    p.translate(x,y);p.scale(size,size);
    p.setBrush(color);
    p.drawRect(QRectF(-1.5,20,3,112));
    for (int i=0;i<5;++i) {
        const double w=10.+i*5;
        const double v=i*19.;
        fill(p,color,{0,v},{{-.2*w,v+15,-.4*w,v+26,-w,v+36},{-w*.6,v+40,.6*w,v+40,w,v+36},
                         {.4*w,v+26,.2*w,v+15,0,v}});
    }
    p.restore();
}

QImage twilight() {
    QImage sky(640,720,QImage::Format_ARGB32_Premultiplied);
    QPainter p(&sky);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(Qt::NoPen);
    QLinearGradient blue(0,0,0,319);
    blue.setColorAt(0,ink);blue.setColorAt(.56,QColor("#236478"));blue.setColorAt(1,mint);
    p.fillRect(sky.rect(),blue);
    QRandomGenerator r(617);
    p.setBrush(cream);
    for (int i=0;i<113;++i) {
        const double radius=r.generateDouble()*1.4+.5;
        p.drawEllipse(QPointF(r.bounded(640),r.bounded(214)),radius,radius);
    }
    for (auto [x,y,size]:std::initializer_list<std::array<double,3>>{
             {120,76,8},{331,98,7},{458,66,12},{510,136,6},{398,174,8},{156,160,5}}) {
        p.save();p.translate(x,y);p.scale(size,size*1.35);
        for (int i=0;i<4;++i) {
            fill(p,cream,{0,0},{{0,0,0,1,0,1},{0,.25,.19,0,1,0}});
            p.rotate(90);
        }
        p.restore();
    }
    QLinearGradient moon(0,55,0,220);
    moon.setColorAt(0,cream);moon.setColorAt(1,gold);
    p.setBrush(moon);
    p.drawEllipse(QPointF(223,134),78,78);
    const QColor cloud("#ffe5ac");
    fill(p,cloud,{84,157},{{151,150,206,148,269,153},{216,159,159,158,84,157}});
    fill(p,cloud,{244,184},{{321,177,355,172,403,180},{347,183,312,185,244,184}});
    for (int i=0;i<3;++i) {
        const auto shade=std::array{QColor("#438f8a"),QColor("#196573"),pine}[i];
        QPainterPath ridge({-12.,740.});
        for (double x=-12;x<690;x+=10.+r.bounded(20)) {
            const double base=214+51*i+44*std::sin(x*.011-.68*i-.47);
            ridge.lineTo(x,base);
            const double h=44+i*35+r.bounded(45);
            tree(p,shade,x,base-h*.76,h*.01);
        }
        ridge.lineTo(690,740);
        p.fillPath(ridge,shade);
    }
    for (auto [x,y,scale]:std::initializer_list<std::array<double,3>>{
             {9,5,4.7},{68,102,3.5},{129,203,2.4},{543,150,2.8},{595,71,3.8},{644,-20,5.8}})
        tree(p,ink,x,y,scale);
    fill(p,ink,{-5,304},{{147,500,484,530,645,324},{645,480,645,580,645,740},{448,740,135,740,-5,740}});
    p.end();
    for (int y=0;y<sky.height();++y) {
        auto *row=reinterpret_cast<QRgb *>(sky.scanLine(y));
        for (int x=0;x<sky.width();++x) {
            const int g=r.bounded(8)-r.bounded(8);
            auto shift=[g](int c){return std::clamp(c+g,0,255);};
            row[x]=qRgb(shift(qRed(row[x])),shift(qGreen(row[x])),shift(qBlue(row[x])));
        }
    }
    return sky;
}

QImage fox() {
    QImage animal(640,720,QImage::Format_ARGB32_Premultiplied);
    animal.fill(Qt::transparent);
    QPainter p(&animal);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(Qt::NoPen);
    // The back, curled haunch and dark legs tuck behind the brush of the tail.
    fill(p,peach,{70,465},{{69,263,299,245,387,339},{481,416,479,491,357,524},
                           {245,594,73,560,70,465}});
    fill(p,flame,{70,469},{{82,275,273,259,387,339},{475,419,453,495,345,524},
                           {245,594,73,560,70,469}});
    fill(p,copper,{135,460},{{197,308,326,314,437,390},{425,507,243,554,135,460}});
    fill(p,umber,{98,438},{{195,396,280,501,329,432},{346,413,398,417,418,482},
                           {329,594,187,558,98,438}});
    // Cream throat and the countershaded edge beneath the near cheek.
    fill(p,cream,{288,362},{{347,394,367,431,425,447},{362,488,306,457,303,453},
                            {329,452,323,449,330,442},{301,443,276,406,288,362}});
    fill(p,QColor("#e1a370"),{299,402},{{320,429,347,443,394,448},{369,416,352,397,299,402}});
    // Tail wraps around from the rump and turns up beneath the nose.
    fill(p,copper,{73,411},{{144,445,234,485,396,460},{494,452,523,438,569,403},
                             {567,544,408,589,227,570},{112,555,49,502,73,411}});
    fill(p,flame,{79,385},{{127,354,144,432,247,458},{374,490,489,460,540,432},
                            {510,542,294,572,179,542},{95,519,48,460,79,385}});
    fill(p,peach,{79,385},{{91,356,153,400,189,425},{254,467,325,475,391,463},
                           {251,511,176,411,145,421},{153,411,173,416,174,415},
                           {137,389,116,389,79,385}});
    fill(p,cream,{354,461},{{469,451,520,447,573,395},{557,514,447,550,360,555},
                            {384,539,404,523,413,508},{387,519,375,524,349,525},
                            {379,509,390,499,399,486},{382,491,357,490,329,485},
                            {359,479,368,476,382,470}});
    fill(p,QColor("#f6c280"),{366,553},{{475,533,543,489,573,395},{556,517,445,551,366,553}});
    fill(p,QColor("#efb47c"),{384,451},{{398,462,411,467,434,449},{419,473,398,475,384,451}});
    fill(p,peach,{305,341},{{272,330,255,279,255,203},{317,219,344,251,366,292}});
    fill(p,flame,{461,300},{{465,269,488,233,542,208},{545,269,536,331,495,347}});
    fill(p,umber,{306,319},{{279,296,271,262,267,223},{319,247,335,268,356,314}});
    fill(p,umber,{471,305},{{482,273,509,242,530,229},{527,279,524,310,496,327}});
    fill(p,peach,{315,322},{{299,305,288,278,287,257},{317,275,334,290,349,318}});
    fill(p,peach,{472,309},{{486,289,498,270,515,262},{516,283,505,303,495,318}});
    const auto head=path({258,384},{{295,342,320,270,402,273},{485,269,496,347,554,376},
                         {520,411,462,405,427,445},{413,461,400,470,385,451},{339,412,291,422,258,384}});
    QLinearGradient cheeks(410,267,413,450);
    cheeks.setColorAt(0,peach);cheeks.setColorAt(1,QColor("#ed4523"));
    p.fillPath(head,cheeks);
    fill(p,cream,{257,381},{{307,358,368,384,391,415},{402,423,406,423,414,413},
                            {439,384,501,352,555,374},{533,398,494,411,451,423},
                            {429,430,422,458,404,462},{389,465,377,440,354,431},
                            {327,420,273,409,257,381}});
    // Closed eyes and little dashes of reflected light.
    for (int side:{-1,1}) {
        p.save();p.translate(403,379);p.scale(side,1);
        fill(p,QColor("#ffbf79"),{13,-45},{{17,-63,28,-74,44,-76},{35,-72,23,-59,13,-45}});
        fill(p,QColor("#ffbf79"),{11,-58},{{10,-73,15,-78,24,-83},{17,-74,15,-66,11,-58}});
        fill(p,umber,{28,-11},{{43,4,61,2,83,-13},{66,9,37,12,28,-11}});
        fill(p,cream,{39,-26},{{36,-35,52,-41,63,-37},{61,-32,44,-26,39,-26}});
        fill(p,peach,{79,9},{{101,4,105,5,114,10},{98,16,87,14,79,9}});
        for (int i=0;i<3;++i) {
            p.setBrush(umber);
            p.drawEllipse(QPointF(39.+i*10,29.-i*5),1.7,1.7);
        }
        p.restore();
    }
    fill(p,umber,{387,437},{{394,432,414,433,419,437},{419,444,408,453,404,453},
                            {399,453,388,443,387,437}});
    fill(p,peach,{395,440},{{396,437,407,436,409,439},{404,438,400,441,395,440}});
    return animal;
}

void undergrowth(Surface &surface,const BrushPack &pack) {
    const auto &cedar=pack.presets[Cedar];
    const auto &flower=pack.presets[Flower];
    const auto &dust=pack.presets[Pollen];
    auto branch=[&](int id,QColor color,QPointF base,Curve curve,double width) {
        stroke(surface,cedar,color,path(base,{curve}),id,width,.42);
    };
    branch(4,pine,{47,758},{50,637,95,574,185,542},121);
    branch(5,pine,{477,764},{511,649,593,587,646,569},104);
    branch(6,QColor("#23776f"),{380,749},{340,669,227,624,142,622},92);
    branch(7,QColor("#288481"),{10,659},{66,561,56,510,16,406},81);
    branch(8,mint,{651,679},{601,627,600,521,610,427},78);
    branch(9,mint,{12,739},{57,645,125,582,166,578},83);
    branch(10,QColor("#438f8a"),{285,750},{335,656,426,608,519,599},87);
    branch(11,QColor("#76b997"),{122,731},{143,688,178,661,235,657},52);
    branch(12,pine,{369,764},{437,684,497,670,569,664},91);
    stroke(surface,dust,gold,path({36,556},{{225,671,436,647,602,533}}),13,62);
    stroke(surface,flower,peach,path({21,590},{{61,607,114,611,156,611}}),29,40,.54);
    stroke(surface,flower,gold,path({192,606},{{253,611,313,641,390,656}}),48,44,.36);
    stroke(surface,flower,cream,path({350,607},{{447,585,508,569,570,523}}),47,38,.24);
    stroke(surface,flower,flame,path({434,686},{{500,678,565,634,613,598}}),49,58,.39);
    stroke(surface,flower,cream,path({113,710},{{155,684,193,697,267,706}}),52,34,.41);
}

Document study(const BrushPack &pack) {
    auto doc=Document::create(false,page,12,"Foxglove",1);
    doc.layers.first().name="Practice · Draw here";
    doc.layers.first().drawings.first().artwork.first().name="Practice";
    auto add=[&](const QString &name)->Surface & {
        auto marks=doc.blankDrawing(0,1);
        marks.artwork.first().name=name;
        doc.layers.append(Layer{doc.nextId++,name,true,true,{marks}});
        return doc.layers.last().drawings.first().artwork.first().pixels;
    };
    drawSamples(add("Brush samples"),pack);
    undergrowth(add("Meadow"),pack);
    auto &tufts=add("Fur");
    const auto &fur=pack.presets[Fur];
    stroke(tufts,fur,peach,path({107,368},{{144,317,203,307,250,313}}),55,20);
    stroke(tufts,fur,QColor("#f47c33"),path({97,441},{{141,507,252,523,325,504}}),17,27);
    stroke(tufts,fur,QColor("#e74426"),path({156,524},{{198,540,262,555,337,535}}),18,15);
    stroke(tufts,fur,QColor("#f6c280"),path({404,524},{{466,504,509,477,543,439}}),22,14);
    add("Sleeping fox").importImage(fox());
    auto &wood=add("Cedar boughs");
    const auto &cedar=pack.presets[Cedar];
    stroke(wood,cedar,pine,path({-30,70},{{46,61,75,51,164,-30}}),31,98,.63);
    stroke(wood,cedar,ink,path({485,-17},{{534,43,599,29,672,61}}),56,93,.45);
    stroke(wood,cedar,mint,path({17,502},{{34,431,65,357,112,304}}),91,75,.47);
    stroke(wood,cedar,QColor("#398d82"),path({626,533},{{552,464,547,348,601,242}}),49,95,.68);
    stroke(wood,pack.presets[Gouache],QColor("#24736e"),path({49,558},{{227,600,473,593,598,520}}),5,84);
    stroke(wood,pack.presets[Gouache],pine,path({75,558},{{252,618,425,588,547,553}}),6,38);
    add("Moonlit hills").importImage(twilight());
    add("Paper and lettering").importImage(paper(pack));
    check(doc.valid(),"Invalid Foxglove project");
    return doc;
}

BrushPack writePack(const QDir &dir) {
    const auto pack=woodland();
    QString error;
    const auto bytes=encodePack(pack,error);
    check(!bytes.isEmpty(),error);
    QFile file(dir.filePath(pack.name+".celbrushes"));
    check(file.open(QIODevice::WriteOnly|QIODevice::NewOnly) && file.write(bytes)==bytes.size() &&
          file.flush(),"Could not write the Woodland pack");
    file.close();
    check(file.open(QIODevice::ReadOnly),"Cannot reopen the Woodland pack");
    const auto saved=decodePack(file.readAll(),error);
    check(saved && *saved==pack,"Woodland brush changed on reload "+error);
    Surface first{TileEdge,{},page},second{TileEdge,{},page};
    drawSamples(first,pack);
    drawSamples(second,*saved);
    check(first.tiles==second.tiles,"Woodland strokes changed after reopening");
    return *saved;
}
}

int main(int argc,char **argv) {
    QGuiApplication app(argc,argv);
    try {
        check(argc==2,"Usage: library_study output-directory");
        QDir dir(app.arguments().at(1));
        check((dir.exists() && dir.isEmpty()) || (!dir.exists() && QDir().mkpath(dir.absolutePath())),
              "Choose a fresh output directory");
        const auto pack=writePack(dir);
        Project project{study(pack),{},0};
        const auto illustration=project.doc.image(0);
        const auto folder=dir.filePath(project.doc.name+".celproj");
        const auto png=dir.filePath(project.doc.name+".png");
        QString error;
        check(save(folder,project,error),error);
        const auto saved=load(folder,error);
        check(saved && !saved->recovered && !saved->legacy && !saved->doc.layers.first().locked &&
              saved->doc.layers.first().drawings.first().artwork.first().pixels.tiles.isEmpty() &&
              saved->doc.image(0)==illustration,"Foxglove changed after reopening "+error);
        check(illustration.save(png) && QImage(png).convertToFormat(illustration.format())==illustration,
              "Foxglove PNG changed on reload");
        std::cout<<"Verified Foxglove, its 1280 x 720 PNG, blank practice layer and all five Woodland presets. "
                 <<"All brush samples matched pixel for pixel after reopening.\n";
    } catch (const std::exception &e) {
        std::cerr<<e.what()<<'\n';
        return 1;
    }
}
