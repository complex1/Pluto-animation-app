#include "brush_pack.h"
#include <QJsonArray>
#include <QJsonDocument>

namespace cel {
namespace {
bool validControls(const Brush &brush,double width,double strength) {
    return brush.allowsSize(width) && strength>=1 && strength<=100;
}
QString packError(const QString &name,qsizetype count) {
    if (name.size()>80 || name.trimmed().isEmpty() || !name.isValidUtf16() || name.contains(QChar::Null))
        return "Choose a brush pack name of 1 to 80 characters.";
    if (count<1 || count>MaxPackPresets)
        return QString("A brush pack must contain 1 to %1 presets.").arg(MaxPackPresets);
    return {};
}
constexpr auto tooLarge="Choose a brush pack of 64 MiB or less.";
}

QJsonObject encodePreset(const Preset &p) {
    if (!validControls(p.brush,p.width,p.strength)) return {};
    const auto brush=encodeBrush(p.brush);
    if (brush.isEmpty()) return {};
    return {{"format","celstudio-brush"},{"version",1},{"width",p.width},
            {"strength",p.strength},{"brush",brush}};
}

std::optional<Preset> decodePreset(const QJsonObject &o) {
    if (o.value("format")!="celstudio-brush" || o.value("version").toInt()!=1) return {};
    const auto width=o.value("width").toDouble(),strength=o.value("strength").toDouble();
    const auto brush=decodeBrush(o.value("brush").toObject());
    if (!brush || !validControls(*brush,width,strength)) return {};
    return Preset{*brush,width,strength};
}

QByteArray encodePack(const BrushPack &pack,QString &error) {
    error=packError(pack.name,pack.presets.size());
    if (!error.isEmpty()) return {};
    // Reject packs whose raw texture rows alone exceed the budget before
    // allocating a JSON tree for both stamps of every preset.
    qint64 textureBytes=0;
    for (const auto &p:pack.presets) {
        const auto &b=p.brush;
        for (const auto *image : {&b.tip,&b.grain,&b.dual.secondary.tip,&b.dual.secondary.grain}) {
            textureBytes+=(qint64(image->width())*image->height()+2)/3*4; // Base64
            if (textureBytes>MaxPackBytes) {error=tooLarge;return {};}
        }
    }
    QJsonArray presets;
    for (const auto &p:pack.presets) {
        const auto item=encodePreset(p);
        if (item.isEmpty()) {
            error=QString("Check the settings and textures of brush %1.").arg(presets.size()+1);
            return {};
        }
        presets.append(item);
    }
    const QJsonObject root{{"format","celstudio-brush-pack"},{"version",1},
                           {"name",pack.name},{"presets",presets}};
    const auto data=QJsonDocument(root).toJson(QJsonDocument::Compact);
    if (data.size()>MaxPackBytes) {error=tooLarge;return {};}
    return data;
}

std::optional<BrushPack> decodePack(const QByteArray &data,QString &error) {
    if (data.size()>MaxPackBytes) {error=tooLarge;return {};}
    const auto root=QJsonDocument::fromJson(data).object();
    if (root.value("format")!="celstudio-brush-pack" || root.value("version").toInt()!=1) {
        error="This file does not contain a supported Pluto brush pack.";
        return {};
    }
    const auto presets=root.value("presets").toArray();
    BrushPack pack{root.value("name").toString(),{}};
    error=packError(pack.name,presets.size());
    if (!error.isEmpty()) return {};
    pack.presets.reserve(presets.size());
    for (const auto &item:presets) {
        const auto preset=decodePreset(item.toObject());
        if (!preset) {
            error=QString("Brush %1 is damaged or unsupported. No brushes were imported.").arg(pack.presets.size()+1);
            return {};
        }
        pack.presets.append(*preset);
    }
    return pack;
}
}
