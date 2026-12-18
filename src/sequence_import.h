#pragma once
#include "model.h"
#include <QStringList>
#include <functional>

class QWidget;

namespace cel {
// Frame indices are zero-based. The document changes only after every image
// succeeds. Cancellation leaves error empty.
bool readPngSequence(Document &doc, int frame, QStringList files, QString &error,
                     const std::function<bool(int)> &progress = {});
bool importSequence(QWidget *parent, Document &doc, int frame);
}
