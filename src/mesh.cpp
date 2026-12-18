#include "mesh.h"
#include "model.h"
#include <QColorSpace>
#include <algorithm>
#include <cmath>

namespace cel {
namespace {
bool bounded(QPointF p) {
    return std::abs(p.x())<=HandleLimit && std::abs(p.y())<=HandleLimit;
}
double cross(QPointF a,QPointF b) {return a.x()*b.y()-a.y()*b.x();}

bool topology(const Mesh &mesh) {
    const auto n=mesh.vertices.size();
    if (n<3 || n>MaxMeshVertices || mesh.triangles.isEmpty() ||
        mesh.triangles.size()>MaxMeshTriangles) return false;
    for (const auto v : mesh.vertices) if (!bounded(v)) return false;
    QSet<quint64> seen;
    for (auto triangle : mesh.triangles) {
        std::sort(triangle.begin(),triangle.end());
        const auto [a,b,c]=triangle;
        if (a<0 || c>=n) return false;
        const auto id=(quint64(a)<<32)|(quint64(b)<<16)|quint64(c);
        if (seen.contains(id)) return false;
        seen.insert(id);
        const auto u=mesh.vertices.at(b)-mesh.vertices.at(a),v=mesh.vertices.at(c)-mesh.vertices.at(a);
        if (std::abs(cross(u,v))<1.e-7) return false;
    }
    return true;
}

// All four components, including coverage, are interpolated in premultiplied space.
QRgb mix(QRgb a,QRgb b,unsigned t) {
    constexpr unsigned lanes=0x00ff00ffu;
    auto pair=[t](unsigned a,unsigned b) {
        return (((a&lanes)*(256-t)+(b&lanes)*t+0x00800080u)>>8)&lanes;
    };
    return pair(a,b)|(pair(a>>8,b>>8)<<8);
}
QRgb sample(const QImage &image,QPointF p) {
    if (p.x()<0 || p.x()>image.width() || p.y()<0 || p.y()>image.height()) return 0;
    const double x=std::max(0.,p.x()-.5),y=std::max(0.,p.y()-.5);
    const int left=int(x),top=int(y),right=std::min(left+1,image.width()-1);
    const auto *a=reinterpret_cast<const QRgb *>(image.constScanLine(top));
    const auto *b=reinterpret_cast<const QRgb *>(image.constScanLine(std::min(top+1,image.height()-1)));
    const auto u=qRound((x-left)*256),v=qRound((y-top)*256);
    return mix(mix(a[left],a[right],u),mix(b[left],b[right],u),v);
}
}

Mesh gridMesh(QRectF bounds,int columns,int rows) {
    if (!bounds.isValid() || !bounded(bounds.topLeft()) || !bounded(bounds.bottomRight()) ||
        columns<1 || rows<1 || columns>=MaxMeshVertices || rows>=MaxMeshVertices ||
        (columns+1)*(rows+1)>MaxMeshVertices) return {};
    Mesh mesh;
    const int stride=columns+1;
    for (int y=0;y<=rows;++y) for (int x=0;x<=columns;++x) {
        mesh.vertices.append({bounds.x()+x*bounds.width()/columns,bounds.y()+y*bounds.height()/rows});
        if (x==columns || y==rows) continue;
        const int i=stride*y+x;
        // Alternate diagonals so that bends have no preferred direction.
        if ((x+y)%2==0) {
            mesh.triangles.append({i,i+1,i+1+stride});
            mesh.triangles.append({i,i+1+stride,i+stride});
        } else {
            mesh.triangles.append({i,i+1,i+stride});
            mesh.triangles.append({i+1,i+1+stride,i+stride});
        }
    }
    return topology(mesh) ? mesh : Mesh{};
}

bool validMesh(const Mesh &mesh) {
    if (!topology(mesh)) return false;
    qsizetype count=0;
    for (auto it=mesh.offsets.cbegin();it!=mesh.offsets.cend();++it) {
        count+=it->size();
        if (it.key()<0 || it.key()>=mesh.vertices.size() || count>MaxPointKeys ||
            it->isEmpty() || it->firstKey()<0 || it->lastKey()>=MaxFrames) return false;
        for (const auto &k : *it)
            if (!bounded(k.value) || k.ease<Ease::Linear || k.ease>=Ease::Custom) return false;
    }
    return true;
}

QVector<QPointF> meshPose(const Mesh &mesh,int frame) {
    auto posed=mesh.vertices;
    for (auto it=mesh.offsets.cbegin();it!=mesh.offsets.cend();++it)
        if (it.key()>=0 && it.key()<posed.size()) posed[it.key()]+=pointAt(*it,frame);
    return posed;
}
QVector<int> meshFrames(const Mesh &mesh) {
    QSet<int> frames;
    for (const auto &track : mesh.offsets)
        for (auto it=track.cbegin();it!=track.cend();++it) frames.insert(it.key());
    auto sorted=frames.values();
    std::sort(sorted.begin(),sorted.end());
    return sorted;
}

QJsonObject encodeMesh(const Mesh &mesh) {
    QJsonArray vertices,triangles,offsets;
    for (auto v : mesh.vertices) vertices.append(QJsonArray{v.x(),v.y()});
    for (auto t : mesh.triangles) triangles.append(QJsonArray{t[0],t[1],t[2]});
    for (auto it=mesh.offsets.cbegin();it!=mesh.offsets.cend();++it) {
        QJsonArray keys;
        for (auto k=it->cbegin();k!=it->cend();++k)
            keys.append(QJsonArray{k.key(),k->value.x(),k->value.y(),int(k->ease)});
        offsets.append(QJsonArray{it.key(),keys});
    }
    return {{"vertices",vertices},{"triangles",triangles},{"offsets",offsets}};
}

std::optional<Mesh> decodeMesh(const QJsonObject &object) {
    const auto v=object["vertices"].toArray(),t=object["triangles"].toArray(),o=object["offsets"].toArray();
    if (v.size()<3 || v.size()>MaxMeshVertices || t.isEmpty() || t.size()>MaxMeshTriangles ||
        !object["offsets"].isArray() || o.size()>v.size()) return {};
    Mesh mesh;
    for (auto entry : v) {
        const auto p=entry.toArray();
        if (p.size()!=2 || !p[0].isDouble() || !p[1].isDouble()) return {};
        mesh.vertices.append({p[0].toDouble(),p[1].toDouble()});
    }
    for (auto entry : t) {
        const auto tri=entry.toArray();
        if (tri.size()!=3) return {};
        mesh.triangles.append({tri[0].toInt(-1),tri[1].toInt(-1),tri[2].toInt(-1)});
    }
    qsizetype count=0;
    for (auto entry : o) {
        const auto pair=entry.toArray();
        if (pair.size()!=2) return {};
        const int index=pair[0].toInt(-1);
        const auto keys=pair[1].toArray();
        count+=keys.size();
        if (index<0 || index>=v.size() || mesh.offsets.contains(index) ||
            count>MaxPointKeys || keys.isEmpty()) return {};
        auto &track=mesh.offsets[index];
        for (auto item : keys) {
            const auto key=item.toArray();
            if (key.size()!=4 || !key[1].isDouble() || !key[2].isDouble()) return {};
            const int f=key[0].toInt(-1);
            if (!track.isEmpty() && f<=track.lastKey()) return {};
            track.insert(f,{{key[1].toDouble(),key[2].toDouble()},Ease(key[3].toInt(-1))});
        }
    }
    if (!validMesh(mesh)) return {};
    return mesh;
}

QImage warpMesh(const QImage &source,const Mesh &mesh,const QVector<QPointF> &dest,QSize size) {
    if (source.isNull() || !Document::supportsCanvas(size) ||
        dest.size()!=mesh.vertices.size() || !topology(mesh)) return {};
    for (const auto p : dest)
        if (!(std::abs(p.x())<1.e9 && std::abs(p.y())<1.e9)) return {};
    const auto texture=source.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    QImage image(size,QImage::Format_ARGB32_Premultiplied);
    if (texture.isNull() || image.isNull()) return {};
    image.setColorSpace(source.colorSpace());
    image.fill(Qt::transparent);
    const bool rest=dest==mesh.vertices && texture.size()==size;
    // Bound work under pathological fold-over while allowing several complete
    // overlapping surfaces. In ordinary use only the covered pixels are visited.
    qint64 budget=8LL*size.width()*size.height()+1048576;
    for (auto face : mesh.triangles) {
        const auto [i,j,k]=face;
        const auto a=dest[i],u=dest[j]-a,v=dest[k]-a;
        const auto area=cross(u,v);
        if (std::abs(area)<1.e-9) continue;
        const auto s=mesh.vertices[i],du=mesh.vertices[j]-s,dv=mesh.vertices[k]-s;
        const auto dx=(du*v.y()-dv*u.y())/area,dy=(dv*u.x()-du*v.x())/area;
        // Evaluate each edge from its lower Y coordinate, whichever triangle
        // owns it. Half-open pixel-center spans meet exactly on shared edges.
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
            if (budget<0) return {};
            auto *line=reinterpret_cast<QRgb *>(image.scanLine(y));
            if (rest) {
                const auto *in=reinterpret_cast<const QRgb *>(texture.constScanLine(y));
                std::copy(in+x0,in+x1,line+x0);
                continue;
            }
            auto uv=s+dy*(cy-a.y())+dx*(x0+.5-a.x());
            for (int x=x0;x<x1;++x,uv+=dx) {
                auto color=sample(texture,uv);
                if (color) line[x]=color;
            }
        }
    }
    return image;
}
} // namespace cel
