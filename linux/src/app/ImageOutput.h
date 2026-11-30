#pragma once

#include <QDateTime>
#include <QImage>
#include <QString>

namespace ImageFile {
/// "Screenshot 2026-11-30 at 19.42.07.png", with " 2", " 3"… when the name is taken.
QString uniquePath(const QString &folder, const QDateTime &when = QDateTime::currentDateTime());
/// Writes atomically, so a half-written file never appears in the folder.
bool write(const QImage &image, const QString &path, QString *error = nullptr);
/// Saves into a folder under a new name. Returns the path, or an empty string on failure.
QString saveNew(const QImage &image, const QString &folder, QString *error = nullptr);
QByteArray pngData(const QImage &image);
}

namespace Clipboard {
/// Puts a PNG on the clipboard. On Wayland this goes through the data-control protocol when
/// available, so it works without the keyboard focus a plain clipboard write needs.
void copy(const QImage &image);
void copyText(const QString &text);
}
