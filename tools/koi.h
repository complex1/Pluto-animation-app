#pragma once
#include "model.h"
#include <algorithm>
#include <utility>

namespace cel {
// The spine follows the local X axis. The body, fins and details are separate
// paths so the swim can bend their handles together in the same coordinate space.
inline VectorArt koi(bool pearl) {
    using Path=QPainterPath;
    using P=QPointF;
    const QColor clear(Qt::transparent),cream("#fff9d9"),light("#fffdf0"),gold("#ffcf61"),
        ink("#14172b"),sumi("#24304a"),rim("#ffefa7");
    VectorArt fish;
    QTransform side;
    auto draw=[&](const Path &path,QColor color,QColor stroke=Qt::transparent,double width=0.) {
        fish.shapes.append({side.map(path),color,stroke,width});
    };
    auto tint=[&](P a,P b,QColor first,QColor last,QGradientStops stops={}) {
        fish.shapes.last().gradient=Gradient{false,side.map(a),side.map(b),first,last,std::move(stops)};
    };
    auto thread=[&](Path path,QColor color,double width) {draw(path,clear,color,width);};
    auto arc=[](P a,P b,P c,P d) {
        Path path(a);
        path.cubicTo(b,c,d);
        return path;
    };
    auto oval=[](P center,double w,double h) {
        Path path;
        path.addEllipse(center,w,h);
        return path;
    };
    const QColor silk=pearl ? "#c6dbfff2" : "#e7ffdc93";
    const QColor fan=pearl ? "#e8a1cbc7" : "#f4ed5539";
    const QColor edge=pearl ? "#ddf7ffe7" : "#eaffedac";

    // A forked caudal fin, two uneven ribbons with a deep scallop between them.
    Path tail({-100,-9});
    tail.cubicTo(-139,-6,-149,-62,-205,-48);
    tail.cubicTo(-187,-43,-187,-36,-176,-22);
    tail.cubicTo(-168,-12,-158,-5,-141,-2);
    tail.cubicTo(-167,3,-171,14,-180,29);
    tail.cubicTo(-184,36,-193,42,-201,45);
    tail.cubicTo(-157,57,-143,17,-102,11);
    tail.closeSubpath();
    draw(tail,clear,edge,1.4);
    tint({-108,0},{-205,0},fan,"#bbfffbd5",{{.36,silk},{.7,pearl ? "#a9a3dbd4" : "#deff8744"}});
    for (int sign : {1,-1}) {
        side=QTransform::fromScale(1,sign);
        Path rays;
        rays.addPath(arc({-117,4},{-145,7},{-167,43},{-192,44}));
        rays.addPath(arc({-118,4},{-148,7},{-163,34},{-181,38}));
        rays.addPath(arc({-122,3},{-154,7},{-158,21},{-171,27}));
        rays.addPath(arc({-123,1},{-149,4},{-152,11},{-164,15}));
        thread(rays,"#affffbd3",1.1);
        Path streak=arc({-110,2},{-139,4},{-158,25},{-172,31});
        streak.cubicTo(-154,17,-145,1,-110,2);
        draw(streak,pearl ? "#b4406878" : "#d5cf472d");

        // Paired pelvic and pectoral fans sit underneath the flank.
        Path pelvic({-43,23});
        pelvic.cubicTo(-58,37,-75,53,-101,46);
        pelvic.cubicTo(-88,42,-87,29,-78,26);
        pelvic.cubicTo(-88,27,-92,23,-96,21);
        pelvic.cubicTo(-75,18,-65,16,-54,14);
        pelvic.closeSubpath();
        draw(pelvic,clear,edge,1.15);
        tint({-59,22},{-92,46},fan,"#72fff6ce",{{.62,silk}});
        thread(arc({-61,24},{-78,28},{-78,40},{-93,45}),edge,1.3);
        thread(arc({-58,24},{-71,29},{-75,38},{-82,40}),edge,1.15);

        const double tip=sign==1 ? 81 : 77;
        Path fin({84,32});
        fin.cubicTo(80,56,53,tip+9,12,tip);
        fin.cubicTo(22,tip-4,26,tip-9,27,tip-12);
        fin.cubicTo(21,tip-12,17,tip-14,14,tip-17);
        fin.cubicTo(28,tip-20,29,54,36,48);
        fin.cubicTo(27,46,25,43,23,40);
        fin.cubicTo(47,42,59,22,84,32);
        draw(fin,clear,edge,1.5);
        tint({72,36},{34,tip+3},fan,"#96ffeaba",{{.5,silk},{.77,pearl ? "#9a97d6cf" : "#a9ffab6a"}});
        Path finRays;
        finRays.addPath(arc({73,39},{67,57},{44,tip-2},{22,tip-1}));
        finRays.addPath(arc({69,40},{61,57},{48,tip-11},{32,tip-7}));
        finRays.addPath(arc({66,40},{56,57},{46,tip-15},{29,tip-13}));
        finRays.addPath(arc({62,39},{54,50},{42,tip-21},{25,tip-17}));
        finRays.addPath(arc({57,40},{49,47},{46,tip-25},{35,tip-22}));
        thread(finRays,"#cafffad8",1.1);
        Path ridge=arc({83,33},{80,51},{61,tip-2},{28,tip});
        ridge.cubicTo(53,tip-3,75,51,73,37);
        draw(ridge,edge);
    }
    side={};

    Path body({-120,-8});
    body.cubicTo(-88,-12,-77,-22,-53,-28);
    body.cubicTo(-34,-34,-21,-39,4,-42);
    body.cubicTo(26,-45,53,-46,74,-42);
    body.cubicTo(95,-39,114,-34,127,-26);
    body.cubicTo(141,-19,148,-12,149,-5);
    body.cubicTo(151,-2,151,3,149,6);
    body.cubicTo(146,13,139,20,128,26);
    body.cubicTo(112,36,91,41,73,43);
    body.cubicTo(49,47,26,44,4,42);
    body.cubicTo(-22,39,-40,32,-59,26);
    body.cubicTo(-83,18,-95,13,-120,11);
    body.cubicTo(-116,5,-116,-3,-120,-8);
    draw(body,clear);
    if (pearl) tint({0,-45},{0,46},"#a3ded7","#6396a6",
        {{.15,"#eaffec"},{.39,"#fff9dd"},{.7,"#e3edda"},{.89,"#9dccca"}});
    else tint({0,-45},{0,46},"#ffa947","#8a2340",
        {{.2,"#ff9836"},{.43,"#ff6826"},{.68,"#f03320"},{.86,"#c01b2c"}});

    // Asymmetrical pigment islands follow the same outer curves as the body.
    auto patch=[&](Path path) {
        draw(path,clear);
        if (pearl) tint({0,-42},{0,44},"#ff9b32","#b11d37",{{.4,"#ff5725"},{.66,"#eb3321"}});
        else tint({0,-42},{0,44},"#fffddc","#91aab9",{{.44,light},{.72,"#fff1ca"}});
    };
    if (!pearl) {
        Path collar({74,-42});
        collar.cubicTo(95,-39,114,-34,127,-26);
        collar.cubicTo(113,-26,107,-15,93,-19);
        collar.cubicTo(82,-23,76,-15,78,-5);
        collar.cubicTo(82,10,62,12,65,23);
        collar.cubicTo(67,32,87,24,73,43);
        collar.cubicTo(49,47,26,44,4,42);
        collar.cubicTo(30,43,12,20,37,18);
        collar.cubicTo(50,18,53,13,51,5);
        collar.cubicTo(47,-9,69,-11,64,-23);
        collar.cubicTo(59,-31,65,-38,74,-42);
        patch(collar);
        Path flank({-53,-28});
        flank.cubicTo(-34,-34,-21,-39,4,-42);
        flank.cubicTo(10,-31,-10,-31,-6,-17);
        flank.cubicTo(-3,-6,-23,-7,-23,0);
        flank.cubicTo(-23,12,-39,7,-42,3);
        flank.cubicTo(-46,-3,-57,-4,-49,-16);
        flank.cubicTo(-44,-21,-47,-26,-53,-28);
        patch(flank);
        Path waist({-120,11});
        waist.cubicTo(-113,2,-102,7,-94,-2);
        waist.cubicTo(-82,-16,-68,-11,-68,0);
        waist.cubicTo(-68,12,-55,12,-59,26);
        waist.cubicTo(-83,18,-95,13,-120,11);
        patch(waist);
        Path cheek({128,26});
        cheek.cubicTo(112,36,91,41,73,43);
        cheek.cubicTo(96,34,94,27,93,23);
        cheek.cubicTo(89,9,102,9,107,14);
        cheek.cubicTo(115,21,122,17,128,26);
        patch(cheek);
    } else {
        Path head({76,-7});
        head.cubicTo(80,-28,106,-31,118,-18);
        head.cubicTo(126,-12,127,3,118,10);
        head.cubicTo(110,15,108,28,93,23);
        head.cubicTo(78,18,71,5,76,-7);
        patch(head);
        Path saddle({4,-42});
        saddle.cubicTo(26,-45,53,-46,74,-42);
        saddle.cubicTo(59,-40,68,-21,53,-21);
        saddle.cubicTo(39,-21,44,0,21,-4);
        saddle.cubicTo(1,-7,14,-20,-2,-22);
        saddle.cubicTo(-17,-24,-7,-36,4,-42);
        patch(saddle);
        Path flank({4,42});
        flank.cubicTo(-22,39,-40,32,-59,26);
        flank.cubicTo(-37,29,-52,1,-32,3);
        flank.cubicTo(-21,6,-21,-11,-4,-4);
        flank.cubicTo(3,-1,3,10,12,10);
        flank.cubicTo(36,12,31,38,4,42);
        patch(flank);
        Path tailSpot({-120,-8});
        tailSpot.cubicTo(-88,-12,-77,-22,-53,-28);
        tailSpot.cubicTo(-50,-12,-73,-17,-72,-6);
        tailSpot.cubicTo(-72,12,-97,-1,-96,15);
        tailSpot.cubicTo(-100,14,-112,11,-120,11);
        tailSpot.cubicTo(-116,5,-116,-3,-120,-8);
        patch(tailSpot);
        Path blot({-57,-15});
        blot.cubicTo(-40,-17,-44,-32,-32,-29);
        blot.cubicTo(-19,-26,-38,-16,-21,-9);
        blot.cubicTo(-26,7,-45,-11,-49,3);
        blot.cubicTo(-60,11,-71,-7,-57,-15);
        draw(blot,sumi);
        Path cape({39,28});
        cape.cubicTo(26,14,58,10,49,-1);
        cape.cubicTo(61,-13,62,6,71,6);
        cape.cubicTo(89,7,86,27,70,28);
        cape.cubicTo(54,27,57,42,39,28);
        draw(cape,sumi);
        draw(oval({29,6},5,4),sumi);
        draw(oval({-77,8},5,3),ink);
        draw(oval({-42,17},6,4),sumi);
    }
    // Broken rows of scales, sparse towards the head and tail.
    for (int sign : {-1,1}) {
        side=QTransform::fromScale(1,sign);
        Path scales;
        for (int row=0;row<3;++row) {
            for (int i=0;i<8;++i) {
                const double x=-70+i*16+(row%2)*8;
                if ((row==2 && i<3) || (row==1 && (i==1 || i==6)) || (row==0 && i==4)) continue;
                const double y=(6+row*10)*(1.+std::min(0.,x*.005));
                scales.addPath(arc({x,y-4.7},{x-8,y-3},{x-8,y+3},{x,y+4.7}));
            }
        }
        thread(scales,sign<0 ? "#92fff2b8" : "#4ec3554a",1.05);
        Path gill=arc({82,38},{97,34},{112,23},{98,12});
        gill.cubicTo(107,26,89,32,82,38);
        draw(gill,"#7e912d39");
        thread(arc({84,37},{95,34},{101,27},{101,22}),cream,1.45);
    }
    side={};
    thread(body,"#c1ffecb0",1.2);
    // A low, folded dorsal follows the moving spine.
    Path dorsal({-85,4});
    dorsal.cubicTo(-51,1,12,7,51,-2);
    dorsal.cubicTo(24,-12,-15,-1,-42,-6);
    dorsal.cubicTo(-38,-4,-36,-3,-34,-2);
    dorsal.cubicTo(-52,-4,-78,-2,-85,4);
    draw(dorsal,"#a9ffc84e",rim,1.1);
    tint({-52,-6},{-52,6},"#f6fff2be","#94e94329",{{.7,"#caffb040"}});
    thread(arc({-70,2},{-19,-2},{24,4},{47,-2}),"#bdc5482e",1.6);
    for (int i=0;i<7;++i) {
        const double x=-22+9*i;
        thread(arc({x+4,0},{x,0},{x-4,-2},{x-5,-4}),"#b7fff7ca",1.);
    }

    // Small fragments of reflected gold follow the lower flank.
    Path flecks;
    for (auto p : {P{-62,13},P{-45,17},P{-16,24},P{-7,27},P{36,29},P{61,23},P{85,21}})
        flecks.addEllipse(p,1.5,1.25);
    draw(flecks,"#d8fff193");
    Path glimmer=arc({-46,24},{-23,32},{-22,31},{-8,35});
    glimmer.cubicTo(-28,33,-35,29,-46,24);
    draw(glimmer,"#b3ffb654");
    // Eyes, mouth and two pairs of tapering barbels.
    for (int sign : {-1,1}) {
        side=QTransform::fromScale(1,sign);
        draw(oval({118,24.5},9.,6.5),pearl ? sumi : QColor("#a32827"));
        draw(oval({118,24.},7.4,5.5),gold);
        draw(oval({119,23.8},5.7,4.8),ink);
        draw(oval({121,23.5-sign*1.5},1.8,1.55),light);
        draw(oval({135,9},2.7,1.5),pearl ? "#ab9086" : "#a03731");
        Path whisker({143,10});
        whisker.cubicTo(162,35,119,45,128,sign==1 ? 54 : 58);
        whisker.cubicTo(116,44,159,34,141,10);
        draw(whisker,cream);
        thread(arc({147,6},{158,13},{159,22},{156,26}),gold,1.5);
    }
    side={};
    thread(arc({146,-9},{149,-5},{149,5},{146,9}),pearl ? "#d9a06e" : "#ac2b29",2.);
    thread(arc({148,-6},{150,-3},{150,3},{148,6}),cream,1.8);
    // Catchlights on the shoulder and along the lacquered back.
    Path flare=arc({-26,-31},{-2,-47},{44,-45},{61,-38});
    flare.cubicTo(20,-40,6,-39,-26,-31);
    draw(flare,"#affff9ce");
    thread(arc({71,-37},{90,-36},{104,-30},{108,-27}),"#f5fff8d9",1.7);
    draw(oval({96,-16},8.,2.8),"#cdfff5cd");
    draw(oval({108,-13},2.7,2.),light);
    draw(oval({26,-31},4,1.8),cream);
    draw(oval({-66,-14},6.,1.9),rim);
    return fish;
}
} // namespace cel
