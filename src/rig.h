#pragma once
#include "model.h"
namespace cel {
int rigOwner(const Scene &,int row);
int rigFrame(const Scene &,int owner,int frame);
bool validRigs(const Scene &);
QImage layerTexture(const Document &,int row,int localFrame,bool includeReferences=false);
struct MeshPatch {
    QPoint origin;
    QImage image;
};
// Per-render pose cache. Transform the bind positions in rig space first,
// then apply the layer hierarchy and camera exactly once.
class RigPass {
    const Document &doc;
    int frame;
    QMap<int,Pose> poses;
public:
    RigPass(const Document &doc,int frame) : doc(doc),frame(frame) {}
    MeshPatch apply(int index,Layer &row,int local,QTransform &output,QSize size,bool includeReferences);
};
}
