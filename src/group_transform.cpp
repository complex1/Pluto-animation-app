#include "artwork_space.h"
#include "group_transform.h"
#include "composite.h"
#include "effect_preview.h"
#include "motion_handles.h"
#include "sampling.h"
#include <cmath>
#include <numbers>

namespace cel {
std::optional<GroupTransform> GroupTransform::from(const Session &s,bool bypassEffects) {
    GroupTransform result;
    result.timeline=s.row().stack.group;
    const auto at=s.target;
    if (!canTransformGroup(s,!result.timeline,result.timeline ? at.row : at.art)) return {};
    MotionHandles measure;
    if (!result.timeline) {
        const auto &items=s.drawing()->artwork;
        for (int i=at.art,end=stackEnd(items,at.art);i<end;++i) {
            const auto &part=items.at(i);
            result.editable|=part.animated() || part.special() || part.puppet.has_value();
        }
    }
    if (result.usesEffects()) {
        const auto doc=bypassEffects ? withoutEffects(s.project.doc) : s.project.doc;
        auto world=worldTransform(doc,doc.size,at.row,at.frame);
        if (result.editable)
            world=artworkSpace(doc,at.row,*doc.layers.at(at.row).at(at.frame),at.art,at.frame,at.frame)*world;
        if (!world.isInvertible()) return {};
        const auto ink=renderedLayerBounds(doc,at.row,at.frame,result.timeline ? -1 : at.art);
        result.bounds=ink.isEmpty() ? measure.bounds(doc,at.row,at.frame) :
            world.inverted().mapRect(QRectF(ink));
        return result;
    }
    const auto &items=s.drawing()->artwork;
    qint64 allocated=0;
    for (int i=at.art+1,end=stackEnd(items,at.art);i<end;++i) {
        const auto &pixels=items[i].pixels;
        const auto ink=measure.ink(pixels);
        if (ink.isEmpty()) continue;
        allocated+=qint64(ink.width()+2)*(ink.height()+2);
        if (allocated>2*MaxCanvasPixels) return {};
        auto lift=PixelLift::fromSurface(pixels,{});
        if (!lift) return {};
        result.children.append({i,std::move(*lift)});
        result.bounds|=QRectF(ink);
    }
    if (result.bounds.isEmpty()) return {};
    return result;
}

namespace {
// Keep ordinary edits visible as position/scale/rotation in Motion. An
// animated or sheared group instead needs one constant change of parent
// space so its existing animation, easing, loops and rig are left intact.
bool setStaticPose(Layer &row,QSize size,const PixelPose &pose) {
    auto m=row.motion;
    if (m.keyed() || !row.effects.isEmpty() || !pose.warp.isIdentity()) return false;
    auto transform=pose.matrix()*m.matrix(size,0);
    const double sx=std::copysign(std::hypot(transform.m11(),transform.m12()),
                                  pose.scaleX*m.value(ScaleX,0));
    if (std::abs(sx)<1.e-8) return false;
    auto delta=transform.map(m.pivot(size,0))-m.pivot(size,0);
    m.tracks[PositionX].base=delta.x();
    m.tracks[PositionY].base=delta.y();
    m.tracks[ScaleX].base=100*sx;
    m.tracks[ScaleY].base=100*transform.determinant()/sx;
    m.tracks[Rotation].base=std::atan2(transform.m12()/sx,transform.m11()/sx)*180/std::numbers::pi;
    // Nonuniform scaling followed by rotation may also require shear.
    if (!m.valid() || !qFuzzyCompare(m.matrix(size,0),transform)) return false;
    row.motion=m;
    return true;
}

// Projective mappings cannot be represented by the affine motion channels.
// Use Pluto's editable four-corner effect, in stage space, for this case.
bool perspective(Effects &effects,QSize size,const QTransform &map) {
    const QRectF page({},size);
    if (effects.size()>=MaxEffects || !mapsRegion(map,page)) return false;
    auto fx=makeEffect(Fx::Perspective);
    fx.stageSpace=true;
    const QPointF corners[]={page.topLeft(),page.topRight(),page.bottomLeft(),page.bottomRight()};
    for (int i=0;i<4;++i) {
        const QPointF delta=map.map(corners[i])-corners[i];
        fx.params[i*2].base=100*delta.x()/size.width();
        fx.params[i*2+1].base=100*delta.y()/size.height();
    }
    effects.append(fx);
    return validEffects(effects);
}
}

std::optional<Document> GroupTransform::preview(const Session &s,const PixelPose &pose,bool bilinear,
                                                bool bypassEffects) const {
    auto doc=s.project.doc;
    const auto at=s.target;
    auto &row=doc.layers[at.row];
    auto matrix=pose.matrix();
    if (editable) {
        auto &drawing=row.drawings[row.indexAt(at.frame)];
        auto &part=drawing.artwork[at.art];
        auto proxy=artworkLayer(part);
        if (matrix.isAffine() && setStaticPose(proxy,doc.size,pose)) part.motion=proxy.motion;
        else {
            // A single four-corner adjustment preserves every motion key,
            // live child, source pixel, Puppet pin and clipping relationship.
            if (bypassEffects) return {};
            const auto space=artworkSpace(doc,at.row,drawing,at.art,at.frame,at.frame);
            if (!space.isInvertible() || !perspective(part.effects,doc.size,space.inverted()*matrix*space)) return {};
        }
    } else if (!timeline) {
        auto &items=row.drawings[row.indexAt(at.frame)].artwork;
        for (const auto &[index,lift]:children)
            if (!lift.placeInto(items[index].pixels,matrix,bilinear)) return {};
    } else if (!matrix.isAffine()) {
        if (bypassEffects) return {};
        auto world=worldTransform(doc,doc.size,at.row,at.frame);
        if (!world.isInvertible() || !perspective(row.effects,doc.size,world.inverted()*matrix*world)) return {};
    } else if (!setStaticPose(row,doc.size,pose)) {
        const auto local=(bypassEffects ? row.motion :
            modifiedMotion(row.motion,row.effects,at.frame,doc.fps)).matrix(doc.size,at.frame);
        if (!local.isInvertible()) return {};
        row.parentOffset=local.inverted()*matrix*local*row.parentOffset;
        if (!validHierarchy(doc)) return {};
    }
    return doc;
}
}
