#pragma once

#include <QObject>
#include <QTimer>
#include <QUrl>

class QNetworkAccessManager;

/// Looks for a newer GitHub release (tag v<version>) once a day and offers it.
///
/// Packaged installs never update themselves: the package manager owns the files. The updater is off when
/// /usr/share/screening/packaged exists (the Arch package ships it) or SCREENING_PACKAGED=1 is set.
class Updater : public QObject {
    Q_OBJECT
public:
    enum class State { Idle, Checking, Available, UpToDate, Failed };

    static Updater &instance();
    static QString repository() { return QStringLiteral("TheRoben-Dev/Screening"); }
    static QString currentVersion() { return QStringLiteral(SCREENING_VERSION); }
    /// True when a package manager installed this copy, which turns the updater off entirely.
    static bool isPackaged();
    /// Compares dotted numbers, so 1.10 is newer than 1.9 and 1.0 equals 1.
    static bool isNewer(const QString &candidate, const QString &current);

    State state() const { return m_state; }
    QString availableVersion() const { return m_availableVersion; }
    QUrl releasePage() const { return m_releasePage; }

    void startAutomaticChecks();
    void stopAutomaticChecks();
    void check(bool userInitiated);

signals:
    void stateChanged();
    /// A newer release exists. userInitiated tells whether to be loud about it.
    void updateAvailable(const QString &version, const QUrl &page, bool userInitiated);
    void upToDate();
    void failed(const QString &message);

private:
    Updater();
    void setState(State state);
    QNetworkAccessManager *m_network = nullptr;
    QTimer m_timer;
    State m_state = State::Idle;
    QString m_availableVersion;
    QUrl m_releasePage;
};
