#include "artwork_space.h"
#include "vector_fill.h"
#include "path_erase.h"
#include <QPainterPathStroker>
#include <algorithm>
#include <cmath>

namespace cel {
namespace {
constexpr int MaxLines=12000;
constexpr double MaxOpening=64.;
bool visibleInk(const std::optional<Gradient> &gradient,QColor color) {
    if (!gradient) return color.alpha()>0;
    for (const auto &stop:gradient->colors()) if (stop.second.alpha()) return true;
    return false;
}
template<class Items> bool visible(const Items &items,int index,int frame,int fps) {
    for (int i=index;i>=0;i=stackParent(items,i)) {
        const auto &item=items.at(i);
        if (!item.visible || item.opacity<=0 || item.stack.mask!=Mask::Show) return false;
        if (modifiedMotion(item.motion,item.effects,frame,fps).value(Opacity,frame)<=0) return false;
    }
    return true;
}

// Work in stage space. This makes gap limits independent of canvas zoom
// and accounts for different transforms on the reference and paint layers.
bool collect(QPainterPath &walls,const Session &s,bool all) {
    const auto &doc=s.project.doc;
    const int playhead=s.target.frame;
    auto add=[&](const auto &row,const QTransform &world,int frame) {
        const double progress=row.reveal.at(frame);
        if (!row.vectorArt || progress<=0 || !world.isInvertible()) return true;
        const auto art=morphArt(*row.vectorArt,row.morph,frame);
        for (const auto &shape:art.shapes) {
            QPainterPath path;
            if (shape.width>0 && visibleInk(shape.strokeGradient,shape.stroke))
                path=visibleStroke(shape,frame,progress);
            else if (visibleInk(shape.gradient,shape.fill))
                path=roundedPath(shape.path,shape.corners.value(frame));
            if (walls.elementCount()+path.elementCount()>MaxLines) return false;
            walls.addPath(world.map(path));
        }
        return true;
    };
    if (!all) return add(s.graphicRow(),s.graphicSpace(),playhead);
    for (int i=0;i<doc.layers.size();++i) {
        const auto &row=doc.layers.at(i);
        const int frame=layerFrame(doc,i,playhead);
        if (frame<0 || !visible(doc.layers,i,frame,doc.fps)) continue;
        const auto matrix=worldTransform(doc,doc.size,i,playhead);
        if (!add(row,matrix,frame)) return false;
        const auto *drawing=row.at(frame);
        if (!drawing) continue;
        for (int j=0;j<drawing->artwork.size();++j) {
            const auto &art=drawing->artwork.at(j);
            if (!art.vectorArt || !visible(drawing->artwork,j,frame,doc.fps)) continue;
            const auto child=artworkSpace(doc,i,*drawing,j,frame,playhead);
            if (!add(art,child*matrix,frame)) return false;
        }
    }
    return true;
}

struct Edge {QPointF a,b; int path; double from,to;};
struct End {QPointF point; int path; double offset;};

// A gap may terminate in the middle of another stroke. Project each
// dangling endpoint onto nearby edges. Reject already joined endpoints
// and short chords along the same Bézier curve.
QVector<QLineF> connections(const QPainterPath &walls) {
    QVector<Edge> edges;
    QVector<End> ends;
    int path=0;
    for (const auto &poly:walls.toSubpathPolygons(QTransform::fromScale(2,2))) {
        if (poly.size()<2) continue;
        double length=0;
        for (int j=1;j<poly.size();++j) {
            const QPointF a=poly.at(j-1)*.5,b=poly.at(j)*.5;
            const auto n=QLineF(a,b).length();
            if (n<1.e-7) continue;
            edges.append({a,b,path,length,length+n});
            length+=n;
        }
        if (length && poly.first()!=poly.last()) {
            ends.append({poly.first()*.5,path,0});
            ends.append({poly.last()*.5,path,length});
        }
        ++path;
    }
    QVector<QLineF> result;
    // The face itself uses the original paths. Bound the optional search
    // for openings independently on complex imported drawings.
    if (qint64(edges.size())*ends.size()>8000000) return {};
    for (const auto &end:ends) {
        QLineF best;
        double limit=MaxOpening+.00001;
        for (const auto &edge:edges) {
            if (edge.path==end.path && (edge.from==end.offset || edge.to==end.offset)) continue;
            const QPointF v=edge.b-edge.a;
            const double t=std::clamp(QPointF::dotProduct(end.point-edge.a,v)/QPointF::dotProduct(v,v),0.,1.);
            const QLineF candidate(end.point,edge.a+t*v);
            const double length=candidate.length();
            if (length>=limit) continue;
            if (edge.path==end.path && std::abs(std::lerp(edge.from,edge.to,t)-end.offset)<1.6*length) continue;
            limit=length;
            best=candidate;
            if (length<.125) break;
        }
        if (best.isNull() || limit<.125) continue;
        if (std::none_of(result.cbegin(),result.cend(),[&](QLineF l){
                return QLineF(l.p1(),best.p2()).length()<.125 && QLineF(l.p2(),best.p1()).length()<.125;
            })) result.append(best);
        if (result.size()>256) return {};
    }
    std::sort(result.begin(),result.end(),[](QLineF a,QLineF b){return a.length()<b.length();});
    return result;
}
}

bool fillVectorNetwork(const Session &s,VectorArt &target,QPointF seed,QColor color,
                       bool merge,bool allVisible,int closeGap,QVector<QLineF> &openings) {
    openings.clear();
    const auto world=s.graphicSpace();
    if (!world.isInvertible()) return false;
    const auto local=world.inverted();
    const auto point=world.map(seed);
    // Generated faces sit below the original outline. Recolor the face
    // without filling the entire outline or stacking a duplicate on it.
    for (int i=target.shapes.size()-1;i>=0;--i) {
        const auto &shape=target.shapes.at(i);
        if ((!shape.fill.alpha() && !shape.gradient) || !shape.path.contains(seed)) continue;
        if (!allVisible || (!shape.gradient && shape.fill==color)) return false;
        target.shapes[i].fill=color;
        target.shapes[i].gradient.reset();
        return true;
    }
    QPainterPath walls;
    if (!collect(walls,s,allVisible) || walls.isEmpty()) return false;
    auto face=vectorFace(walls,point);
    if (!face.isEmpty() && closeGap==0) return insertVectorFace(target,local.map(face),color,merge);
    const auto gaps=connections(walls);
    auto bridge=[&](QLineF gap) {walls.moveTo(gap.p1());walls.lineTo(gap.p2());};
    int used=0;
    for (const auto &gap:gaps) {
        if (gap.length()>closeGap+1.e-6) break;
        bridge(gap);++used;
    }
    if (used) face=vectorFace(walls,point);
    if (!face.isEmpty()) return insertVectorFace(target,local.map(face),color,merge);
    // A proposed bridge is only a hint when it actually bounds the tapped
    // face. Keep unrelated open ends and gaps elsewhere off the overlay.
    if (used==gaps.size()) return false;
    for (int i=used;i<gaps.size();++i) bridge(gaps.at(i));
    face=vectorFace(walls,point);
    if (face.isEmpty()) return false;
    QPainterPathStroker outline;
    outline.setWidth(.75);
    const auto rim=outline.createStroke(face);
    for (int i=used;i<gaps.size();++i)
        if (rim.contains(gaps.at(i).center())) openings.append(local.map(gaps.at(i)));
    return false;
}
}
