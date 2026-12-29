#pragma once

#include <QPointF>
#include <QStringList>

class QSettings;

namespace cel {

QStringList workspaceTools();

struct WorkspaceLayout {
    bool inspectorLeft=false,toolsRight=false,inspector=true,tools=true,timeline=true,header=true;
    int inspectorWidth=285,timelineHeight=174;
    QStringList order=workspaceTools(),hidden={};
    bool navigator=false,navigatorFolded=false;
    QPointF navigatorPosition{1,0}; // Fraction of available travel on each axis.
    int navigatorWidth=274;
    int contextOpacity=34,cameraDarkness=32;
    bool light=false,alwaysShade=true,thumbnails=true,wrapOnions=false,linkOnions=false;
    bool autoKey=true,anchorFirst=true,manualFirst=false;
    bool summaryAlways=true,keyedOnly=false,allKeyLayers=false,selectedEffectOnly=false;
    bool operator==(const WorkspaceLayout &) const=default;
};

// Current includes unsaved tweaks. Switching back to the same name restores
// its saved layout, while restarting the application preserves the tweaks.
class WorkspaceProfiles {
public:
    WorkspaceLayout current{};
    QString active="Standard";
    QStringList names() const;
    bool custom(const QString &name) const;
    bool select(const QString &name);
    bool store(const QString &name);
    bool remove(const QString &name);
    bool modified() const;
    void load(QSettings &);
    void save(QSettings &) const;

private:
    struct Preset {QString name; WorkspaceLayout layout;};
    static const QList<Preset> &defaults();
    QList<Preset> presets=defaults();
    int indexOf(const QString &name) const;
};

} // namespace cel
