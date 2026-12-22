#include "effects.h"
#include "sampling.h"
#include <QPainter>
#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>

namespace cel {
namespace {
const QRgb *readLine(const QImage &image,int y) {
    return reinterpret_cast<const QRgb *>(image.constScanLine(y));
}
QRgb *writeLine(QImage &image,int y) {
    return reinterpret_cast<QRgb *>(image.scanLine(y));
}
int channel(double value,int maximum=255) {
    return qRound(std::clamp(value,0.,double(maximum)));
}
double smooth(double t) {
    t=std::clamp(t,0.,1.);
    return t*t*(3.-2.*t);
}
constexpr double radians=std::numbers::pi/180.;
QRect ink(const QImage &image) {
    int left=image.width(),right=-1,top=image.height(),bottom=-1;
    for (int y=0;y<image.height();++y) {
        const auto *pixels=readLine(image,y);
        int x=0;
        while (x<image.width() && !qAlpha(pixels[x])) ++x;
        if (x==image.width()) continue;
        top=std::min(top,y);
        bottom=y;
        left=std::min(left,x);
        x=image.width()-1;
        while (x>right && !qAlpha(pixels[x])) --x;
        right=std::max(right,x);
    }
    return QRect(QPoint(left,top),QPoint(right,bottom));
}

// Approximate a Gaussian with three identical, separable box passes. For
// sigma = radius/2, choose fractional outer taps to give each pass exactly
// sigma²/3 variance. The running sum keeps cost independent of the radius.
struct Kernel {
    int taps;
    float edge,gain;
    explicit Kernel(double radius) {
        const double v=radius*radius*.25;
        taps=int((std::sqrt(1+4*v)-1)*.5);
        edge=float((v-taps*(taps+1.))*(2*taps+1)/(2*(3.*(taps+1.)*(taps+1.)-v)));
        gain=1.f/(2*taps+1+2*edge);
    }
    int support() const {return 3*(taps+int(edge>0));}
    uchar apply(int sum,int edges) const {
        return uchar((sum+edges*edge)*gain+.5f);
    }
};
template<int channels>
void box(const QImage &source,QImage &temp,QImage &dest,const Kernel &kx,const Kernel &ky) {
    const int w=source.width(),h=source.height();
    for (int y=0;y<h;++y) {
        const auto *row=source.constScanLine(y);
        auto *out=temp.scanLine(y);
        int sum[channels]{};
        for (int x=0;x<std::min(w,kx.taps+1);++x)
            for (int c=0;c<channels;++c) sum[c]+=row[x*channels+c];
        for (int x=0;x<w;++x) {
            const int l=x-kx.taps-1,r=x+kx.taps+1;
            for (int c=0;c<channels;++c) {
                int prev=l>=0 ? row[l*channels+c] : 0;
                int next=r<w ? row[r*channels+c] : 0;
                out[x*channels+c]=kx.apply(sum[c],prev+next);
                sum[c]+=next;
                if (l+1>=0) sum[c]-=row[(l+1)*channels+c];
            }
        }
    }
    // Accumulate entire scanlines at once to avoid striding by a row per pixel.
    const int n=w*channels;
    QVector<int> sums(n);
    const QVector<uchar> empty(n);
    const auto row=[&](int y){return y<0 || y>=h ? empty.constData() : temp.constScanLine(y);};
    for (int y=0;y<std::min(h,ky.taps+1);++y) {
        const auto *in=row(y);
        for (int i=0;i<n;++i) sums[i]+=in[i];
    }
    for (int y=0;y<h;++y) {
        const auto *prev=row(y-ky.taps-1), *next=row(y+ky.taps+1), *drop=row(y-ky.taps);
        auto *out=dest.scanLine(y);
        auto *sum=sums.data();
        for (int i=0;i<n;++i) {
            out[i]=ky.apply(sum[i],prev[i]+next[i]);
            sum[i]+=next[i]-drop[i];
        }
    }
}
void blur(QImage &image,const Kernel &horizontal,const Kernel &vertical) {
    if ((!horizontal.support() && !vertical.support()) || image.isNull()) return;
    QImage temp(image.size(),image.format());
    for (int i=0;i<3;++i) {
        if (image.format()==QImage::Format_Alpha8) box<1>(image,temp,image,horizontal,vertical);
        else box<4>(image,temp,image,horizontal,vertical);
    }
}
QImage softened(const QImage &src,double radius,bool clip,double sharpen=0) {
    if (radius<=0) return src;
    const QRect bounds=ink(src);
    if (bounds.isEmpty()) return src;
    const Kernel kernel(radius);
    const int m=kernel.support();
    const auto work=bounds.adjusted(-m,-m,m,m).intersected(src.rect());
    auto patch=src.copy(work);
    blur(patch,kernel,kernel);
    const auto target=clip || sharpen ? bounds : work;
    if (!sharpen && target==src.rect()) return patch;
    QImage result=src;
    for (int y=target.top();y<=target.bottom();++y) {
        auto *out=writeLine(result,y)+target.left();
        const auto *low=readLine(patch,y-work.top())+target.left()-work.left();
        if (!sharpen) std::copy_n(low,target.width(),out);
        else for (int x=0;x<target.width();++x) {
            const auto a=qAlpha(out[x]), b=qAlpha(low[x]);
            if (!a || !b) continue;
            // Normalize by blurred coverage to avoid a bright rim around ink.
            auto boost=[&](int c,int blurred) {return channel(c+sharpen*(c-double(blurred)*a/b),a);};
            out[x]=qRgba(boost(qRed(out[x]),qRed(low[x])),boost(qGreen(out[x]),qGreen(low[x])),
                         boost(qBlue(out[x]),qBlue(low[x])),a);
        }
    }
    return result;
}

QImage shadow(const QImage &src,QColor color,double opacity,QPointF offset,double radiusX,double radiusY) {
    if (opacity<=0 || !color.alpha()) return src;
    const auto bounds=ink(src);
    if (bounds.isEmpty()) return src;
    const Kernel horizontal(radiusX),vertical(radiusY);
    const int mx=horizontal.support(),my=vertical.support();
    const auto work=bounds.adjusted(-mx,-my,mx,my);
    const auto target=QRectF(work).translated(offset).toAlignedRect().intersected(src.rect());
    if (target.isEmpty()) return src;
    QImage mask(work.size(),QImage::Format_Alpha8);
    mask.fill(0);
    for (int y=0;y<bounds.height();++y) {
        const auto *in=readLine(src,y+bounds.top())+bounds.left();
        auto *out=mask.scanLine(y+my)+mx;
        for (int x=0;x<bounds.width();++x) out[x]=qAlpha(in[x]);
    }
    blur(mask,horizontal,vertical);
    const auto shift=QTransform::fromTranslate(offset.x(),offset.y());
    const auto coverage=mappedImage(mask,work.topLeft(),target,shift,true);
    std::array<QRgb,256> palette;
    for (int i=0;i<256;++i)
        palette[i]=qPremultiply(qRgba(color.red(),color.green(),color.blue(),channel(i*opacity*color.alphaF())));
    QImage patch(target.size(),src.format());
    for (int y=0;y<patch.height();++y) {
        const auto *in=coverage.constScanLine(y);
        auto *out=writeLine(patch,y);
        for (int x=0;x<patch.width();++x) out[x]=palette[in[x]];
    }
    auto result=src;
    QPainter p(&result);
    p.setCompositionMode(QPainter::CompositionMode_DestinationOver);
    p.drawImage(target.topLeft(),patch);
    p.end();
    return result;
}

QImage adjust(const QImage &src,double hue,double saturation,double brightness,double contrast) {
    if (!hue && !saturation && !brightness && !contrast) return src;
    // Rotate around the neutral RGB axis, scale saturation around luma, then
    // apply contrast around middle grey. Keep all operations premultiplied.
    const double angle=hue*radians;
    const double c=std::cos(angle),s=std::sin(angle)/std::sqrt(3.),t=(1-c)/3.;
    const double gain=(100.+contrast)/100.,sat=(100.+saturation)/100.;
    const double offset=brightness*.01+(1.-gain)*.5;
    const double weights[]={.2126,.7152,.0722};
    double matrix[3][3]={{c+t,t-s,t+s},{t+s,c+t,t-s},{t-s,t+s,c+t}};
    for (auto &row : matrix)
        for (int i=0;i<3;++i) row[i]=gain*(sat*row[i]+(1-sat)*weights[i]);
    auto result=src;
    for (int y=0;y<src.height();++y) {
        auto *line=writeLine(result,y);
        for (int x=0;x<src.width();++x) {
            const auto p=line[x];
            if (!p) continue;
            const int a=qAlpha(p);
            auto color=[&](int i) {
                return channel(matrix[i][0]*qRed(p)+matrix[i][1]*qGreen(p)+matrix[i][2]*qBlue(p)+offset*a,a);
            };
            const int red=color(0);
            line[x]=sat==0 ? qRgba(red,red,red,a) : qRgba(red,color(1),color(2),a);
        }
    }
    return result;
}

QImage pixelate(const QImage &src,int size,int pivotX,int pivotY) {
    if (size<=1) return src;
    auto result=src;
    auto start=[size](int p) {return (p%size+size)%size;};
    for (int y=start(pivotY)-size;y<src.height();y+=size) {
        for (int x=start(pivotX)-size;x<src.width();x+=size) {
            auto block=QRect(x,y,size,size).intersected(src.rect());
            if (block.isEmpty()) continue;
            qint64 r=0,g=0,b=0,a=0;
            for (int j=block.top();j<=block.bottom();++j) {
                const auto *row=readLine(src,j);
                for (int i=block.left();i<=block.right();++i) {
                    const auto p=row[i];
                    r+=qRed(p);g+=qGreen(p);b+=qBlue(p);a+=qAlpha(p);
                }
            }
            const int count=block.width()*block.height();
            auto average=[count](qint64 sum){return int((sum+count/2)/count);};
            const auto value=qRgba(average(r),average(g),average(b),average(a));
            for (int j=block.top();j<=block.bottom();++j)
                std::fill_n(writeLine(result,j)+block.left(),block.width(),value);
        }
    }
    return result;
}

// RGB chromaticity removes overall brightness. Black is achromatic, so
// assign it the same coordinates as all other shades of grey.
std::array<double,3> chromaticity(QRgb p) {
    const double sum=qRed(p)+qGreen(p)+qBlue(p);
    if (!sum) return {1./3,1./3,1./3};
    return {qRed(p)/sum,qGreen(p)/sum,qBlue(p)/sum};
}
QImage chroma(const QImage &src,QColor color,double threshold,double feather,bool matchRGB) {
    auto result=src;
    const auto key=chromaticity(color.rgb());
    for (int y=0;y<src.height();++y) {
        auto *line=writeLine(result,y);
        for (int x=0;x<src.width();++x) {
            const auto p=line[x];
            if (!p) continue;
            double distance;
            if (matchRGB) {
                const auto rgb=qUnpremultiply(p);
                const int r=qRed(rgb)-color.red(),g=qGreen(rgb)-color.green(),b=qBlue(rgb)-color.blue();
                distance=100.*std::sqrt((r*r+g*g+b*b)/3.)/255.;
            } else {
                const auto pixel=chromaticity(p);
                const double r=pixel[0]-key[0],g=pixel[1]-key[1],b=pixel[2]-key[2];
                // The greatest distance is between two primaries (sqrt(2)).
                distance=100.*std::sqrt(.5*(r*r+g*g+b*b));
            }
            if (distance<=threshold) line[x]=0;
            else if (distance<threshold+feather) {
                const double k=smooth((distance-threshold)/feather);
                line[x]=qRgba(channel(k*qRed(p)),channel(k*qGreen(p)),channel(k*qBlue(p)),channel(k*qAlpha(p)));
            }
        }
    }
    return result;
}

QImage halftone(const QImage &src,double size,double angle,double bleed,bool color) {
    // The threshold at radius r is the area of a disk of that radius
    // intersected with a unit cell. This gives a continuous screen with
    // approximately linear ink coverage, even where adjacent dots touch.
    static const auto coverage=[] {
        std::array<double,1025> lookup;
        for (int i=0;i<=1024;++i) {
            const double square=i/2048.;
            double area=std::numbers::pi*square;
            if (square>.25)
                area-=4*(square*std::acos(.5/std::sqrt(square))-.5*std::sqrt(square-.25));
            lookup[i]=std::clamp(area,0.,1.);
        }
        return lookup;
    }();
    const double c=std::cos(angle*radians)/size,s=std::sin(angle*radians)/size;
    auto result=src;
    for (int y=0;y<src.height();++y) {
        auto *line=writeLine(result,y);
        for (int x=0;x<src.width();++x) {
            const auto p=line[x];
            const int a=qAlpha(p);
            if (!a) continue;
            const double u=(x+.5)*c+(y+.5)*s,v=(y+.5)*c-(x+.5)*s;
            const double dx=u-std::floor(u)-.5,dy=v-std::floor(v)-.5;
            const double threshold=coverage[qRound(2048.*(dx*dx+dy*dy))];
            // Fade over approximately one output pixel. Share the screen
            // across RGB channels so neutral input remains neutral.
            const double gain=std::max(2.,size*.45);
            const double offset=((threshold-1.)*(gain-1.)-bleed*.005*gain)*a;
            auto screen=[&](double value) {return channel(gain*value+offset,a);};
            if (color) line[x]=qRgba(screen(qRed(p)),screen(qGreen(p)),screen(qBlue(p)),a);
            else {
                const int grey=screen(.2126*qRed(p)+.7152*qGreen(p)+.0722*qBlue(p));
                line[x]=qRgba(grey,grey,grey,a);
            }
        }
    }
    return result;
}

QRgb sample(const QImage &image,double x,double y) {
    if (x<=-1 || x>=image.width() || y<=-1 || y>=image.height()) return 0;
    auto pixel=[&](int i,int j)->QRgb {
        return i<0 || i>=image.width() || j<0 || j>=image.height() ? 0 : readLine(image,j)[i];
    };
    auto mix=[](QRgb a,QRgb b,unsigned t) {
        constexpr unsigned mask=0x00ff00ffu;
        auto pair=[t](unsigned u,unsigned v) {
            return (((u&mask)*(256-t)+(v&mask)*t+0x00800080u)>>8)&mask;
        };
        return pair(a,b)|(pair(a>>8,b>>8)<<8);
    };
    const int i=int(std::floor(x)),j=int(std::floor(y));
    const auto u=qRound((x-i)*256),v=qRound((y-j)*256);
    return mix(mix(pixel(i,j),pixel(i+1,j),u),mix(pixel(i,j+1),pixel(i+1,j+1),u),v);
}
// New displacements interpolate independent lattice fields at adjacent
// evolution values. The last field wraps onto the first for seamless loops.
// A zero cycle keeps advancing through distinct seeded patterns.
struct Evolution {
    unsigned first=0,second=0;
    double weight=0,phase=0;
    static unsigned salt(int step,int cycle) {
        const int wrapped=cycle>0 ? ((step%cycle)+cycle)%cycle : step;
        return unsigned(wrapped)*0x27d4eb2du;
    }
    static Evolution at(double position,int cycle) {
        Evolution e;
        const int step=int(std::floor(position));
        e.first=salt(step,cycle);
        e.second=salt(step+1,cycle);
        e.weight=e.first==e.second ? 0. : smooth(position-step);
        return e;
    }
};

// Stable two-component value noise. Cache just the two lattice rows needed
// by the current scanline, even at a one-pixel wavelength.
struct Octave {
    QVector<QPointF> upper,lower;
    double inverse,c,s;
    unsigned seed;
    Evolution evolution;
    int x0,y0=std::numeric_limits<int>::min();
    QPointF vector(unsigned hash) const {
        hash^=hash>>16;
        hash*=0x7feb352du;
        hash^=hash>>15;
        hash*=0x846ca68bu;
        hash^=hash>>16;
        const double u=(hash&0xffff)/32767.5-1.,v=(hash>>16)/32767.5-1.;
        return {c*u-s*v,s*u+c*v};
    }
    void fill(QVector<QPointF> &row,int y) {
        for (int i=0;i<row.size();++i) {
            const auto hash=unsigned(i+x0)*0x85ebca6bu+unsigned(y)*0xc2b2ae35u+seed;
            const auto a=vector(hash+evolution.first);
            row[i]=evolution.weight ? a+evolution.weight*(vector(hash+evolution.second)-a) : a;
        }
    }
    void update(double y) {
        const int j=int(std::floor(y*inverse));
        if (j==y0) return;
        if (j==y0+1) upper.swap(lower);else fill(upper,j);
        fill(lower,j+1);
        y0=j;
    }
};
QImage turbulence(const QImage &src,double size,double amount,QPointF offset,int complexity,unsigned seed,Evolution evolution) {
    if (!amount) return src;
    const auto bounds=ink(src);
    if (bounds.isEmpty()) return src;
    const int margin=int(std::ceil(std::abs(amount)*std::sqrt(2.)))+1;
    const auto area=bounds.adjusted(-margin,-margin,margin,margin).intersected(src.rect());
    QVector<Octave> octaves;
    double amplitude=amount/(2.-std::ldexp(2.,-complexity));
    for (int o=0;o<complexity;++o,size*=.5,amplitude*=.5) {
        if (o && size<1.) break; // sub-pixel frequencies would alias
        Octave field;
        field.inverse=1./std::max(1.,size);
        field.evolution=evolution;
        field.c=std::cos(evolution.phase*(o+1))*amplitude;
        field.s=std::sin(evolution.phase*(o+1))*amplitude;
        field.seed=seed+0x9e3779b9u*(o+1);
        field.x0=int(std::floor((area.x()-offset.x())*field.inverse));
        field.upper.resize(int(std::ceil(area.width()*field.inverse))+2);
        field.lower.resize(field.upper.size());
        octaves.append(std::move(field));
    }
    auto result=src;
    QVector<QPointF> delta(area.width());
    for (int y=area.top();y<=area.bottom();++y) {
        auto *out=writeLine(result,y)+area.x();
        delta.fill({});
        for (auto &field : octaves) {
            const double fy=y-offset.y();
            field.update(fy);
            const double ty=smooth(fy*field.inverse-field.y0);
            const auto *upper=field.upper.constData(),*lower=field.lower.constData();
            auto *d=delta.data();
            for (int x=0;x<area.width();++x) {
                const double u=(area.x()+x-offset.x())*field.inverse-field.x0;
                const int i=int(u);
                const double tx=smooth(u-i);
                const QPointF a=upper[i]+tx*(upper[i+1]-upper[i]);
                const QPointF b=lower[i]+tx*(lower[i+1]-lower[i]);
                d[x]+=a+ty*(b-a);
            }
        }
        for (int x=0;x<area.width();++x)
            out[x]=sample(src,x+area.x()+delta[x].x(),y+delta[x].y());
    }
    return result;
}

// Exact Euclidean distance to the silhouette. First find the closest seed
// in each column. The lower envelope of row parabolas then gives the closest
// seed in 2D. Work is linear in the cropped image area, even for wide strokes.
void outline(QImage &result,const QImage &src,const QRect &bounds,double width,
             bool inside,QColor color,double opacity,int antialias) {
    if (width<=0) return;
    const int extra=inside ? 1 : int(std::ceil(width))+1;
    const QRect area=bounds.adjusted(-extra,-extra,extra,extra);
    const int w=area.width(),h=area.height();
    constexpr int far=1000000000;
    QVector<int> dist(w*h),sites(w),top(w,-1);
    QVector<double> start(w);
    for (int y=0;y<h;++y) {
        const int sy=y+area.top();
        const auto *row=sy>=0 && sy<src.height() ? readLine(src,sy) : nullptr;
        auto *d=dist.data()+y*w;
        for (int x=0;x<w;++x) {
            const int sx=x+area.left();
            const bool filled=row && sx>=0 && sx<src.width() && qAlpha(row[sx])>0;
            if (filled!=inside) top[x]=y;
            d[x]=top[x]<0 ? far : (y-top[x])*(y-top[x]);
        }
    }
    top.fill(-1);
    for (int y=h-1;y>=0;--y) {
        auto *d=dist.data()+y*w;
        for (int x=0;x<w;++x) {
            if (!d[x]) top[x]=y;
            if (top[x]>=0) d[x]=std::min(d[x],(y-top[x])*(y-top[x]));
        }
        int last=-1;
        for (int x=0;x<w;++x) {
            if (d[x]==far) continue;
            double edge=0;
            while (last>=0) {
                const int i=sites[last];
                edge=double(x*x+d[x]-i*i-d[i])/(2*(x-i));
                if (edge>start[last]) break;
                --last;
            }
            sites[++last]=x;
            start[last]=last ? edge : -1.;
        }
        const int sy=y+area.top();
        if (last<0 || sy<0 || sy>=src.height()) continue;
        auto *out=writeLine(result,sy);
        const auto *row=readLine(src,sy);
        int candidate=0;
        for (int x=0;x<w;++x) {
            const int sx=x+area.left();
            if (sx<0 || sx>=src.width()) continue;
            const int alpha=qAlpha(row[sx]);
            if ((inside && !alpha) || (!inside && alpha==255)) continue;
            while (candidate<last && start[candidate+1]<x) ++candidate;
            const int i=sites[candidate];
            const double distance=std::sqrt((x-i)*(x-i)+d[i]);
            if (distance>=width+1.25) continue;
            // The classic fringe used the seed's center plus half a pixel.
            // For smooth corners, measure to its square footprint instead.
            double coverage;
            if (antialias==0) coverage=distance<=std::round(width) ? 1. : 0.;
            else if (antialias==1 && distance>width-1.) {
                const double dx=std::max(0.,std::abs(x-i)-.5);
                const double dy=std::max(0.,std::sqrt(d[i])-.5);
                coverage=std::clamp(width+.5-std::sqrt(dx*dx+dy*dy),0.,1.);
            } else coverage=std::clamp(width+1.-distance,0.,1.);
            if (!coverage) continue;
            if (!inside && alpha) {
                // Extend the outline under partially covered edge pixels
                // only as far as nearby ink extends. A uniformly translucent
                // interior must not become an opaque block of stroke color.
                int peak=alpha;
                for (int j=std::max(0,sy-1);j<=std::min(src.height()-1,sy+1);++j) {
                    const auto *nearby=readLine(src,j);
                    for (int u=std::max(0,sx-1);u<=std::min(src.width()-1,sx+1);++u)
                        peak=std::max(peak,qAlpha(nearby[u]));
                }
                coverage=(peak-alpha)/255.*std::min(width,1.);
            } else if (antialias && !inside && distance>=width) {
                // Carry the fractional coverage of the nearest ink pixel
                // across the outermost pixel of an antialiased contour.
                const int dy=qRound(std::sqrt(d[i])),cx=area.left()+i;
                int peak=0;
                for (int j : {sy-dy,sy+dy}) if (j>=0 && j<src.height())
                    peak=std::max(peak,qAlpha(readLine(src,j)[cx]));
                coverage*=peak/255.;
            }
            const double k=opacity*color.alphaF()*coverage;
            if (k<=0) continue;
            const auto p=out[sx];
            const int a=inside ? qAlpha(p) : std::min(255,alpha+channel(k*255));
            auto blend=[&](int value,int ink) {
                return inside ? channel((1-k)*value+k*a*ink/255.,a) : channel(value+k*ink,a);
            };
            out[sx]=qRgba(blend(qRed(p),color.red()),blend(qGreen(p),color.green()),blend(qBlue(p),color.blue()),a);
        }
    }
}
} // namespace

QImage filterImage(const QImage &source,const Effect &fx,int frame,double scale,
                   QTransform localToOutput,int /*fps*/) {
    if (!fx.enabled || source.isNull() || !std::isfinite(scale) || scale<=0) return source;
    const auto src=source.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    auto p=[&](int index){return fx.value(index,frame);};
    auto radius=[&](int index){return std::min(1024.,p(index)*scale);};
    switch (fx.type) {
    case Fx::Blur: return softened(src,radius(0),p(1)!=0);
    case Fx::Adjustments: return adjust(src,p(0),p(1),p(2),p(3));
    case Fx::Pixelate: {
        const int size=qRound(p(0)*scale);
        if (!p(3)) return pixelate(src,size,qRound(p(1)*scale),qRound(p(2)*scale));
        const auto bounds=ink(src);
        if (bounds.isEmpty()) return src;
        // Anchor a block's center in the layer's occupied area, even when
        // the layer moves, the block size animates or the export is scaled.
        const int x=qRound(bounds.x()+bounds.width()*p(1)*.01-size*.5);
        const int y=qRound(bounds.y()+bounds.height()*p(2)*.01-size*.5);
        return pixelate(src,size,x,y);
    }
    case Fx::Chroma: return chroma(src,fx.colorAt(frame),p(0),p(1),p(2)!=0);
    case Fx::Sharpness: return p(0)>0 ? softened(src,radius(1),true,p(0)*.01) : src;
    case Fx::Halftone: return halftone(src,std::max(1.,p(0)*scale),p(1),p(2),p(3)!=0);
    case Fx::LineBoil: {
        // Reuse the displacement field, sampling only whole variations.
        // Layer-local time keeps the same pose on holds, seeks and exports.
        const int hold=qRound(p(2)),variants=qRound(p(3));
        const auto pose=Evolution::at(std::floor(double(frame)/hold),variants);
        return turbulence(src,p(1)*scale,p(0)*scale,{},2,qRound(p(4)),pose);
    }
    case Fx::Turbulence: {
        const int mode=qRound(p(9));
        Evolution evolution;
        if (mode==3) {
            const int hold=std::max(1,qRound(p(8)));
            const int cycle=qRound(p(7));
            const int position=cycle>0 ? (frame%cycle)/hold*hold : 0;
            frame-=frame%hold;
            evolution.phase=std::remainder(p(6)+(cycle>0 ? 360.*position/cycle : 0.),360.)*radians;
        } else {
            const auto frames=p(10);
            const double time=mode && frames>0 ? frame/frames : 0.;
            evolution=Evolution::at(p(6)+(mode==1 ? std::floor(time) : time),qRound(p(11)));
        }
        return turbulence(src,p(0)*scale,p(1)*scale,QPointF(p(2),p(3))*scale,
                          qRound(p(4)),qRound(p(5)),evolution);
    }
    case Fx::Stroke: {
        const QColor color=fx.colorAt(frame);
        if (!p(0) || !p(2) || !color.alpha()) return src;
        const auto bounds=ink(src);
        if (bounds.isEmpty()) return src;
        auto result=src;
        const int side=qRound(p(1));
        const double width=radius(0)*(side==1 ? .5 : 1.);
        if (side!=2) outline(result,src,bounds,width,false,color,p(2)*.01,qRound(p(3)));
        if (side!=0) outline(result,src,bounds,width,true,color,p(2)*.01,qRound(p(3)));
        return result;
    }
    case Fx::Shadow: {
        const QPointF offset(p(0),p(1));
        const auto shift=p(4) ? localToOutput.map(offset)-localToOutput.map(QPointF{}) : offset*scale;
        double rx=radius(2),ry=rx;
        if (p(4) && p(5)) {
            // Project the local kernel onto both raster axes. The transform
            // already includes the export scale, so apply it only once.
            rx=std::min(1024.,p(2)*std::hypot(localToOutput.m11(),localToOutput.m21()));
            ry=std::min(1024.,p(2)*std::hypot(localToOutput.m12(),localToOutput.m22()));
        }
        return shadow(src,fx.colorAt(frame),p(3)*.01,shift,rx,ry);
    }
    default: return source;
    }
}
} // namespace cel
