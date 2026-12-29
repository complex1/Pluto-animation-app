#pragma once
#include <QColorSpace>
#include <QColorTransform>

namespace cel {
enum class PaintMode { Front, Behind, Erase, Automatic };
// Source-atop preserves even fractional destination alpha. Erase deliberately
// ignores transparency lock while still honoring the selection.
inline QRgb blended(QRgb dest, QRgb color, int alpha, PaintMode mode, bool locked, bool linear) {
    const int a = qAlpha(dest);
    if (mode == PaintMode::Erase) {
        const int keep = 255 - alpha;
        return qRgba((qRed(dest) * keep + 127) / 255, (qGreen(dest) * keep + 127) / 255,
                     (qBlue(dest) * keep + 127) / 255, (a * keep + 127) / 255);
    }
    if (mode == PaintMode::Behind && locked) return dest;
    const int front = alpha * (locked ? a : mode == PaintMode::Behind ? 255 - a : 255);
    if (!front) return dest;
    const int back = a * (mode == PaintMode::Behind ? 255 : 255 - alpha);
    const int total = front + back;
    const int resultAlpha = (total + 127) / 255;
    if (!back) return qPremultiply(qRgba(qRed(color), qGreen(color), qBlue(color), resultAlpha));
    dest = qUnpremultiply(dest);
    if (linear) {
        static const auto decode = QColorSpace(QColorSpace::SRgb).transformationToColorSpace(QColorSpace::SRgbLinear);
        static const auto encode = QColorSpace(QColorSpace::SRgbLinear).transformationToColorSpace(QColorSpace::SRgb);
        const auto src = decode.map(QRgba64::fromArgb32(color));
        const auto dst = decode.map(QRgba64::fromArgb32(dest));
        auto mix = [&](quint32 f, quint32 b) { return (f * front + b * back + total / 2) / total; };
        const auto result = QRgba64::fromRgba64(mix(src.red(), dst.red()), mix(src.green(), dst.green()),
                                                mix(src.blue(), dst.blue()), resultAlpha * 257);
        return qPremultiply(encode.map(result).toArgb32());
    }
    auto mix = [&](int f, int b) { return (f * front + b * back + total / 2) / total; };
    return qPremultiply(qRgba(mix(qRed(color), qRed(dest)), mix(qGreen(color), qGreen(dest)),
                              mix(qBlue(color), qBlue(dest)), resultAlpha));
}

}
