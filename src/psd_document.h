#pragma once
#include "psd.h"

namespace cel {
std::optional<PsdFile> readPsd(const QString &path,QString &error);
bool writePsd(const QString &path,const PsdFile &file,QString &error);

// Capture a single camera frame, independent of editor overlays and solo state.
// A null layer list with layersError still permits a merged export.
PsdFile psdFrame(const Document &doc,int frame);
PsdFile mergedPsd(const QImage &image,const QString &name);

// Produce a new project, or a candidate for a single undoable scene edit.
// Source images and the current project remain untouched until acceptance.
std::optional<Document> psdDocument(const PsdFile &file,bool merged,QString name,QString &error,
                                    const Document *scene=nullptr,int frame=0,bool fit=false);
struct PsdDifference {
    qint64 changed=0;
    int maximum=0;
};
PsdDifference comparePsd(const QImage &a,const QImage &b);
}
