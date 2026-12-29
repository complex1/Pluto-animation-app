#pragma once
#include "mesh.h"
#include <algorithm>
#include <cmath>

namespace cel::mesh_raster {
// All four components, including coverage, are interpolated in premultiplied space.
inline QRgb mix(QRgb a,QRgb b,unsigned t) {
    constexpr unsigned lanes=0x00ff00ffu;
    auto pair=[t](unsigned a,unsigned b) {
        return (((a&lanes)*(256-t)+(b&lanes)*t+0x00800080u)>>8)&lanes;
    };
    return pair(a,b)|(pair(a>>8,b>>8)<<8);
}

inline uchar mix(uchar a,uchar b,unsigned t) {
    return uchar((a*(256-t)+b*t+128)>>8);
}

// Cache QImage layout outside the per-pixel loop. The source remains alive
// and immutable throughout the raster pass.
template<typename Pixel>
class Texture {
    const Pixel *data;
    qsizetype stride;
    int width,height;
public:
    explicit Texture(const QImage &image)
        : data(reinterpret_cast<const Pixel *>(image.constBits())),
          stride(image.bytesPerLine()/int(sizeof(Pixel))),width(image.width()),height(image.height()) {}

    Pixel operator()(QPointF p) const {
        if (p.x()<0 || p.x()>width || p.y()<0 || p.y()>height) return 0;
        const double x=std::max(0.,p.x()-.5),y=std::max(0.,p.y()-.5);
        const int left=int(x),top=int(y),right=std::min(left+1,width-1);
        const auto *a=data+stride*top;
        const auto *b=data+stride*std::min(top+1,height-1);
        const auto u=qRound((x-left)*256),v=qRound((y-top)*256);
        return mix(mix(a[left],a[right],u),mix(b[left],b[right],u),v);
    }
};

// Emit half-open spans at pixel centers. The caller validates the topology,
// vertex positions and target size before entering this inner loop.
template<typename Draw>
bool spans(const QVector<Triangle> &faces,const QVector<QPointF> &source,
           const QVector<QPointF> &dest,QSize size,Draw draw) {
    // Bound work under pathological fold-over while allowing several complete
    // overlapping surfaces. In ordinary use only the covered pixels are visited.
    qint64 budget=8LL*size.width()*size.height()+1048576;
    for (auto face : faces) {
        const auto [i,j,k]=face;
        const auto a=dest[i],u=dest[j]-a,v=dest[k]-a;
        const auto area=u.x()*v.y()-u.y()*v.x();
        if (std::abs(area)<1.e-9) continue;
        const auto s=source[i],du=source[j]-s,dv=source[k]-s;
        const auto dx=(du*v.y()-dv*u.y())/area,dy=(dv*u.x()-du*v.x())/area;
        // Evaluate each edge from its lower Y coordinate, whichever triangle
        // owns it. Adjacent spans meet exactly on shared edges.
        std::sort(face.begin(),face.end(),[&](int l,int r){return dest[l].y()<dest[r].y();});
        const auto top=dest[face[0]],mid=dest[face[1]],bottom=dest[face[2]];
        auto edge=[](QPointF p,QPointF q,double y){
            return p.x()+(y-p.y())*(q.x()-p.x())/(q.y()-p.y());
        };
        auto clip=[](double x,int limit){return int(std::ceil(std::clamp(x-.5,0.,double(limit))));};
        for (int y=clip(top.y(),size.height()),end=clip(bottom.y(),size.height());y<end;++y) {
            const double cy=y+.5;
            int x0=clip(edge(top,bottom,cy),size.width());
            int x1=clip(cy<mid.y()?edge(top,mid,cy):edge(mid,bottom,cy),size.width());
            if (x0>x1) std::swap(x0,x1);
            budget-=x1-x0;
            if (budget<0) return false;
            if (x0<x1 && !draw(y,x0,x1,s+dy*(cy-a.y())+dx*(x0+.5-a.x()),dx)) return false;
        }
    }
    return true;
}
}
