#include "puppet_study.h"
#include <QPainter>
#include <QPainterPath>

namespace cel {
// A single connected silhouette with room to lift the extended arm.
Document puppetStudy() {
    auto doc=Document::create(false,{1000,650},24,"Orbit · Puppet Warp",48);
    doc.background=QColor("#203451");
    QImage image(doc.size,QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    QPainter p(&image);
    p.setRenderHint(QPainter::Antialiasing);
    const QColor ink("#101F39"),seal("#38557B"),ice("#C4E0EF"),white("#FFFDF1");
    const QColor gold("#FFC24D"),tangerine("#FF7537"),rust("#C23B35"),light("#8CFFF1");
    auto shade=[](int top,int bottom,QColor a,QColor b,QColor c) {
        QLinearGradient wash(0,top,0,bottom);
        wash.setColorAt(0,a);wash.setColorAt(.55,b);wash.setColorAt(1,c);
        return QBrush(wash);
    };
    auto style=[&](QBrush fill,int width) {
        p.setBrush(fill);
        p.setPen(width ? QPen(ink,width,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin) : QPen(Qt::NoPen));
    };
    auto box=[&](int x,int y,int w,int h,int radius,QBrush fill,int width=6) {
        style(fill,width);p.drawRoundedRect(QRectF(x,y,w,h),radius,radius);
    };
    auto disk=[&](int x,int y,int r,QBrush fill,int width=0) {
        style(fill,width);p.drawEllipse(QPoint(x,y),r,r);
    };
    auto stroke=[&](QPoint a,QPoint b,QColor color,int width) {
        p.setPen(QPen(color,width,Qt::SolidLine,Qt::RoundCap));
        p.drawLine(a,b);
    };

    // Scarf, life pack and the trailing mitten.
    QPainterPath scarf(QPointF(390,286));
    scarf.cubicTo(255,314,228,188,99,265);
    scarf.quadTo(134,262,155,277);
    scarf.lineTo(109,318);
    scarf.cubicTo(225,255,256,373,395,331);
    scarf.closeSubpath();
    style(shade(237,325,gold,tangerine,rust),6);
    p.drawPath(scarf);
    stroke({180,247},{173,285},white,9);
    stroke({197,248},{191,286},gold,6);
    box(276,301,109,164,32,seal);
    box(286,326,34,106,13,ice,4);
    box(296,346,13,37,6,light,0);
    p.save();
    p.translate(340,355);p.rotate(150);
    box(-15,-32,134,64,31,shade(-32,32,ice,white,seal));
    box(74,-34,27,68,10,seal);
    box(99,-35,83,70,30,shade(-35,35,rust,tangerine,gold));
    box(107,6,52,38,19,tangerine,5);
    p.restore();

    // Two short boots set at different angles.
    for (bool left:{true,false}) {
        p.save();
        p.translate(left?381:458,451);p.rotate(left?22:-35);
        box(-33,-19,66,115,27,seal);
        box(-37,15,74,58,18,shade(15,73,white,ice,seal));
        box(-40,61,80,26,10,tangerine,5);
        box(-42,91,110,43,18,seal);
        box(-42,78,110,45,20,shade(78,123,white,white,ice));
        box(-28,87,29,14,7,ice,0);
        p.restore();
    }
    // The elbow is midway between the two arm seals.
    box(479,321,344,58,28,seal);
    for (int x:{515,682}) {
        box(x,314,107,72,26,shade(314,386,white,white,QColor("#99B2D3")));
        stroke({x+23,326},{x+58,326},ice,5);
        box(x+76,314,13,71,6,ice,0);
    }
    disk(660,350,37,ink);
    disk(660,350,30,seal);
    disk(660,350,22,shade(328,372,gold,tangerine,rust),4);
    disk(660,350,9,ink);
    disk(660,350,5,light);
    box(786,313,40,74,11,seal);
    box(795,318,10,64,5,light,0);
    box(820,310,97,82,34,shade(310,392,gold,tangerine,rust));
    box(823,283,37,66,18,shade(283,349,gold,tangerine,tangerine),5);
    stroke({882,336},{912,336},rust,4);
    stroke({883,359},{911,359},rust,4);
    stroke({836,302},{836,315},white,5);
    disk(513,350,46,shade(304,396,white,ice,seal),6);
    disk(513,350,23,seal,4);
    disk(513,350,12,gold);

    // Suit and chest console.
    box(326,277,167,212,63,shade(277,489,seal,ice,seal));
    box(346,303,144,160,54,shade(303,463,ice,white,ice),5);
    box(372,361,98,73,18,seal,5);
    box(384,373,74,28,8,ink,0);
    stroke({393,387},{425,387},light,6);
    disk(445,387,5,gold);
    for (int x:{392,412,432}) disk(x,417,5,x==392?tangerine:ice);
    box(316,273,183,62,27,shade(273,335,gold,tangerine,rust));
    stroke({342,314},{382,320},gold,6);

    // Tilt the visor toward the waving hand.
    p.save();
    p.translate(403,196);p.rotate(-7);
    stroke({-71,-77},{-100,-147},ink,13);
    stroke({-71,-77},{-100,-147},ice,5);
    disk(-100,-147,17,tangerine,5);
    disk(-104,-152,6,gold);
    box(-144,-125,286,237,106,shade(-125,112,white,white,QColor("#85B2D5")),7);
    box(-94,-83,229,167,78,seal,6);
    box(-84,-73,209,146,68,shade(-73,73,QColor("#246886"),ink,QColor("#22436D")),5);
    stroke({-54,-37},{-26,-55},QColor("#548EAB"),9);
    for (int x:{-7,79}) {
        box(x-10,-19,20,43,10,light,0);
        box(x-6,-15,12,18,6,white,0);
        box(x-19,31,27,8,4,QColor("#FF9276"),0);
    }
    QPainterPath smile(QPointF(21,27));
    smile.quadTo(36,44,51,27);
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(light,6,Qt::SolidLine,Qt::RoundCap));
    p.drawPath(smile);
    disk(-123,2,47,seal,6);
    disk(-123,2,35,shade(-33,37,gold,tangerine,rust),4);
    disk(-123,2,18,white,4);
    disk(-123,2,10,seal);
    p.restore();
    p.end();
    auto &layer=doc.layers.first();
    layer.name="Orbit";
    auto &art=layer.drawings.first().artwork.first();
    art.name="Space suit";
    art.pixels.importImage(image);
    return doc;
}
}
