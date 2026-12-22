#include "brush_library.h"
#include <QCoreApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSettings>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <iostream>
#include <stdexcept>

using namespace cel;
#define CHECK(expr) do { if (!(expr)) throw std::runtime_error("Line "+std::to_string(__LINE__)+" " #expr); } while(false)

namespace {
constexpr auto key="library/v4";

Preset named(const QString &name,int brush=0) {
    Preset value{defaultBrush(brush),43.5,77};
    value.brush.name=name;
    return value;
}
void write(QSettings &prefs,const QString &path,const QByteArray &bytes) {
    prefs.setValue(path,bytes);
    prefs.sync();
    CHECK(prefs.status()==QSettings::NoError);
}
void roundTrip(const BrushLibrary &lib) {
    QString error="old error";
    CHECK(saveBrushLibrary(lib,error) && error.isEmpty());
    CHECK(loadBrushLibrary()==lib);
}
void migration(QSettings &prefs) {
    const auto stock=BrushLibrary::defaults();
    CHECK(!stock.entries.isEmpty() && stock.customCount()==0 && stock.entries.size()==brushNames().size());
    CHECK(loadBrushLibrary()==stock && prefs.allKeys().isEmpty());
    // Each newer legacy key takes precedence. Reading an old library must
    // leave it alone until Apply writes a separate v4 value.
    QMap<QString,QByteArray> originals;
    const int brushes[]={2,7,11};
    for (int v=1;v<=3;++v) {
        const auto name=QString("library/v%1").arg(v);
        const auto preset=named(QString("Saved %1").arg(v),brushes[v-1]);
        const auto bytes=QJsonDocument(QJsonArray{encodePreset(preset)}).toJson(QJsonDocument::Compact);
        write(prefs,name,bytes);
        originals[name]=bytes;
        auto lib=loadBrushLibrary();
        CHECK(lib && lib->customCount()==1 && lib->entries.last().preset==preset);
        CHECK(!prefs.contains(key));
        lib->entries.last().favorite=true;
        lib->used(lib->entries.size()-1);
        roundTrip(*lib);
        CHECK(prefs.contains(key));
        for (const auto &path:originals.keys()) CHECK(prefs.value(path).toByteArray()==originals.value(path));
        prefs.remove(key);
    }
    QJsonArray legacy;
    for (int i=0;i<32;++i) legacy.append(encodePreset(named(QString("Old %1").arg(i))));
    write(prefs,"library/v3",QJsonDocument(legacy).toJson());
    auto lib=loadBrushLibrary();
    CHECK(lib && lib->customCount()==32 && MaxLibraryBrushes>32);
    const int first=lib->entries.size();
    QString error;
    BrushPack bundle{"New",QVector<Preset>(MaxLibraryBrushes-32,named("Imported"))};
    CHECK(lib->appendPack(bundle,error)==first && lib->customCount()==MaxLibraryBrushes);
    roundTrip(*lib);
    const auto full=*lib;
    CHECK(lib->appendPack({"Overflow",{Preset{}}},error)<0 && !error.isEmpty() && *lib==full);
    lib->entries.append({named("Extra"),false,{}});
    CHECK(!saveBrushLibrary(*lib,error) && !error.isEmpty() && loadBrushLibrary()==full);
    prefs.remove(key);
    legacy.append(encodePreset(named("Extra")));
    write(prefs,"library/v3",QJsonDocument(legacy).toJson());
    CHECK(!loadBrushLibrary());
    write(prefs,"library/v3","[{}]");
    CHECK(!loadBrushLibrary());
    prefs.clear();
}

void foldersAndPacks() {
    auto lib=BrushLibrary::defaults();
    CHECK(lib.uniqueName("   ")=="My brush" && lib.uniqueFolder(" ")=="Imported brushes");
    CHECK(lib.uniqueName(" solid ")=="solid 2" && lib.uniqueName("Solid",0)=="Solid");
    CHECK(lib.uniqueName(QString(79,'a')+"✨").size()==80);
    const auto split=lib.uniqueName(QString(79,'a')+"🌊");
    CHECK(split.size()==79 && split.isValidUtf16());
    QString error="old error";
    auto draft=named("Rain",9);
    draft.brush.minSize=12;
    draft.brush.maxSize=44;
    draft.draft=true;
    const int index=lib.entries.size();
    CHECK(lib.appendPack({" Ink ",{draft,named("RAIN",7),named("Solid",11)}},error)==index);
    CHECK(error.isEmpty() && lib.folders==QStringList{"Ink"} && lib.customCount()==3);
    draft.draft=false;
    CHECK(lib.entries[index].preset==draft && lib.entries[index].folder=="Ink");
    CHECK(lib.entries[index+1].preset.brush.name=="RAIN 2");
    CHECK(lib.entries[index+2].preset.brush.name=="Solid 2");
    CHECK(lib.appendPack({"ink",{named("Rain")}},error)==index+3);
    CHECK(lib.entries.last().folder=="ink 2" && lib.entries.last().preset.brush.name=="Rain 3");
    lib.entries[0].folder="Ink";
    lib.entries[0].favorite=true;
    lib.entries[index].favorite=true;
    lib.used(index);
    lib.used(0);
    lib.entries.move(index,1);
    roundTrip(lib);
    const auto before=lib;
    CHECK(!lib.renameFolder("Ink","INK 2") && !lib.renameFolder("Ink","  "));
    CHECK(!lib.renameFolder("Missing","New") && lib==before);
    CHECK(lib.renameFolder(lib.folders.first(),"Water") && lib.renameFolder("Water","WATER"));
    for (const auto &e:lib.entries) CHECK(e.folder!="Ink" && e.folder!="Water");
    CHECK(lib.entries[0].folder=="WATER" && lib.entries[1].folder=="WATER");
    CHECK(lib.entries.last().folder=="ink 2");
    roundTrip(lib);
    CHECK(lib.renameFolder(lib.folders.first(),{}));
    auto expected=before;
    expected.folders.removeFirst();
    for (auto &e:expected.entries) if (e.folder=="Ink") e.folder.clear();
    CHECK(lib==expected && lib.customCount()==4);
    roundTrip(lib);

    auto reject=[&](BrushPack pack) {
        const auto original=lib;
        error.clear();
        CHECK(lib.appendPack(pack,error)==-1 && !error.isEmpty() && lib==original);
    };
    reject({"Empty",{}});
    reject({"  ",{draft}});
    reject({QString(81,'b'),{draft}});
    auto invalid=draft;
    invalid.brush.dual.secondary.spacing=0;
    reject({"Invalid",{draft,invalid}});
    invalid=draft;invalid.strength=101;
    reject({"Invalid",{draft,invalid}});
    invalid=draft;invalid.width=45;
    reject({"Out of range",{draft,invalid}});
    reject({"Too many",QVector<Preset>(MaxLibraryBrushes-3,Preset{})});
    while (lib.folders.size()<MaxFolders) lib.folders.append(QString::number(lib.folders.size()));
    roundTrip(lib);
    reject({"Overflow",{draft}});
}

void recent() {
    auto lib=BrushLibrary::defaults();
    QString error;
    CHECK(lib.appendPack({"Custom",{named("Latest")}},error)>0);
    const auto count=lib.entries.size();
    CHECK(count>MaxRecent);
    const auto before=lib;
    lib.used(-1);
    lib.used(count);
    CHECK(lib==before);
    for (int i=0;i<count;++i) lib.used(i);
    for (int i=0;i<count;++i)
        CHECK(lib.entries[i].recent==(count-i<=MaxRecent ? count-i : 0));
    const auto used=lib;
    lib.used(count-1);
    CHECK(lib==used);
    lib.used(count-3);
    CHECK(lib.entries[count-3].recent==1 && lib.entries[count-1].recent==2 &&
          lib.entries[count-2].recent==3 && lib.entries[count-4].recent==4);
    lib.used(0);
    CHECK(lib.entries[0].recent==1 && lib.entries[count-3].recent==2 &&
          lib.entries[count-MaxRecent].recent==0);
    roundTrip(lib);
}

void invalidSave(QSettings &prefs) {
    auto lib=BrushLibrary::defaults();
    QString error;
    CHECK(lib.appendPack({"Water",{named("Wash",7)}},error)>0);
    lib.used(0);
    roundTrip(lib);
    const auto original=prefs.value(key).toByteArray();
    auto reject=[&](BrushLibrary invalid) {
        error.clear();
        CHECK(!saveBrushLibrary(invalid,error) && !error.isEmpty());
        CHECK(prefs.value(key).toByteArray()==original && loadBrushLibrary()==lib);
    };
    auto bad=lib;bad.folders.append("water");reject(bad);
    bad=lib;bad.folders.clear();reject(bad);
    bad=lib;bad.entries.last().recent=1;reject(bad);
    bad=lib;bad.entries.last().recent=-1;reject(bad);
    bad=lib;bad.entries.last().preset.width=0;reject(bad);
    bad=lib;bad.entries.last().preset.brush.minSize=44;reject(bad);
    bad=lib;bad.entries.removeFirst();reject(bad);
    bad=lib;bad.entries.append(lib.entries.first());reject(bad);
    bad=lib;bad.entries.first().preset.brush.name="Missing";reject(bad);
}

void malformed(QSettings &prefs) {
    const auto good=prefs.value(key).toByteArray();
    const auto root=QJsonDocument::fromJson(good).object();
    const auto entries=root["entries"].toArray();
    CHECK(root["version"].toInt()==4 && !entries.isEmpty());
    // Do not silently fall back to an old list if v4 needs recovery.
    write(prefs,"library/v3","[]");
    write(prefs,key,"{");
    CHECK(!loadBrushLibrary() && prefs.value(key).toByteArray()=="{");
    auto reject=[&](const QString &field,const QJsonValue &value) {
        auto bad=root;
        bad[field]=value;
        const auto data=QJsonDocument(bad).toJson();
        write(prefs,key,data);
        CHECK(!loadBrushLibrary() && prefs.value(key).toByteArray()==data);
    };
    reject("version",5);
    reject("folders",QJsonArray{"Water","WATER"});
    reject("folders",QJsonArray{"   "});
    reject("folders",QJsonArray{}); // Existing brush references a missing folder.
    reject("entries",QJsonArray{});
    auto a=entries.first().toObject(),b=entries.at(1).toObject();
    CHECK(a.contains("builtin") && !a.contains("preset"));
    a["recent"]=0;b["recent"]=0;
    reject("entries",QJsonArray{a,a});
    auto bad=a;bad["builtin"]="Missing";reject("entries",QJsonArray{bad});
    bad=a;bad["preset"]=encodePreset(Preset{});reject("entries",QJsonArray{bad});
    bad=a;bad["favorite"]=1;reject("entries",QJsonArray{bad});
    bad=a;bad["recent"]=MaxRecent+1;reject("entries",QJsonArray{bad});
    a["recent"]=1;b["recent"]=1;reject("entries",QJsonArray{a,b});
    bad=entries.last().toObject();bad["preset"]=QJsonObject{};
    reject("entries",QJsonArray{bad});
    // Missing built-ins are restored at the end when a release adds brushes.
    auto older=root;
    older["entries"]=QJsonArray{b};
    write(prefs,key,QJsonDocument(older).toJson());
    const auto restored=loadBrushLibrary();
    CHECK(restored && restored->entries.size()==brushNames().size());
    CHECK(restored->entries.first().preset.brush==defaultBrush(1));
    CHECK(restored->entries.first().recent==1 && restored->entries.at(1).preset.brush==defaultBrush(0));
}
}

int main(int argc,char **argv) {
    QCoreApplication app(argc,argv);
    QStandardPaths::setTestModeEnabled(true);
    QTemporaryDir local;
    if (!local.isValid()) return 1;
    QSettings::setPath(QSettings::IniFormat,QSettings::UserScope,local.path());
    QSettings::setPath(QSettings::IniFormat,QSettings::SystemScope,local.path());
    try {
        QSettings prefs(QSettings::IniFormat,QSettings::UserScope,"Cel Studio","brushes");
        CHECK(prefs.fileName().startsWith(local.path()+"/"));
        migration(prefs);
        foldersAndPacks();
        recent();
        invalidSave(prefs);
        malformed(prefs);
        std::cout<<"Brush library migration, folders, favorites, recents, atomic pack imports and invalid data passed\n";
    } catch (const std::exception &e) {
        std::cerr<<e.what()<<'\n';
        return 1;
    }
}
