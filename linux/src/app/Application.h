#pragma once

#include "CommandLine.h"

#include <QObject>
#include <QPointer>
#include <QTimer>
#include <functional>

class QMenu;
class QSystemTrayIcon;
class ScreenCapture;
class SettingsDialog;

/// Routes shortcuts, menu picks, command lines and D-Bus calls through capture, delivery and the editor.
class Application : public QObject {
    Q_OBJECT
public:
    /// Called once a capture has finished: the saved path (empty when nothing was saved),
    /// and an error message when it failed. Cancelling gives neither.
    using Done = std::function<void(const QString &path, const QString &error)>;

    explicit Application(QObject *parent = nullptr);
    static Application *instance();

    void showTray();
    bool hasTray() const { return m_tray != nullptr; }

    void capture(const CommandRequest &request, bool fromMenu = false, const Done &done = {});
    void openEditor(const QString &path, bool showsShadow, bool allTools);
    void showSettings();
    void quit();
    void cancelTimer();
    bool isBusy() const { return m_busy; }

signals:
    void captureSaved(const QString &path);
    void captureCopied();
    void captureFailed(const QString &message);
    /// Emitted when nothing is in progress and no window is open, for one-shot runs.
    void idle();

private:
    void startCapture(const CommandRequest &request, bool fromMenu, const Done &done);
    void deliver(const CommandRequest &request, const Screenshot &shot, const Done &done);
    void finish(const Done &done, const QString &path, const QString &error);
    void showThumbnail(const Screenshot &shot, const QString &path, bool showsShadow);
    void rebuildMenu();
    void updateTrayIcon();
    void checkIdle();

    ScreenCapture *m_capture;
    QSystemTrayIcon *m_tray = nullptr;
    QMenu *m_menu = nullptr;
    QPointer<SettingsDialog> m_settings;
    bool m_busy = false;
    QTimer m_countdownTimer;
    int m_countdown = 0;
    std::function<void()> m_afterCountdown;
};
