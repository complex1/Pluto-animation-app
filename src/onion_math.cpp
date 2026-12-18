#include "onion_math.h"
#include "spacing_math.h"
#include <QtMath>
#include <cmath>

namespace cel {
namespace {
bool finite(QPointF p) {
    return std::isfinite(p.x()) && std::isfinite(p.y());
}

bool usable(const OnionPose &pose) {
    if (!finite(pose.shift) || !(pose.scale>0) || !std::isfinite(pose.scale)) return false;
    const auto m=pose.matrix();
    return std::isfinite(m.determinant()) && m.isInvertible() && finite(m.map(QPointF{}));
}
}

QTransform OnionPose::matrix() const {
    QTransform result;
    result.translate(pivot.x()+shift.x(),pivot.y()+shift.y());
    result.rotate(angle);
    result.scale(scale,scale);
    result.translate(-pivot.x(),-pivot.y());
    return result;
}

std::optional<OnionAlignment> alignOnions(OnionPins before,OnionPins after,bool two,
    double fraction,QPointF bend,std::optional<QPointF> target) {
    if (!(fraction>=0 && fraction<=1) || !finite(before.a) || !finite(after.a)) return {};
    if (!target) {
        const QPointF anchor(std::lerp(before.a.x(),after.a.x(),fraction),
                             std::lerp(before.a.y(),after.a.y(),fraction));
        target=anchor+bend;
    }
    if (!finite(*target)) return {};
    OnionAlignment result{{before.a,*target-before.a},{after.a,*target-after.a},*target};
    if (two) {
        const auto u=before.b-before.a,v=after.b-after.a;
        const double first=std::hypot(u.x(),u.y()),last=std::hypot(v.x(),v.y());
        if (!std::isfinite(first) || !std::isfinite(last) || first<1.e-6 || last<1.e-6) return {};

        // Interpolate the two pin spans in polar form. This keeps opposing
        // pin directions from collapsing the drawing at the halfway pose.
        const double degrees=qRadiansToDegrees(std::atan2(v.y(),v.x())-std::atan2(u.y(),u.x()));
        const double turn=std::remainder(degrees,360.);
        const double span=std::lerp(first,last,fraction);
        result.before.angle=turn*fraction;
        result.after.angle=turn*(fraction-1.);
        result.before.scale=span/first;
        result.after.scale=span/last;
    }
    if (!usable(result.before) || !usable(result.after)) return {};
    return result;
}

std::optional<QPointF> onionPathPosition(const SpacingPath &path,int frame) {
    const int index=spacingIndexAt(path,frame);
    if (index<0) return {};
    const auto &point=path.points.at(index);
    if (!(point.distance>=0 && point.distance<=1)) return {};
    const SpacingCurve curve(path.line);
    if (curve.length()<=.0001) return {};
    const auto position=curve.position(point);
    if (!finite(position)) return {};
    return position;
}

} // namespace cel
