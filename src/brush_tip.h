#pragma once
#include "brush.h"
#include <algorithm>

namespace cel {
// The existing texture format carries a flat tip without a new brush version.
inline const QImage &rectangleTip() {
    static const QImage tip=[] {
        QImage mask(2,1,QImage::Format_Grayscale8);
        mask.fill(255);
        return mask;
    }();
    return tip;
}

// Keep the on-canvas outline and the stamp sampler in the same tip space.
inline QSizeF tipExtent(double diameter,double aspect,const StampDynamics &d) {
    const double spread=1.+.005*d.bleed;
    return {std::max(1.,diameter*std::min(1.,aspect)*(1+d.stretch*.01)*spread),
            std::max(1.,diameter*std::min(1.,1./aspect)*(1-d.compression*.01)*spread)};
}
}
