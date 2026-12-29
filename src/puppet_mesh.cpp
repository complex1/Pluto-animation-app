#include "puppet_mesh.h"
#include "canvas_limits.h"
#include <QPainter>
#include <QtMath>
#include <algorithm>
#include <cmath>
#include <functional>
#include <limits>
#include <queue>
#include <vector>

namespace cel {
namespace {
constexpr double vertexEpsilon=1.e-7;
double cross(QPointF a,QPointF b) {return a.x()*b.y()-a.y()*b.x();}
bool bounded(QPointF p) {
    return std::abs(p.x())<=HandleLimit && std::abs(p.y())<=HandleLimit;
}

// A conservative lattice cover. Accumulate alpha runs directly into a small
// difference grid. Even a 64 px expansion doesn't require a large dilated mask.
QVector<int> coverage(const QImage &pixels,int columns,int rows,int expansion,bool stagger) {
    const double dx=(pixels.width()+2.*expansion)/columns,dy=(pixels.height()+2.*expansion)/rows;
    const int stride=columns+1;
    QVector<int> cells((rows+1)*stride);
    // Allow half a pixel for bilinear sampling, plus the stagger on alternate rows.
    const double extra=stagger?.25:0.;
    const bool mask=pixels.format()==QImage::Format_Alpha8;
    for (int y=0;y<pixels.height();++y) {
        const auto *line=pixels.constScanLine(y);
        const auto *rgba=reinterpret_cast<const QRgb *>(line);
        const auto opaque=[&](int x){return mask ? line[x]!=0 : qAlpha(rgba[x])!=0;};
        const int top=std::max(0,int(std::floor((y-.5)/dy)))*stride;
        const int bottom=std::min(rows,int(std::ceil((y+1.5+2*expansion)/dy)))*stride;
        for (int x=0;x<pixels.width();) {
            while (x<pixels.width() && !opaque(x)) ++x;
            if (x==pixels.width()) break;
            const int start=x;
            while (x<pixels.width() && opaque(x)) ++x;
            const int l=std::max(0,int(std::floor((start-.5)/dx-extra)));
            const int r=std::min(columns,int(std::ceil((x+.5+2*expansion)/dx+extra)));
            ++cells[top+l];--cells[top+r];
            --cells[bottom+l];++cells[bottom+r];
        }
    }
    for (int y=0;y<rows;++y) {
        int sum=0;
        for (int x=0;x<columns;++x) {
            const int i=y*stride+x;
            sum+=cells[i];
            cells[i]=sum+(y ? cells[i-stride] : 0);
        }
    }

    // Flood only the exterior. A pin inside a closed ink outline should still
    // bind to the surrounding drawing.
    QVector<int> exterior;
    auto visit=[&](int i) {
        if (cells[i]==0) {cells[i]=-1;exterior.append(i);}
    };
    for (int x=0;x<columns;++x) {visit(x);visit((rows-1)*stride+x);}
    for (int y=0;y<rows;++y) {visit(y*stride);visit(y*stride+columns-1);}
    while (!exterior.isEmpty()) {
        const int i=exterior.takeLast(),x=i%stride;
        if (x>0) visit(i-1);
        if (x+1<columns) visit(i+1);
        if (i>=stride) visit(i-stride);
        if (i+stride<rows*stride) visit(i+stride);
    }
    return cells;
}

Mesh lattice(const QImage &pixels,QPoint origin,bool stagger,int density,int expansion) {
    const QPointF corner=QPointF(origin)-QPointF(expansion,expansion);
    const double width=pixels.width()+2.*expansion,height=pixels.height()+2.*expansion;
    const double step=std::max(width,height)/density;
    const int columns=int(std::ceil(width/step-1.e-9));
    const int rows=int(std::ceil(height/(stagger?step*std::sqrt(.75):step)-1.e-9));
    const int stride=columns+1;
    const auto cells=coverage(pixels,columns,rows,expansion,stagger);
    Mesh mesh;
    QVector<int> used(cells.size(),-1);
    auto vertex=[&](int x,int y) {
        auto &index=used[y*stride+x];
        if (index==-1) {
            index=int(mesh.vertices.size());
            const double shift=stagger && x && x<columns ? (y%2?.25:-.25) : 0.;
            mesh.vertices.append(corner+QPointF((x+shift)*width/columns,y*height/rows));
        }
        return index;
    };
    for (int y=0;y<rows;++y) for (int x=0;x<columns;++x) {
        if (cells[y*stride+x]<0) continue;
        const int a=vertex(x,y), b=vertex(x+1,y), c=vertex(x,y+1), d=vertex(x+1,y+1);
        // Staggered rows use the short diagonal. In rectangular mode alternate
        // the hidden diagonals to avoid an artificial direction of bending.
        if (stagger ? y%2==0 : (x+y)%2==0) {
            mesh.triangles.append({a,b,c});
            mesh.triangles.append({b,d,c});
        } else {
            mesh.triangles.append({a,b,d});
            mesh.triangles.append({a,d,c});
        }
    }
    return mesh;
}

// Insert the constraint at the exact subpixel location, including both faces
// when it lands on a shared edge. No pin snaps to a nearby lattice handle.
int insertAnchor(Mesh &mesh,QPointF point) {
    const auto &v=mesh.vertices;
    const int n=int(v.size());
    for (int i=0;i<n;++i) if ((v[i]-point).manhattanLength()<vertexEpsilon) return i;
    const int faces=int(mesh.triangles.size());
    for (int i=0;i<faces;++i) {
        const auto t=mesh.triangles.at(i);
        std::array<double,3> sides;
        for (int j=0;j<3;++j) sides[j]=cross(v[t[j]]-point,v[t[(j+1)%3]]-point);
        const auto side=std::min_element(sides.begin(),sides.end());
        if (*side < -1.e-7) continue;
        const int j=int(side-sides.begin());
        const int a=t[j],b=t[(j+1)%3],c=t[(j+2)%3];
        mesh.vertices.append(point);
        if (*side>1e-7) {
            mesh.triangles[i]={a,b,n};
            mesh.triangles.append({b,c,n});
            mesh.triangles.append({c,a,n});
        } else {
            mesh.triangles[i]={a,n,c};
            mesh.triangles.append({n,b,c});
            for (int k=0;k<faces;++k) {
                if (k==i) continue;
                const auto other=mesh.triangles.at(k);
                for (int l=0;l<3;++l) if (other[l]==b && other[(l+1)%3]==a) {
                    const int d=other[(l+2)%3];
                    mesh.triangles[k]={b,n,d};
                    mesh.triangles.append({n,a,d});
                    return n;
                }
            }
        }
        return n;
    }
    return -1;
}

struct Neighbor {int vertex;double length;};
using Graph=QVector<QVector<Neighbor>>;

Graph connectEdges(PuppetMesh &out,bool stagger) {
    const auto &v=out.mesh.vertices;
    Graph graph(v.size());
    QSet<int> seen;
    for (auto t:out.mesh.triangles) for (int k=0;k<3;++k) {
        const int a=t[k],b=t[(k+1)%3];
        const int key=std::min(a,b)*MaxMeshVertices+std::max(a,b);
        if (seen.contains(key)) continue;
        seen.insert(key);
        const auto delta=v[b]-v[a];
        const double length=std::hypot(delta.x(),delta.y());
        graph[a].append({b,length});
        graph[b].append({a,length});
        if (stagger || std::abs(delta.x())<1.e-7 || std::abs(delta.y())<1.e-7)
            out.edges.append({a,b});
    }
    return graph;
}

// Use shortest paths through the covered artwork rather than influencing a
// disconnected island or jumping across a gap between two limbs.
void cacheWeights(PuppetMesh &out,const Graph &graph) {
    const auto &v=out.mesh.vertices;
    out.weights.resize(v.size());
    for (auto &row:out.weights) row.resize(out.anchors.size());
    using Visit=std::pair<double,int>;
    for (int i=0;i<out.anchors.size();++i) {
        const int start=out.anchors.at(i);
        std::priority_queue<Visit,std::vector<Visit>,std::greater<Visit>> queue;
        QVector<double> distance(v.size(),std::numeric_limits<double>::infinity());
        distance[start]=0;
        queue.emplace(0.,start);
        while (!queue.empty()) {
            const auto [cost,k]=queue.top();queue.pop();
            if (cost>distance[k]) continue;
            // Discount the small detour imposed by the lattice's edge directions.
            const QPointF r=v[k]-v[start];
            const double d2=std::max(QPointF::dotProduct(r,r),.75*cost*cost);
            // The rotation fit also includes squared lever lengths. Fall off
            // faster so moving a wrist has little effect on the opposite arm.
            if (d2>0) out.weights[k][i]=1./(d2*d2);
            for (auto [neighbor,length]:graph[k]) if (cost+length<distance[neighbor]) {
                distance[neighbor]=cost+length;
                queue.emplace(distance[neighbor],neighbor);
            }
        }
    }
}

// Rigid moving least squares. The local best-fit rotation can bend an arm
// without shrinking the stroke width as a blend of translations would.
QPointF deform(QPointF vertex,const QVector<double> &weights,const QVector<PuppetPin> &pins) {
    double total=0.,angle=0.;
    int first=-1;
    bool translation=true;
    QPointF shift;
    QPointF from,to;
    for (int i=0;i<pins.size();++i) {
        const double w=weights[i];
        if (w==0) continue;
        const auto delta=pins[i].position-pins[i].rest;
        if (first<0) {first=i;shift=delta;}
        if (pins[i].angle!=0 || delta!=shift) translation=false;
        from+=pins[i].rest*w;
        to+=pins[i].position*w;
        angle+=pins[i].angle*w;
        total+=w;
    }
    if (translation) return vertex+shift;
    from/=total;to/=total;
    double dot=0.,turn=0.;
    for (int i=0;i<pins.size();++i) {
        const QPointF a=pins[i].rest-from,b=pins[i].position-to;
        dot+=weights[i]*QPointF::dotProduct(a,b);
        turn+=weights[i]*cross(a,b);
    }
    const double fit=std::hypot(dot,turn);
    const double rotation=qDegreesToRadians(angle/total);
    double c=fit<1.e-12 ? 1. : dot/fit;
    double s=fit<1.e-12 ? 0. : turn/fit;
    if (rotation!=0) {
        const double cosA=std::cos(rotation),sinA=std::sin(rotation);
        const double x=c*cosA-s*sinA;
        s=s*cosA+c*sinA;
        c=x;
    }
    const auto r=vertex-from;
    return to+QPointF(c*r.x()-s*r.y(),s*r.x()+c*r.y());
}
}

PuppetBasis puppetBasis(const PuppetMesh &previous,const QVector<PuppetPin> &pinsIncludingNew) {
    const auto &vertices=previous.mesh.vertices;
    if (previous.posed==vertices || pinsIncludingNew.size()!=previous.anchors.size()+1) return {};
    PuppetBasis result{previous.posed,pinsIncludingNew};
    // Inserting a pin only subdivides an existing triangle or shared edge.
    // Its newly appended vertex lies exactly on the old piecewise affine pose.
    const auto &added=pinsIncludingNew.back();
    for (auto v:vertices) if ((v-added.rest).manhattanLength()<vertexEpsilon) return result;
    result.posed.append(added.position);
    return result;
}

PuppetMesh solvePuppet(const QImage &pixels,QPoint origin,PuppetGrid grid,int density,
                       int expansion,const QVector<PuppetPin> &pins,const PuppetBasis &basis) {
    if (pixels.isNull() || pixels.width()>MaxCanvasDimension+2 || pixels.height()>MaxCanvasDimension+2 ||
        !bounded(origin) || density<4 || density>48 || expansion<0 || expansion>64 ||
        (grid!=PuppetGrid::Triangles && grid!=PuppetGrid::Rectangles) || pins.size()>MaxPuppetPins) return {};
    const auto input=pixels.format()==QImage::Format_Alpha8 || pixels.format()==QImage::Format_ARGB32_Premultiplied
        || pixels.format()==QImage::Format_ARGB32 ? pixels : pixels.convertToFormat(QImage::Format_Alpha8);
    if (input.isNull()) return {};
    const bool stagger=grid==PuppetGrid::Triangles;
    PuppetMesh out;
    out.mesh=lattice(input,origin,stagger,density,expansion);
    for (const auto &pin:pins) {
        if (!bounded(pin.rest)) return {};
        const int index=insertAnchor(out.mesh,pin.rest);
        if (index<0 || out.anchors.contains(index)) return {};
        out.anchors.append(index);
    }
    if (!validMesh(out.mesh)) return {};
    out.basis=basis;
    const auto graph=connectEdges(out,stagger);
    cacheWeights(out,graph);
    if (!posePuppet(out,pins)) return {};
    return out;
}

PuppetMesh solveAnimatedPuppet(const QImage &pixels,QPoint origin,PuppetGrid grid,int density,
                              int expansion,const QVector<PuppetPin> &pins) {
    auto mesh=solvePuppet(pixels,origin,grid,density,expansion,pins);
    if (!mesh.mesh.triangles.isEmpty() || pixels.isNull() || pins.isEmpty() ||
        pins.size()>MaxPuppetPins || expansion<0 || expansion>64) return mesh;

    // Rest artwork edits can erase an edge which supported a pin. Add a
    // one-pixel mark per pin to temporary coverage only. Never expand or
    // draw on the source cutout, which still samples its own origin.
    const QRect page(-1,-1,MaxCanvasDimension+2,MaxCanvasDimension+2);
    QRect bounds(origin,pixels.size());
    if (!page.contains(bounds)) return {};
    QVector<QPoint> marks;
    for (const auto &pin:pins) {
        if (!bounded(pin.rest)) return {};
        const QPoint mark(std::clamp(qFloor(pin.rest.x()),page.left(),page.right()),
                          std::clamp(qFloor(pin.rest.y()),page.top(),page.bottom()));
        bounds|=QRect(mark,QSize(1,1));
        marks.append(mark);
    }
    if (qint64(bounds.width())*bounds.height()>MaxCanvasPixels+4*(MaxCanvasDimension+1)) return {};
    QImage coverage(bounds.size(),QImage::Format_Alpha8);
    if (coverage.isNull()) return {};
    coverage.fill(0);
    QPainter(&coverage).drawImage(origin-bounds.topLeft(),pixels);
    for (const auto &pt:marks)
        coverage.scanLine(pt.y()-bounds.top())[pt.x()-bounds.left()]=255;
    return solvePuppet(coverage,bounds.topLeft(),grid,density,expansion,pins);
}

bool posePuppet(PuppetMesh &out,const QVector<PuppetPin> &pins) {
    const auto &v=out.mesh.vertices;
    if (v.isEmpty() || pins.size()!=out.anchors.size() || v.size()!=out.weights.size()) return false;
    const bool bound=!out.basis.pins.isEmpty() || !out.basis.posed.isEmpty();
    if (bound && (out.basis.posed.size()!=v.size() || out.basis.pins.size()!=pins.size())) return false;
    QVector<PuppetPin> controls=pins;
    bool moved=false;
    for (int i=0;i<pins.size();++i) {
        const int j=out.anchors.at(i);
        const auto &pin=pins[i];
        if (j<0 || j>=v.size() || !bounded(pin.position) || !bounded(pin.rest) ||
            (v[j]-pin.rest).manhattanLength()>=vertexEpsilon || !std::isfinite(pin.angle)) return false;
        if (pin.position!=pin.rest || pin.angle!=0.) moved=true;
        if (bound) {
            const auto &base=out.basis.pins.at(i);
            if (base.rest!=pin.rest || !bounded(base.position) || !std::isfinite(base.angle)) return false;
            controls[i].rest=base.position;
            controls[i].angle=std::remainder(pin.angle-base.angle,360.);
        }
    }
    if (!moved) {out.posed=v;return true;}
    // Work from the pose at insertion for the whole gesture, never from the
    // last preview. The texture coordinates in mesh.vertices remain unchanged.
    const auto &start=bound ? out.basis.posed : v;
    QVector<QPointF> next;
    next.reserve(v.size());
    for (int j=0;j<v.size();++j) {
        const auto &w=out.weights.at(j);
        if (w.size()!=pins.size()) return false;
        const auto p=deform(start[j],w,controls);
        if (!bounded(p)) return false;
        next.append(p);
    }
    for (int i=0;i<pins.size();++i) next[out.anchors.at(i)]=pins[i].position;
    out.posed=std::move(next);
    return true;
}

std::optional<QPointF> puppetRestAt(const PuppetMesh &out,QPointF point) {
    if (out.posed.size()!=out.mesh.vertices.size() || !bounded(point)) return {};
    // Later triangles cover earlier ones at a fold, matching raster order.
    for (auto it=out.mesh.triangles.crbegin();it!=out.mesh.triangles.crend();++it) {
        const auto [i,j,k]=*it;
        if (std::min({i,j,k})<0 || std::max({i,j,k})>=out.posed.size()) return {};
        const auto a=out.posed[i],u=out.posed[j]-a,v=out.posed[k]-a;
        const double area=cross(u,v);
        if (std::abs(area)<1.e-9) continue;
        const double s=cross(point-a,v)/area,t=cross(u,point-a)/area;
        if (s< -1.e-9 || t< -1.e-9 || s+t>1.+1.e-9) continue;
        const auto &rest=out.mesh.vertices;
        return rest[i]+s*(rest[j]-rest[i])+t*(rest[k]-rest[i]);
    }
    return {};
}
}
