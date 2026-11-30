#pragma once

#include "Types.h"

#include <QStringList>
#include <QVariantMap>
#include <optional>

/// What one invocation of `screening` asks for. See `screening --help` and docs/INTEGRATION.md.
struct CommandRequest {
    enum class Command { Default, Tray, Capture, OpenEditor, Settings, Quit };
    Command command = Command::Default;

    // Capture
    CaptureAction action = CaptureAction::Area;
    int delaySeconds = 0;
    bool clipboardOnly = false;
    QString output;
    std::optional<AfterCapture> after;
    std::optional<bool> shadow;

    // Open editor
    QString file;
    bool allTools = false;

    /// The options map passed over D-Bus to Capture(mode, options).
    QVariantMap captureOptions() const;
    /// The reverse, for the receiving side. Returns false on a bad value, with a message.
    static bool fromCaptureOptions(const QString &mode, const QVariantMap &options, CommandRequest *out, QString *error);
};

namespace CommandLine {
/// Parses arguments (including argv[0]). On --help or --version, prints and exits.
/// Returns false with a message for bad input.
bool parse(const QStringList &arguments, CommandRequest *request, QString *error);
}
