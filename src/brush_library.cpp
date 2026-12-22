#include "brush_library.h"
#include <QJsonArray>
#include <QJsonDocument>
#include <QSettings>
#include <QSet>
#include <algorithm>

namespace cel {
namespace {
constexpr auto key="library/v4";
constexpr int MaxLibraryBytes=96*1024*1024;
QString truncateName(QString name,int limit=80) {
    name=name.trimmed().left(limit);
    if (!name.isEmpty() && name.back().isHighSurrogate()) name.chop(1);
    return name.trimmed();
}
bool validFolder(const QString &s) {
    return !s.isEmpty() && s.size()<=80 && s==s.trimmed() && s.isValidUtf16() && !s.contains(QChar::Null);
}
QString available(QString name,const auto &taken) {
    name=truncateName(name);
    if (!taken(name)) return name;
    const auto stem=truncateName(name,74);
    for (int n=2;;++n) {
        const auto candidate=stem+" "+QString::number(n);
        if (!taken(candidate)) return candidate;
    }
}
}
BrushLibrary BrushLibrary::defaults() {
    static constexpr int sizes[]={16,44,54,48,60,26,10,58,72,56,46,48,46,82};
    BrushLibrary result;
    for (int i=0;i<brushNames().size();++i)
        result.entries.append({{defaultBrush(i),i<int(std::size(sizes)) ? double(sizes[i]) : 32.,100},true,{}});
    return result;
}
int BrushLibrary::customCount() const {
    return std::count_if(entries.begin(),entries.end(),[](const auto &item){return !item.builtIn;});
}
void BrushLibrary::used(int index) {
    if (index<0 || index>=entries.size()) return;
    const int previous=entries.at(index).recent;
    if (previous==1) return;
    for (auto &e:entries) {
        if (e.recent && (!previous || e.recent<previous))
            e.recent=e.recent>=MaxRecent ? 0 : e.recent+1;
    }
    entries[index].recent=1;
}
QString BrushLibrary::uniqueName(QString name,int skip) const {
    if (name.trimmed().isEmpty()) name="My brush";
    return available(name,[&](const QString &s){
        for (int i=0;i<entries.size();++i)
            if (i!=skip && !entries.at(i).preset.brush.name.compare(s,Qt::CaseInsensitive)) return true;
        return false;
    });
}
QString BrushLibrary::uniqueFolder(QString name) const {
    if (name.trimmed().isEmpty()) name="Imported brushes";
    return available(name,[&](const QString &s){return folders.contains(s,Qt::CaseInsensitive);});
}
bool BrushLibrary::renameFolder(QString oldName,QString newName) {
    const int i=folders.indexOf(oldName);
    if (i<0) return false;
    if (newName.isEmpty()) folders.removeAt(i);
    else {
        if (!validFolder(newName) || (newName.compare(oldName,Qt::CaseInsensitive) &&
            folders.contains(newName,Qt::CaseInsensitive))) return false;
        folders[i]=newName;
    }
    for (auto &entry:entries) if (entry.folder==oldName) entry.folder=newName;
    return true;
}
int BrushLibrary::appendPack(const BrushPack &pack,QString &error) {
    error.clear();
    const int room=MaxLibraryBrushes-customCount();
    if (room<=0) error="Remove a custom brush to make room for this pack.";
    else if (folders.size()>=MaxFolders) error="Remove an empty folder before importing another pack.";
    else if (pack.presets.isEmpty() || pack.presets.size()>room)
        error=QString("Choose between 1 and %1 brushes to import.").arg(room);
    else if (!validFolder(pack.name.trimmed())) error="Choose a valid folder name.";
    for (const auto &p:pack.presets)
        if (!validBrush(p.brush) || !p.brush.allowsSize(p.width) || !(p.strength>=1 && p.strength<=100))
            error="The pack contains an invalid brush.";
    if (!error.isEmpty()) return -1;
    const auto folder=uniqueFolder(pack.name);
    folders.append(folder);
    const int first=entries.size();
    for (auto preset:pack.presets) {
        preset.brush.name=uniqueName(preset.brush.name);
        preset.draft=false;
        entries.append({preset,false,folder});
    }
    return first;
}

std::optional<BrushLibrary> loadBrushLibrary() {
    QSettings prefs(QSettings::IniFormat,QSettings::UserScope,"Cel Studio","brushes");
    auto stock=BrushLibrary::defaults();
    const auto source=prefs.contains(key) ? QString(key) : prefs.contains("library/v3") ?
        QStringLiteral("library/v3") : prefs.contains("library/v2") ?
        QStringLiteral("library/v2") : QStringLiteral("library/v1");
    const auto bytes=prefs.value(source).toByteArray();
    if (prefs.status()!=QSettings::NoError || bytes.size()>MaxLibraryBytes) return {};
    if (source!=key && bytes.isEmpty() && !prefs.contains(source)) return stock;
    const auto doc=QJsonDocument::fromJson(bytes);
    if (source!=key) {
        if (!doc.isArray() || doc.array().size()>32) return {};
        for (const auto &item:doc.array()) {
            const auto preset=decodePreset(item.toObject());
            if (!preset) return {};
            stock.entries.append({*preset,false,{}});
        }
        return stock;
    }
    const auto root=doc.object();
    if (root["version"].toInt()!=4 || !root["folders"].isArray() || !root["entries"].isArray()) return {};
    BrushLibrary result;
    const auto folders=root["folders"].toArray(),items=root["entries"].toArray();
    if (folders.size()>MaxFolders || items.size()>stock.entries.size()+MaxLibraryBrushes || items.isEmpty()) return {};
    for (const auto &value:folders) {
        const auto name=value.toString();
        if (!validFolder(name) || result.folders.contains(name,Qt::CaseInsensitive)) return {};
        result.folders.append(name);
    }
    QSet<int> ranks;
    for (const auto &value:items) {
        const auto item=value.toObject();
        LibraryEntry entry;
        if (item.contains("builtin")) {
            const auto name=item["builtin"].toString();
            auto it=std::find_if(stock.entries.begin(),stock.entries.end(),
                [&](const LibraryEntry &e){return e.preset.brush.name==name;});
            if (it==stock.entries.end() || item.contains("preset")) return {};
            entry=*it;
            stock.entries.erase(it);
        } else {
            const auto preset=decodePreset(item["preset"].toObject());
            if (!preset) return {};
            entry.preset=*preset;
        }
        if (!item["folder"].isString() || !item["favorite"].isBool()) return {};
        entry.folder=item["folder"].toString();
        entry.favorite=item["favorite"].toBool();
        entry.recent=item["recent"].toInt(-1);
        if ((!entry.folder.isEmpty() && !result.folders.contains(entry.folder)) ||
            entry.recent<0 || entry.recent>MaxRecent || ranks.contains(entry.recent)) return {};
        if (entry.recent) ranks.insert(entry.recent);
        result.entries.append(entry);
    }
    if (result.customCount()>MaxLibraryBrushes) return {};
    result.entries+=stock.entries; // Include any newly shipped presets.
    return result;
}
bool saveBrushLibrary(const BrushLibrary &library,QString &error) {
    error.clear();
    if (library.customCount()>MaxLibraryBrushes || library.folders.size()>MaxFolders) {
        error="The brush library is full.";
        return false;
    }
    QSet<QString> labels;
    for (const auto &folder:library.folders) {
        if (!validFolder(folder) || labels.contains(folder.toCaseFolded())) {
            error="Check the brush folder names.";
            return false;
        }
        labels.insert(folder.toCaseFolded());
    }
    auto builtIns=brushNames();
    QSet<int> ranks;
    QJsonArray items;
    for (const auto &e:library.entries) {
        if ((!e.folder.isEmpty() && !library.folders.contains(e.folder)) ||
            e.recent<0 || e.recent>MaxRecent || ranks.contains(e.recent) ||
            (e.builtIn && !builtIns.removeOne(e.preset.brush.name))) {
            error="Check the brush library entries.";
            return false;
        }
        if (e.recent) ranks.insert(e.recent);
        QJsonObject item{{"folder",e.folder},{"favorite",e.favorite},{"recent",e.recent}};
        if (e.builtIn) item["builtin"]=e.preset.brush.name;
        else {
            const auto preset=encodePreset(e.preset);
            if (preset.isEmpty()) {error="Check the settings of "+e.preset.brush.name+".";return false;}
            item["preset"]=preset;
        }
        items.append(item);
    }
    if (!builtIns.isEmpty()) {error="Missing built-in brushes.";return false;}
    const QJsonObject json{{"version",4},{"folders",QJsonArray::fromStringList(library.folders)},{"entries",items}};
    const auto bytes=QJsonDocument(json).toJson(QJsonDocument::Compact);
    if (bytes.size()>MaxLibraryBytes) {
        error="The library exceeds 96 MiB. Export and remove some textured brushes first.";
        return false;
    }
    QSettings prefs(QSettings::IniFormat,QSettings::UserScope,"Cel Studio","brushes");
    prefs.setValue(key,bytes);
    prefs.sync();
    if (prefs.status()==QSettings::NoError) return true;
    error="Could not save the brush library. Export a pack before closing.";
    return false;
}
}
