#pragma once
#include "mesh.h"
#include "transform.h"

namespace cel {
struct PuppetResult {
    Surface pixels;
    PixelSelection selection;
    bool clipped=false;
};

// Both sets of mesh vertices use artwork coordinates. Previews may skip
// transforming the selection mask. Apply always requests it. Animated
// in-betweens can move completely off the page without losing the source.
std::optional<PuppetResult> renderPuppet(const PixelLift &lift,const Mesh &mesh,
                                        const QVector<QPointF> &posed,bool mapSelection,
                                        bool playback=false);

// Sample a persistent warp on its drawing's local clock. Leaves the source
// surface and tracks intact, even for poses entirely outside the page.
Surface puppetPixels(const Artwork &,int frame);
}
