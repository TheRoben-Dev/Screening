#include "ImageOutput.h"

#include <QBuffer>
#include <QClipboard>
#include <QDir>
#include <QFileInfo>
#include <QGuiApplication>
#include <QMimeData>
#include <QProcess>
#include <QSaveFile>
#include <QStandardPaths>

#ifdef HAVE_KGUIADDONS
#include <KSystemClipboard>
#endif

namespace ImageFile {

QString uniquePath(const QString &folder, const QDateTime &when)
{
    const QString stem = QStringLiteral("Screenshot ") + when.toString(QStringLiteral("yyyy-MM-dd 'at' HH.mm.ss"));
    QDir dir(folder);
    QString path = dir.filePath(stem + QStringLiteral(".png"));
    for (int counter = 2; QFileInfo::exists(path); ++counter)
        path = dir.filePath(QStringLiteral("%1 %2.png").arg(stem).arg(counter));
    return path;
}

QByteArray pngData(const QImage &image)
{
    QByteArray data;
    QBuffer buffer(&data);
    buffer.open(QIODevice::WriteOnly);
    image.save(&buffer, "PNG");
    return data;
}

bool write(const QImage &image, const QString &path, QString *error)
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly)) {
        if (error) *error = file.errorString();
        return false;
    }
    const QByteArray data = pngData(image);
    if (data.isEmpty()) {
        if (error) *error = QObject::tr("The image couldn’t be encoded.");
        file.cancelWriting();
        return false;
    }
    file.write(data);
    if (!file.commit()) {
        if (error) *error = file.errorString();
        return false;
    }
    return true;
}

QString saveNew(const QImage &image, const QString &folder, QString *error)
{
    if (!QDir().mkpath(folder)) {
        if (error) *error = QObject::tr("Couldn’t create %1").arg(folder);
        return {};
    }
    const QString path = uniquePath(folder);
    return write(image, path, error) ? path : QString();
}

}

namespace Clipboard {

namespace {
QMimeData *mimeFor(const QImage &image)
{
    auto *mime = new QMimeData;
    mime->setData(QStringLiteral("image/png"), ImageFile::pngData(image));
    mime->setImageData(image);
    return mime;
}

bool isWayland() { return QGuiApplication::platformName().startsWith(QLatin1String("wayland")); }

/// Without KSystemClipboard, wl-copy is the next best way to own the Wayland clipboard without focus.
bool copyWithWlCopy(const QByteArray &data, const QString &type)
{
    const QString wlCopy = QStandardPaths::findExecutable(QStringLiteral("wl-copy"));
    if (wlCopy.isEmpty())
        return false;
    auto *process = new QProcess;
    QObject::connect(process, &QProcess::finished, process, &QObject::deleteLater);
    process->start(wlCopy, {QStringLiteral("--type"), type});
    if (!process->waitForStarted(2000)) {
        process->deleteLater();
        return false;
    }
    process->write(data);
    process->closeWriteChannel();
    return true;
}
}

void copy(const QImage &image)
{
#ifdef HAVE_KGUIADDONS
    if (auto *clipboard = KSystemClipboard::instance()) {
        clipboard->setMimeData(mimeFor(image), QClipboard::Clipboard);
        return;
    }
#endif
    if (isWayland() && copyWithWlCopy(ImageFile::pngData(image), QStringLiteral("image/png")))
        return;
    QGuiApplication::clipboard()->setMimeData(mimeFor(image));
}

void copyText(const QString &text)
{
#ifdef HAVE_KGUIADDONS
    if (auto *clipboard = KSystemClipboard::instance()) {
        auto *mime = new QMimeData;
        mime->setText(text);
        clipboard->setMimeData(mime, QClipboard::Clipboard);
        return;
    }
#endif
    if (isWayland() && copyWithWlCopy(text.toUtf8(), QStringLiteral("text/plain;charset=utf-8")))
        return;
    QGuiApplication::clipboard()->setText(text);
}

}
