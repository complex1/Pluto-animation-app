#include "model.h"
#include <QPolygonF>
#include <QSet>
#include <cmath>

namespace cel {
namespace {
using Params=QVector<FxParam>;
Params handles(int side) {
    Params result;
    for (int i=0;i<side*side;++i) {
        const QString title=side==2 ? QStringList{"Top left","Top right","Bottom left","Bottom right"}.at(i)
                                    : QString("Point %1").arg(i+1);
        for (auto axis : {" X"," Y"}) result.append({title+axis,-200,200,0,2,"%"});
    }
    return result;
}
FxParam options(QString label,QStringList choices,int initial=0) {
    return {label,0,double(choices.size()-1),double(initial),0,{},choices};
}
bool colored(Fx type) {return type==Fx::Chroma || type==Fx::Stroke || type==Fx::Shadow;}
}
QString fxName(Fx type) {
    static const QStringList names={"Gaussian blur","Adjustments","Pixelate","Chroma key","Sharpness",
        "Halftone","Turbulent Displace","Stroke","Drop shadow","Perspective","Warp",
        "Noise","Orient Along Motion Path","Spin","Parallax","Line Boil"};
    return names.value(int(type));
}
const QVector<FxParam> &fxParams(Fx type) {
    static const Params specs[]={
        {{"Radius",0,120,8,1," px"},options("Bounds",{"Expand","Clip"})},
        {{"Hue",-180,180,0,1,"°"},{"Saturation",-100,100,0,1,"%"},{"Brightness",-100,100,0,1,"%"},
         {"Contrast",-100,100,0,1,"%"}},
        {{"Block size",1,256,12,0," px"},{"Pivot X",-8192,8192,0,0," px"},{"Pivot Y",-8192,8192,0,0," px"},
         options("Pivot space",{"Pixels","Layer bounds (%)"})},
        {{"Threshold",0,100,16,1,"%"},{"Feather",0,100,12,1,"%"},options("Match",{"Chromaticity","RGB"})},
        {{"Amount",0,300,70,1,"%"},{"Radius",0,20,2,1," px"}},
        {{"Dot size",2,128,10,1," px"},{"Rotation",-360,360,30,1,"°"},{"Bleed",-100,100,0,1,"%"},options("Ink",{"Black","Color"})},
        {{"Size",1,1024,36,1," px"},{"Intensity",-256,256,3,1," px"},{"Offset X",-8192,8192,0,1," px"},
         {"Offset Y",-8192,8192,0,1," px"},{"Complexity",1,6,2,0},{"Seed",0,65535,17,0},
         {"Evolution",-36000,36000,0,2},{"Cycle frames",0,MaxFrames,0,0},{"Hold frames",1,1000,1,0},
         options("Animation",{"None","Discrete","Continuous","Classic"},1),
         {"Frames per evolution",0,MaxFrames,2,0},{"Evolution cycle",0,MaxFrames,3,0}},
        {{"Width",0,64,4,1," px"},options("Alignment",{"Outer","Center","Inner"}),{"Opacity",0,100,100,1,"%"},
         options("Anti-aliasing",{"Off","On","Classic"},1)},
        {{"Offset X",-4096,4096,8,1," px"},{"Offset Y",-4096,4096,12,1," px"},
         {"Radius",0,120,12,1," px"},{"Opacity",0,100,65,1,"%"},options("Space",{"Global","Local"}),
         options("Scale blur",{"Off","On"},1)},
        handles(2),handles(4),
        {options("Property",{"Position X","Position Y","Rotation","Scale X","Scale Y","Pivot X","Pivot Y","Opacity"}),
         options("Mode",{"Add","Replace","Multiply (%)"}),{"Minimum",-8192,8192,-5,2},{"Maximum",-8192,8192,5,2},
         {"Seed",0,65535,23,0},{"Hold frames",1,MaxFrames,1,0}},
        {{"Offset",-360,360,0,1,"°"},options("At rest",{"Original rotation","Hold heading"})},
        {{"Speed",-3600,3600,90,1,"°/s"},{"Offset",-3600,3600,0,1,"°"},
         options("Direction",{"Clockwise","Counterclockwise","Classic"}),{"Speed",0,10,.25,3," turns/s"}},
        {{"Depth",-200,200,50,1,"%"},{"Origin frame",1,MaxFrames,1,0}},
        {{"Amount",0,32,2,1," px"},{"Size",2,256,24,1," px"},{"Hold frames",1,24,2,0},
         {"Variations",2,24,3,0},{"Seed",0,65535,17,0}}
    };
    static_assert(std::size(specs)==int(Fx::Count));
    static const Params none;
    return type>=Fx::Blur && type<Fx::Count ? specs[int(type)] : none;
}
Effect makeEffect(Fx type) {
    Effect fx;
    fx.type=type;
    fx.name=fxName(type);
    if (colored(type)) fx.color=type==Fx::Chroma ? Qt::green : Qt::black;
    for (const auto &spec : fxParams(type)) fx.params.append(Track{spec.initial,{}});
    return fx;
}
QColor Effect::colorAt(int frame) const {
    if (colorKeys.isEmpty()) return color;
    auto right=colorKeys.upperBound(frame);
    if (right==colorKeys.begin()) return right->color;
    auto left=std::prev(right);
    if (right==colorKeys.end() || frame==left.key()) return left->color;
    const auto t=keyProgress(Key{0,left->ease,1,{},{},left->curve},frame-left.key(),right.key()-left.key());
    auto mix=[&](int a,int b){return std::clamp(qRound(a+t*(b-a)),0,255);};
    const auto &a=left->color,&b=right->color;
    return {mix(a.red(),b.red()),mix(a.green(),b.green()),mix(a.blue(),b.blue()),mix(a.alpha(),b.alpha())};
}

double Effect::value(int i,int f) const {
    const auto &spec=fxParams(type).at(i);
    const auto &track=params.at(i);
    // Discrete controls must never transition through unrelated modes.
    if (!spec.choices.isEmpty() && !track.keys.isEmpty() &&
        ((type==Fx::Spin && i==2) || (type==Fx::Orient && i==1) ||
         (type==Fx::Turbulence && i==9) || (type==Fx::Stroke && i==3) ||
         (type==Fx::Shadow && i==5) || (type==Fx::Chroma && i==2) ||
         (type==Fx::Pixelate && i==3) || (type==Fx::Halftone && i==3))) {
        auto key=track.keys.upperBound(f);
        return std::round((key==track.keys.begin() ? key : std::prev(key))->value);
    }
    const double n=std::clamp(track.value(f),spec.min,spec.max);
    return spec.decimals==0 ? std::round(n) : n;
}
QVector<int> effectFrames(const Effects &effects) {
    QSet<int> keys;
    for (const auto &fx : effects) {
        for (const auto &track : fx.params)
            for (auto it=track.keys.cbegin();it!=track.keys.cend();++it) keys.insert(it.key());
        for (auto it=fx.colorKeys.cbegin();it!=fx.colorKeys.cend();++it) keys.insert(it.key());
    }
    auto frames=keys.values();
    std::sort(frames.begin(),frames.end());
    return frames;
}
bool validEffects(const Effects &list) {
    if (list.size()>MaxEffects) return false;
    qsizetype count=0;
    for (const auto &fx : list) {
        const auto &specs=fxParams(fx.type);
        if (fx.stageSpace && fx.type!=Fx::Perspective) return false;
        if (specs.isEmpty() || fx.params.size()!=specs.size() || fx.name.trimmed().isEmpty() ||
            fx.name.size()>96 || colored(fx.type)!=fx.color.isValid()) return false;
        if ((!colored(fx.type) && !fx.colorKeys.isEmpty()) || (count+=fx.colorKeys.size())>MaxPointKeys) return false;
        for (auto it=fx.colorKeys.cbegin();it!=fx.colorKeys.cend();++it)
            if (it.key()<0 || it.key()>=MaxFrames || !it->color.isValid() || it->ease<Ease::Linear || it->ease>=Ease::Count || !it->curve.valid())
                return false;
        for (int i=0;i<specs.size();++i) {
            const auto &p=fx.params[i];
            auto valid=[&](double n){return n>=specs[i].min && n<=specs[i].max;};
            if (!valid(p.base) || (count+=p.keys.size())>MaxPointKeys) return false;
            for (auto it=p.keys.cbegin();it!=p.keys.cend();++it)
                if (it.key()<0 || it.key()>=MaxFrames || !valid(it->value) || it->ease<Ease::Linear ||
                    it->ease>=Ease::Count || !it->curve.valid() || it->loop || it->incoming || it->outgoing ||
                    it->step<1 || it->step>MaxFrames) return false;
        }
    }
    return true;
}

QJsonArray encodeEffects(const Effects &list) {
    QJsonArray data;
    for (const auto &fx : list) {
        QJsonArray params;
        for (const auto &param : fx.params) {
            QJsonArray track{param.base};
            for (auto it=param.keys.cbegin();it!=param.keys.cend();++it) {
                QJsonArray key{it.key(),it->value,int(it->ease),it->step};
                if (it->curve!=EaseCurve{}) {
                    const auto &c=it->curve;
                    key.append(c.encode());
                }
                track.append(key);
            }
            params.append(track);
        }
        QJsonObject entry{{"type",int(fx.type)},{"name",fx.name},{"enabled",fx.enabled},{"params",params}};
        if (fx.stageSpace) entry["stageSpace"]=true;
        if (fx.color.isValid()) entry["color"]=fx.color.name(QColor::HexArgb);
        if (!fx.colorKeys.isEmpty()) {
            QJsonArray colors;
            for (auto it=fx.colorKeys.cbegin();it!=fx.colorKeys.cend();++it)
            {
                QJsonArray data{it.key(),it->color.name(QColor::HexArgb),int(it->ease)};
                const auto &c=it->curve;
                if (it->ease==Ease::Custom || c!=EaseCurve{}) data.append(c.encode());
                colors.append(data);
            }
            entry["colorKeys"]=colors;
        }
        data.append(entry);
    }
    return data;
}
std::optional<Effects> decodeEffects(const QJsonArray &data,int schema) {
    if (data.size()>MaxEffects) return {};
    Effects result;
    int total=0;
    for (const auto &v : data) {
        const auto entry=v.toObject();
        const auto type=Fx(entry["type"].toInt(-1));
        if (type<Fx::Blur || type>=Fx::Count || (schema<16 && type==Fx::LineBoil) ||
            !entry["enabled"].isBool()) return {};
        auto effect=makeEffect(type);
        effect.name=entry["name"].toString();
        effect.enabled=entry["enabled"].toBool();
        if (entry.contains("stageSpace")) {
            if (schema<24 || !entry["stageSpace"].isBool()) return {};
            effect.stageSpace=entry["stageSpace"].toBool();
        }
        if (colored(type)) {
            const auto hex=entry["color"].toString();
            if (hex.size()!=9 || !hex.startsWith('#')) return {};
            effect.color=QColor(hex);
        } else if (entry.contains("color")) return {};
        if (entry.contains("colorKeys")) {
            if (schema<16 || !colored(type) || !entry["colorKeys"].isArray()) return {};
            const auto colors=entry["colorKeys"].toArray();
            if (colors.isEmpty() || colors.size()>MaxPointKeys-total) return {};
            total+=colors.size();
            for (const auto &key:colors) {
                const auto pair=key.toArray();
                if (pair.size()!=3 && pair.size()!=4) return {};
                const int f=pair[0].toInt(-1);
                const auto text=pair[1].toString();
                if (f<0 || f>=MaxFrames || (!effect.colorKeys.isEmpty() && f<=effect.colorKeys.lastKey()) ||
                    text.size()!=9 || !text.startsWith('#')) return {};
                QJsonArray tuple{f,0.,0.,pair[2]};
                if (pair.size()==4) tuple.append(pair[3]);
                const auto parsed=readPointTuple(tuple);
                if (!parsed || (schema<23 && parsed->curve.tuned())) return {};
                effect.colorKeys.insert(f,{QColor(text),parsed->ease,parsed->curve});
            }
        }
        const auto params=entry["params"].toArray();
        int expected=effect.params.size();
        if (schema==15) {
            // Schema 15 projects retain the exact previous algorithms,
            // including signed degrees per second and the old noise clock.
            auto legacy=[&](int oldCount,int choice){expected=oldCount;effect.params[oldCount].base=choice;};
            switch (type) {
            case Fx::Pixelate: legacy(3,0);break;
            case Fx::Stroke: legacy(3,2);break;
            case Fx::Chroma: legacy(2,1);break;
            case Fx::Halftone: legacy(3,1);break;
            case Fx::Shadow: legacy(5,0);break;
            case Fx::Turbulence: legacy(9,3);break;
            case Fx::Spin: legacy(2,2);break;
            case Fx::Orient: legacy(1,0);break;
            default: break;
            }
        }
        if (params.size()!=expected) return {};
        for (int i=0;i<params.size();++i) {
            auto &track=effect.params[i];
            const auto array=params[i].toArray();
            if (array.isEmpty() || !array.first().isDouble()) return {};
            track.base=array.first().toDouble();
            for (int k=1;k<array.size();++k) {
                const auto v=array[k].toArray();
                if (++total>MaxPointKeys || (v.size()!=4 && v.size()!=5) || !v[1].isDouble()) return {};
                const int frame=v[0].toInt(-1);
                if (frame<0 || (!track.keys.isEmpty() && track.keys.lastKey()>=frame)) return {};
                Key key{v[1].toDouble(),Ease(v[2].toInt(-1)),v[3].toInt(-1)};
                if (v.size()==5) {
                    const auto c=EaseCurve::decode(v[4].toArray(),schema);
                    if (!c) return {};
                    key.curve=*c;
                }
                track.keys.insert(frame,key);
            }
        }
        result.append(effect);
    }
    if (!validEffects(result)) return {};
    return result;
}

QImage distortImage(const QImage &source,const Effect &fx,int frame) {
    if (!fx.enabled || source.isNull() || (fx.type!=Fx::Warp && fx.type!=Fx::Perspective)) return source;
    QVector<QPointF> delta;
    bool moved=false;
    for (int i=0;i<fx.params.size();i+=2) {
        delta.append({fx.value(i,frame)*source.width()/100.,fx.value(i+1,frame)*source.height()/100.});
        moved|=!delta.last().isNull();
    }
    if (!moved) return source;
    const QRectF page(source.rect());
    if (fx.type==Fx::Perspective) {
        QPolygonF from{page.topLeft(),page.topRight(),page.bottomRight(),page.bottomLeft()},to=from;
        for (int i=0;i<4;++i) to[i]+=delta[i<2 ? i : 5-i];
        // Reject collapsed or crossed corners before asking the rasterizer
        // to sample a projective mapping with a pole inside the page.
        double sign=0;
        for (int i=0;i<4;++i) {
            const auto a=to[(i+1)%4]-to[i],b=to[(i+2)%4]-to[(i+1)%4];
            const double cross=a.x()*b.y()-a.y()*b.x();
            if (std::abs(cross)<1.e-7 || cross*sign<0) return source;
            sign=cross;
        }
        QTransform matrix;
        if (!QTransform::quadToQuad(from,to,matrix)) return source;
        QImage result(source.size(),QImage::Format_ARGB32_Premultiplied);
        result.fill(Qt::transparent);
        QPainter p(&result);
        p.setRenderHint(QPainter::SmoothPixmapTransform);
        p.setTransform(matrix);
        p.drawImage(0,0,source);
        p.end();
        return result;
    }
    // Tensor Catmull-Rom interpolation passes through all sixteen controls.
    auto interpolate=[](const QPointF *p,double x){
        const int j=std::min(2,int(x));
        const double t=x-j;
        const auto a=p[std::max(0,j-1)],b=p[j],c=p[j+1],d=p[std::min(j+2,3)];
        return b+.5*t*((c-a)+t*((2*a-5*b+4*c-d)+t*(3*b-3*c+d-a)));
    };
    const auto grid=gridMesh(page,24,24);
    auto points=grid.vertices;
    for (auto &p : points) {
        QPointF rows[4];
        for (int i=0;i<4;++i) rows[i]=interpolate(delta.constData()+4*i,3*p.x()/source.width());
        p+=interpolate(rows,3*p.y()/source.height());
    }
    return warpMesh(source,grid,points,source.size());
}
} // namespace cel
