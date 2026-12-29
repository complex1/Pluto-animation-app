#include "psd_animation.h"
#include <QVariant>
#include <QtEndian>
#include <bit>
#include <cmath>
#include <numbers>

namespace cel {
namespace {
// Only the descriptor types used by timelines are needed. Unknown or broken
// metadata never invalidates the saved pixel layers.
using Map=QVariantMap;
using List=QVariantList;
struct BadMetadata {};
struct Reader {
    QByteArrayView data;
    int budget=150000;
    bool graphic=false;
    quint16 word() {return qFromBigEndian<quint16>(get(2).data());}
    QByteArrayView get(qint64 n) {
        if (n<0 || n>data.size()) throw BadMetadata{};
        const auto bytes=data.first(n);
        data=data.sliced(n);
        return bytes;
    }
    quint32 n() {return qFromBigEndian<quint32>(get(4).data());}
    QString id() {
        const auto len=n();
        if (len>128) throw BadMetadata{};
        return QString::fromLatin1(get(len?len:4));
    }
    QVariant value(int depth,QByteArrayView type) {
        if (depth>16 || --budget<0) throw BadMetadata{};
        if (type=="Objc" || type=="GlbO") {
            get(2ll*n());
            const auto cls=id();
            Map result;
            if (graphic) result.insert("_class",cls);
            for (auto count=n();count;--count) {
                auto name=id();
                result.insert(name,value(depth+1,get(4)));
            }
            return result;
        }
        if (type=="ObAr" && graphic) {
            // A Photoshop identity warp often carries a rationalPoint grid.
            // Preserve it only long enough to distinguish a real deformation.
            const auto rows=n();
            get(2ll*n());id();
            const auto columns=n();
            if (rows>256 || columns>8) throw BadMetadata{};
            Map result;
            for (quint32 i=0;i<columns;++i) {
                const auto key=id();
                if (get(4)!="UnFl") throw BadMetadata{};
                get(4);
                if (n()!=rows) throw BadMetadata{};
                List values;
                for (quint32 k=0;k<rows;++k) values.append(value(depth+1,"doub"));
                result.insert(key,values);
            }
            return result;
        }
        if (type=="VlLs") {
            List result;
            for (auto count=n();count;--count) result.append(value(depth+1,get(4)));
            return result;
        }
        if (type=="enum") { id();return id(); }
        if (type=="long") return qint32(n());
        if (type=="bool") return bool(get(1)[0]);
        if (type=="doub" || type=="UntF") {
            if (type=="UntF") get(4);
            const double number=std::bit_cast<double>(qFromBigEndian<quint64>(get(8).data()));
            if (!std::isfinite(number) || std::abs(number)>1e9) throw BadMetadata{};
            return number;
        }
        if (type=="TEXT") {
            const auto count=n();
            const auto bytes=get(2ll*count);
            if (!graphic || count>MaxTitleLength+1) return {};
            QString value(count,Qt::Uninitialized);
            if (count) qFromBigEndian<quint16>(bytes.data(),count,value.data());
            return value;
        }
        if (type=="tdta" && graphic) {
            const auto bytes=get(n());
            return QByteArray(bytes.data(),bytes.size());
        }
        if (type=="tdta" || type=="alis") {get(n());return {};}
        throw BadMetadata{};
    }
    Map descriptor() {
        if (n()!=16) throw BadMetadata{};
        return value(0,"Objc").toMap();
    }
};
double seconds(QVariant value) {
    const auto t=value.toMap();
    const auto d=t.value("denominator").toInt();
    return d>0?t.value("numerator").toInt()/double(d):0;
}
QPointF point(const Map &object) {
    return {object.value("Hrzn").toDouble(),object.value("Vrtc").toDouble()};
}
void warn(PsdFile &file,QString text) {
    if (!file.warnings.contains(text)) file.warnings.append(text);
}
void videoKeys(const Map &desc,PsdLayer &layer,PsdFile &file) {
    const auto range=desc.value("timeScope").toMap();
    const double origin=seconds(range.value("Strt"));
    layer.start=std::max(0.,origin+seconds(range.value("inTime")));
    layer.end=origin+seconds(range.value("outTime"));
    if (layer.end<=layer.start) layer.end=layer.start+seconds(range.value("duration"));
    for (const auto &track:desc.value("trackList").toList()) {
        for (const auto &entry:track.toMap().value("keyList").toList()) {
            const auto item=entry.toMap(),key=item.value("animKey").toMap();
            const auto type=key.value("Type").toString();
            const double time=origin+seconds(item.value("time"));
            const auto ease=item.value("animInterpStyle")=="hold"?Ease::Hold:Ease::Linear;
            auto add=[&](int c,double v){layer.keys.append({time,c,Key{v,ease}});};
            if (type=="Opct") add(Opacity,key.value("Opct").toDouble());
            else if (type=="Pstn" || type=="Trnf") {
                const auto p=point(type=="Pstn"?key:key.value("translation").toMap());
                add(PositionX,p.x());add(PositionY,p.y());
                if (type=="Trnf") {
                    const auto scale=point(key.value("Scl ").toMap());
                    add(ScaleX,100*scale.x());add(ScaleY,100*scale.y());
                    add(Rotation,key.value("rotation").toDouble());
                    warn(file,"Transform keys use the canvas pivot. Skew and smart-object placement may differ.");
                }
            } else warn(file,"Unsupported Photoshop animation tracks were skipped.");
        }
    }
}
QByteArray number(quint32 x) {
    x=qToBigEndian(x);
    return QByteArray(reinterpret_cast<const char *>(&x),4);
}
QByteArray block(const QByteArray &b) {return number(b.size())+b;}
QByteArray encode(const QVariant &v) {
    QByteArray out;
    switch (v.typeId()) {
    case QMetaType::QVariantMap: {
        const auto map=v.toMap();
        out="Objc"+number(1)+QByteArray(2,0)+number(0)+"null"+number(map.size());
        for (auto it=map.begin();it!=map.end();++it) {
            auto name=it.key().toLatin1();
            out+=number(name.size()==4 && name!="time"?0:name.size())+name+encode(it.value());
        }
        break;
    }
    case QMetaType::QVariantList: {
        const auto list=v.toList();
        out="VlLs"+number(list.size());
        for (const auto &item:list) out+=encode(item);
        break;
    }
    case QMetaType::Bool: out="bool";out.append(char(v.toBool()));break;
    case QMetaType::Double: {
        const quint64 x=std::bit_cast<quint64>(v.toDouble());
        out="doub"+number(x>>32)+number(x);
        break;
    }
    default: out="long"+number(v.toInt());break;
    }
    return out;
}
QByteArray descriptor(const Map &m) {return number(16)+encode(m).mid(4);}
Map fraction(int n,int fps) {return {{"numerator",n},{"denominator",fps}};}
QByteArray resource(int id,QByteArray bytes) {
    auto data=block(bytes);
    if (data.size()%2) data.append(char(0));
    return "8BIM"+number(id<<16)+data;
}
}

namespace {
// TySh's engine dictionary is a PostScript-like structure. Inspect only
// bounded literals for a single style. Never interpret its contents.
double engineNumber(const QByteArray &data,const QByteArray &key,double fallback) {
    const auto index=data.indexOf(key);
    if (index<0) return fallback;
    auto part=data.mid(index+key.size(),48).simplified();
    if (part.isEmpty()) return fallback;
    const auto end=part.indexOf(' ');
    bool ok=false;
    const double value=part.left(end<0?part.size():end).toDouble(&ok);
    return ok && std::isfinite(value) && value>=0 && value<=4096?value:fallback;
}
QString engineFont(const QByteArray &data,int fontIndex) {
    auto offset=data.indexOf("/FontSet");
    if (offset<0 || fontIndex<0 || fontIndex>64) return {};
    for (int i=0;i<=fontIndex;++i) {
        offset=data.indexOf("/Name",offset+1);
        if (offset<0) return {};
    }
    auto value=data.mid(offset+5,560).trimmed();
    if (!value.startsWith("(\xfe\xff")) return {};
    QString name;
    for (qsizetype i=3;i+1<value.size() && value[i]!=')' && name.size()<255;i+=2)
        name+=QChar(qFromBigEndian<quint16>(value.constData()+i));
    return name;
}

double signedSetting(const QByteArray &data,QByteArrayView key,double fallback) {
    const auto start=data.indexOf(key);
    if (start<0) return fallback;
    const auto token=data.mid(start+key.size(),48).simplified().split(' ').value(0);
    bool ok=false;
    const auto value=token.toDouble(&ok);
    return ok && std::abs(value)<=8192?value:fallback;
}

void textStyle(Title &t,const QByteArray &engine,const QByteArray &style,double scale) {
    const auto font=engineFont(engine,int(engineNumber(style,"/Font ",0)));
    t.family=font=="AdobeInvisFont"?QString{}:font.section('-',0,0);
    t.bold=font.contains("Bold",Qt::CaseInsensitive) || style.contains("/FauxBold true");
    t.italic=font.contains("Italic",Qt::CaseInsensitive) || style.contains("/FauxItalic true");
    const auto requested=engineNumber(style,"/FontSize ",0)*scale;
    if (requested>0) t.size=requested;
    t.letterSpacing=t.size*signedSetting(style,"/Tracking ",0)/1000.;
    if (const auto lead=engineNumber(style,"/Leading ",0);lead && !style.contains("/AutoLeading true"))
        t.lineSpacing=std::clamp(lead*scale/t.size,.25,5.);
    const auto index=style.indexOf("/FillColor");
    if (index<0) return;
    const auto color=style.mid(index,192);
    const auto values=color.indexOf("/Values");
    const auto begin=color.indexOf('[',values),end=color.indexOf(']',begin);
    if (values<0 || begin<0 || end<=begin) return;
    const auto numbers=color.mid(begin+1,end-begin-1).simplified().split(' ');
    if (numbers.size()!=4) return;
    double components[4];
    for (int i=0;i<4;++i) {
        bool ok=false;
        components[i]=numbers[i].toDouble(&ok);
        if (!ok || !(components[i]>=0 && components[i]<=1)) return;
    }
    t.fill=QColor::fromRgbF(components[1],components[2],components[3],components[0]);
}

// Read bounded style runs without evaluating the text engine dictionary.
// Pluto uses one Title per independently editable style.
void readType(QByteArrayView data,PsdLayer &layer) {
    if (data.size()>1024*1024 || layer.image.isNull()) return;
    Reader reader{data,8192,true};
    if (reader.word()!=1) return;
    double matrix[6];
    for (double &v:matrix) v=reader.value(0,"doub").toDouble();
    if (matrix[0]<=0 || std::abs(matrix[0]-matrix[3])>1e-5 ||
        std::abs(matrix[1])>1e-5 || std::abs(matrix[2])>1e-5 || reader.word()!=50) return;
    const auto type=reader.descriptor();
    if (type.value("Ornt","Hrzn")!="Hrzn" || type.contains("TxPT") || reader.word()!=1) return;
    const auto warp=reader.descriptor();
    const auto kind=warp.value("warpStyle","warpNone").toString();
    if (kind!="warpNone" && kind!="warpArch" && kind!="warpArc" && kind!="warpWave" &&
        kind!="warpFlag" && kind!="warpBulge") return;
    reader.get(16);
    Title title;
    title.text=type.value("Txt ").toString();
    if (title.text.endsWith(QChar::Null)) title.text.chop(1);
    title.text.replace("\r\n","\n").replace('\r','\n');
    if (title.text.trimmed().isEmpty() || title.text.size()>MaxTitleLength) return;
    const auto engine=type.value("EngineData").toByteArray();
    const auto styleStart=engine.indexOf("/StyleRun");
    const auto style=styleStart<0?QByteArray{}:engine.mid(styleStart,256*1024);
    const auto runs=style.indexOf("/RunLengthArray");
    QList<QByteArray> lengths;
    if (runs>=0) {
        const auto block=style.mid(runs,1024);
        const auto open=block.indexOf('['),close=block.indexOf(']');
        if (open<0 || close<=open) return;
        lengths=block.mid(open+1,close-open-1).simplified().split(' ');
    }
    if (lengths.size()>std::min(64,MaxLayers-2)) return;
    const auto runArray=style.indexOf("/RunArray");
    const auto first=runArray<0?style:style.mid(runArray);
    const auto lines=1+title.text.count('\n');
    const auto &image=layer.image;
    title.size=image.height()/(double(lines)*.82);
    title.alignment=Qt::AlignLeft;
    QColor ink(Qt::transparent);
    for (int y=0;y<image.height() && ink.alpha()<255;++y) {
        const auto *pixels=reinterpret_cast<const QRgb *>(image.constScanLine(y));
        for (int x=0;x<image.width();++x) if (qAlpha(pixels[x])>ink.alpha()) {
            ink=image.pixelColor(x,y);
            if (ink.alpha()==255) break;
        }
    }
    if (!ink.alpha()) return;
    ink.setAlpha(255);
    title.fill=ink;
    auto box=[&](Title &t) {
        t.box=QRectF(layer.offset.x(),layer.offset.y()-.18*t.size,
                     image.width()*1.08+t.size,std::max(image.height()+t.size,1.35*lines*t.size));
    };
    if (lengths.size()<2) {
        textStyle(title,engine,first,matrix[0]);
        box(title);
        if (!validTitle(title)) return;
        layer.title=title;
    } else {
        QVector<Title> spans;
        QVector<int> spanLines;
        int line=0;
        qsizetype from=0,at=first.indexOf("/StyleSheetData");
        for (const auto &size:lengths) {
            if (at<0) return;
            const auto next=first.indexOf("/StyleSheetData",at+1);
            int count=size.toInt();
            if (count<=0 || count>title.text.size()+1-from) return;
            auto span=title;
            span.text=title.text.mid(from,count);
            from+=count;
            textStyle(span,engine,first.mid(at,next<0?-1:next-at),matrix[0]);
            at=next;
            box(span);
            const auto fragments=span.text.split('\n');
            for (int j=0;j<fragments.size();++j) {
                if (j>0) ++line;
                span.text=fragments.at(j);
                if (span.text.trimmed().isEmpty()) {
                    if (!span.text.isEmpty() && !spans.isEmpty() && spanLines.last()==line) spans.last().text+=span.text;
                    continue;
                }
                if (!validTitle(span) || spans.size()>=std::min(64,MaxLayers-2)) return;
                spans.append(span);
                spanLines.append(line);
            }
        }
        if (from<title.text.size() || spans.isEmpty()) return;
        layer.spans=std::move(spans);
        layer.spanLines=std::move(spanLines);
    }
    if (kind!="warpNone") {
        layer.textWarp=kind;
        layer.bend=std::clamp(warp.value("warpValue").toDouble(),-100.,100.);
    }
}

QColor rgbColor(const Map &rgb) {
    if (rgb.contains("H   ") && rgb.contains("Strt") && rgb.contains("Brgh")) {
        const double h=rgb.value("H   ").toDouble(),sat=rgb.value("Strt").toDouble(),v=rgb.value("Brgh").toDouble();
        if (!(h>=0 && h<=360 && sat>=0 && sat<=100 && v>=0 && v<=100)) throw BadMetadata{};
        return QColor::fromHsvF(h/360.,sat/100.,v/100.).toRgb();
    }
    auto component=[&](const QString &key) {
        bool ok=false;
        const double value=rgb.value(key).toDouble(&ok);
        if (!ok || value<0 || value>255) throw BadMetadata{};
        return qRound(value);
    };
    return {component("Rd  "),component("Grn "),component("Bl  ")};
}

// Color and opacity may have independent stop locations. Keep both sets
// of knots and evaluate the other channel at each missing position.
Gradient gradient(const Map &style,const QRectF &bounds) {
    const auto grad=style.value("Grad").toMap();
    const auto kind=style.value("Type","Lnr ").toString();
    if (grad.value("GrdF","CstS")!="CstS" ||
        (kind!="Lnr " && kind!="Rdl " && kind!="Angl" && kind!="Rflc")) throw BadMetadata{};
    const double range=grad.value("Intr",4096).toDouble();
    if (range<=0 || bounds.isEmpty()) throw BadMetadata{};
    QMap<double,QColor> colors;
    QMap<double,double> alpha;
    QMap<double,bool> knots{{0,true},{1,true}};
    for (bool opacity:{false,true}) {
        const auto items=grad.value(opacity?"Trns":"Clrs").toList();
        if (items.size()>MaxGradientStops) throw BadMetadata{};
        for (const auto &item:items) {
            const auto stop=item.toMap();
            const double t=stop.value("Lctn",-1).toDouble()/range;
            if (t<0 || t>1) throw BadMetadata{};
            const double x=style.value("Rvrs").toBool()?1-t:t;
            knots.insert(x,true);
            if (opacity) alpha.insert(x,std::clamp(stop.value("Opct",100).toDouble()/100.,0.,1.));
            else colors.insert(x,rgbColor(stop.value("Clr ").toMap()));
        }
    }
    if (colors.size()<2 || knots.size()>MaxGradientStops) throw BadMetadata{};
    if (alpha.isEmpty()) alpha.insert(0,1.);
    auto sample=[](const auto &values,double x,auto channel) {
        auto right=values.lowerBound(x);
        if (right==values.end()) return channel(values.last());
        if (right==values.begin()) return channel(right.value());
        auto left=std::prev(right);
        return double(std::lerp(channel(left.value()),channel(right.value()),(x-left.key())/(right.key()-left.key())));
    };
    Gradient g;
    for (auto it=knots.cbegin();it!=knots.cend();++it) {
        const double t=it.key();
        const auto c=QColor::fromRgbF(
            sample(colors,t,[](QColor c){return double(c.redF());}),
            sample(colors,t,[](QColor c){return double(c.greenF());}),
            sample(colors,t,[](QColor c){return double(c.blueF());}),
            sample(alpha,t,[](double a){return a;}));
        if (t==0) g.first=c;
        else if (t==1) g.last=c;
        else g.stops.append({t,c});
    }
    g.conical=kind=="Angl";
    g.radial=kind=="Rdl ";
    const double angle=style.value("Angl").toDouble()*std::numbers::pi/180.;
    const auto shift=point(style.value("Ofst").toMap());
    const auto center=bounds.center()+QPointF(shift.x()*bounds.width()/100.,shift.y()*bounds.height()/100.);
    const QPointF direction(std::cos(angle),-std::sin(angle));
    const double radius=.5*(std::abs(direction.x())*bounds.width()+std::abs(direction.y())*bounds.height())*
        style.value("Scl ",100).toDouble()/100.;
    if (kind=="Rflc") g.spread=QGradient::ReflectSpread;
    g.start=kind=="Lnr "?center-radius*direction:center;
    g.end=center+radius*direction;
    return g;
}

QPainterPath readPath(QByteArrayView mask,QSize size) {
    if (mask.isEmpty()) {
        QPainterPath rect;
        rect.addRect(QRectF(QPointF(),size));
        return rect;
    }
    if (mask.size()>26*4096+8) throw BadMetadata{};
    Reader paths{mask};
    if (paths.n()!=3) throw BadMetadata{};
    const auto flags=paths.n();
    if (flags&~3u) throw BadMetadata{};
    QPainterPath result;
    int subpaths=0;
    while (paths.data.size()>=26) {
        const auto tag=paths.word();
        if (tag==6 || tag==7) {paths.get(24);continue;}
        if (tag==8) {
            if (paths.word()) result.addRect(QRectF(QPointF(),size));
            paths.get(22);
            continue;
        }
        if (tag!=0 || ++subpaths>128) throw BadMetadata{};
        const int count=paths.word(),op=paths.word();
        if (count<2 || count>4096 || (op>3 && op!=65535)) throw BadMetadata{};
        QPainterPath part;
        if (paths.word()==2) part.setFillRule(Qt::WindingFill);
        paths.get(18);
        auto xy=[&] {
            const auto y=qint32(paths.n())/16777216.,x=qint32(paths.n())/16777216.;
            return QPointF(x*size.width(),y*size.height());
        };
        QPointF start,firstHandle,previous;
        for (int i=0;i<count;++i) {
            const auto type=paths.word();
            if (type!=1 && type!=2) throw BadMetadata{};
            const auto incoming=xy(),anchor=xy(),outgoing=xy();
            if (!i) {start=anchor;firstHandle=incoming;part.moveTo(anchor);}
            else part.cubicTo(previous,incoming,anchor);
            previous=outgoing;
        }
        part.cubicTo(previous,firstHandle,start);
        part.closeSubpath();
        if (result.isEmpty() && subpaths==1) result=part;
        else if (op==1) result=result.united(part);
        else if (op==2) result=result.subtracted(part);
        else if (op==3) result=result.intersected(part);
        else {result.setFillRule(Qt::OddEvenFill);result.addPath(part);}
        if (result.elementCount()>MaxVectorElements) throw BadMetadata{};
    }
    if (paths.data.size()>3 || !subpaths || result.isEmpty()) throw BadMetadata{};
    if (flags&1) {
        QPainterPath canvas;
        canvas.addRect(QRectF(QPointF(),size));
        result=canvas.subtracted(result);
    }
    return result;
}

std::optional<VectorArt> readShape(QByteArrayView mask,QByteArrayView fill,QByteArrayView stroke,QSize size) {
    if (fill.size()>65536 || stroke.size()>65536) return {};
    VectorShape shape;
    shape.path=readPath(mask,size);
    shape.width=0;
    const auto paint=Reader{fill,4096}.descriptor();
    if (paint.contains("Grad")) {
        const auto bounds=paint.value("Algn",true).toBool()?shape.path.boundingRect():QRectF(QPointF(),size);
        shape.gradient=gradient(paint,bounds);
    } else shape.fill=rgbColor(paint.value("Clr ").toMap());
    if (!stroke.isEmpty()) {
        const auto style=Reader{stroke,1024}.descriptor();
        if (style.value("strokeEnabled",true).toBool()) {
            shape.width=style.value("strokeStyleLineWidth").toDouble();
            const auto content=style.value("strokeStyleContent").toMap();
            const auto alpha=std::clamp(style.value("strokeStyleOpacity",100).toDouble()/100.,0.,1.);
            if (content.contains("Grad")) {
                auto g=gradient(content,shape.path.boundingRect());
                g.first.setAlphaF(g.first.alphaF()*alpha);
                g.last.setAlphaF(g.last.alphaF()*alpha);
                for (auto &stop:g.stops) stop.second.setAlphaF(stop.second.alphaF()*alpha);
                shape.strokeGradient=g;
            } else {
                shape.stroke=rgbColor(content.value("Clr ").toMap());
                shape.stroke.setAlphaF(alpha);
            }
            const auto join=style.value("strokeStyleLineJoinType").toString();
            if (join=="strokeStyleMiterJoin") shape.join=Qt::MiterJoin;
            if (join=="strokeStyleBevelJoin") shape.join=Qt::BevelJoin;
            const auto align=style.value("strokeStyleLineAlignment").toString();
            shape.alignment=align=="strokeStyleAlignInside"?1:align=="strokeStyleAlignOutside"?2:0;
        }
        if (!style.value("fillEnabled",true).toBool()) {shape.fill=Qt::transparent;shape.gradient.reset();}
    }
    VectorArt art{{shape}};
    if (!validVector(art)) return {};
    return art;
}
}

void readPsdGraphics(PsdLayer &layer,QSize size,QByteArrayView text,QByteArrayView mask,
                     QByteArrayView fill,QByteArrayView stroke) {
    try {
        if (!text.isEmpty() && mask.isEmpty()) readType(text,layer);
        else if (text.isEmpty() && !fill.isEmpty()) layer.vectorArt=readShape(mask,fill,stroke,size);
        else if (!mask.isEmpty() && !layer.image.isNull()) layer.vectorMask=readPath(mask,size);
    } catch (BadMetadata &) {
        // Keep the layer's saved pixels if optional metadata is unsupported.
    }
}

// Only the bytes stored in the document are candidates for conversion.
// Never resolve aliases or external paths found in a linked-file record.
void readPsdEmbedded(QByteArrayView bytes,QMap<QString,QByteArray> &images) {
    try {
        Reader records{bytes};
        for (int i=0;i<MaxPsdLayers && records.data.size()>=8;++i) {
            if (records.n()) return;
            const auto length=records.n();
            Reader r{records.get(length),4096,true};
            if (length%4 && !records.data.isEmpty()) records.get(4-length%4);
            if (r.get(4)!="liFD") continue;
            const auto version=r.n();
            if (version<1 || version>7) continue;
            const auto id=QString::fromLatin1(r.get(uchar(r.get(1)[0])));
            if (id.isEmpty() || id.size()>128) continue;
            r.get(2ll*r.n()+8);
            if (r.n()) continue;
            const auto size=r.n();
            if (r.get(1)[0]) r.descriptor();
            if (size==0 || size>32*1024*1024 || images.contains(id) || images.size()>=MaxPsdLayers) continue;
            const auto payload=r.get(size);
            if (payload.startsWith("8BPS") || payload.startsWith("\x89PNG") || payload.startsWith("\xff\xd8"))
                images.insert(id,QByteArray(payload.data(),payload.size()));
        }
    } catch (BadMetadata &) {}
}

void readPsdSmart(PsdLayer &layer,QByteArrayView bytes) {
    layer.smart=true;
    try {
        if (bytes.size()>1024*1024) return;
        Reader reader{bytes,8192,true};
        if (reader.get(4)!="soLD") return;
        const auto version=reader.n();
        if (version!=4 && version!=5) return;
        const auto info=reader.descriptor();
        const auto quad=info.value("Trnf").toList();
        if (quad.size()!=8 || info.contains("quiltWarp")) return;
        const auto warp=info.value("warp").toMap();
        if (warp.value("warpStyle","warpNone")!="warpNone") {
            if (warp.value("warpStyle")!="warpCustom") return;
            const auto grid=warp.value("customEnvelopeWarp").toMap().value("meshPoints").toMap();
            for (const auto *axis:{"Hrzn","Vrtc"}) {
                const auto knots=grid.value(axis).toList();
                if (knots.size()!=16) return;
                for (int i=0;i<16;++i) {
                    const int index=QByteArrayView(axis)=="Hrzn"?i%4:i/4;
                    const double t=std::lerp(knots.first().toDouble(),knots.last().toDouble(),index/3.);
                    if (std::abs(t-knots[i].toDouble())>.01) return;
                }
            }
        }
        const auto nonAffine=info.value("nonAffineTransform").toList();
        if (!nonAffine.isEmpty() && nonAffine!=quad) return;
        QPolygonF corners;
        for (int i=0;i<8;i+=2) {
            const QPointF p(quad[i].toDouble(),quad[i+1].toDouble());
            if (std::abs(p.x())>65536 || std::abs(p.y())>65536) return;
            corners.append(p);
        }
        if (QLineF(corners[0]+corners[2],corners[1]+corners[3]).length()>.01) return;
        const auto style=info.value("filterFX").toMap();
        const auto list=style.value("filterFXList").toList();
        if (list.size()>MaxEffects) return;
        Effects stack;
        for (const auto &item:list) {
            const auto spec=item.toMap();
            const auto params=spec.value("Fltr").toMap();
            const auto cls=params.value("_class").toString();
            const auto blend=spec.value("blendOptions").toMap();
            if (blend.value("Opct",100).toDouble()!=100 || blend.value("Md  ","Nrml")!="Nrml") return;
            Effect fx;
            if (cls=="GsnB" && params.contains("Rds ")) {
                fx=makeEffect(Fx::Blur);
                fx.params[0].base=params.value("Rds ").toDouble();
            } else if (cls=="Msc " && params.contains("ClSz")) {
                fx=makeEffect(Fx::Pixelate);
                fx.params[0].base=params.value("ClSz").toDouble();
            } else if (cls=="UnsM" && params.contains("Amnt") && params.contains("Rds ")) {
                fx=makeEffect(Fx::Sharpness);
                fx.params[0].base=params.value("Amnt").toDouble();
                fx.params[1].base=params.value("Rds ").toDouble();
            } else {
                layer.unsupportedFilters=true;
                continue;
            }
            fx.enabled=style.value("enab",true).toBool() && spec.value("enab",true).toBool();
            stack.prepend(fx);
        }
        if (!validEffects(stack) || (layer.unsupportedFilters && stack.isEmpty())) return;
        auto id=info.value("Idnt").toString();
        if (id.endsWith(QChar::Null)) id.chop(1);
        if (id.isEmpty() || id.size()>128) return;
        layer.smartId=id;
        layer.corners=corners;
        layer.filters=stack;
    } catch (BadMetadata &) {}
}

void readPsdTimeline(QByteArrayView bytes,PsdFile &file,int resourceId) {
    try {
        Reader reader{bytes};
        if (resourceId==1075) {
            const auto info=reader.descriptor();
            if (!info.value("enab").toBool()) return;
            const double duration=seconds(info.value("duration"));
            if (duration<=0 || duration>MaxFrames) throw BadMetadata{};
            file.rate=qBound(1,qRound(info.value("frameRate").toDouble()),MaxFps);
            file.duration=duration;
            file.timeline.clear();
        } else if (bytes.startsWith("maniIRFR") && !file.rate) {
            reader.get(8);
            Reader blocks{reader.get(reader.n())};
            while (blocks.data.size()>=12) {
                auto name=blocks.get(8);
                Reader payload{blocks.get(blocks.n())};
                if (name!="8BIMAnDs") continue;
                auto info=payload.descriptor();
                QMap<int,double> delays;
                for (auto v:info.value("FrIn").toList()) {
                    auto item=v.toMap();
                    const int ticks=item.value("FrDl").toInt();
                    delays.insert(item.value("FrID").toInt(),ticks>0?ticks/100.:1./Rate);
                }
                const auto order=info.value("FSts").toList().value(0).toMap().value("FsFr").toList();
                if (order.isEmpty() || order.size()>MaxVideoFrames) throw BadMetadata{};
                auto frames=decltype(file.timeline){};
                double duration=0;
                for (auto v:order) {
                    const int id=v.toInt();
                    if (!delays.contains(id)) throw BadMetadata{};
                    frames.append({id,delays[id]});
                    duration+=delays[id];
                    if (duration>MaxFrames) throw BadMetadata{};
                }
                file.timeline=std::move(frames);
                file.duration=duration;
                return;
            }
        }
    } catch (BadMetadata &) {warn(file,"Could not read all Photoshop timeline information.");}
}

void readPsdMetadata(QByteArrayView bytes,PsdFile &file,PsdLayer &layer) {
    if (!file.duration) return;
    try {
        Reader reader{bytes};
        for (auto count=reader.n();count;--count) {
            const auto name=reader.get(8);
            reader.get(4);
            const auto size=reader.n();
            Reader payload{reader.get(size)};
            if (size%2) reader.get(1);
            if (name=="8BIMtmln" && file.rate) videoKeys(payload.descriptor(),layer,file);
            if (name!="8BIMmlst" || file.timeline.isEmpty()) continue;
            for (const auto &item:payload.descriptor().value("LaSt").toList()) {
                const auto props=item.toMap(),blend=props.value("blendOptions").toMap();
                for (auto v:props.value("FrLs").toList()) {
                    auto &state=layer.states[v.toInt()];
                    if (props.contains("enab")) state.visible=props.value("enab").toBool();
                    if (props.contains("Ofst")) state.offset=point(props.value("Ofst").toMap());
                    if (blend.contains("Opct")) state.alpha=blend.value("Opct").toDouble();
                }
            }
        }
    } catch (BadMetadata &) {warn(file,"Some layer animation data could not be read. Check visibility and timing.");}
}

QByteArray psdTimelineResource(const PsdFile &file) {
    if (file.layers.isEmpty() || file.layers.first().exposure!=0 || file.rate<=0) return {};
    const int count=file.layers.size(),rate=file.rate;
    if (file.timeline.isEmpty()) {
        const auto span=fraction(count,rate),zero=fraction(0,rate);
        return resource(1075,descriptor({{"Vrsn",1},{"enab",true},{"frameStep",fraction(1,rate)},
            {"frameRate",double(rate)},{"time",zero},{"duration",span},{"workInTime",zero},
            {"workOutTime",span},{"LCnt",0},{"globalTrackList",List{}},
            {"audioClipGroupList",Map{{"audioClipGroupList",List{}}}}}));
    }
    List details,order;
    for (int i=0;i<count;++i) {
        order.append(i+1);
        details.append(Map{{"FrID",i+1},{"FrDl",qRound(100.*(i+1)/rate)-qRound(100.*i/rate)}});
    }
    auto desc=descriptor({{"FrIn",details},{"FSts",List{Map{{"FsID",1},{"AFrm",0},{"LCnt",0},{"FsFr",order}}}}});
    return resource(4000,"maniIRFR"+block("8BIMAnDs"+block(desc)+"8BIMRoll"+block(QByteArray(8,0))))+
           resource(4001,"mfri"+number(2)+number(16)+number(count)+number(0)+number(1)+number(0));
}

QByteArray psdLayerMetadata(const PsdFile &file,const PsdLayer &layer,int id) {
    const int frame=layer.exposure,rate=file.rate;
    if (frame<0 || rate<=0) return {};
    QByteArray data;
    if (!file.timeline.isEmpty()) {
        List hidden;
        for (int j=0;j<file.layers.size();++j) if (frame!=j) hidden.append(j+1);
        List states{Map{{"enab",true},{"FrLs",List{frame+1}}}};
        if (!hidden.isEmpty()) states.append(Map{{"enab",false},{"FrLs",hidden}});
        data=descriptor({{"LaID",id},{"LaSt",states}});
    } else {
        const Map scope{{"Vrsn",1},{"Strt",fraction(frame,rate)},{"duration",fraction(1,rate)},
                        {"inTime",fraction(0,rate)},{"outTime",fraction(1,rate)}};
        data=descriptor({{"Vrsn",1},{"timeScope",scope},{"autoScope",false},{"audioLevel",0.},
                         {"trackList",List{}},{"LyrI",id}});
    }
    if (data.size()%2) data.append(char(0));
    const QByteArray kind=file.timeline.isEmpty()?"tmln":"mlst";
    return "8BIMshmd"+block(number(1)+"8BIM"+kind+number(0)+block(data));
}

void psdMotion(const PsdFile &file,const PsdLayer &src,Layer &row,int origin,int fps,double scale) {
    if (file.duration<=0) return;
    const auto at=[&](double t){return qBound(0,origin+qRound(qBound(-double(MaxFrames),t,double(MaxFrames))*fps),MaxFrames-1);};
    auto set=[&](int channel,int frame,double value,Ease ease=Ease::Hold) {
        row.motion.tracks[channel].keys.insert(frame,Key{qBound(channelMin(channel),value,channelMax(channel)),ease});
    };
    if (!file.timeline.isEmpty() && !src.states.isEmpty()) {
        bool visible=src.visible;
        double opacity=100*src.opacity,t=0;
        row.visible=true;
        row.opacity=1;
        for (auto [id,delay]:file.timeline) {
            const auto state=src.states.value(id);
            visible=state.visible.value_or(visible);
            opacity=state.alpha.value_or(opacity);
            set(Opacity,at(t),visible?opacity:0.);
            if (state.offset) {
                set(PositionX,at(t),state.offset->x()*scale);
                set(PositionY,at(t),state.offset->y()*scale);
            }
            t+=delay;
        }
    } else {
        for (const auto &key:src.keys) {
            if (key.channel==Opacity) row.opacity=1;
            set(key.channel,at(key.time),key.key.value*(key.channel<=PositionY?scale:1.),key.key.ease);
        }
        if (row.stack.group && src.end>src.start) {
            if (src.start>0) {
                const auto first=at(src.start);
                const auto opacity=row.motion.value(Opacity,first);
                set(Opacity,origin,0.);
                set(Opacity,first,opacity);
            }
            if (src.end<file.duration) set(Opacity,at(src.end),0.);
        }
    }
}

// A rendered animation represents one drawing per exposure. Collapse only
// disjoint, unmodified Pluto frame layers, keeping ordinary PSDs as rows.
bool separatePsdExposures(const PsdFile &file) {
    if (file.duration<=0 || file.layers.isEmpty()) return false;
    double previous=0;
    for (const auto &layer:file.layers) {
        if (!layer.name.startsWith("Pluto frame ") || layer.stack!=Stack{} ||
            layer.opacity!=1 || !layer.keys.isEmpty()) return false;
        if (file.timeline.isEmpty()) {
            if (!layer.visible || layer.end<=layer.start || layer.start<previous-1e-6) return false;
            previous=layer.end;
        } else {
            double t=0;
            int shown=0;
            for (auto [id,d]:file.timeline) {
                auto state=layer.states.value(id);
                if (!state.visible || state.offset || state.alpha) return false;
                if (*state.visible) {
                    if (++shown>1 || t<previous-1e-6) return false;
                    previous=t+d;
                }
                t+=d;
            }
            if (!shown) return false;
        }
    }
    return true;
}
} // namespace cel
