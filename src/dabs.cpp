#include "model.h"
#include "brush_tip.h"
#include "paint_blend.h"
#include <cmath>
#include <algorithm>
#include <numbers>

namespace cel {
namespace {
double randomSigned(quint32 seed,quint32 index,quint32 channel) {
    quint32 hash=seed*0x7feb352du+(index+1)*0x9e3779b9u+channel*0x846ca68bu;
    hash=(hash^(hash>>16))*0x21f0aaadu;
    hash=(hash^(hash>>15))*0x735a2d97u;
    return double(hash^(hash>>15))*(2./4294967295.)-1.;
}
// A sensor reading belongs to a position along the stroke. Reuse it for
// every impression in that cluster, including the copies made by symmetry.
struct Sensors {
    double pressure,tilt,speed,rotation;
    bool pen;

    double response(const BrushResponse &r,double random) const {
        const double taper=pen ? (r.pressure>0 ? (1-pressure)*r.pressure : -pressure*r.pressure) : 0;
        const double offset=r.tilt*tilt+r.speed*speed+r.roll*(std::abs(rotation)/180.)+r.jitter*random;
        const double value=r.base-(r.base-r.minimum)*taper*.01+(r.maximum-r.minimum)*offset*.01;
        return std::clamp(value,r.minimum,r.maximum)*.01;
    }
};
Sensors readings(const Sample &a,const Sample &z,double t,double pressure,double speed,bool pen) {
    if (!pen) return {1.,0.,speed,0.,false};
    const double tilt=std::hypot(std::lerp(a.tiltX,z.tiltX,t),std::lerp(a.tiltY,z.tiltY,t));
    double angle=0;
    if (a.rotation && z.rotation) {
        const double start=std::remainder(*a.rotation,360.);
        const double delta=std::remainder(std::remainder(*z.rotation,360.)-start,360.);
        angle=std::remainder(start+delta*t,360.);
    }
    return {pressure,std::isfinite(tilt) ? std::min(1.,tilt/60.) : 0.,speed,std::isfinite(angle) ? angle : 0.,true};
}
QPointF polar(double theta) {return {std::cos(theta),std::sin(theta)};}
QPointF scatterOffset(const StampDynamics &d,const Sensors &input,double diameter,double direction,
                      double along,double across) {
    const double amount=1.+.01*((input.pen ? input.pressure*d.scatterPressure : 0.)+input.tilt*d.scatterTilt);
    const double distance=diameter*d.scatter*.01*std::max(0.,amount);
    switch (d.direction) {
    case ScatterMode::Radial: // Uniform density throughout the disk.
        return polar(across*std::numbers::pi)*(distance*std::sqrt((along+1)*.5));
    case ScatterMode::Across: return polar(direction+std::numbers::pi*.5)*(along*distance);
    case ScatterMode::Along: return polar(direction)*(along*distance);
    case ScatterMode::Fixed: return polar(qDegreesToRadians(d.scatterAngle))*(along*distance);
    }
    return {};
}
QColor brushColor(const Stroke &s,quint32 seed,quint32 index) {
    const auto &b=s.brush;
    auto variation=[&](int channel){return randomSigned(seed,b.perDab ? index : 0,channel);};
    const double amount=std::clamp((b.mix+b.mixJitter*variation(1))*.01,0.,1.);
    auto color=s.color;
    if (amount>0) {
        const auto &other=s.secondary;
        auto channel=[&](int a,int c){return qRound(std::lerp(double(a),double(c),amount));};
        color=QColor(channel(color.red(),other.red()),channel(color.green(),other.green()),
                     channel(color.blue(),other.blue()),channel(color.alpha(),other.alpha()));
    }
    if (!b.hue && !b.saturation && !b.brightnessJitter) return color;
    const int hue=(std::max(0,color.hsvHue())+qRound(variation(2)*b.hue)+360)%360;
    const int sat=std::clamp(color.hsvSaturation()+qRound(variation(3)*2.55*b.saturation),0,255);
    const int val=std::clamp(color.value()+qRound(variation(4)*2.55*b.brightnessJitter),0,255);
    return QColor::fromHsv(hue,sat,val,color.alpha()).toRgb();
}
// The stroke owns immutable Grayscale8 images. Resolve their storage once
// per tip and segment, preserving padding on odd-width or imported rows.
struct TextureView {
    const uchar *pixels;
    qsizetype stride;
    int width,height;
    explicit TextureView(const QImage &image)
        : pixels(image.constBits()),stride(image.bytesPerLine()),width(image.width()),height(image.height()) {}
};

// Tip coordinates are bounded. Paper coordinates wrap both ways, including
// across the negative side of the canvas for a moving texture.
double sample(const TextureView &image,double u,double v,bool repeat) {
    auto axis=[&](double t,int size,int &a,int &b) {
        t=t*size-.5;
        if (repeat) t-=std::floor(t/size)*size;
        else t=std::clamp(t,0.,double(size-1));
        a=std::min(int(t),size-1);
        b=a+1<size ? a+1 : repeat ? 0 : a;
        return t-a;
    };
    int x,x1,y,y1;
    const double dx=axis(u,image.width,x,x1),dy=axis(v,image.height,y,y1);
    const auto *a=image.pixels+y*image.stride,*b=image.pixels+y1*image.stride;
    return ((a[x]+dx*(a[x1]-a[x]))*(1.-dy)+(b[x]+dx*(b[x1]-b[x]))*dy)/255.;
}
// The two tips use exactly the same stamp sampler, including rotation,
// fractional edge coverage, paper coordinates and moving grain anchors.
struct Impression {
    const BrushStamp &b;
    const TextureView &tipTexture,&grainTexture;
    const QPointF center,u,v,anchor;
    const double radius,grainW,grainH,contrast;
    const bool hasTip,grain,shaped,limited;
    const double feather,opacity,flow,depth;
    bool antialias;
    Blend blend;

    double at(int x,int y) const {
        const QPointF p(x+.5,y+.5),q=p-center;
        const double dx=.5+QPointF::dotProduct(q,u),dy=.5+QPointF::dotProduct(q,v);
        double coverage;
        if (hasTip) {
            if (dx<0 || dy<0 || dx>=1 || dy>=1) return 0;
            coverage=sample(tipTexture,b.flipTipX ? 1-dx : dx,b.flipTipY ? 1-dy : dy,false);
            if (b.invertTip) coverage=1.-coverage;
        } else if (!shaped) {
            coverage=std::clamp(radius+.5-std::sqrt(QPointF::dotProduct(q,q)),0.,1.);
        } else {
            // Tip-local distance keeps the feather aligned with a stretched
            // ellipse at any rotation. The half-pixel edge stays antialiased.
            const double r=std::sqrt((dx-.5)*(dx-.5)+(dy-.5)*(dy-.5))*2.;
            coverage=std::clamp((1.-r)*radius+.5,0.,1.);
        }
        if (!antialias) coverage=coverage>=.5 ? 1. : 0.;
        if (!coverage) return 0;
        if (feather>0) {
            const double r=hasTip ? 2.*std::max(std::abs(dx-.5),std::abs(dy-.5)) :
                                   2.*std::sqrt((dx-.5)*(dx-.5)+(dy-.5)*(dy-.5));
            const double k=std::clamp((1.-r)/feather,0.,1.);
            coverage*=k*k*(3.-2.*k);
        }
        if (grain) {
            const double gx=b.mode==GrainMode::Stamp ? (dx-.5)*100/b.scale+.5 : (p.x()-anchor.x())/grainW;
            const double gy=b.mode==GrainMode::Stamp ? (dy-.5)*100/b.scale+.5 : (p.y()-anchor.y())/grainH;
            double value=sample(grainTexture,b.flipGrainX ? 1-gx : gx,b.flipGrainY ? 1-gy : gy,true);
            if (b.invertGrain) value=1.-value;
            value=std::clamp((value-.5)*contrast+.5+b.brightness*.01,0.,1.);
            coverage*=1.-depth*.01*(1-value);
        }
        return coverage;
    }
};

int dualAlpha(int a,int b,DualMode mode) {
    switch (mode) {
    case DualMode::Multiply: return (a*b+127)/255;
    case DualMode::Darken: return std::min(a,b);
    case DualMode::Lighten: return std::max(a,b);
    case DualMode::Screen: return a+b-(a*b+127)/255;
    case DualMode::Add: return std::min(255,a+b);
    case DualMode::Subtract: return std::max(0,a-b);
    case DualMode::Difference: return std::abs(a-b);
    case DualMode::Overlay: return a<128 ? (2*a*b+127)/255 : 255-(2*(255-a)*(255-b)+127)/255;
    case DualMode::Count: break;
    }
    return 0;
}

QImage &destination(Surface &surface,int key,QSize size) {
    auto &tile=surface.tiles[key];
    if (tile.isNull()) {
        tile=QImage(size,QImage::Format_ARGB32_Premultiplied);
        tile.setColorSpace(QColorSpace::SRgb);
        tile.fill(Qt::transparent);
    }
    return tile;
}

// Integer sums make pickup independent of how tiles divide the stamp.
// Transparent parts of the footprint dilute pigment without tinting it black.
struct Pickup {
    quint64 weight=0,alpha=0,r=0,g=0,b=0;
    void add(QRgb pixel,int w,bool linear) {
        weight+=w;
        if (!qAlpha(pixel)) return;
        const quint64 a=quint64(w)*qAlpha(pixel);
        alpha+=a;
        if (linear) {
            static const auto decode=QColorSpace(QColorSpace::SRgb).transformationToColorSpace(QColorSpace::SRgbLinear);
            const auto c=decode.map(QRgba64::fromArgb32(qUnpremultiply(pixel)));
            r+=a*c.red();g+=a*c.green();b+=a*c.blue();
        } else {
            r+=quint64(w)*qRed(pixel);
            g+=quint64(w)*qGreen(pixel);
            b+=quint64(w)*qBlue(pixel);
        }
    }
    QColor color(bool linear) const {
        if (!alpha) return Qt::transparent;
        const int opacity=int((alpha+weight/2)/weight);
        if (linear) {
            static const auto encode=QColorSpace(QColorSpace::SRgbLinear).transformationToColorSpace(QColorSpace::SRgb);
            auto value=[&](quint64 sum){return quint16((sum+alpha/2)/alpha);};
            const auto rgb=encode.map(QRgba64::fromRgba64(value(r),value(g),value(b),opacity*257));
            return QColor::fromRgba(rgb.toArgb32());
        }
        auto value=[&](quint64 sum){return int((sum*255+alpha/2)/alpha);};
        return {value(r),value(g),value(b),opacity};
    }
};

template<class Visit> void eachTile(const Surface &surface,const QRect &bounds,Visit visit) {
    const int cols=(surface.size.width()+surface.edge-1)/surface.edge;
    for (int ty=bounds.top()/surface.edge;ty<=bounds.bottom()/surface.edge;++ty)
        for (int tx=bounds.left()/surface.edge;tx<=bounds.right()/surface.edge;++tx) {
            const int key=ty*cols+tx;
            const auto tile=surface.tileRect(key);
            visit(key,tile,tile.intersected(bounds));
        }
}

QColor pickup(const Surface &surface,const DabState &state,const QRect &bounds,const Impression &stamp,
              const QImage &selection,bool linear) {
    if (state.pickup.isEmpty()) return Qt::transparent;
    if (state.pickup.size()<surface.tileCount()) {
        // Only skip a wholly empty footprint. When pigment is present,
        // missing tiles still contribute transparent weight to dilution.
        bool present=false;
        eachTile(surface,bounds,[&](int key,QRect,QRect){
            if (!present && state.pickup.contains(key)) present=true;
        });
        if (!present) return Qt::transparent;
    }
    Pickup sum;
    eachTile(surface,bounds,[&](int key,QRect tile,QRect clip){
        const auto source=state.pickup.constFind(key);
        for (int y=clip.top();y<=clip.bottom();++y) {
            const auto *mask=selection.isNull() ? nullptr : selection.constScanLine(y);
            const auto *row=source==state.pickup.cend() ? nullptr :
                reinterpret_cast<const QRgb *>(source->constScanLine(y-tile.y()));
            for (int x=clip.left();x<=clip.right();++x) {
                if (mask && !mask[x]) continue;
                const int w=qRound(stamp.at(x,y)*(mask ? mask[x] : 255));
                if (w) sum.add(row ? row[x-tile.x()] : 0,w,linear);
            }
        }
    });
    return sum.color(linear);
}

// Keep fractional coverage between impressions. Rounding every low-flow
// dab to eight bits would make faint brushes stop depositing paint.
int alpha8(quint16 value) {return (value+128)/257;}
void addCoverage(quint16 &value,double target,double rate) {
    const double remaining=target*257.-value;
    if (remaining>0) value+=qRound(remaining*rate);
}
QRect deposit(Surface &surface,DabState &state,const Impression &stamp,int key,QRect tile,QRect clip,
              const QImage &selection,QColor color,PaintMode mode,bool constrain,bool linear) {
    QImage *dest=nullptr,*mask=nullptr;
    const QRgb rgb=color.rgb();
    const int opacity=color.alpha();
    if (stamp.limited) {
        mask=&state.coverage[key];
        if (mask->isNull()) {
            *mask=QImage(tile.size(),QImage::Format_Grayscale16);
            mask->fill(0);
        }
    }
    bool changed=false;
    for (int y=clip.top();y<=clip.bottom();++y) {
        auto *used=mask ? reinterpret_cast<quint16 *>(mask->scanLine(y-tile.y())) : nullptr;
        const auto *selected=selection.isNull() ? nullptr : selection.constScanLine(y);
        QRgb *line=nullptr;
        for (int x=clip.left();x<=clip.right();++x) {
            if (selected && !selected[x]) continue;
            const double weight=stamp.at(x,y);
            if (!weight) continue;
            const double fraction=selected ? selected[x]/255. : 1.;
            int alpha;
            if (used) {
                // Limit the new stroke independently of the artwork below.
                // Convert the coverage increment to a source-over alpha.
                auto &value=used[x-tile.x()];
                const int old=alpha8(value);
                addCoverage(value,stamp.opacity*opacity*fraction,weight*stamp.flow);
                const int delta=alpha8(value)-old;
                if (!delta) continue;
                alpha=qRound(delta*255./(255-old));
            } else alpha=qRound(weight*opacity*fraction);
            if (!alpha) continue;
            if (!dest) dest=&destination(surface,key,tile.size());
            if (!line) line=reinterpret_cast<QRgb *>(dest->scanLine(y-tile.y()));
            auto &pixel=line[x-tile.x()];
            const auto result=blended(pixel,mode==PaintMode::Front && stamp.blend!=Blend::Normal ?
                brushBlendColor(pixel,rgb,stamp.blend,constrain) : rgb,alpha,mode,constrain,linear);
            if (pixel!=result) {pixel=result;changed=true;}
        }
    }
    return changed ? clip : QRect{};
}

// The tips advance on separate arc-length lattices. Keep their pigments
// independent until both masks have been sampled, so splitting an input
// event cannot alter pickup or add a second dose of color.
QRgb dualPigment(QRgb first,QRgb second,int a,int b,DualMode mode,bool linear) {
    if (!a) return second;
    if (!b || first==second || mode==DualMode::Subtract) return first;
    if (mode==DualMode::Difference) return a>b ? first : second;
    const int left=a*qAlpha(first),right=b*qAlpha(second);
    if (!left && !right) return 0;
    const int alpha=(left+right+(a+b)/2)/(a+b);
    const auto rgb=blended(first|0xff000000u,second|0xff000000u,
                           qRound(255.*right/(left+right)),PaintMode::Front,false,linear);
    return qRgba(qRed(rgb),qGreen(rgb),qBlue(rgb),alpha);
}

// Store coverage and pigment separately. Strength and selection affect
// the combined mask only once, including when the second tip paints alone.
void accumulate(DualTile &layer,const Impression &stamp,QRect clip,QRect tile,
                const QImage &selection,bool second,QColor ink,bool vary) {
    auto &mask=second ? layer.secondary : layer.primary;
    const QRgb rgba=ink.rgba();
    if (mask.isNull()) {
        mask=QImage(tile.size(),stamp.limited ? QImage::Format_Grayscale16 : QImage::Format_Alpha8);
        mask.fill(0);
    }
    auto &pigment=second ? layer.secondaryInk : layer.ink;
    if (vary && pigment.isNull()) {
        pigment=QImage(tile.size(),QImage::Format_ARGB32);
        pigment.fill(0);
    }
    for (int y=clip.top();y<=clip.bottom();++y) {
        auto *row=mask.scanLine(y-tile.y());
        auto *colors=vary ? reinterpret_cast<QRgb *>(pigment.scanLine(y-tile.y())) : nullptr;
        const auto *selected=selection.isNull() ? nullptr : selection.constScanLine(y);
        for (int x=clip.left();x<=clip.right();++x) {
            if (selected && !selected[x]) continue;
            const int j=x-tile.x();
            if (!colors && !stamp.limited && row[j]==255) continue;
            const double coverage=stamp.at(x,y);
            if (coverage<=0) continue;
            if (colors) colors[j]=rgba;
            if (stamp.limited)
                addCoverage(reinterpret_cast<quint16 *>(row)[j],255*stamp.opacity,coverage*stamp.flow);
            else row[j]+=qRound((255-row[j])*coverage);
        }
    }
}

QRect compositeDual(Surface &surface,const Stroke &stroke,const QImage &selection,bool locked,
                    const QVector<int> &keys,DabState &state,QColor initial) {
    const bool constrain=locked && !stroke.erase;
    const auto mode=stroke.erase ? PaintMode::Erase : stroke.brush.behind ? PaintMode::Behind : PaintMode::Front;
    const QRgb initialInk=initial.rgba();
    const bool wet=stroke.brush.wetActive() && !stroke.erase;
    QRect dirty;
    for (const int key:keys) {
        auto &layer=state.dual[key];
        const QRect clip=layer.changed,tile=surface.tileRect(key);
        layer.changed={};
        bool changed=false;
        QImage *dest=nullptr;
        for (int y=clip.top();y<=clip.bottom();++y) {
            const int line=y-tile.y();
            auto maskRow=[line](const QImage &mask){
                const auto *pixels=mask.isNull() ? nullptr : mask.constScanLine(line);
                return [pixels,wide=mask.format()==QImage::Format_Grayscale16](int x) {
                    if (!pixels) return 0;
                    return wide ? alpha8(reinterpret_cast<const quint16 *>(pixels)[x]) : int(pixels[x]);
                };
            };
            const auto a=maskRow(layer.primary),b=maskRow(layer.secondary);
            const auto *colors=layer.ink.isNull() ? nullptr : reinterpret_cast<const QRgb *>(layer.ink.constScanLine(line));
            const auto *secondColors=layer.secondaryInk.isNull() ? nullptr :
                reinterpret_cast<const QRgb *>(layer.secondaryInk.constScanLine(line));
            const auto *base=layer.original.isNull() ? nullptr : reinterpret_cast<const QRgb *>(layer.original.constScanLine(line));
            const auto *selected=selection.isNull() ? nullptr : selection.constScanLine(y);
            QRgb *out=nullptr;
            for (int x=clip.left();x<=clip.right();++x) {
                if (selected && !selected[x]) continue;
                const int j=x-tile.left();
                const int first=a(j),second=b(j);
                if (!first && !second) continue;
                const int combined=dualAlpha(first,second,stroke.brush.dual.mode);
                const QRgb color=wet ? dualPigment(colors ? colors[j] : 0,secondColors ? secondColors[j] : 0,
                                                       first,second,stroke.brush.dual.mode,stroke.linearBlend)
                                     : colors && first ? colors[j] : initialInk;
                const int alpha=qRound(combined*qAlpha(color)*(selected ? selected[x]/255. : 1.)/255.);
                const QRgb source=base ? base[j] : 0;
                const QRgb result=alpha ? blended(source,mode==PaintMode::Front && stroke.brush.blend!=Blend::Normal ?
                    brushBlendColor(source,color,stroke.brush.blend,constrain) : color|0xff000000u,alpha,mode,constrain,stroke.linearBlend) : source;
                if (!out) {
                    if (!result && !surface.tiles.contains(key)) continue;
                    if (!dest) dest=&destination(surface,key,tile.size());
                    out=reinterpret_cast<QRgb *>(dest->scanLine(line));
                }
                if (out[j]!=result) {out[j]=result;changed=true;}
            }
        }
        if (changed) dirty|=clip;
    }
    return dirty;
}
}

// The lattice is indexed by arc length in drawing pixels. Neither tablet
// event density nor the number of intersected tiles advances the RNG.
QRect paintDabs(Surface &surface,const Stroke &stroke,qsizetype i,const QImage &selection,bool locked,
                double prior,const QTransform &copy,DabState *state) {
    const auto &brush=stroke.brush;
    if (i<0 || i>=stroke.points.size() || surface.edge<=0 || surface.size.isEmpty() ||
        (!selection.isNull() && (selection.size()!=surface.size || selection.format()!=QImage::Format_Alpha8))
        || !validBrush(brush) || !(stroke.width>0 && stroke.width<=MaxBrushSize)) return {};
    const auto &a=stroke.points[std::max<qsizetype>(0,i-1)],&z=stroke.points[i];
    const QPointF delta=z.position-a.position;
    const double length=std::hypot(delta.x(),delta.y());
    if (i && length<1.e-9) return {};
    if (prior<0) {
        prior=0;
        for (qsizetype k=1;k<i;++k) prior+=QLineF(stroke.points[k-1].position,stroke.points[k].position).length();
    }
    const bool dual=brush.dual.enabled,wet=brush.wetActive() && !stroke.erase;
    DabState local;
    if (!state) state=&local;
    if (i==0 && copy.isIdentity()) {
        // Other symmetry arms share these masks. Their separate wet
        // reservoirs are initialized from the same pre-stroke surface.
        state->dual.clear();
        state->coverage.clear();
        state->wet={};
        state->secondaryWet={};
        if (wet) state->pickup=surface.tiles;
    }
    const auto origin=copy.map(stroke.points.first().position);
    const auto page=QRect({},surface.size);
    const bool constrain=locked && !stroke.erase;
    const auto mode=stroke.erase ? PaintMode::Erase : stroke.brush.behind ? PaintMode::Behind : PaintMode::Front;
    QVector<int> touched;
    QRect dirty;
    const double speed=z.timeMs>a.timeMs ? std::min(1.,length/(2.*double(z.timeMs-a.timeMs))) : 0.;
    const double tangent=length>0 ? std::atan2(delta.y(),delta.x()) : 0.;
    const QPointF zero=copy.map(QPointF{});
    auto stampTip=[&](const BrushStamp &b,double diameter,bool second) {
        const auto &dyn=b.dynamics;
        const bool shaped=dyn.compression || dyn.stretch || dyn.bleed;
        const bool limited=dyn!=StampDynamics{} || brush.falloff || brush.pixelPerfect || brush.blend!=Blend::Normal;
        const bool defaultSize=dyn.size==StampDynamics{}.size;
        const double spread=1.+.005*dyn.bleed;
        const double feather=std::min(1.,(dyn.gradation*.01+spread-1.)/spread);
        const auto seed=quint32(b.seed)^(stroke.variant*0x9e3779b9u);
        const double step=brush.pixelPerfect && diameter<=4 ? .5 : std::max(.5,diameter*b.spacing/100.);
        const auto first=i ? qint64(std::floor(prior/step+1.e-9))+1 : 0;
        const auto last=i ? qint64(std::floor((prior+length)/step+1.e-9)) : 0;
        const double direction=b.follow ? tangent : 0.;
        const TextureView tipTexture(b.tip),grainTexture(b.grain);
        const double grainW=std::max(1.,grainTexture.width*b.scale*.01);
        const double grainH=std::max(1.,grainTexture.height*b.scale*.01);
        const double contrast=1+b.contrast/(b.contrast>0 ? 50. : 100.);
        const bool hasTip=!b.tip.isNull(),grain=!b.grain.isNull();
        const double aspect=hasTip ? double(tipTexture.width)/tipTexture.height : 1.;
        for (auto d=first;d<=last;++d) {
            const double t=i ? std::clamp((d*step-prior)/length,0.,1.) : 0;
            const double pressure=stroke.device=="mouse" ? 1. :
                brush.pressureAt(std::pow(std::clamp(std::lerp(a.pressure,z.pressure,t),0.,1.),stroke.pressureExponent));
            const auto input=readings(a,z,t,pressure,speed,stroke.device!="mouse");
            const double reduction=(1.+randomSigned(seed,quint32(d),8))*.005*dyn.countJitter;
            const int count=std::max(1,dyn.count-qRound((dyn.count-1)*reduction));
            const QPointF pathPoint=a.position+delta*t;
            for (int n=0;n<count;++n) {
                // Use independent channels for placement, scale and paint. Keep
                // the original stream for a single impression and all old files.
                const quint32 index=quint32(d)^(quint32(n)*0xa511e9b3u);
                auto random=[&](int channel){return randomSigned(seed,index,channel);};
                const double size=defaultSize ? .08+.92*pressure : input.response(dyn.size,random(11));
                const double opacity=input.response(dyn.opacity,random(12))*
                    std::max(0.,1.-brush.falloff*.001*d*step/stroke.width);
                const double depth=std::clamp(b.depth+(input.pen ? (pressure-1.)*b.depthPressure : 0.)+
                    b.depthTilt*input.tilt+b.depthSpeed*input.speed+b.depthJitter*random(14),0.,100.);
                const double flow=input.response(dyn.flow,random(13));
                if (size<=0 || opacity<=0 || flow<=0) continue;
                const double radius=std::max(.5,diameter*size*.5);
                const double theta=direction+qDegreesToRadians(b.angle+b.rotationJitter*random(5)+dyn.rotationRoll*input.rotation*.01);
                const QPointF axis=polar(theta),normal(-axis.y(),axis.x());
                auto point=pathPoint;
                if (dyn.scatter) point+=scatterOffset(dyn,input,diameter,tangent,random(9),random(10));
                if (dyn.shift) point+=normal*(2*radius*dyn.shift*.01);
                // Offset before mapping so a mirror reflects the entire cluster.
                const auto position=copy.map(point);
                auto fixed=[](double x){return std::round(x*65536.)/65536.;};
                const QPointF center=brush.pixelPerfect ?
                    QPointF(std::floor(position.x())+.5,std::floor(position.y())+.5) :
                    QPointF(fixed(position.x()),fixed(position.y()));
                const auto extent=tipExtent(2*radius,aspect,dyn);
                const double width=extent.width(),height=extent.height();
                const auto u=(copy.map(axis)-zero)/width;
                const auto v=(copy.map(normal)-zero)/height;
                const double padding=shaped ? .5*std::hypot(width,height)+1 : (hasTip ? 1.415 : 1.)*radius+1;
                const auto bounds=QRectF(center-QPointF(padding,padding),QSizeF(2*padding,2*padding)).toAlignedRect().intersected(page);
                if (bounds.isEmpty() && !wet) continue;
                auto color=stroke.erase ? QColor(Qt::white) : brushColor(stroke,seed,index);
                const auto anchor=b.mode==GrainMode::Stroke ? origin+(center-origin)*(b.movement/100.) : QPointF{};
                const Impression stamp{b,tipTexture,grainTexture,center,u,v,anchor,shaped ? .5*std::min(width,height) : radius,
                                       grainW,grainH,contrast,hasTip,grain,shaped,limited,feather,opacity,flow,depth,
                                       brush.antialias && !brush.pixelPerfect,brush.blend};
                if (wet) {
                    const double tx=std::lerp(a.tiltX,z.tiltX,t),ty=std::lerp(a.tiltY,z.tiltY,t);
                    const double tilt=std::min(1.,std::hypot(tx,ty)/60.);
                    const double angle=a.rotation && z.rotation ?
                        std::remainder(*a.rotation+std::remainder(*z.rotation-*a.rotation,360.)*t,360.) :
                        qRadiansToDegrees(std::atan2(ty,tx));
                    const auto picked=bounds.isEmpty() ? QColor(Qt::transparent) :
                        pickup(surface,*state,bounds,stamp,selection,stroke.linearBlend);
                    auto &reservoir=second ? state->secondaryWet : state->wet;
                    color=wetPigment(reservoir,brush.wet,color,picked,pressure,tilt,std::abs(angle)/180.,
                        d && n==0 ? step/stroke.width : 0.,random(6),random(7),stroke.linearBlend);
                }
                if (bounds.isEmpty() || (!dual && !color.alpha())) continue;
                eachTile(surface,bounds,[&](int key,QRect tile,QRect clip){
                    if ((stroke.erase || constrain) && !surface.tiles.contains(key)) return;
                    if (dual) {
                        auto it=state->dual.find(key);
                        if (it==state->dual.end()) {
                            DualTile layer;
                            layer.original=surface.tiles.value(key);
                            it=state->dual.insert(key,std::move(layer));
                        }
                        if (it->changed.isEmpty()) touched.append(key);
                        it->changed|=clip;
                        accumulate(*it,stamp,clip,tile,selection,second,color,
                                   wet || (!second && brush.perDab && !stroke.erase));
                        return;
                    }
                    dirty|=deposit(surface,*state,stamp,key,tile,clip,selection,color,mode,constrain,stroke.linearBlend);
                });
            }
        }
    };
    stampTip(brush,stroke.width,false);
    if (!dual) return dirty;
    stampTip(brush.dual.secondary,stroke.width*brush.dual.size*.01,true);
    const auto initial=stroke.erase ? QColor(Qt::white) :
        brushColor(stroke,quint32(brush.seed)^(stroke.variant*0x9e3779b9u),0);
    return compositeDual(surface,stroke,selection,locked,touched,*state,initial);
}
}
