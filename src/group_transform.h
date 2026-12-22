#pragma once
#include "transform.h"

namespace cel {
// Timeline groups own a transform. Artwork groups only have pixels in the
// current drawing, so all descendants must be writable before lifting them.
inline bool canTransformGroup(const Session &s,bool artwork,int index) {
    const auto &rows=s.project.doc.layers;
    const int row=artwork ? s.target.row : index;
    if (row<0 || row>=rows.size() || stackLocked(rows,row) || !stackVisible(rows,row) ||
        layerFrame(s.project.doc,row,s.target.frame)!=s.target.frame) return false;
    if (!artwork)
        return rows[row].stack.group && stackEnd(rows,row)>row+1 &&
               worldTransform(s.project.doc,s.project.doc.size,row,s.target.frame).isInvertible();
    if (!s.drawing()) return false;
    const auto &items=s.drawing()->artwork;
    if (index<0 || index>=items.size() || !items[index].stack.group ||
        stackLocked(items,index) || !stackVisible(items,index)) return false;
    bool ink=false;
    for (int i=index+1,end=stackEnd(items,index);i<end;++i) {
        if (items[i].locked) return false;
        ink|=!items[i].pixels.tiles.isEmpty();
    }
    return ink;
}

struct GroupTransform {
    QRectF bounds;
    bool timeline=false;
    QVector<QPair<int,PixelLift>> children;
    static std::optional<GroupTransform> from(const Session &);
    std::optional<Document> preview(const Session &,const PixelPose &,bool bilinear,bool bypassEffects) const;
};
}
