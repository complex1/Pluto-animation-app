#include "workspace_layout.h"
#include <QCoreApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSettings>
#include <QTemporaryDir>
#include <iostream>
#include <limits>
#include <stdexcept>

using namespace cel;
namespace {
#define CHECK(expr) do { if (!(expr)) throw std::runtime_error("Line "+std::to_string(__LINE__)+" " #expr); } while(false)

void builtins() {
    WorkspaceProfiles p;
    CHECK(p.names()==QStringList({"Standard","Drawing","Animation","Left-handed"}));
    CHECK(!p.modified() && p.current==WorkspaceLayout{});
    CHECK(p.current.order.size()==16 && !p.current.order.contains("Set up bones…") && p.current.order.first()=="Brush");
    CHECK(p.current.order.last(2)==QStringList({"Navigator","Fit canvas"}));
    CHECK(!p.current.navigator && !p.current.navigatorFolded && p.current.navigatorWidth==274);
    CHECK(p.current.navigatorPosition==QPointF(1,0));
    for (const auto &name:p.names()) CHECK(!p.custom(name) && !p.remove(name) && !p.store(name));
    CHECK(p.select("Drawing") && p.current.inspectorWidth==318 && !p.current.timeline);
    CHECK(p.current.order.mid(0,6)==QStringList({"Brush","Eraser","Color picker","Fill","Shapes","Select"}));
    CHECK(p.current.hidden==QStringList{"Mesh deformation…"});
    p.current.hidden.clear();
    CHECK(p.modified() && p.select(p.active) && !p.modified() && p.current.hidden.size()==1);
    CHECK(p.select("Left-handed") && p.current.toolsRight && p.current.inspectorLeft);
    CHECK(p.select("Animation") && p.current.timelineHeight==278 && p.current.inspectorWidth==306);
    CHECK(p.current.timeline && p.current.hidden.isEmpty() && p.current.order==workspaceTools());
    CHECK(!p.select("missing") && !p.custom("missing") && !p.remove("missing") && p.active=="Animation");
}

void namesAndLimits() {
    WorkspaceProfiles p;
    CHECK(!p.store(" standard ") && !p.store("  ") && !p.store("Bad\nname") && !p.store(QString(41,'a')));
    CHECK(p.store(QString(40,'a')) && p.remove(p.active) && p.active=="Standard");
    CHECK(p.store("  Sketch  ") && p.active=="Sketch" && !p.store("sketch"));
    for (int i=1;i<24;++i) CHECK(p.store(QString::number(i)));
    CHECK(!p.store("Overflow") && p.names().size()==28);
    p.current.header=false;
    CHECK(p.store("Sketch") && !p.modified());
    CHECK(p.remove("2") && p.active=="Sketch" && !p.current.header && p.store("Overflow"));
    CHECK(p.select("Standard") && p.current.header && p.select("Sketch") && !p.current.header);
    CHECK(p.remove("Sketch") && p.active=="Standard" && p.current==WorkspaceLayout{});
}

void persistence(const QString &path) {
    WorkspaceProfiles p;
    CHECK(p.select("Left-handed"));
    p.current.inspector=false;
    p.current.tools=false;
    p.current.header=false;
    p.current.timeline=false;
    p.current.inspectorWidth=410;
    p.current.timelineHeight=233;
    p.current.navigator=true;
    p.current.navigatorWidth=361;
    p.current.navigatorPosition={.23,.92};
    p.current.order.move(p.current.order.indexOf("Navigator"),0);
    p.current.hidden={"Paths","Eraser"};
    const auto named=p.current;
    CHECK(p.store("Studio / 夜"));
    p.current.order.move(2,8);
    p.current.header=true;
    p.current.navigatorFolded=true;
    p.current.navigatorPosition={.77,.16};
    p.current.navigatorWidth=248;
    p.current.hidden.append("Navigator");
    p.current.hidden.append("Fill");
    {
        QSettings settings(path,QSettings::IniFormat);
        settings.setValue("shortcuts/Brush","Ctrl+K");
        p.save(settings);
        settings.sync();
        CHECK(settings.status()==QSettings::NoError && settings.group().isEmpty());
    }
    QSettings settings(path,QSettings::IniFormat);
    WorkspaceProfiles loaded;
    loaded.load(settings);
    CHECK(loaded.names()==p.names() && loaded.current==p.current && loaded.modified());
    CHECK(loaded.active=="Studio / 夜" && loaded.custom(loaded.active));
    CHECK(loaded.select(loaded.active) && loaded.current==named && !loaded.modified());
    CHECK(loaded.remove(loaded.active));
    loaded.save(settings);
    p.load(settings);
    CHECK(p.current==WorkspaceLayout{} && p.names().size()==4 && p.active=="Standard");
    CHECK(settings.value("shortcuts/Brush").toString()=="Ctrl+K" && settings.group().isEmpty());
}

void previousLayouts(const QString &path) {
    QSettings settings(path,QSettings::IniFormat);
    WorkspaceProfiles p;
    for (const auto &preset:p.names()) {
        CHECK(p.select(preset));
        auto legacy=p.current.order;
        CHECK(legacy.removeOne("Navigator"));
        CHECK(legacy.removeOne("Shapes"));
        const QJsonObject current{{"order",QJsonArray::fromStringList(legacy)}};
        const QJsonObject root{{"version",1},{"active",preset},{"current",current}};
        settings.setValue("workspace/profiles",QJsonDocument(root).toJson());
        p.load(settings);
        CHECK(p.active==preset && !p.modified() && !p.current.navigator);
    }
    auto legacy=workspaceTools();
    legacy.removeOne("Navigator");
    legacy.move(legacy.indexOf("Fit canvas"),2);
    const QJsonObject layout{{"order",QJsonArray::fromStringList(legacy)},{"hidden",QJsonArray{"Pan"}}};
    const QJsonObject custom{{"name","Ink"},{"layout",layout}};
    const QJsonObject root{{"version",1},{"active","Ink"},{"custom",QJsonArray{custom}}};
    settings.setValue("workspace/profiles",QJsonDocument(root).toJson());
    p.load(settings);
    legacy.insert(2,"Navigator");
    CHECK(p.active=="Ink" && !p.modified() && p.current.order==legacy && p.current.hidden==QStringList{"Pan"});
}

void recovery(const QString &path) {
    QSettings settings(path,QSettings::IniFormat);
    constexpr auto key="workspace/profiles";
    WorkspaceProfiles p;
    const QJsonObject odd{{"inspectorWidth",80},{"timelineHeight",900},{"timeline","invalid"},
        {"navigator",true},{"navigatorFolded","invalid"},{"navigatorWidth",500},
        {"navigatorX",-0.1},{"navigatorY",2.5},
        {"order",QJsonArray{"Pan","Pan","Retired",42,"Brush"}},
        {"hidden",QJsonArray{"Fill","Fill","Retired",false}}};
    QJsonArray presets;
    for (const auto name:{"Standard","drawing","", "Old","OLD"}) {
        presets.append(QJsonObject{{"name",name},{"layout",odd}});
    }
    presets.append(QJsonObject{{"name","No data"}});
    QJsonObject root{{"version",1},{"custom",presets},{"active","Old"}};
    settings.setValue(key,QJsonDocument(root).toJson());
    p.load(settings);
    CHECK(p.active=="Old" && p.names().size()==5 && !p.modified());
    CHECK(p.current.inspectorWidth==285 && p.current.timelineHeight==480 && p.current.timeline);
    CHECK(p.current.navigator && !p.current.navigatorFolded && p.current.navigatorWidth==380);
    CHECK(p.current.navigatorPosition==QPointF(0,1));
    p.current.navigatorWidth=40;
    p.current.navigatorPosition={std::numeric_limits<double>::quiet_NaN(),std::numeric_limits<double>::infinity()};
    CHECK(p.store("Recovered") && p.current.navigatorWidth==248 && p.current.navigatorPosition==QPointF(1,0));
    auto tools=workspaceTools();
    tools.move(tools.indexOf("Pan"),0);
    CHECK(p.current.order==tools && p.current.hidden==QStringList{"Fill"});
    CHECK(p.select("Standard") && p.current==WorkspaceLayout{});
    root["active"]="Missing";
    root["current"]=QJsonObject{{"inspectorWidth",999},{"timelineHeight",-7}};
    settings.setValue(key,QJsonDocument(root).toJson());
    p.load(settings);
    CHECK(p.active=="Standard" && p.modified() && p.current.inspectorWidth==440 && p.current.timelineHeight==100);
    for (const auto &invalid:{QByteArray("{"),QByteArray("{\"version\":99}"),QByteArray(200000,'x')}) {
        CHECK(p.store("Temporary"));
        settings.setValue(key,invalid);
        p.load(settings);
        CHECK(p.names().size()==4 && p.current==WorkspaceLayout{} && p.active=="Standard");
    }
}
} // namespace

int main(int argc,char **argv) {
    QCoreApplication app(argc,argv);
    try {
        QTemporaryDir dir;
        CHECK(dir.isValid());
        builtins();
        namesAndLimits();
        persistence(dir.filePath("prefs.ini"));
        previousLayouts(dir.filePath("old.ini"));
        recovery(dir.filePath("invalid.ini"));
        std::cout<<"Workspace presets, tool ordering, persistence and recovery passed.\n";
    } catch (const std::exception &error) {
        std::cerr<<error.what()<<'\n';
        return 1;
    }
}
