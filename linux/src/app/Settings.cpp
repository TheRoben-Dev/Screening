#include "Settings.h"

#include <QFile>
#include <QDir>
#include <QStandardPaths>

namespace {
const char *kFolder = "General/saveFolder";
const char *kAfter = "General/afterCapture";
const char *kAnimation = "General/playAnimation";
const char *kShadow = "General/addShadow";
const char *kSound = "General/captureSound";
const char *kClipboardMode = "General/clipboardOnlyMode";
const char *kUpdates = "Updates/checkAutomatically";
const char *kTheme = "Appearance/theme";
const char *kRecents = "State/recents";

QString expandHome(QString path)
{
    if (path == QLatin1String("~") || path.startsWith(QLatin1String("~/")))
        path.replace(0, 1, QDir::homePath());
    path.replace(QLatin1String("$HOME"), QDir::homePath());
    const QString pictures = QStandardPaths::writableLocation(QStandardPaths::PicturesLocation);
    path.replace(QLatin1String("$PICTURES"), pictures);
    return path;
}
}

Settings &Settings::instance()
{
    static Settings settings;
    return settings;
}

Settings::Settings()
{
    // QSettings' own XDG fallback would read /etc/xdg/screening/screening.conf too, but keeping the
    // two files apart lets reads fall back per key while writes only ever touch the user's file.
    const QString config = QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation);
    m_user = std::make_unique<QSettings>(config + QStringLiteral("/screening/screening.conf"), QSettings::IniFormat);
    QStringList dirs = qEnvironmentVariable("XDG_CONFIG_DIRS").split(u':', Qt::SkipEmptyParts);
    if (dirs.isEmpty())
        dirs << QStringLiteral("/etc/xdg");
    for (const QString &dir : dirs) {
        const QString file = dir + QStringLiteral("/screening/screening.conf");
        if (QFile::exists(file)) {
            m_system = std::make_unique<QSettings>(file, QSettings::IniFormat);
            break;
        }
    }
}

Settings::Settings(const QString &userFile, const QString &systemFile, QObject *parent)
    : QObject(parent)
{
    m_user = std::make_unique<QSettings>(userFile, QSettings::IniFormat);
    if (!systemFile.isEmpty())
        m_system = std::make_unique<QSettings>(systemFile, QSettings::IniFormat);
}

QVariant Settings::value(const QString &key, const QVariant &fallback) const
{
    if (m_user->contains(key))
        return m_user->value(key);
    if (m_system && m_system->contains(key))
        return m_system->value(key);
    return fallback;
}

void Settings::setValue(const QString &key, const QVariant &value)
{
    m_user->setValue(key, value);
    m_user->sync();
    emit changed();
}

void Settings::reload()
{
    m_user->sync();
    if (m_system)
        m_system->sync();
    emit changed();
}

QString Settings::saveFolder() const
{
    const QString fallback = QStandardPaths::writableLocation(QStandardPaths::PicturesLocation) + QStringLiteral("/Screenshots");
    QString folder = expandHome(value(kFolder, fallback).toString());
    return folder.isEmpty() ? fallback : folder;
}
void Settings::setSaveFolder(const QString &path) { setValue(kFolder, path); }

AfterCapture Settings::afterCapture() const
{
    AfterCapture after = AfterCapture::Editor;
    afterCaptureFromString(value(kAfter, QStringLiteral("editor")).toString(), &after);
    return after;
}
void Settings::setAfterCapture(AfterCapture value) { setValue(kAfter, toString(value)); }

bool Settings::playsAnimation() const { return value(kAnimation, true).toBool(); }
void Settings::setPlaysAnimation(bool value) { setValue(kAnimation, value); }

bool Settings::addsShadow() const { return value(kShadow, true).toBool(); }
void Settings::setAddsShadow(bool value) { setValue(kShadow, value); }

QString Settings::captureSound() const { return value(kSound, QStringLiteral("shutter")).toString(); }
void Settings::setCaptureSound(const QString &value) { setValue(kSound, value); }

CaptureMode Settings::clipboardMode() const
{
    CaptureMode mode = CaptureMode::Area;
    captureModeFromString(value(kClipboardMode, QStringLiteral("area")).toString(), &mode);
    return mode;
}
void Settings::setClipboardMode(CaptureMode value) { setValue(kClipboardMode, toString(value)); }

Theme Settings::theme() const
{
    const QString name = value(kTheme, QStringLiteral("liquid-glass")).toString().trimmed().toLower();
    // "nightgrid" is what 1.1.3 called Dossier; keep honouring it.
    return name == QLatin1String("dossier") || name == QLatin1String("nightgrid") ? Theme::Dossier : Theme::LiquidGlass;
}

void Settings::setTheme(Theme value)
{
    setValue(kTheme, value == Theme::Dossier ? QStringLiteral("dossier") : QStringLiteral("liquid-glass"));
}

bool Settings::checksForUpdates() const { return value(kUpdates, true).toBool(); }
void Settings::setChecksForUpdates(bool value) { setValue(kUpdates, value); }

QStringList Settings::recents() const { return m_user->value(kRecents).toStringList(); }

void Settings::addRecent(const QString &path)
{
    QStringList list = recents();
    list.removeAll(path);
    list.prepend(path);
    while (list.size() > 5)
        list.removeLast();
    setValue(kRecents, list);
}

// MARK: Names

QString toString(CaptureAction action)
{
    switch (action) {
    case CaptureAction::Area: return QStringLiteral("region");
    case CaptureAction::Window: return QStringLiteral("window");
    case CaptureAction::Display: return QStringLiteral("fullscreen");
    case CaptureAction::ClipboardOnly: return QStringLiteral("clipboard-only");
    case CaptureAction::Text: return QStringLiteral("text");
    }
    return {};
}

bool captureActionFromString(const QString &raw, CaptureAction *out)
{
    const QString name = raw.toLower();
    // The macOS names (area, display, clipboardOnly) are accepted too, so scripts carry over.
    if (name == u"region" || name == u"area" || name == u"selection") *out = CaptureAction::Area;
    else if (name == u"window") *out = CaptureAction::Window;
    else if (name == u"fullscreen" || name == u"display" || name == u"screen") *out = CaptureAction::Display;
    else if (name == u"clipboard-only" || name == u"clipboardonly") *out = CaptureAction::ClipboardOnly;
    else if (name == u"text") *out = CaptureAction::Text;
    else return false;
    return true;
}

QString toString(CaptureMode mode)
{
    switch (mode) {
    case CaptureMode::Area: return QStringLiteral("region");
    case CaptureMode::Window: return QStringLiteral("window");
    case CaptureMode::Display: return QStringLiteral("fullscreen");
    }
    return {};
}

bool captureModeFromString(const QString &raw, CaptureMode *out)
{
    const QString name = raw.toLower();
    if (name == u"region" || name == u"area") *out = CaptureMode::Area;
    else if (name == u"window") *out = CaptureMode::Window;
    else if (name == u"fullscreen" || name == u"display") *out = CaptureMode::Display;
    else return false;
    return true;
}

QString toString(AfterCapture after)
{
    switch (after) {
    case AfterCapture::Editor: return QStringLiteral("editor");
    case AfterCapture::Thumbnail: return QStringLiteral("thumbnail");
    case AfterCapture::Nothing: return QStringLiteral("nothing");
    }
    return {};
}

bool afterCaptureFromString(const QString &raw, AfterCapture *out)
{
    const QString name = raw.toLower();
    if (name == u"editor") *out = AfterCapture::Editor;
    else if (name == u"thumbnail" || name == u"notification") *out = AfterCapture::Thumbnail;
    else if (name == u"nothing" || name == u"none") *out = AfterCapture::Nothing;
    else return false;
    return true;
}

QString menuTitle(CaptureAction action)
{
    switch (action) {
    case CaptureAction::Area: return QObject::tr("Capture Selection");
    case CaptureAction::Window: return QObject::tr("Capture Window");
    case CaptureAction::Display: return QObject::tr("Capture Entire Screen");
    case CaptureAction::ClipboardOnly: return QObject::tr("Copy to Clipboard Only");
    case CaptureAction::Text: return QObject::tr("Capture Text");
    }
    return {};
}
