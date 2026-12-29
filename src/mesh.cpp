#include "mesh.h"
#include "mesh_raster.h"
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

namespace {
std::array<double,3> barycentric(const Mesh &m,Triangle t,QPointF p) {
    const auto a=m.vertices[t[0]],b=m.vertices[t[1]],c=m.vertices[t[2]];
    const auto d=cross(b-a,c-a);
    return {cross(b-p,c-p)/d,cross(c-p,a-p)/d,cross(a-p,b-p)/d};
}
bool inside(const std::array<double,3> &w) {
    return std::min({w[0],w[1],w[2]})>=-1.e-10;
}

// Insert every keyed rest point into the new triangulation. Split both
// triangles along a shared edge so coarsening cannot leave a T junction.
int keepAnchor(Mesh &m,QPointF p) {
    for (int i=0;i<m.vertices.size();++i)
        if (m.vertices.at(i)==p) return i;
    if (m.vertices.size()>=MaxMeshVertices) return -1;
    const int id=m.vertices.size();
    bool inserted=false;
    QVector<Triangle> faces;
    faces.reserve(m.triangles.size()+2);
    for (const auto &t:std::as_const(m.triangles)) {
        const auto w=barycentric(m,t,p);
        if (!inside(w)) {faces.append(t);continue;}
        inserted=true;
        for (int k=0;k<3;++k)
            if (w[k]>1.e-10) faces.append({t[(k+1)%3],t[(k+2)%3],id});
    }
    if (!inserted || faces.size()>MaxMeshTriangles) return -1;
    m.vertices.append(p);
    m.triangles=std::move(faces);
    return id;
}
}

std::optional<Mesh> regenerateMesh(const Mesh &old,QRectF bounds,int columns,int rows) {
    if (!validMesh(old) || !bounds.isValid()) return {};
    for (auto it=old.offsets.cbegin();it!=old.offsets.cend();++it) {
        const auto p=old.vertices.at(it.key());
        bounds.setLeft(std::min(bounds.left(),p.x()));
        bounds.setTop(std::min(bounds.top(),p.y()));
        bounds.setRight(std::max(bounds.right(),p.x()));
        bounds.setBottom(std::max(bounds.bottom(),p.y()));
    }
    Mesh mesh=gridMesh(bounds,columns,rows);
    if (mesh.vertices.isEmpty()) return {};
    if (old.offsets.isEmpty()) return mesh;
    int budget=MaxPointKeys;
    const int gridPoints=mesh.vertices.size();
    for (auto it=old.offsets.cbegin();it!=old.offsets.cend();++it) {
        const auto i=keepAnchor(mesh,old.vertices.at(it.key()));
        if (i<0 || mesh.offsets.contains(i)) return {};
        mesh.offsets.insert(i,*it);
        budget-=it->size();
    }
    // Match the prior displacement at each neighboring key. A single
    // influencing track also retains its full easing between keys.
    for (int i=0;i<gridPoints;++i) {
        if (mesh.offsets.contains(i)) continue;
        for (const auto &t:old.triangles) {
            const auto w=barycentric(old,t,mesh.vertices.at(i));
            if (!inside(w)) continue;
            QSet<int> frames;
            std::array<const PointTrack *,3> tracks{};
            for (int k=0;k<3;++k) {
                auto it=old.offsets.constFind(t[k]);
                if (w[k]<=1.e-10 || it==old.offsets.cend()) continue;
                tracks[k]=&*it;
                for (auto key=it->cbegin();key!=it->cend();++key) frames.insert(key.key());
            }
            if (frames.size()>budget) return {};
            budget-=frames.size();
            for (int frame:std::as_const(frames)) {
                PointKey sample;
                double best=0;
                for (int k=0;k<3;++k) if (tracks[k]) {
                    sample.value+=pointAt(*tracks[k],frame)*w[k];
                    auto key=tracks[k]->constFind(frame);
                    if (key!=tracks[k]->cend() && w[k]>best) {
                        sample.ease=key->ease;
                        sample.curve=key->curve;
                        best=w[k];
                    }
                }
                mesh.offsets[i].insert(frame,sample);
            }
            break;
        }
    }
    if (!validMesh(mesh)) return {};
    return mesh;
}

bool validMesh(const Mesh &mesh) {
    if (!topology(mesh)) return false;
    qsizetype count=0;
    for (auto it=mesh.offsets.cbegin();it!=mesh.offsets.cend();++it) {
        count+=it->size();
        if (it.key()<0 || it.key()>=mesh.vertices.size() || count>MaxPointKeys ||
            it->isEmpty() || it->firstKey()<0 || it->lastKey()>=MaxFrames) return false;
        for (const auto &k : *it)
            if (!bounded(k.value) || k.ease<Ease::Linear || k.ease>=Ease::Count || !k.curve.valid()) return false;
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
            keys.append(pointTuple(k.key(),*k));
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
            const auto sample=readPointTuple(key);
            if (!sample) return {};
            const int f=key[0].toInt(-1);
            if (!track.isEmpty() && f<=track.lastKey()) return {};
            track.insert(f,*sample);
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
    const mesh_raster::Texture<QRgb> sample(texture);
    const auto draw=[&](int y,int x0,int x1,QPointF uv,QPointF dx) {
        auto *line=reinterpret_cast<QRgb *>(image.scanLine(y));
        if (rest) {
            const auto *in=reinterpret_cast<const QRgb *>(texture.constScanLine(y));
            std::copy(in+x0,in+x1,line+x0);
        } else {
            for (int x=x0;x<x1;++x,uv+=dx) {
                auto color=sample(uv);
                if (color) line[x]=color;
            }
        }
        return true;
    };
    if (!mesh_raster::spans(mesh.triangles,mesh.vertices,dest,size,draw)) return {};
    return image;
}
} // namespace cel
