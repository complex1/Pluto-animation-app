#include "rig.h"
#include "composite.h"
#include <QSet>
#include <QPolygonF>
#include <cmath>

namespace cel {
int rigOwner(const Scene &scene,int row) {
    for (int i=row;i>=0;i=stackParent(scene.layers,i))
        if (scene.layers[i].skeleton) return i;
    return -1;
}

int rigFrame(const Scene &scene,int owner,int frame) {
    // A group skeleton runs on the clock of its contents.
    const int child=owner+1;
    return layerFrame(scene,child<scene.layers.size() && scene.layers[child].stack.depth>
        scene.layers[owner].stack.depth ? child : owner,frame);
}

bool validRigs(const Scene &scene) {
    for (int i=0;i<scene.layers.size();++i) {
        const auto &row=scene.layers[i];
        const auto &binding=row.binding;
        if (row.skeleton && (stackGuide(row) || !validSkeleton(*row.skeleton))) return false;
        if (row.mesh && (stackGuide(row) || row.stack.group || !validMesh(*row.mesh))) return false;
        if (binding==Binding{}) continue;
        const int owner=rigOwner(scene,i);
        if (stackGuide(row) || row.stack.group || binding.mode<BindMode::Auto || binding.mode>BindMode::Off ||
            owner<0 || binding.bones.size()>MaxBones) return false;
        QSet<int> used;
        for (int id : binding.bones) {
            if (used.contains(id) || boneIndex(*scene.layers[owner].skeleton,id)<0) return false;
            used.insert(id);
        }
    }
    return true;
}

static QImage layerTextureAt(const Document &doc,int row,int local,bool includeReferences,int playhead) {
    if (row<0 || row>=doc.layers.size() || local<0) return {};
    auto layer=doc.layers.at(row);
    if (layer.stack.group || stackGuide(layer)) return {};
    // An isolated source includes the drawing stack, glyphs, morph or nested
    // symbol. Compositing opacity, clipping and motion happen outside the mesh.
    // The isolated mesh texture has no camera. Sample animated drawing
    // children while their host transform and camera are still available.
    if (const auto *drawing=layer.at(local);drawing && needsArtworkSampling(drawing))
        layer.drawings={sampledDrawing(doc,*drawing,local,row,playhead)};
    layer.stack={};
    layer.binding={};
    layer.skeleton.reset();
    layer.mesh.reset();
    layer.effects.clear();
    layer.opacity=1;
    layer.visible=true;
    layer.parentId=0;
    layer.parentOffset.reset();
    layer.motion={};
    layer.referenceOnly=false;
    Document isolated;
    isolated.size=doc.size;
    isolated.frameRect=doc.frameRect;
    isolated.fps=doc.fps;
    isolated.length=doc.length;
    isolated.symbols=doc.symbols;
    isolated.layers.append(std::move(layer));
    return isolated.stageImage(local,includeReferences);
}

QImage layerTexture(const Document &doc,int row,int local,bool includeReferences) {
    return layerTextureAt(doc,row,local,includeReferences,local);
}

namespace {
QPointF bindCenter(const Layer &layer,QSize size,int frame) {
    if (layer.graphic()) return layer.graphicBounds(frame).center();
    if (layer.video) return QRectF(layer.video->offset,layer.video->size).center();
    if (layer.mesh) return QPolygonF(layer.mesh->vertices).boundingRect().center();
    if (const auto *drawing=layer.at(frame)) {
        QRect bounds;
        for (const auto &part : drawing->artwork)
            for (auto it=part.pixels.tiles.cbegin();it!=part.pixels.tiles.cend();++it)
                bounds |= part.pixels.tileRect(it.key());
        if (!bounds.isEmpty()) return QRectF(bounds).center();
    }
    return QRectF({},size).center();
}
struct Skin {
    const Skeleton &skeleton;
    const Pose &bones;
    const Binding &binding;
    QTransform relative, inverse;

    QTransform at(QPointF anchor) const {
        const auto m=skinTransform(skeleton,bones,relative.map(anchor),binding.bones);
        return relative*m*inverse;
    }
    void deform(VectorArt &art) const {
        for (auto &shape : art.shapes) {
            const auto original=shape.path;
            QTransform previous;
            for (int i=0;i<original.elementCount();++i) {
                const auto e=original.elementAt(i);
                auto m=previous;
                if (binding.mode==BindMode::Local) m=at(e);
                else if (e.isCurveTo()) m=previous;
                else if (e.type==QPainterPath::CurveToDataElement && original.elementAt(i-1).isCurveTo())
                    m=at(original.elementAt(i+1));
                else m=at(e);
                previous=m;
                const auto p=m.map(QPointF(e));
                shape.path.setElementPositionAt(i,p.x(),p.y());
            }
            if (shape.gradient) {
                auto &g=*shape.gradient;
                g.start=at(g.start).map(g.start);
                g.end=at(g.end).map(g.end);
            }
        }
    }
};
}

MeshPatch RigPass::apply(int index,Layer &layer,int local,QTransform &output,QSize size,bool includeReferences) {
    const int owner=rigOwner(doc,index);
    const auto &binding=layer.binding;
    std::optional<Skin> skin;
    if (owner>=0 && binding.mode!=BindMode::Off) {
        const auto &s=*doc.layers[owner].skeleton;
        const auto world=worldTransform(doc,doc.size,index,frame);
        const auto rig=worldTransform(doc,doc.size,owner,frame);
        if (!rig.isInvertible() || !world.isInvertible()) return {};
        const auto relative=index==owner ? QTransform{} : world*rig.inverted();
        auto it=poses.constFind(owner);
        if (it==poses.cend()) it=poses.insert(owner,solve(s,rigFrame(doc,owner,frame)));
        if (binding.mode==BindMode::Rigid || (!layer.vectorArt && !layer.mesh)) {
            const auto center=relative.map(bindCenter(layer,doc.size,local));
            output=relative*rigidTransform(s,*it,center,binding.bones)*relative.inverted()*output;
        } else {
            skin.emplace(Skin{s,*it,binding,relative,relative.inverted()});
        }
    }
    if (!layer.mesh) {
        if (skin && layer.vectorArt) skin->deform(*layer.vectorArt);
        return {};
    }
    const auto &mesh=*layer.mesh;
    auto points=meshPose(mesh,local);
    for (int i=0;i<points.size();++i) {
        // Weights follow the rest vertex, never the last frame or a vertex
        // already moved by the bone. Offset keys use that vertex's basis.
        const auto p=skin ? skin->at(mesh.vertices[i]).map(points.at(i)) : points.at(i);
        points[i]=output.map(p);
        if (!std::isfinite(points.at(i).x()) || !std::isfinite(points.at(i).y())) return {};
    }
    const auto area=QPolygonF(points).boundingRect().intersected(QRectF({},size)).toAlignedRect();
    if (area.isEmpty()) return {};
    for (auto &p : points) p-=area.topLeft();
    const auto source=layerTextureAt(doc,index,local,includeReferences,frame);
    if (source.isNull()) return {};
    return {area.topLeft(),warpMesh(source,mesh,points,area.size())};
}
}
