#include "export.h"
#include "composite.h"
#include <QScopedValueRollback>
#include <QDir>
#include <QFutureWatcher>
#include <QMessageBox>
#include <QProgressDialog>
#include <QPromise>
#include <QThreadPool>
#include <memory>

#ifdef Q_OS_MACOS
#include <stdio.h>
#elif defined(Q_OS_WIN)
#include <qt_windows.h>
#elif defined(Q_OS_LINUX)
#include <linux/fs.h>
#include <fcntl.h>
#include <sys/syscall.h>
#include <unistd.h>
#endif

namespace cel {
QImage exportFrame(const Document &doc,int frame,QSize size,int sampling) {
    if (sampling==1)
        return doc.image(frame).scaled(size,Qt::IgnoreAspectRatio,Qt::FastTransformation);
    QScopedValueRollback<bool> filter(nearestRasterExport,sampling==2);
    if (sampling==3) {
        const auto doubled=size*2;
        if (Document::supports(doubled,doc.fps))
            return doc.imageAtSize(frame,doubled).scaled(size,Qt::IgnoreAspectRatio,Qt::SmoothTransformation);
    }
    return doc.imageAtSize(frame,size);
}
// A simultaneous job may finish after validation. Refuse replacement even
// when an empty directory has appeared at the target during encoding.
bool publishExport(const QString &source, const QString &target) {
#ifdef Q_OS_MACOS
    return renamex_np(QFile::encodeName(source), QFile::encodeName(target), RENAME_EXCL) == 0;
#elif defined(Q_OS_WIN)
    return MoveFileW(qUtf16Printable(QDir::toNativeSeparators(source)),
                     qUtf16Printable(QDir::toNativeSeparators(target)));
#elif defined(Q_OS_LINUX) && defined(SYS_renameat2)
    return syscall(SYS_renameat2, AT_FDCWD, QFile::encodeName(source).constData(),
                   AT_FDCWD, QFile::encodeName(target).constData(), RENAME_NOREPLACE) == 0;
#else
    return QDir().rename(source, target);
#endif
}

void runExport(QWidget *parent, QString label, int count, ExportTask task) {
    auto *progress = new QProgressDialog("Exporting " + label, "Cancel", 0, count, parent);
    progress->setWindowTitle("Export " + label);
    progress->setAutoReset(false);
    progress->setAutoClose(false);
    progress->setWindowModality(Qt::NonModal);
    auto *watcher = new QFutureWatcher<SequenceResult>(progress);
    QObject::connect(progress, &QProgressDialog::canceled, watcher, &QFutureWatcherBase::cancel);
    QObject::connect(progress, &QObject::destroyed, watcher, &QFutureWatcherBase::cancel);
    QObject::connect(watcher, &QFutureWatcherBase::progressValueChanged, progress, &QProgressDialog::setValue);
    QObject::connect(watcher, &QFutureWatcherBase::finished, progress, [=] {
        progress->deleteLater();
        if (watcher->isCanceled()) return;
        const auto result = watcher->result();
        if (result.status == SequenceStatus::Cancelled) return;
        const bool ok = result.status == SequenceStatus::Completed;
        const QString summary = label + (ok ? " exported" : " export failed");
        auto *message = new QMessageBox(ok ? QMessageBox::Information : QMessageBox::Warning,
                                        "Pluto", summary, QMessageBox::Ok, parent);
        message->setTextFormat(Qt::PlainText);
        message->setInformativeText(result.message);
        message->setAttribute(Qt::WA_DeleteOnClose);
        message->setWindowModality(Qt::NonModal);
        message->show();
    });
    auto promise = std::make_shared<QPromise<SequenceResult>>();
    promise->start();
    promise->setProgressRange(0, count);
    watcher->setFuture(promise->future());
    progress->show();
    QThreadPool::globalInstance()->start([promise, task = std::move(task)] {
        const auto result = task([&](int done) {
            promise->setProgressValue(done);
            return !promise->isCanceled();
        });
        promise->addResult(result);
        promise->finish();
    });
}
} // namespace cel
