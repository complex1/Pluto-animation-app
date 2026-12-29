#pragma once
#include "model.h"
#include <functional>

class QWidget;

namespace cel {
QImage exportFrame(const Document &,int frame,QSize size,int sampling);
struct SequenceOptions {
    QString directory;
    QString prefix;
    int first = 1;
    int last = Frames;
    QSize size;
};

enum class SequenceStatus { Completed, Cancelled, Failed };
struct SequenceResult {
    SequenceStatus status;
    QString message;
};
bool publishExport(const QString &source, const QString &target);
using ExportTask = std::function<SequenceResult(const std::function<bool(int)> &)>;
void runExport(QWidget *parent, QString label, int count, ExportTask task);

// The range is inclusive and uses the editor's one-based frame numbers.
// Return false from progress(completedFrames) to discard the staged export.
SequenceResult writePngSequence(Document snapshot, SequenceOptions options,
                                const std::function<bool(int)> &progress = {});
} // namespace cel
