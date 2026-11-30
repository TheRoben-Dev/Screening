#include "Sound.h"

#include <QHash>
#include <QAudioOutput>
#include <QCoreApplication>
#include <QFile>
#include <QMediaPlayer>
#include <QSoundEffect>
#include <QStandardPaths>
#include <QUrl>

namespace Sound {

QList<QPair<QString, QString>> choices()
{
    return {
        {QStringLiteral("shutter"), QObject::tr("Shutter")},
        {QStringLiteral("liquid"), QObject::tr("Liquid")},
        {QStringLiteral("scanner"), QObject::tr("Scanner")},
        {QStringLiteral("instantCamera"), QObject::tr("Instant Camera")},
        {QStringLiteral("none"), QObject::tr("None")},
    };
}

namespace {
QString themeShutter()
{
    // freedesktop sound theme naming: Plasma's Ocean theme and the freedesktop theme both ship it.
    for (const QString &theme : {QStringLiteral("ocean"), QStringLiteral("freedesktop")}) {
        for (const QString &ext : {QStringLiteral("oga"), QStringLiteral("ogg"), QStringLiteral("wav")}) {
            const QString path = QStandardPaths::locate(QStandardPaths::GenericDataLocation,
                QStringLiteral("sounds/%1/stereo/camera-shutter.%2").arg(theme, ext));
            if (!path.isEmpty())
                return path;
        }
    }
    return {};
}

QSoundEffect *effect(const QString &resource)
{
    static QHash<QString, QSoundEffect *> cache;
    if (auto *existing = cache.value(resource))
        return existing;
    auto *sound = new QSoundEffect(QCoreApplication::instance());
    sound->setSource(QUrl(QStringLiteral("qrc:/sounds/%1.wav").arg(resource)));
    sound->setVolume(0.8f);
    cache.insert(resource, sound);
    return sound;
}
}

void play(const QString &id)
{
    if (id == u"liquid") effect(QStringLiteral("LiquidRipple"))->play();
    else if (id == u"scanner") effect(QStringLiteral("ScannerSweep"))->play();
    else if (id == u"instantCamera") effect(QStringLiteral("PhotoEject"))->play();
    else if (id == u"shutter") {
        static QMediaPlayer *player = nullptr;
        const QString file = themeShutter();
        if (file.isEmpty()) {
            effect(QStringLiteral("PhotoEject"))->play();
            return;
        }
        if (!player) {
            player = new QMediaPlayer(QCoreApplication::instance());
            auto *output = new QAudioOutput(player);
            output->setVolume(0.8f);
            player->setAudioOutput(output);
            player->setSource(QUrl::fromLocalFile(file));
        }
        player->stop();
        player->play();
    }
}

}
