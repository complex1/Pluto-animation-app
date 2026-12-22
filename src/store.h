#pragma once
#include "model.h"

namespace cel {
// Up to 30 fully painted UHD drawings and two held layers (15 × 9
// tiles each). At 256 × 256 RGBA this bounds distinct tiles to 1080 MiB.
// Reference images also count here and have their own pixel budget.
inline constexpr int MaxObjects = 4320;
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
