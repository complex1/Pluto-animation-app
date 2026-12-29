#include "workspace_layout.h"
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSettings>
#include <algorithm>
#include <cmath>

namespace cel {

QStringList workspaceTools() {
    return {"Brush","Eraser","Smudge","Fill","Shapes","Select","Magic wand","Transform pixels…","Liquify…",
            "Color picker","Pan","Text","Paths","Mesh deformation…",
            "Ruler toolbar","Navigator","Fit canvas"};
}

namespace {
constexpr auto key="workspace/profiles";
constexpr int maxCustom=24;

// Ignore retired tools and repeated entries without disturbing the artist's ordering.
QStringList filtered(const QStringList &ids,bool appendMissing) {
    auto unused=workspaceTools();
    QStringList result;
    for (const auto &id:ids) if (unused.removeOne(id)) result.append(id);
    if (appendMissing) {
        // Keep older presets in sync with the new default position beside Fit.
        const auto fit=result.indexOf("Fit canvas");
        if (fit>=0 && unused.removeOne("Navigator")) result.insert(fit,"Navigator");
        const auto fill=result.indexOf("Fill");
        if (fill>=0 && unused.removeOne("Shapes")) result.insert(fill+1,"Shapes");
        // Anchor Smudge to Fill so Drawing keeps Color picker ahead of
        // both tools. Preserve any explicit position in newer layouts.
        if (fill>=0 && unused.removeOne("Smudge")) result.insert(fill,"Smudge");
        result.append(unused);
    }
    return result;
}

WorkspaceLayout normalize(WorkspaceLayout layout) {
    layout.inspectorWidth=std::clamp(layout.inspectorWidth,285,440);
    layout.timelineHeight=std::clamp(layout.timelineHeight,100,480);
    layout.contextOpacity=std::clamp(layout.contextOpacity,0,100);
    layout.cameraDarkness=std::clamp(layout.cameraDarkness,0,100);
    layout.navigatorWidth=std::clamp(layout.navigatorWidth,248,380);
    auto fraction=[](double value,double fallback) {
        return std::isfinite(value)?std::clamp(value,0.,1.):fallback;
    };
    layout.navigatorPosition={fraction(layout.navigatorPosition.x(),1),fraction(layout.navigatorPosition.y(),0)};
    layout.order=filtered(layout.order,true);
    layout.hidden=filtered(layout.hidden,false);
    return layout;
}

QJsonObject encode(const WorkspaceLayout &layout) {
    return {{"inspectorLeft",layout.inspectorLeft},{"toolsRight",layout.toolsRight},
            {"inspector",layout.inspector},{"tools",layout.tools},{"timeline",layout.timeline},
            {"header",layout.header},{"inspectorWidth",layout.inspectorWidth},
            {"timelineHeight",layout.timelineHeight},{"order",QJsonArray::fromStringList(layout.order)},
            {"hidden",QJsonArray::fromStringList(layout.hidden)},
            {"navigator",layout.navigator},{"navigatorFolded",layout.navigatorFolded},
            {"navigatorX",layout.navigatorPosition.x()},{"navigatorY",layout.navigatorPosition.y()},
            {"light",layout.light},{"alwaysShade",layout.alwaysShade},{"cameraDarkness",layout.cameraDarkness},
            {"contextOpacity",layout.contextOpacity},{"thumbnails",layout.thumbnails},
            {"wrapOnions",layout.wrapOnions},{"linkOnions",layout.linkOnions},
            {"autoKey",layout.autoKey},{"anchorFirst",layout.anchorFirst},{"manualFirst",layout.manualFirst},
            {"summaryAlways",layout.summaryAlways},{"keyedOnly",layout.keyedOnly},
            {"allKeyLayers",layout.allKeyLayers},{"selectedEffectOnly",layout.selectedEffectOnly},
            {"navigatorWidth",layout.navigatorWidth}};
}

WorkspaceLayout decode(const QJsonObject &data,WorkspaceLayout base={}) {
    base.inspectorLeft=data["inspectorLeft"].toBool(base.inspectorLeft);
    base.toolsRight=data["toolsRight"].toBool(base.toolsRight);
    base.inspector=data["inspector"].toBool(base.inspector);
    base.tools=data["tools"].toBool(base.tools);
    base.timeline=data["timeline"].toBool(base.timeline);
    base.header=data["header"].toBool(base.header);
    base.inspectorWidth=data["inspectorWidth"].toInt(base.inspectorWidth);
    base.timelineHeight=data["timelineHeight"].toInt(base.timelineHeight);
    base.navigator=data["navigator"].toBool(base.navigator);
    base.navigatorFolded=data["navigatorFolded"].toBool(base.navigatorFolded);
    base.navigatorPosition={data["navigatorX"].toDouble(base.navigatorPosition.x()),
                            data["navigatorY"].toDouble(base.navigatorPosition.y())};
    base.autoKey=data["autoKey"].toBool(base.autoKey);
    base.anchorFirst=data["anchorFirst"].toBool(base.anchorFirst);
    base.manualFirst=data["manualFirst"].toBool(base.manualFirst);
    base.summaryAlways=data["summaryAlways"].toBool(base.summaryAlways);
    base.keyedOnly=data["keyedOnly"].toBool(base.keyedOnly);
    base.allKeyLayers=data["allKeyLayers"].toBool(base.allKeyLayers);
    base.selectedEffectOnly=data["selectedEffectOnly"].toBool(base.selectedEffectOnly);
    base.light=data["light"].toBool(base.light);
    base.alwaysShade=data["alwaysShade"].toBool(base.alwaysShade);
    base.thumbnails=data["thumbnails"].toBool(base.thumbnails);
    base.wrapOnions=data["wrapOnions"].toBool(base.wrapOnions);
    base.linkOnions=data["linkOnions"].toBool(base.linkOnions);
    base.contextOpacity=data["contextOpacity"].toInt(base.contextOpacity);
    base.cameraDarkness=data["cameraDarkness"].toInt(base.cameraDarkness);
    base.navigatorWidth=data["navigatorWidth"].toInt(base.navigatorWidth);
    auto read=[](QJsonValue value,QStringList &ids) {
        if (!value.isArray()) return;
        ids.clear();
        for (const auto id:value.toArray()) if (id.isString()) ids.append(id.toString());
    };
    read(data["order"],base.order);
    read(data["hidden"],base.hidden);
    return normalize(base);
}
} // namespace

const QList<WorkspaceProfiles::Preset> &WorkspaceProfiles::defaults() {
    static const QList<Preset> layouts=[] {
        WorkspaceLayout drawing,animation,left;
        drawing.inspectorWidth=318;
        drawing.timeline=false;
        drawing.order.move(drawing.order.indexOf("Color picker"),2);
        drawing.hidden={"Mesh deformation…"};
        animation.inspectorWidth=306;
        animation.timelineHeight=278;
        left.toolsRight=left.inspectorLeft=true;
        return QList<Preset>{{"Standard",{}},{"Drawing",drawing},{"Animation",animation},{"Left-handed",left}};
    }();
    return layouts;
}

int WorkspaceProfiles::indexOf(const QString &name) const {
    for (int i=0;i<presets.size();++i) if (presets.at(i).name==name) return i;
    return -1;
}

QStringList WorkspaceProfiles::names() const {
    QStringList names;
    for (const auto &p:presets) names.append(p.name);
    return names;
}

bool WorkspaceProfiles::custom(const QString &name) const {
    return indexOf(name)>=defaults().size();
}

bool WorkspaceProfiles::modified() const {
    const int i=indexOf(active);
    return i<0 || current!=presets.at(i).layout;
}

bool WorkspaceProfiles::select(const QString &name) {
    const int i=indexOf(name);
    if (i<0) return false;
    current=presets.at(i).layout;
    active=presets.at(i).name;
    return true;
}

bool WorkspaceProfiles::store(const QString &name) {
    const auto label=name.trimmed();
    if (label.isEmpty() || label.size()>40 || !label.isValidUtf16() ||
        std::any_of(label.begin(),label.end(),[](QChar c){return c.category()==QChar::Other_Control;})) return false;
    const int i=indexOf(label);
    if (i<0) {
        if (presets.size()-defaults().size()>=maxCustom || names().contains(label,Qt::CaseInsensitive)) return false;
        presets.append({label,normalize(current)});
    } else {
        if (i<defaults().size()) return false;
        presets[i].layout=normalize(current);
    }
    return select(label);
}

bool WorkspaceProfiles::remove(const QString &name) {
    const int i=indexOf(name);
    if (i<defaults().size()) return false;
    presets.removeAt(i);
    if (active==name) select("Standard");
    return true;
}

void WorkspaceProfiles::load(QSettings &settings) {
    *this=WorkspaceProfiles{};
    const auto bytes=settings.value(key).toByteArray();
    if (bytes.isEmpty() || bytes.size()>128*1024) return;
    const auto root=QJsonDocument::fromJson(bytes).object();
    if (root["version"].toInt()!=1) return;
    for (const auto item:root["custom"].toArray()) {
        if (presets.size()-defaults().size()>=maxCustom) break;
        const auto entry=item.toObject();
        const auto label=entry["name"].toString().trimmed();
        if (!entry["layout"].isObject() || custom(label)) continue;
        current=decode(entry["layout"].toObject());
        store(label);
    }
    if (!select(root["active"].toString())) select("Standard");
    current=decode(root["current"].toObject(),current);
}

void WorkspaceProfiles::save(QSettings &settings) const {
    QJsonArray custom;
    for (int i=defaults().size();i<presets.size();++i) {
        const auto &preset=presets.at(i);
        custom.append(QJsonObject{{"name",preset.name},{"layout",encode(preset.layout)}});
    }
    const QJsonObject root{{"version",1},{"active",active},{"current",encode(normalize(current))},{"custom",custom}};
    settings.setValue(key,QJsonDocument(root).toJson(QJsonDocument::Compact));
}
} // namespace cel
