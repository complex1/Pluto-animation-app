#pragma once
#include <QImage>
#include <QString>

namespace cel {
// The first four indices are part of the original project format.
enum class Blend {
    Normal, Multiply, Screen, PassThrough,
    Darken, ColorBurn, LinearBurn, DarkerColor, Lighten, ColorDodge, Add, LighterColor,
    Overlay, SoftLight, HardLight, VividLight, LinearLight, PinLight, HardMix,
    Difference, Exclusion, Subtract, Divide, Hue, Saturation, Color, Luminosity, Count
};
QString blendName(Blend);
QRgb brushBlendColor(QRgb premultiplied,QRgb source,Blend mode,bool alphaLocked);
void blendImage(QImage &dest,const QImage &source,double opacity,Blend);
} // namespace cel
