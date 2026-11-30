#include "TextRecognizer.h"

#include <QHash>
#include <QLocale>
#include <QProcess>
#include <QStandardPaths>
#include <QTemporaryFile>

namespace TextRecognizer {

namespace {
QString tesseract() { return QStandardPaths::findExecutable(QStringLiteral("tesseract")); }

/// Tesseract languages for the user's UI languages that are installed, plus English.
QString languages()
{
    QProcess list;
    list.start(tesseract(), {QStringLiteral("--list-langs")});
    list.waitForFinished(3000);
    const QStringList installed = QString::fromUtf8(list.readAllStandardOutput()).split(u'\n', Qt::SkipEmptyParts);
    QStringList wanted;
    // ISO 639-1 to Tesseract's ISO 639-2 names, for the common cases.
    static const QHash<QString, QString> names = {
        {"en", "eng"}, {"sv", "swe"}, {"de", "deu"}, {"fr", "fra"}, {"es", "spa"}, {"it", "ita"}, {"nl", "nld"},
        {"pt", "por"}, {"da", "dan"}, {"nb", "nor"}, {"fi", "fin"}, {"pl", "pol"}, {"ja", "jpn"}, {"zh", "chi_sim"},
        {"ko", "kor"}, {"ru", "rus"}, {"uk", "ukr"}, {"cs", "ces"}, {"tr", "tur"}};
    for (const QString &ui : QLocale().uiLanguages()) {
        const QString code = names.value(ui.left(2).toLower());
        if (!code.isEmpty() && installed.contains(code) && !wanted.contains(code))
            wanted << code;
    }
    if (installed.contains(QStringLiteral("eng")) && !wanted.contains(QStringLiteral("eng")))
        wanted << QStringLiteral("eng");
    return wanted.join(u'+');
}
}

bool isAvailable() { return !tesseract().isEmpty(); }

void recognize(const QImage &image, const std::function<void(QString, QString)> &done)
{
    if (!isAvailable()) {
        done({}, QObject::tr("Capture Text needs Tesseract. Install the “tesseract” package and a language, such as “tesseract-data-eng”."));
        return;
    }
    auto *file = new QTemporaryFile(QStringLiteral("%1/screening-ocr-XXXXXX.png").arg(QStandardPaths::writableLocation(QStandardPaths::TempLocation)));
    if (!file->open()) {
        delete file;
        done({}, QObject::tr("Couldn’t write a temporary file for text recognition."));
        return;
    }
    // Small UI text recognizes much better when enlarged first.
    QImage input = image;
    if (input.height() < 600)
        input = input.scaled(input.size() * 2, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    input.save(file, "PNG");
    file->close();

    auto *process = new QProcess;
    QStringList args{file->fileName(), QStringLiteral("stdout")};
    const QString langs = languages();
    if (!langs.isEmpty())
        args << QStringLiteral("-l") << langs;
    QObject::connect(process, &QProcess::finished, process, [process, file, done](int code, QProcess::ExitStatus) {
        const QString text = QString::fromUtf8(process->readAllStandardOutput()).trimmed();
        const QString error = QString::fromUtf8(process->readAllStandardError()).trimmed();
        process->deleteLater();
        delete file;
        if (code != 0)
            done({}, error.isEmpty() ? QObject::tr("Text recognition failed.") : error);
        else
            done(text, {});
    });
    process->start(tesseract(), args);
}

}
