#pragma once
#include "graphics.h"
#include <QStringList>

namespace cel {
struct SvgImport {
    VectorArt art;
    QStringList warnings;
};

// Read a local static SVG into editable shapes fitted to the page.
// This importer never requests external resources or executes scripts.
std::optional<SvgImport> importSvg(const QString &path,QSize page,QString &error);
} // namespace cel
