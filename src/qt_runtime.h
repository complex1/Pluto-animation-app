#pragma once
#include <QFileInfo>
#include <QDir>
#include <QtGlobal>

// Launch Services and command-line launches can resolve a relative qt.conf
// prefix differently. Prefer the actual plugins shipped next to this binary.
inline void useBundledQt(const char *exe) {
#ifdef Q_OS_MACOS
    const auto macos=QFileInfo(QString::fromLocal8Bit(exe)).absoluteDir();
    const auto plugins=QDir::cleanPath(macos.filePath("../PlugIns"));
    if(QFileInfo::exists(plugins+"/platforms/libqcocoa.dylib")) {
        qputenv("QT_PLUGIN_PATH",QFile::encodeName(plugins));
        qputenv("QT_QPA_PLATFORM_PLUGIN_PATH",QFile::encodeName(plugins+"/platforms"));
    }
#else
    Q_UNUSED(exe)
#endif
}
