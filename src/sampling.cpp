#include "sampling.h"
#include <QtMath>
#include <cmath>

namespace cel {
namespace {
struct TranslationSpan {
    int begin=0,end=0,source=0,weight=0;
};

// A fractional pan samples the same two columns with the same horizontal
// weight on every scanline. Find the interior span once so the inner loop
// can blend contiguous pixels without four bounds checks per sample.
TranslationSpan translationSpan(const QImage &image,QPoint origin,const QRect &target,
                                const QTransform &inverse) {
    if (inverse.type()>QTransform::TxTranslate || inverse.m11()!=1. || inverse.m12()!=0. ||
        inverse.m21()!=0. || inverse.m22()!=1. || target.height()<4) return {};
    const auto left=inverse.map(QPointF(target.x()+.5,target.y()+.5)).x()-origin.x();
    TranslationSpan span;
    for (int x=0;x<target.width();++x) {
        const auto u=left+x;
        if (!(u>=.5 && u<image.width()-.5)) continue;
        const int i=qFloor(u-.5),weight=qRound((u-.5-i)*256);
        if (span.end==0) span={x,x+1,i,weight};
        // If floating-point rounding crosses a weight threshold, keep the
        // general sampler's exact per-pixel result.
        else if (weight!=span.weight || i!=span.source+x-span.begin) return {};
        else span.end=x+1;
    }
    return span;
}

// DrawImage can round fractional translations to physical pixels. Sample the
// original at destination pixel centers so the selection and ink stay aligned
// for both nearest and bilinear interpolation, even for a half-pixel nudge.
template<typename T>
void resample(const QImage &image, QPoint origin, const QRect &target, const QTransform &inverse,
              bool bilinear, QImage &result) {
    const auto stride = image.bytesPerLine() / int(sizeof(T));
    const auto *source = reinterpret_cast<const T *>(image.constBits());
    auto pixel = [&](int x, int y) -> T {
        if (x < 0 || y < 0 || x >= image.width() || y >= image.height()) return 0;
        return source[y * stride + x];
    };
    auto blend = [](T a, T b, int weight) -> T {
        if constexpr (sizeof(T) == 1) return (a * (256 - weight) + b * weight + 128) >> 8;
        // Each pair has 8 guard bits between components. Interpolate directly
        // in premultiplied color to avoid fringes against transparent pixels.
        constexpr unsigned mask = 0x00ff00ff;
        auto pair = [&](unsigned u, unsigned v) {
            return ((((u & mask) * (256 - weight) + (v & mask) * weight) + 0x00800080) >> 8) & mask;
        };
        return pair(a, b) | (pair(a >> 8, b >> 8) << 8);
    };
    const bool projective = !inverse.isAffine();
    const auto span=bilinear && !projective ? translationSpan(image,origin,target,inverse) : TranslationSpan{};
    for (int y = 0; y < target.height(); ++y) {
        auto *out = reinterpret_cast<T *>(result.scanLine(y));
        auto sampleAt=[&](int x, double u, double v) {
            if (!(u >= -.5 && u < image.width() + .5 && v >= -.5 && v < image.height() + .5)) return;
            if (!bilinear) {
                out[x] = pixel(qFloor(u), qFloor(v));
                return;
            }
            const int i = qFloor(u - .5), j = qFloor(v - .5);
            const int dx = qRound((u - .5 - i) * 256), dy = qRound((v - .5 - j) * 256);
            out[x] = blend(blend(pixel(i,j), pixel(i+1,j), dx), blend(pixel(i,j+1), pixel(i+1,j+1), dx), dy);
        };
        if (projective) {
            // A projective row has a varying denominator. Use absolute
            // pixel centers so cropped ink and full-page masks agree.
            // The inverse horizon can cross empty parts of the target.
            const auto py = target.y() + y + .5;
            for (int x = 0; x < target.width(); ++x) {
                const auto px = target.x() + x + .5;
                const auto w = px * inverse.m13() + py * inverse.m23() + inverse.m33();
                if (!(w > 0) || !std::isfinite(w)) continue;
                const auto invW = 1. / w;
                sampleAt(x, (px * inverse.m11() + py * inverse.m21() + inverse.dx()) * invW - origin.x(),
                            (px * inverse.m12() + py * inverse.m22() + inverse.dy()) * invW - origin.y());
            }
            continue;
        }
        const auto first = inverse.map(QPointF(target.x() + .5, target.y() + y + .5)) - origin;
        auto sample=[&](int x) {
            sampleAt(x, first.x() + x * inverse.m11(), first.y() + x * inverse.m12());
        };
        const auto v=first.y();
        if (span.end && v>=.5 && v<image.height()-.5) {
            const int j=qFloor(v-.5),dy=qRound((v-.5-j)*256);
            const auto *a=source+j*stride+span.source;
            const auto *b=a+stride;
            for (int x=0;x<span.end-span.begin;++x)
                out[span.begin+x]=blend(blend(a[x],a[x+1],span.weight),blend(b[x],b[x+1],span.weight),dy);
            // At most one more column at each edge has partial coverage.
            if (span.begin) sample(span.begin-1);
            if (span.end<target.width()) sample(span.end);
        } else {
            for (int x=0;x<target.width();++x) sample(x);
        }
    }
}

} // namespace
bool mapsRegion(const QTransform &matrix, const QRectF &source) {
    if (source.isEmpty() || !std::isfinite(matrix.determinant()) || !matrix.isInvertible()) return false;
    if (matrix.isAffine()) return true;
    // w is linear, so its minimum on a rectangle is at a corner. Qt
    // clips projective paths at its near plane, before w reaches zero.
    for (const auto &p : {source.topLeft(), source.topRight(), source.bottomRight(), source.bottomLeft()}) {
        const auto w = p.x() * matrix.m13() + p.y() * matrix.m23() + matrix.m33();
        if (!std::isfinite(w) || w < 1e-6) return false;
    }
    return true;
}

QImage mappedImage(const QImage &image, QPoint origin, const QRect &target,
                   const QTransform &matrix, bool bilinear) {
    if (matrix.type() <= QTransform::TxTranslate && matrix.dx() == std::round(matrix.dx()) &&
        matrix.dy() == std::round(matrix.dy())) {
        return image.copy(target.translated(-matrix.map(origin)));
    }
    QImage result(target.size(), image.format());
    result.fill(0);
    if (!matrix.isInvertible() || result.isNull()) return result;
    if (image.format() == QImage::Format_Alpha8)
        resample<uchar>(image, origin, target, matrix.inverted(), bilinear, result);
    else resample<QRgb>(image, origin, target, matrix.inverted(), bilinear, result);
    return result;
}
} // namespace cel
