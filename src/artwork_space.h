#pragma once
#include "model.h"

namespace cel {
// Camera displacement uses the scene clock. The effect itself can be
// animated on the local clock of a repeated exposure.
inline QPointF cameraParallax(const Scene &scene,const Effects &effects,int local,int frame) {
    QPointF offset;
    for (const auto &fx:effects) if (fx.enabled && fx.type==Fx::Parallax) {
        const int camera=scene.cameraRow();
        if (camera<0) break;
        const auto &m=scene.layers.at(camera).motion;
        const int origin=int(fx.value(1,local))-1;
        offset+=QPointF(m.value(PositionX,frame)-m.value(PositionX,origin),
                        m.value(PositionY,frame)-m.value(PositionY,origin))*fx.value(0,local)/100.;
    }
    return offset;
}

// A camera shift is expressed in stage pixels, even inside a rotated,
// scaled or mirrored drawing group. Bring it into the parent coordinate
// system of the affected artwork before projecting the drawing.
inline QTransform localCameraShift(QPointF offset,const QTransform &parent) {
    if (offset.isNull()) return {};
    bool ok=false;
    const auto inverse=parent.inverted(&ok);
    if (!ok) return {};
    if (parent.isAffine()) {
        const QPointF local=inverse.map(offset)-inverse.map(QPointF{});
        return QTransform::fromTranslate(local.x(),local.y());
    }
    return parent*QTransform::fromTranslate(offset.x(),offset.y())*inverse;
}

inline QTransform artworkSpace(const Document &doc,int row,const Drawing &drawing,int index,
                               int local,int frame,bool includeSelf=true) {
    auto space=artworkSpace(drawing,index,doc.size,local,doc.fps,includeSelf);
    const auto &items=drawing.artwork;
    if (index<0 || index>=items.size()) return space;
    QPointF offset;
    for (int i=includeSelf?index:stackParent(items,index);i>=0;i=stackParent(items,i))
        offset+=cameraParallax(doc,items.at(i).effects,local,frame);
    if (!offset.isNull()) space*=localCameraShift(offset,worldTransform(doc,doc.size,row,frame));
    return space;
}
}
