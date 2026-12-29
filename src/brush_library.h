#pragma once
#include "brush_pack.h"

namespace cel {
inline constexpr int MaxLibraryBrushes=128,MaxFolders=128,MaxRecent=12;

struct LibraryEntry {
    Preset preset;
    bool builtIn=false;
    QString folder;
    bool favorite=false;
    int recent=0; // 1 is the last applied preset. Zero is outside the recent list.
    QString conversionWarning{}; // Review only. Never part of the saved brush.
    bool operator==(const LibraryEntry &) const =default;
};

// Keep metadata with the preset so moving or renaming it preserves its
// folder, favorite and recent state. Built-in brushes are stored by name.
struct BrushLibrary {
    QVector<LibraryEntry> entries;
    QStringList folders;
    bool operator==(const BrushLibrary &) const =default;
    static BrushLibrary defaults();
    int customCount() const;
    void used(int index);
    QString uniqueName(QString name,int skip=-1) const;
    QString uniqueFolder(QString name) const;
    bool renameFolder(QString oldName,QString newName);
    int appendPack(const BrushPack &pack,QString &error);
};

std::optional<BrushLibrary> loadBrushLibrary();
bool saveBrushLibrary(const BrushLibrary &library,QString &error);
}
