#include "svg_import.h"
#include "model.h"
#include <QFile>
#include <QFileInfo>
#include <QXmlStreamReader>
#include <algorithm>
#include <cmath>
#include <numbers>

namespace cel {
namespace {
using Attributes=QHash<QString,QString>;
constexpr int MaxBytes=4*1024*1024, MaxDepth=64;
constexpr double Pi=std::numbers::pi_v<double>;
struct Issue { QString reason; };
[[noreturn]] void fail(const QString &why) { throw Issue{why}; }
void checkElements(int count) {
    if (count>MaxVectorElements)
        fail(QString("Too many path elements. Simplify the artwork to %1 elements or fewer.").arg(MaxVectorElements));
}

// SVG permits e.g. "M.5-.8" and two adjacent single-digit arc flags.
// Parse exactly one token at a time without splitting the entire path.
class Scanner {
    QStringView input;
    qsizetype pos=0;
    bool afterNumber=false;
    QChar current() const { return pos<input.size() ? input[pos] : QChar(); }
    bool accept(char c) {
        if (current()!=c) return false;
        ++pos;
        return true;
    }
    bool digits() {
        const auto start=pos;
        while (current()>='0' && current()<='9') ++pos;
        return pos!=start;
    }
    void spaces() {
        while (current().isSpace()) ++pos;
    }
    void separate() {
        spaces();
        if (afterNumber && accept(',')) spaces();
        afterNumber=true;
    }
public:
    explicit Scanner(const QString &text):input(text) {}
    bool end() { spaces(); return pos==input.size(); }
    QChar command() {
        spaces();
        if (!current().isLetter()) return {};
        afterNumber=false;
        return input[pos++];
    }
    double number() {
        separate();
        const auto begin=pos;
        if (!accept('-')) accept('+');
        bool any=digits();
        if (accept('.')) any=digits() || any;
        if (!any) fail("Expected a number in the SVG.");
        if (accept('e') || accept('E')) {
            if (!accept('-')) accept('+');
            if (!digits()) fail("Invalid exponent in the SVG.");
        }
        bool ok=false;
        const double value=input.mid(begin,pos-begin).toDouble(&ok);
        if (!ok || !(std::abs(value)<=1e9)) fail("An SVG coordinate is outside the supported range.");
        return value;
    }
    bool flag() {
        separate();
        if (accept('0')) return false;
        if (accept('1')) return true;
        fail("Arc flags must be 0 or 1.");
    }
    QPointF point() { return {number(),number()}; }
};

QVector<double> numbers(const QString &input,int limit=6) {
    Scanner scanner(input);
    QVector<double> values;
    while (!scanner.end()) {
        if (values.size()==limit) fail("Too many values in an SVG attribute.");
        values.append(scanner.number());
    }
    return values;
}

// Convert endpoint arcs to cubic segments spanning at most 90 degrees.
// Work in the rotated ellipse's coordinate system to correct short radii.
void arc(QPainterPath &path,double rx,double ry,double rotation,bool large,bool sweep,QPointF to) {
    const auto from=path.currentPosition();
    if (from==to) return;
    rx=std::abs(rx); ry=std::abs(ry);
    if (rx<1e-9 || ry<1e-9) { path.lineTo(to);return; }
    const double angle=std::remainder(rotation,360.)*Pi/180.;
    const double c=std::cos(angle),s=std::sin(angle);
    const auto half=(from-to)*.5;
    const double x=c*half.x()+s*half.y(), y=-s*half.x()+c*half.y();
    const double scale=std::hypot(x/rx,y/ry);
    if (scale>1) { rx*=scale;ry*=scale; }
    const double dx=x/rx, dy=y/ry;
    const double squared=dx*dx+dy*dy;
    if (squared<1e-290) { path.lineTo(to);return; }
    const double factor=(large==sweep ? -1 : 1)*std::sqrt(std::max(0.,1/squared-1));
    const double cx=dy*factor, cy=-dx*factor;
    const QPointF center=(from+to)*.5+QPointF(c*cx*rx-s*cy*ry,s*cx*rx+c*cy*ry);
    const auto map=[&](double a,double b) {return QPointF(c*a*rx-s*b*ry,s*a*rx+c*b*ry);};
    const double start=std::atan2(dy-cy,dx-cx);
    double delta=std::atan2(-dy-cy,-dx-cx)-start;
    if (sweep && delta<0) delta+=2*Pi;
    if (!sweep && delta>0) delta-=2*Pi;
    const int count=std::max(1,int(std::ceil(std::abs(delta)/(Pi*.5))));
    const double step=delta/count, k=4./3*std::tan(step*.25);
    for (int i=0;i<count;++i) {
        const double a=start+i*step, b=a+step;
        const auto dest=i+1==count ? to : center+map(std::cos(b),std::sin(b));
        path.cubicTo(path.currentPosition()+map(-std::sin(a),std::cos(a))*k,
                     dest-map(-std::sin(b),std::cos(b))*k,dest);
    }
}

QPainterPath pathData(const QString &data) {
    Scanner in(data);
    QPainterPath path;
    QPointF control;
    char previous=0;
    QChar active;
    int commands=0;
    while (!in.end()) {
        checkElements(++commands);
        const auto next=in.command();
        if (!next.isNull()) active=next;
        const char op=active.toUpper().toLatin1();
        if (!previous && op!='M') fail("Each SVG path must begin with a move.");
        const auto here=path.currentPosition();
        const auto origin=active.isLower() ? here : QPointF();
        auto point=[&] {return origin+in.point();};
        switch (op) {
        case 'M':
            path.moveTo(point());
            active=active.isLower() ? 'l' : 'L';
            break;
        case 'L': path.lineTo(point());break;
        case 'H': path.lineTo(origin.x()+in.number(),here.y());break;
        case 'V': path.lineTo(here.x(),origin.y()+in.number());break;
        case 'C':
        case 'S': {
            const auto first=op=='C' ? point() :
                (previous=='C' || previous=='S' ? here*2-control : here);
            control=point();
            path.cubicTo(first,control,point());
            break;
        }
        case 'Q':
        case 'T':
            control=op=='Q' ? point() : (previous=='Q' || previous=='T' ? here*2-control : here);
            path.quadTo(control,point());
            break;
        case 'A': {
            const auto radii=in.point();
            const double rotation=in.number();
            const bool large=in.flag(),sweep=in.flag();
            arc(path,radii.x(),radii.y(),rotation,large,sweep,point());
            break;
        }
        case 'Z':
            path.closeSubpath();
            active={};
            break;
        default: fail("Invalid SVG path command.");
        }
        checkElements(path.elementCount());
        previous=op;
    }
    return path;
}

QTransform transform(const QString &value) {
    QTransform result;
    qsizetype i=0;
    int count=0;
    while (i<value.size()) {
        const auto open=value.indexOf('(',i), close=value.indexOf(')',i);
        if (open<0 || close<open || ++count>128) fail("Invalid SVG transform list.");
        const auto op=value.mid(i,open-i).trimmed();
        const auto v=numbers(value.mid(open+1,close-open-1));
        QTransform t;
        if (op=="matrix" && v.size()==6) t=QTransform(v[0],v[1],v[2],v[3],v[4],v[5]);
        else if (op=="translate" && (v.size()==1 || v.size()==2)) t.translate(v[0],v.value(1));
        else if (op=="scale" && (v.size()==1 || v.size()==2)) t.scale(v[0],v.value(1,v[0]));
        else if (op=="rotate" && (v.size()==1 || v.size()==3))
            t.translate(v.value(1),v.value(2)).rotate(v[0]).translate(-v.value(1),-v.value(2));
        else if (op=="skewX" && v.size()==1) t.shear(std::tan(v[0]*Pi/180.),0);
        else if (op=="skewY" && v.size()==1) t.shear(0,std::tan(v[0]*Pi/180.));
        else fail("Invalid SVG transform.");
        result=t*result;
        i=close+1;
        while (i<value.size() && (value[i].isSpace() || value[i]==',')) ++i;
    }
    return result;
}

double length(QString text,double reference=1) {
    text=text.trimmed();
    double factor=1;
    if (text.endsWith('%')) {text.chop(1);factor=reference/100.;}
    else if (text.size()>2 && text.back().isLetter()) {
        const auto units=text.right(2);
        text.chop(2);
        if (units=="in") factor=96;
        else if (units=="cm") factor=96/2.54;
        else if (units=="mm") factor=96/25.4;
        else if (units=="pt") factor=96/72.;
        else if (units=="pc") factor=16;
        else if (units!="px") fail("Use pixels, physical lengths or percentages for SVG dimensions.");
    }
    bool ok=false;
    const double n=text.toDouble(&ok);
    if (!ok || !(std::abs(n*factor)<=1e9)) fail("An SVG length is invalid.");
    return n*factor;
}

QPainterPath geometry(const QString &name,const Attributes &attrs,QSizeF bounds) {
    auto x=[&](const QString &key) {return length(attrs.value(key,"0"),bounds.width());};
    auto y=[&](const QString &key) {return length(attrs.value(key,"0"),bounds.height());};
    QPainterPath path;
    if (name=="path") return pathData(attrs.value("d"));
    if (name=="line") {
        path.moveTo(x("x1"),y("y1"));
        path.lineTo(x("x2"),y("y2"));
    } else if (name=="polyline" || name=="polygon") {
        const auto points=attrs.value("points");
        Scanner scanner(points);
        if (!scanner.end()) path.moveTo(scanner.point());
        int count=1;
        while (!scanner.end()) {
            checkElements(++count);
            path.lineTo(scanner.point());
        }
        if (name=="polygon") path.closeSubpath();
    } else if (name=="rect") {
        const QRectF area(x("x"),y("y"),x("width"),y("height"));
        if (area.width()<0 || area.height()<0) fail("A rectangle has negative dimensions.");
        if (area.isEmpty()) return {};
        const double rx=attrs.contains("rx") ? x("rx") : y("ry");
        const double ry=attrs.contains("ry") ? y("ry") : x("rx");
        if (rx<0 || ry<0) fail("A corner radius cannot be negative.");
        if (rx && ry) path.addRoundedRect(area,std::min(area.width()/2,rx),std::min(area.height()/2,ry));
        else path.addRect(area);
    } else {
        const double r=length(attrs.value("r","0"),std::hypot(bounds.width(),bounds.height())/std::sqrt(2.));
        const double rx=name=="circle" ? r : x("rx"), ry=name=="circle" ? r : y("ry");
        if (rx<0 || ry<0) fail("An ellipse radius cannot be negative.");
        if (rx && ry) path.addEllipse({x("cx"),y("cy")},rx,ry);
    }
    return path;
}

double fraction(const QString &value) { return std::clamp(length(value),0.,1.); }

QColor color(QString text) {
    text=text.trimmed().toLower();
    if (text=="none" || text=="transparent") return Qt::transparent;
    if (text=="rebeccapurple") return QColor("#663399");
    if (text.startsWith('#') && (text.size()==5 || text.size()==9)) {
        // SVG puts alpha last. Qt's eight-digit hex format puts it first.
        if (text.size()==5)
            text="#"+text.mid(1,1).repeated(2)+text.mid(2,1).repeated(2)
                    +text.mid(3,1).repeated(2)+text.right(1).repeated(2);
        return QColor("#"+text.right(2)+text.mid(1,6));
    }
    if ((text.startsWith("rgb(") || text.startsWith("rgba(")) && text.endsWith(')')) {
        text=text.mid(text.indexOf('(')+1);
        text.chop(1);
        text.replace(',',' ').replace('/',' ');
        const auto values=text.simplified().split(' ');
        if (values.size()!=3 && values.size()!=4) return {};
        auto channel=[&](int i) {return qRound(std::clamp(length(values[i],255),0.,255.));};
        return QColor(channel(0),channel(1),channel(2),qRound(255*fraction(values.value(3,"1"))));
    }
    return QColor::fromString(text);
}

QColor fade(QColor value,double multiplier) {
    value.setAlpha(qRound(value.alpha()*multiplier));
    return value;
}

struct Style {
    QString fill="black", stroke="none", current="black";
    double opacity=1, fillOpacity=1, strokeOpacity=1, width=1;
    Qt::PenCapStyle cap=Qt::FlatCap;
    Qt::PenJoinStyle join=Qt::MiterJoin;
    Qt::FillRule rule=Qt::WindingFill;
    QTransform matrix;
    bool hidden=false, defs=false;
};
struct PaintServer {
    Attributes attributes;
    bool radial=false;
    QVector<QPair<double,QColor>> stops;
};
struct Item {
    QPainterPath path;
    Style style;
};

class Importer {
    SvgImport result;
    QHash<QString,PaintServer> paints;
    QVector<Item> items;
    QSizeF units;
    int elements=0;
    int tags=0;

    void warn(const QString &message) {
        if (!result.warnings.contains(message)) result.warnings.append(message);
    }

    Attributes attributes(const QXmlStreamReader &xml) {
        Attributes a;
        const auto attrs=xml.attributes();
        if (attrs.size()>128) fail("An SVG element has too many attributes.");
        for (const auto &attr : attrs) {
            const auto key=attr.name().toString();
            // Embedded images can carry large data URIs. No linked resource
            // is resolved, so retain only the presence of its reference.
            if (key=="href") { a.insert(key,QString());continue; }
            if (key!="d" && key!="points" && attr.value().size()>8192)
                fail("An SVG attribute is too long.");
            a[key]=attr.value().trimmed().toString();
        }
        const auto style=a.take("style");
        for (const auto &field : style.split(';',Qt::SkipEmptyParts)) {
            const auto colon=field.indexOf(':');
            if (colon>0) a[field.left(colon).trimmed()]=field.mid(colon+1).trimmed();
        }
        for (const auto &key : {"color","fill","stroke","opacity","fill-opacity","stroke-opacity","stroke-width",
                                "stroke-linecap","stroke-linejoin","fill-rule","visibility"})
            if (a.value(key)=="inherit") a.remove(key);
        if (a.contains("clip-path") || a.contains("mask")) warn("Clipping paths and masks were ignored.");
        if (a.contains("filter") || a.contains("mix-blend-mode")) warn("Filters and blend modes were ignored.");
        if (a.contains("stroke-dasharray") && a.value("stroke-dasharray")!="none")
            warn("Dashed strokes became solid strokes.");
        if (a.contains("vector-effect") || a.contains("marker-start") || a.contains("marker-end") || a.contains("marker-mid"))
            warn("Stroke markers and vector effects were ignored.");
        return a;
    }

    QTransform viewport(const Attributes &a,QSize page) {
        QRectF box;
        if (a.contains("viewBox")) {
            const auto view=numbers(a.value("viewBox"),4);
            if (view.size()!=4) fail("The SVG viewBox needs four values.");
            box=QRectF(view[0],view[1],view[2],view[3]);
        } else {
            box=QRectF(0,0,length(a.value("width","300"),page.width()),length(a.value("height","150"),page.height()));
        }
        if (!(box.width()>=1e-8 && box.height()>=1e-8)) fail("The SVG needs a positive viewBox width and height.");
        units=box.size();
        const double fit=std::min(page.width()/units.width(),page.height()/units.height());
        QTransform matrix;
        matrix.translate(page.width()*.5,page.height()*.5).scale(fit,fit).translate(-box.center().x(),-box.center().y());
        const auto aspect=a.value("preserveAspectRatio","xMidYMid meet");
        if (aspect!="xMidYMid meet" && aspect!="xMidYMid") warn("The entire viewBox was centered and fitted to the page.");
        return matrix;
    }

    void inherit(Style &s,const Attributes &a,bool group) {
        if (a.contains("transform")) s.matrix=transform(a.value("transform"))*s.matrix;
        for (const double n : {s.matrix.m11(),s.matrix.m12(),s.matrix.m21(),s.matrix.m22(),s.matrix.dx(),s.matrix.dy()})
            if (!(std::abs(n)<=1e14)) fail("The transformed SVG coordinates are too large.");
        if (a.contains("visibility")) s.hidden=a.value("visibility")!="visible";
        s.fill=a.value("fill",s.fill);
        s.stroke=a.value("stroke",s.stroke);
        s.current=a.value("color",s.current);
        if (a.contains("opacity")) {
            const double opacity=fraction(a.value("opacity"));
            s.opacity*=opacity;
            if (group && opacity!=1) warn("Group opacity was applied to each child shape.");
        }
        if (a.contains("fill-opacity")) s.fillOpacity=fraction(a.value("fill-opacity"));
        if (a.contains("stroke-opacity")) s.strokeOpacity=fraction(a.value("stroke-opacity"));
        if (a.contains("stroke-width")) {
            s.width=length(a.value("stroke-width"),std::hypot(units.width(),units.height())/std::sqrt(2.));
            if (s.width<0) fail("A stroke width cannot be negative.");
        }
        if (a.contains("stroke-linecap")) {
            const auto cap=a.value("stroke-linecap");
            s.cap=cap=="round" ? Qt::RoundCap : cap=="square" ? Qt::SquareCap : Qt::FlatCap;
        }
        if (a.contains("stroke-linejoin")) {
            const auto join=a.value("stroke-linejoin");
            s.join=join=="round" ? Qt::RoundJoin : join=="bevel" ? Qt::BevelJoin : Qt::MiterJoin;
        }
        if (a.contains("fill-rule")) s.rule=a.value("fill-rule")=="evenodd" ? Qt::OddEvenFill : Qt::WindingFill;
    }

    void gradient(QXmlStreamReader &xml,const Attributes &a,bool radial) {
        PaintServer server{a,radial,{}};
        if (a.contains("href")) warn("Gradients inheriting other paint definitions use only their local stops.");
        if (a.contains("fx") || a.contains("fy"))
            warn("Custom radial focal points were centered.");
        while (xml.readNextStartElement()) {
            if (xml.name()==u"stop") {
                const auto stop=attributes(xml);
                auto c=color(stop.value("stop-color","black"));
                if (!c.isValid()) { c=Qt::black;warn("An unsupported gradient stop color became black."); }
                const auto opacity=fraction(stop.value("stop-opacity","1"));
                // SVG clamps decreasing offsets to the preceding stop.
                const double previous=server.stops.isEmpty() ? 0. : server.stops.last().first;
                if (server.stops.size()>=MaxGradientStops) {
                    warn(QString("Some gradients were reduced to %1 stops.").arg(MaxGradientStops));
                    server.stops.removeLast();
                }
                server.stops.append({std::max(previous,fraction(stop.value("offset","0"))),fade(c,opacity)});
            }
            xml.skipCurrentElement();
        }
        if (!a.value("id").isEmpty()) paints.insert(a.value("id"),std::move(server));
    }

    // Read the entire XML stream before resolving paints so definitions may
    // follow the paths that reference them. Group transforms are baked once.
    void element(QXmlStreamReader &xml,Style parent,QSize page,int depth) {
        if (depth>MaxDepth || ++tags>65536) fail("The SVG has too many nested elements.");
        const auto name=xml.name().toString();
        const auto uri=xml.namespaceUri();
        if (depth==0 && (name!="svg" || (!uri.isEmpty() && uri!=u"http://www.w3.org/2000/svg")))
            fail("Choose an SVG document.");
        if (!uri.isEmpty() && uri!=u"http://www.w3.org/2000/svg") {
            xml.skipCurrentElement();
            return;
        }
        const auto a=attributes(xml);
        if (a.value("display")=="none") { xml.skipCurrentElement();return; }
        if (depth==0) parent.matrix=viewport(a,page);
        if (name=="linearGradient" || name=="radialGradient") {
            gradient(xml,a,name=="radialGradient");
            return;
        }
        const bool group=!depth || name=="g" || name=="a" || name=="defs";
        if (group) {
            if (name=="defs") parent.defs=true;
            inherit(parent,a,true);
            while (xml.readNextStartElement()) element(xml,parent,page,depth+1);
            return;
        }
        if (name=="path" || name=="rect" || name=="circle" || name=="ellipse" ||
            name=="line" || name=="polyline" || name=="polygon") {
            if (!parent.defs) {
                inherit(parent,a,false);
                if (!parent.hidden && parent.opacity>0) {
                    auto path=geometry(name,a,units);
                    elements+=path.elementCount();
                    checkElements(elements);
                    if (!path.isEmpty()) {
                        if (items.size()>=MaxVectorShapes)
                            fail(QString("Import at most %1 shapes at once.").arg(MaxVectorShapes));
                        path.setFillRule(parent.rule);
                        items.append({std::move(path),parent});
                    }
                }
                while (xml.readNextStartElement()) {
                    if (xml.name()!=u"title" && xml.name()!=u"desc")
                        warn("Animation and other nested shape content were ignored.");
                    xml.skipCurrentElement();
                }
                return;
            }
        } else if (name=="text" || name=="tspan" || name=="textPath")
            warn("Text was skipped. Convert lettering to outlines before importing.");
        else if (name=="image") warn("Embedded or linked images were skipped.");
        else if (name=="use" || name=="symbol") warn("Linked shapes were skipped. Expand instances into paths first.");
        else if (name=="style") warn("Stylesheets were ignored. Use inline SVG styles or presentation attributes.");
        else if (name=="clipPath" || name=="mask") warn("Clipping paths and masks were ignored.");
        else if (name.startsWith("animate") || name=="set") warn("Animation was skipped. Only static geometry was imported.");
        else if (name=="script" || name=="foreignObject") warn("Scripts and embedded documents were skipped.");
        else if (name!="desc" && name!="metadata" && name!="title")
            warn("Some unsupported SVG elements were skipped.");
        xml.skipCurrentElement();
    }

    QColor paint(const QString &spec,const Style &style,double opacity) {
        auto c=color(spec=="currentColor" ? style.current : spec);
        if (!c.isValid()) { c=Qt::transparent;warn("Unsupported colors and paint references were skipped."); }
        return fade(c,style.opacity*opacity);
    }

    void applyGradient(VectorShape &shape,const PaintServer &server,const Item &item) {
        const auto &stops=server.stops;
        if (stops.isEmpty()) {warn("A gradient without color stops was ignored.");return;}
        const auto &s=item.style;
        shape.fill=fade(stops.last().second,s.opacity*s.fillOpacity);
        if (stops.size()==1) return;
        const auto &a=server.attributes;
        const bool user=a.value("gradientUnits")=="userSpaceOnUse";
        const QRectF box=user ? QRectF(QPointF(),units) : QRectF(0,0,1,1);
        auto x=[&](const QString &key,const QString &def) {return length(a.value(key,def),box.width());};
        auto y=[&](const QString &key,const QString &def) {return length(a.value(key,def),box.height());};
        QTransform t=s.matrix;
        if (!user) {
            const auto bounds=item.path.boundingRect();
            t.translate(bounds.left(),bounds.top()).scale(bounds.width(),bounds.height());
        }
        t=transform(a.value("gradientTransform"))*t;
        QPointF p,q;
        if (server.radial) {
            p={x("cx","50%"),y("cy","50%")};
            const double r=length(a.value("r","50%"),std::hypot(box.width(),box.height())/std::sqrt(2.));
            q=p+QPointF(r,0);
            if (!qFuzzyCompare(QLineF(t.map(p),t.map(q)).length(),
                    QLineF(t.map(p),t.map(p+QPointF(0,r))).length()))
                warn("Elliptical gradients use a circular approximation.");
        } else {
            p={x("x1","0%"),y("y1","0%")};
            q={x("x2","100%"),y("y2","0%")};
        }
        const auto start=t.map(p);
        auto direction=t.map(q)-start;
        if (!server.radial) {
            // A skewed linear gradient stays perpendicular to its color
            // bands, which need not be perpendicular to the mapped axis.
            const auto band=t.map(p+QPointF(p.y()-q.y(),q.x()-p.x()))-start;
            const auto denom=QPointF::dotProduct(band,band);
            if (denom>1e-12) direction-=band*(QPointF::dotProduct(direction,band)/denom);
        }
        const auto spread=a.value("spreadMethod","pad");
        // Preserve the compact two-handle representation for simple P4 ramps.
        // Repeating gradients retain the full axis, including any flat ends.
        const bool compact=!server.radial && spread=="pad" && stops.size()==2 &&
                           stops.first().first<stops.last().first;
        const auto from=compact ? start+direction*stops.first().first : start;
        const auto to=start+direction*(compact ? stops.last().first : 1.);
        if (QLineF(from,to).length()<1e-6) {
            warn("A zero-length gradient became a solid fill.");
            return;
        }
        shape.gradient=Gradient{server.radial,from,to,fade(stops.first().second,s.opacity*s.fillOpacity),shape.fill};
        if (compact) return;
        auto &g=*shape.gradient;
        if (spread=="reflect") g.spread=QGradient::ReflectSpread;
        else if (spread=="repeat") g.spread=QGradient::RepeatSpread;
        else if (spread!="pad") warn("Unknown gradient spread methods used pad.");
        // Qt replaces colors at identical positions. Keep SVG hard edges
        // with adjacent offsets, including discontinuities at the endpoints.
        constexpr double gap=1e-7;
        const int first=stops.first().first==0 ? 1 : 0;
        const int end=int(stops.size())-(stops.last().first==1 ? 1 : 0);
        double previous=0.;
        for (int i=first;i<end;++i) {
            if (g.stops.size()>=MaxGradientStops-2) {
                warn(QString("Some gradients were reduced to %1 stops.").arg(MaxGradientStops));
                break;
            }
            const auto &[position,c]=stops[i];
            const double offset=std::min(1.-(end-i)*gap,std::max(previous+gap,position));
            g.stops.append({offset,fade(c,s.opacity*s.fillOpacity)});
            previous=offset;
        }
    }

    void convert(const Item &item) {
        const auto &s=item.style;
        VectorShape shape;
        shape.path=s.matrix.map(item.path);
        shape.cap=s.cap;
        shape.join=s.join;
        shape.fill=Qt::transparent;
        if (s.fill.startsWith("url(#") && s.fill.endsWith(')')) {
            const auto ref=paints.constFind(s.fill.mid(5,s.fill.size()-6));
            if (ref==paints.cend()) warn("An unknown fill reference was ignored.");
            else applyGradient(shape,ref.value(),item);
        } else shape.fill=paint(s.fill,s,s.fillOpacity);
        shape.stroke=paint(s.stroke,s,s.strokeOpacity);
        const auto &t=s.matrix;
        const double sx=std::hypot(t.m11(),t.m12()), sy=std::hypot(t.m21(),t.m22());
        shape.width=s.width*std::sqrt(std::abs(t.determinant()));
        if (shape.stroke.alpha() && (!qFuzzyCompare(sx,sy) || std::abs(t.m11()*t.m21()+t.m12()*t.m22())>1e-8))
            warn("Nonuniformly transformed strokes use a single averaged width.");
        if (shape.width<=0) shape.stroke=Qt::transparent;
        if (!shape.stroke.alpha()) shape.width=0;
        if (!s.matrix.isInvertible()) return;
        if (!shape.gradient && !shape.fill.alpha() && !shape.stroke.alpha()) return;
        result.art.shapes.append(std::move(shape));
    }

public:
    SvgImport read(QXmlStreamReader &xml,QSize page) {
        bool root=false;
        while (!xml.atEnd()) {
            const auto token=xml.readNext();
            if (token==QXmlStreamReader::DTD || token==QXmlStreamReader::EntityReference)
                fail("Remove the document type and custom entities before importing.");
            if (token==QXmlStreamReader::ProcessingInstruction && xml.processingInstructionTarget()==u"xml-stylesheet")
                warn("External stylesheets were ignored.");
            if (token!=QXmlStreamReader::StartElement) continue;
            if (root) fail("Expected a single SVG root.");
            root=true;
            element(xml,{},page,0);
        }
        if (xml.hasError()) fail("Invalid SVG XML. "+xml.errorString());
        for (const auto &item : std::as_const(items)) convert(item);
        if (result.art.shapes.isEmpty()) {
            QString reason="No visible, editable paths were found.";
            if (!result.warnings.isEmpty()) reason+=" "+result.warnings.first();
            fail(reason);
        }
        if (!validVector(result.art)) fail("The SVG exceeds the supported coordinates or stroke widths. Simplify the artwork first.");
        return std::move(result);
    }
};
} // namespace

std::optional<SvgImport> importSvg(const QString &path,QSize page,QString &error) {
    error.clear();
    QFile file(path);
    if (!Document::supportsCanvas(page)) error="Choose a valid destination size.";
    else if (!QFileInfo(path).isFile() || !file.open(QIODevice::ReadOnly)) error="Choose a readable local SVG file.";
    else if (file.size()>MaxBytes) error="Choose an SVG file no larger than 4 MiB.";
    if (!error.isEmpty()) return {};
    const auto bytes=file.read(MaxBytes+1);
    if (bytes.size()>MaxBytes || file.error()!=QFile::NoError) { error="Could not read the SVG.";return {}; }
    QXmlStreamReader xml(bytes);
    xml.setEntityExpansionLimit(128);
    try { return Importer().read(xml,page); }
    catch (const Issue &e) {
        error=QString("%1 (line %2)").arg(e.reason).arg(xml.lineNumber());
        return {};
    }
}
} // namespace cel
