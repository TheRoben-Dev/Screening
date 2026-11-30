#pragma once

#include <QDBusContext>
#include <QObject>
#include <QVariantMap>

class Application;

/// The D-Bus API: service io.github.theroben.Screening, object /io/github/theroben/Screening,
/// interface io.github.theroben.Screening. Introspection XML: data/io.github.theroben.Screening.xml.
/// Documented in docs/INTEGRATION.md. The service is D-Bus activatable, so calling it starts Screening.
class DBusInterface : public QObject, protected QDBusContext {
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "io.github.theroben.Screening")
    Q_PROPERTY(QString Version READ version)
    Q_PROPERTY(QString Backend READ backend)
    Q_PROPERTY(bool Packaged READ packaged)
    Q_PROPERTY(bool Busy READ busy)

public:
    static constexpr const char *serviceName = SCREENING_APP_ID;
    static constexpr const char *objectPath = "/io/github/theroben/Screening";

    explicit DBusInterface(Application *app);
    /// Claims the bus name and exports the object. False when another instance already has the name.
    bool registerOnBus();

    QString version() const;
    QString backend() const;
    bool packaged() const;
    bool busy() const;

public slots:
    // Fire-and-forget actions, the same as the menu and shortcuts.
    Q_NOREPLY void CaptureRegion();
    Q_NOREPLY void CaptureFullscreen();
    Q_NOREPLY void CaptureWindow();
    Q_NOREPLY void CaptureText();
    Q_NOREPLY void CaptureClipboardOnly();
    /// The general form. Replies when the capture has finished, with the saved path, or an empty
    /// string when nothing was saved (cancelled, clipboard only, text). Errors come back as D-Bus errors.
    /// mode: region | window | fullscreen | text | clipboard-only
    /// options: delay (i, seconds), clipboard-only (b), output (s, file or folder),
    ///          after (s: editor | thumbnail | nothing), shadow (b), activation-token (s)
    QString Capture(const QString &mode, const QVariantMap &options);
    void OpenEditor(const QString &path);
    void ShowSettings();
    /// Hands over an xdg-activation token for the next window, so it can take focus on Wayland.
    void SetActivationToken(const QString &token);
    Q_NOREPLY void Quit();

signals:
    void CaptureSaved(const QString &path);
    void CaptureCopied();
    void CaptureFailed(const QString &message);

private:
    void simple(const QString &mode);
    Application *m_app;
};
