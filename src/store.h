#pragma once
#include "model.h"

namespace cel {
inline constexpr int MaxObjects = 2048;
enum class Fault { None, DuringObject, AfterObjects, AfterCheckpoint, DuringManifest };
struct Project {
    Document doc;
    QString id;
    int revision = 0;
    bool recovered = false;
    bool legacy = false;
    // In-memory identity of the JSON content read from disk or committed
    // here. Two independently edited copies can share both id and revision.
    QString manifestHash = {};
};
bool matchesSavedManifest(const QString &dir,const QString &hash);
bool save(const QString &dir,Project &project,QString &message,Fault fault=Fault::None);
bool fitsStorage(const Document &doc, QString &message);
std::optional<Project> load(const QString &dir,QString &message);
}
