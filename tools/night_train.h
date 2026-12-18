#pragma once
#include "graphics.h"
#include <array>

// Four cars, in local drawing coordinates. Each cab uses the same silhouette
// with its own pilot, glazing, marker lamps and passenger details.
inline cel::VectorArt nightTrain() {
    using Path=QPainterPath;
    using Point=QPointF;
    const QColor clear(Qt::transparent), ink("#271936"), plum("#45254c"), rail("#725276"),
        maroon("#842440"), coral("#fa5840"), red("#dc3032"), rose("#ff9381"),
        pearl("#ffebbf"), gold("#ffc355"), light("#fffbce"), dusk("#ae5261");
    cel::VectorArt result;
    QTransform coordinates;
    auto draw=[&](const Path &p,QColor fill,QColor stroke=Qt::transparent,double width=0) {
        cel::VectorShape s;
        s.path=coordinates.map(p);
        s.fill=fill;
        s.stroke=stroke;
        s.width=width;
        result.shapes.append(std::move(s));
    };
    auto tint=[&](double y1,double y2,QColor from,QColor to) {
        result.shapes.last().gradient=cel::Gradient{false,coordinates.map(Point(0,y1)),
            coordinates.map(Point(0,y2)),from,to};
    };
    auto rect=[&](double x,double y,double w,double h,double r=0.) {
        Path p;
        if (r) p.addRoundedRect(x,y,w,h,r,r);
        else p.addRect(x,y,w,h);
        return p;
    };
    auto circle=[&](double x,double y,double r) {
        Path p;
        p.addEllipse({x,y},r,r);
        return p;
    };
    auto line=[&](std::initializer_list<Point> points) {
        Path p;
        for (const auto &pt : points) {
            if (p.elementCount()==0) p.moveTo(pt); else p.lineTo(pt);
        }
        return p;
    };
    // Accordion connections and the continuous low link behind each gap.
    for (double x : {386.,784.,1182.}) {
        draw(rect(x-9,39,30,81,5),plum,ink,3);
        draw(rect(x-9,110,30,17,5),ink);
        Path ribs;
        for (int i=0;i<3;++i) { ribs.moveTo(x+2+i*4,44);ribs.lineTo(x+2+i*4,108); }
        draw(ribs,clear,rail,1.6);
    }
    for (int i=0;i<4;++i) {
        const bool cab=i==0 || i==3;
        const double end=cab ? 317 : 385;
        const double door=cab ? 258 : 319;
        coordinates=QTransform::fromTranslate(i*398.,0);
        if (!i) { coordinates.translate(386,0);coordinates.scale(-1,1); }

        // Dark wheel bogies, exposed springs and equipment housings.
        draw(rect(19,114,337,19,8),ink);
        draw(rect(118,117,142,19,4),plum,ink,3);
        Path vents;
        for (int j=0;j<12;++j) vents.addRect(127+6*j,125,3,6);
        draw(vents,ink);
        draw(rect(224,127,21,3,1.5),rail);
        for (double axis : {70.,306.}) {
            for (double x : {axis-18,axis+18}) {
                draw(circle(x,135,13),ink);
                draw(circle(x,135,9.3),plum,rail,1.7);
            }
            draw(rect(axis-34,125,68,11,5),plum,ink,2.4);
            draw(line({{axis-17,135},{axis+17,135}}),clear,rail,3);
            Path hubs;
            hubs.addPath(circle(axis-18,135,4.6));
            hubs.addPath(circle(axis+18,135,4.6));
            draw(hubs,dusk,ink,1.8);
        }

        // Rooftop air intakes and sprung current collectors.
        for (double x : {32.,211.}) {
            draw(rect(x,14,70,14,5),rail,ink,2.5);
            draw(rect(x+4,15,62,3,1),rose);
            draw(rect(x+10,19,50,4,1),plum);
        }
        if (i==0 || i==2) {
            draw(rect(117,18,79,10,3),plum,ink,2);
            draw(line({{175,20},{131,11},{166,2}}),clear,ink,4);
            draw(line({{146,1.5},{185,1.5}}),clear,ink,3);
            draw(line({{170,18},{139,11}}),clear,rose,1.3);
        } else draw(rect(141,17,34,10,4),maroon,ink,2);

        Path body;
        body.moveTo(2,111);
        body.lineTo(2,38);body.quadTo(2,23,18,23);
        if (cab) {
            body.lineTo(289,23);
            body.cubicTo(326,23,334,30,348,48);
            body.lineTo(377,85);
            body.cubicTo(390,102,385,119,363,122);
        } else {
            body.lineTo(368,23);body.quadTo(384,23,384,38);
            body.lineTo(384,109);body.quadTo(384,122,370,122);
        }
        body.lineTo(14,122);body.quadTo(2,122,2,111);body.closeSubpath();
        draw(body,coral);tint(25,120,coral,red);
        draw(line({{11,29},{cab?307.:374.,29}}),clear,rose,3);
        draw(line({{22,26},{cab?294.:361.,26}}),clear,pearl,1.5);
        draw(line({{9,35},{cab?322.:378.,35}}),clear,maroon,2.1);

        Path belt;
        belt.moveTo(2,39);belt.lineTo(cab ? 335 : 384,39);
        if (cab) {
            belt.quadTo(343,42,347,49);
            belt.lineTo(374,85);belt.lineTo(369,85);
            belt.cubicTo(348,82,331,73,306,80);
            belt.quadTo(288,86,265,86);
        } else belt.lineTo(384,86);
        belt.lineTo(2,86);belt.closeSubpath();
        draw(belt,pearl);tint(39,86,light,QColor("#ffbf85"));
        draw(line({{2,88},{end-24,88}}),clear,maroon,1.7);
        draw(line({{2,107},{end-5,107}}),clear,rose,2);
        Path sill;
        sill.moveTo(2,111);
        sill.lineTo(cab?310:384,111);
        if (cab) sill.quadTo(352,111,383,104);
        if (cab) sill.cubicTo(380,116,374,120,363,122);
        else sill.quadTo(383,122,370,122);
        sill.lineTo(14,122);sill.quadTo(2,122,2,111);
        draw(sill,maroon);
        draw(line({{14,118},{cab?341.:371.,118}}),clear,plum,3.2);

        // Warm pools of light. Vary the passengers, luggage and glass
        // reflections in each window while keeping a common belt line.
        const int count=cab ? 4 : 5;
        const double pitch=cab ? 46 : 49;
        for (int j=0;j<count;++j) {
            const double x=71+j*pitch,w=pitch-6;
            const int seat=(3*j+7*i)%11;
            draw(rect(x,46,w,33,6),gold,ink,3);
            tint(48,77,seat==1?QColor("#ffbc59"):light,seat==1?QColor("#f37848"):QColor("#ffad48"));
            draw(line({{x+5,49},{x+w-5,49}}),clear,pearl,2.3);
            if (seat!=1 && seat!=8) {
                const double cx=x+(seat%2?.64:.37)*w,cy=seat==5?60.:63.;
                Path person;
                person.moveTo(cx-10,77.5);
                person.quadTo(cx-10,69,cx-4,68);
                person.cubicTo(cx-9,64,cx-7,cy-7,cx,cy-7);
                person.quadTo(cx+6,cy-7,cx+6,cy);
                person.lineTo(cx+7.5,cy+2);person.lineTo(cx+6,cy+2);
                person.quadTo(cx+6,cy+6,cx+3,cy+6);
                person.lineTo(cx+3,69);person.quadTo(cx+10,70,cx+11,77.5);
                person.closeSubpath();
                draw(person,seat%3 ? plum : dusk);
                if (seat==3 || seat==7) draw(circle(cx-5,cy-6,3.6),plum);
                if (seat==5) draw(rect(cx-7,cy-6,17,2.5,1),plum);
            }
            if (seat%3) draw(rect(x+3,66,7,11.5,2),maroon);
            if (!(seat%2))
                draw(line({{x+w-11,49},{x+w-5,49},{x+w-18,76},{x+w-25,76}}),QColor("#4ffffce7"));
            draw(line({{x+3,81},{x+w-3,81}}),clear,QColor("#eb9064"),1.5);
        }

        // Symmetrical sliding vestibule doors with dark jambs.
        for (double x : {19.,door}) {
            draw(rect(x,38,43,76,5),coral,maroon,2.8);
            draw(rect(x+1.5,43,40,40),pearl);
            draw(rect(x+1.5,84,40,27),red);
            draw(line({{x+21.5,39},{x+21.5,112}}),clear,maroon,2);
            Path glass;
            glass.addPath(rect(x+5,48,12.5,29,3));
            glass.addPath(rect(x+25.5,48,12.5,29,3));
            draw(glass,gold,ink,2.4);tint(48,76,light,QColor("#ff9e3d"));
            draw(line({{x+4,109},{x+39,109}}),clear,rose,1.5);
            draw(rect(x,114,43,4,2),ink);
            draw(rect(x+17,36,9,3,1),gold);
        }

        // Winged setting-sun badge.
        const double cx=cab ? 160 : 190;
        Path wings;
        for (int side : {-1,1}) for (int k=0;k<3;++k) {
            wings.moveTo(cx+side*16,94+3*k);
            wings.lineTo(cx+side*(58-9*k),94+3*k);
        }
        draw(wings,clear,gold,1.5);
        draw(circle(cx,97,11),maroon,pearl,1.7);
        draw(circle(cx,97,7),gold);
        draw(line({{cx-7,98},{cx+7,98}}),clear,maroon,1.7);
        draw(line({{cx-6,101},{cx+6,101}}),clear,maroon,1.7);
        if (cab) {
            Path cabWindow;
            cabWindow.moveTo(310,51);
            cabWindow.quadTo(310,46,315,46);
            cabWindow.lineTo(326,46);
            cabWindow.quadTo(330,46,333,51);
            cabWindow.lineTo(342,69);cabWindow.quadTo(344,73,338,73);
            cabWindow.lineTo(315,75);cabWindow.quadTo(310,75,310,70);
            cabWindow.closeSubpath();
            draw(cabWindow,gold,ink,3);tint(45,75,light,gold);
            if (i) {
                draw(circle(322,61,5.2),plum);
                draw(rect(317,55,13,2,1),plum);
                auto pilot=line({{315,73},{317,66},{325,65},{330,70},{337,70},{338,73}});
                draw(pilot,plum);
            }
            Path windshield;
            windshield.moveTo(334,39);windshield.quadTo(342,39,351,52);
            windshield.lineTo(371,78);windshield.lineTo(355,74);
            windshield.quadTo(351,73,349,66);windshield.closeSubpath();
            draw(windshield,plum,ink,2.3);tint(43,72,QColor("#965e88"),ink);
            draw(line({{343,49},{355,68}}),clear,rose,2);
            Path sweep;
            sweep.moveTo(306,95);sweep.cubicTo(328,86,343,88,354,92);
            sweep.lineTo(374,98);
            draw(sweep,clear,pearl,2.5);
            draw(line({{315,100},{346,100}}),clear,gold,1.5);
            draw(rect(309,106,45,2,1),rose);
            draw(rect(355,92,24,12,6),ink);
            draw(rect(359,95,18,6,3),i?light:coral);
            draw(rect(369,111,9,5,2),gold);
            if (i) {
                draw(circle(372,98,12),QColor("#7affb742"));
                draw(line({{366,98},{383,98}}),clear,light,3);
                draw(circle(373,98,4),Qt::white);
            } else draw(circle(373,98,2.5),rose);
        }
        draw(body,clear,ink,3);
    }
    return result;
}
