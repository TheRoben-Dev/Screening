#include "CommandLine.h"

#include <QCommandLineParser>
#include <QDir>
#include <QFileInfo>
#include <QUrl>

QVariantMap CommandRequest::captureOptions() const
{
    QVariantMap options;
    if (delaySeconds > 0) options.insert(QStringLiteral("delay"), delaySeconds);
    if (clipboardOnly) options.insert(QStringLiteral("clipboard-only"), true);
    if (!output.isEmpty()) options.insert(QStringLiteral("output"), output);
    if (after) options.insert(QStringLiteral("after"), toString(*after));
    if (shadow) options.insert(QStringLiteral("shadow"), *shadow);
    return options;
}

bool CommandRequest::fromCaptureOptions(const QString &mode, const QVariantMap &options, CommandRequest *out, QString *error)
{
    CommandRequest request;
    request.command = Command::Capture;
    if (!captureActionFromString(mode, &request.action)) {
        *error = QStringLiteral("Unknown capture mode “%1”. Use region, window, fullscreen, text or clipboard-only.").arg(mode);
        return false;
    }
    request.delaySeconds = std::clamp(options.value(QStringLiteral("delay"), 0).toInt(), 0, 600);
    request.clipboardOnly = options.value(QStringLiteral("clipboard-only"), false).toBool();
    request.output = options.value(QStringLiteral("output")).toString();
    if (options.contains(QStringLiteral("after"))) {
        AfterCapture after;
        if (!afterCaptureFromString(options.value(QStringLiteral("after")).toString(), &after)) {
            *error = QStringLiteral("Unknown value for after: use editor, thumbnail or nothing.");
            return false;
        }
        request.after = after;
    }
    if (options.contains(QStringLiteral("shadow")))
        request.shadow = options.value(QStringLiteral("shadow")).toBool();
    *out = request;
    return true;
}

namespace CommandLine {

bool parse(const QStringList &arguments, CommandRequest *request, QString *error)
{
    QCommandLineParser parser;
    parser.setApplicationDescription(QStringLiteral(
        "Screening: capture, mark up and share screenshots.\n"
        "With no options it starts in the system tray, or opens Settings if it's already running.\n"
        "A running instance receives every command over D-Bus (io.github.theroben.Screening)."));
    parser.addHelpOption();
    parser.addVersionOption();

    const QCommandLineOption region(QStringList{QStringLiteral("r"), QStringLiteral("region")}, QStringLiteral("Capture a selection you drag out."));
    const QCommandLineOption fullscreen(QStringList{QStringLiteral("f"), QStringLiteral("fullscreen")}, QStringLiteral("Capture the screen with the pointer (Plasma: the active screen)."));
    const QCommandLineOption window(QStringList{QStringLiteral("w"), QStringLiteral("window")}, QStringLiteral("Capture a window you pick."));
    const QCommandLineOption text(QStringLiteral("text"), QStringLiteral("Select an area and copy the text in it (needs tesseract)."));
    const QCommandLineOption clipboard(QStringList{QStringLiteral("c"), QStringLiteral("clipboard-only")},
        QStringLiteral("Only copy to the clipboard: no file, no editor. On its own it uses the mode set in Settings."));
    const QCommandLineOption delay(QStringList{QStringLiteral("d"), QStringLiteral("delay")}, QStringLiteral("Wait this many seconds first."), QStringLiteral("seconds"));
    const QCommandLineOption output(QStringList{QStringLiteral("o"), QStringLiteral("output")},
        QStringLiteral("Save to this file (PNG), or into this folder, instead of the screenshots folder."), QStringLiteral("path"));
    const QCommandLineOption after(QStringLiteral("after"), QStringLiteral("What to do after saving: editor, thumbnail or nothing. Overrides Settings."), QStringLiteral("action"));
    const QCommandLineOption shadow(QStringLiteral("shadow"), QStringLiteral("With --open-editor: start with the shadow on. With a capture: force the shadow on."));
    const QCommandLineOption noShadow(QStringLiteral("no-shadow"), QStringLiteral("With a capture: no shadow, whatever Settings say."));
    const QCommandLineOption edit(QStringList{QStringLiteral("e"), QStringLiteral("open-editor"), QStringLiteral("edit")}, QStringLiteral("Open an image in the editor."), QStringLiteral("file"));
    const QCommandLineOption allTools(QStringLiteral("all-tools"), QStringLiteral("With --open-editor: show every tool from the start."));
    const QCommandLineOption tray(QStringLiteral("tray"), QStringLiteral("Start in the system tray and wait (used by autostart and D-Bus activation)."));
    const QCommandLineOption settings(QStringLiteral("settings"), QStringLiteral("Open Settings."));
    const QCommandLineOption quit(QStringLiteral("quit"), QStringLiteral("Quit the running instance."));
    const QCommandLineOption trigger(QStringLiteral("trigger"), QStringLiteral("Same as the capture options, by name (macOS compatible): area, window, display, clipboardOnly, text."), QStringLiteral("action"));
    parser.addOptions({region, fullscreen, window, text, clipboard, delay, output, after, shadow, noShadow, edit, allTools, tray, settings, quit, trigger});
    parser.addPositionalArgument(QStringLiteral("file"), QStringLiteral("An image to open in the editor."), QStringLiteral("[file]"));
    parser.process(arguments);

    CommandRequest r;
    int modes = 0;
    if (parser.isSet(region)) { r.action = CaptureAction::Area; ++modes; }
    if (parser.isSet(fullscreen)) { r.action = CaptureAction::Display; ++modes; }
    if (parser.isSet(window)) { r.action = CaptureAction::Window; ++modes; }
    if (parser.isSet(text)) { r.action = CaptureAction::Text; ++modes; }
    if (parser.isSet(trigger)) {
        if (!captureActionFromString(parser.value(trigger), &r.action)) {
            *error = QStringLiteral("Unknown action for --trigger: %1").arg(parser.value(trigger));
            return false;
        }
        ++modes;
    }
    if (modes > 1) {
        *error = QStringLiteral("Choose one of --region, --fullscreen, --window or --text.");
        return false;
    }
    if (parser.isSet(clipboard)) {
        if (modes == 0)
            r.action = CaptureAction::ClipboardOnly;
        r.clipboardOnly = true;
        modes = 1;
    }
    if (modes == 1)
        r.command = CommandRequest::Command::Capture;

    if (parser.isSet(delay)) {
        bool ok = false;
        r.delaySeconds = parser.value(delay).toInt(&ok);
        if (!ok || r.delaySeconds < 0 || r.delaySeconds > 600) {
            *error = QStringLiteral("--delay takes a number of seconds from 0 to 600.");
            return false;
        }
    }
    if (parser.isSet(output))
        r.output = QFileInfo(parser.value(output)).absoluteFilePath();
    if (parser.isSet(after)) {
        AfterCapture value;
        if (!afterCaptureFromString(parser.value(after), &value)) {
            *error = QStringLiteral("--after takes editor, thumbnail or nothing.");
            return false;
        }
        r.after = value;
    }
    if (parser.isSet(noShadow)) r.shadow = false;
    else if (parser.isSet(shadow) && r.command == CommandRequest::Command::Capture) r.shadow = true;

    QString file = parser.isSet(edit) ? parser.value(edit) : QString();
    if (file.isEmpty() && !parser.positionalArguments().isEmpty())
        file = parser.positionalArguments().first();
    if (!file.isEmpty()) {
        if (r.command == CommandRequest::Command::Capture) {
            *error = QStringLiteral("Open a file or take a capture, not both.");
            return false;
        }
        if (file.startsWith(QLatin1String("file://")))
            file = QUrl(file).toLocalFile();
        r.command = CommandRequest::Command::OpenEditor;
        r.file = QFileInfo(file).absoluteFilePath();
        r.shadow = parser.isSet(shadow);
        r.allTools = parser.isSet(allTools);
    }

    if (r.command == CommandRequest::Command::Default) {
        if (parser.isSet(quit)) r.command = CommandRequest::Command::Quit;
        else if (parser.isSet(settings)) r.command = CommandRequest::Command::Settings;
        else if (parser.isSet(tray)) r.command = CommandRequest::Command::Tray;
    }
    *request = r;
    return true;
}

}
