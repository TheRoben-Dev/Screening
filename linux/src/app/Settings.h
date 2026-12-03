#pragma once

#include "Types.h"

#include <QObject>
#include <QSettings>
#include <QStringList>

/// Preferences, stored in ~/.config/screening/screening.conf (INI).
/// Any key missing there falls back to /etc/xdg/screening/screening.conf, then to the built-in default,
/// which lets a distribution change defaults without touching user files. See docs/INTEGRATION.md.
class Settings : public QObject {
    Q_OBJECT
public:
    static Settings &instance();

    QString saveFolder() const;
    void setSaveFolder(const QString &path);

    AfterCapture afterCapture() const;
    void setAfterCapture(AfterCapture value);

    bool playsAnimation() const;
    void setPlaysAnimation(bool value);

    bool addsShadow() const;
    void setAddsShadow(bool value);

    QString captureSound() const;
    void setCaptureSound(const QString &value);

    CaptureMode clipboardMode() const;
    void setClipboardMode(CaptureMode value);

    /// Stored as "liquid-glass" or "dossier" (1.1.3's "nightgrid" also reads as Dossier). Anything else reads as Liquid Glass.
    Theme theme() const;
    void setTheme(Theme value);

    bool checksForUpdates() const;
    void setChecksForUpdates(bool value);

    /// The last five saved files, newest first, existing or not.
    QStringList recents() const;
    void addRecent(const QString &path);

    /// Reads again, for changes made by hand or by a migration while the app runs.
    void reload();

    /// For tests: use a different file.
    explicit Settings(const QString &userFile, const QString &systemFile = QString(), QObject *parent = nullptr);

signals:
    void changed();

private:
    Settings();
    QVariant value(const QString &key, const QVariant &fallback) const;
    void setValue(const QString &key, const QVariant &value);

    std::unique_ptr<QSettings> m_user;
    std::unique_ptr<QSettings> m_system;
};
