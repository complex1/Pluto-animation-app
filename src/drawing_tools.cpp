#include "drawing_tools.h"
#include <QJsonArray>
#include <algorithm>
#include <cmath>

namespace cel {
namespace {
bool bounded(double v,double lo,double hi) {return v>=lo && v<=hi;}
bool inside(QPointF p,double lo,double hi) {
    return bounded(p.x(),lo,hi) && bounded(p.y(),lo,hi);
}
QJsonArray xy(QPointF p) {return {p.x(),p.y()};}
bool readPoint(QJsonValue v,QPointF &point) {
    const auto a=v.toArray();
    if (a.size()!=2 || !a[0].isDouble() || !a[1].isDouble()) return false;
    point={a[0].toDouble(),a[1].toDouble()};
    return true;
}
bool readColor(QJsonValue v,QColor &color) {
    const auto text=v.toString();
    if (text.size()!=9 || !text.startsWith('#')) return false;
    color=QColor(text);
    return color.isValid();
}
bool flag(QJsonValue v,bool &value) {
    if (!v.isBool()) return false;
    value=v.toBool();
    return true;
}
}

bool DrawingTools::validTools() const {
    const auto &g=guide;
    const auto &s=symmetry;
    return g.mode>=GuideMode::Grid && g.mode<=GuideMode::Fisheye &&
        bounded(g.opacity,0,1) && bounded(g.angle,-180,180) &&
        g.spacing>0 && g.spacing<=1 && g.radius>0 && g.radius<=4 &&
        inside(g.origin,-5,6) && inside(g.first,-5,6) && inside(g.second,-5,6) && inside(g.third,-5,6) &&
        g.color.isValid() && g.secondColor.isValid() && g.thirdColor.isValid() &&
        s.mode>=SymmetryMode::Vertical && s.mode<=SymmetryMode::Octagon &&
        inside(s.center,0,1) && bounded(s.angle,-180,180) && s.sectors>=2 && s.sectors<=12 &&
        rulers.size()<=MaxRulers && std::all_of(rulers.cbegin(),rulers.cend(),validRuler);
}

void DrawingTools::extendTools(QSize before,QMargins extra) {
    const auto after=before.grownBy(extra);
    const QPointF shift(extra.left(),extra.top());
    auto moved=[&](QPointF p) {
        return QPointF((p.x()*before.width()+shift.x())/after.width(),
                       (p.y()*before.height()+shift.y())/after.height());
    };
    if (guide!=DrawingGuide{}) {
        const double scale=double(std::min(before.width(),before.height()))/std::min(after.width(),after.height());
        guide.spacing*=scale;
        guide.radius*=scale;
        for (auto *p:{&guide.origin,&guide.first,&guide.second,&guide.third}) *p=moved(*p);
    }
    if (symmetry!=Symmetry{}) symmetry.center=moved(symmetry.center);
    for (auto &r:rulers) {r.a+=shift;r.b+=shift;r.c+=shift;}
}

QJsonObject encodeTools(const DrawingTools &tools) {
    const auto &g=tools.guide;
    const auto &s=tools.symmetry;
    QJsonObject guide{{"mode",int(g.mode)},{"visible",g.visible},{"assist",g.assist},
        {"spacing",g.spacing},{"angle",g.angle},{"opacity",g.opacity},{"radius",g.radius},
        {"origin",xy(g.origin)},{"first",xy(g.first)},{"second",xy(g.second)},{"third",xy(g.third)},
        {"color",g.color.name(QColor::HexArgb)},{"secondColor",g.secondColor.name(QColor::HexArgb)},
        {"thirdColor",g.thirdColor.name(QColor::HexArgb)}};
    QJsonObject symmetry{{"mode",int(s.mode)},{"enabled",s.enabled},{"visible",s.visible},
        {"center",xy(s.center)},{"angle",s.angle},{"sectors",s.sectors}};
    QJsonArray rulers;
    for (const auto &r:tools.rulers)
        rulers.append(QJsonObject{{"kind",int(r.kind)},{"a",xy(r.a)},{"b",xy(r.b)},{"c",xy(r.c)},
                                  {"visible",r.visible},{"assist",r.assist}});
    return {{"guide",guide},{"symmetry",symmetry},{"rulers",rulers}};
}

bool decodeTools(const QJsonValue &value,DrawingTools &out) {
    DrawingTools next;
    const auto obj=value.toObject();
    const auto grid=obj["guide"].toObject(),mirror=obj["symmetry"].toObject();
    auto &g=next.guide;
    auto &s=next.symmetry;
    g.mode=GuideMode(grid["mode"].toInt(-1));
    g.spacing=grid["spacing"].toDouble(-1);
    g.radius=grid["radius"].toDouble(-1);
    g.angle=grid["angle"].toDouble(-999);
    g.opacity=grid["opacity"].toDouble(-1);
    if (!flag(grid["visible"],g.visible) || !flag(grid["assist"],g.assist) ||
        !readPoint(grid["origin"],g.origin) || !readPoint(grid["first"],g.first) ||
        !readPoint(grid["second"],g.second) || !readPoint(grid["third"],g.third) ||
        !readColor(grid["color"],g.color) || !readColor(grid["secondColor"],g.secondColor) ||
        !readColor(grid["thirdColor"],g.thirdColor)) return false;
    s.mode=SymmetryMode(mirror["mode"].toInt(-1));
    s.angle=mirror["angle"].toDouble(-999);
    s.sectors=mirror["sectors"].toInt(-1);
    if (!flag(mirror["enabled"],s.enabled) || !flag(mirror["visible"],s.visible) ||
        !readPoint(mirror["center"],s.center)) return false;
    const auto rows=obj["rulers"].toArray();
    if (!obj["rulers"].isArray() || rows.size()>MaxRulers) return false;
    for (const auto item:rows) {
        const auto data=item.toObject();
        Ruler r;
        r.kind=RulerKind(data["kind"].toInt(-1));
        if (!flag(data["visible"],r.visible) || !flag(data["assist"],r.assist) ||
            !readPoint(data["a"],r.a) || !readPoint(data["b"],r.b) || !readPoint(data["c"],r.c)) return false;
        next.rulers.append(r);
    }
    if (!next.validTools()) return false;
    out=std::move(next);
    return true;
}
}
