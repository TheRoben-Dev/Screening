#pragma once

#include <QByteArray>
#include <QList>
#include <QRect>
#include <QString>

/// Just enough of Hyprland's IPC for window capture: which windows are showing, and where.
namespace Hyprland {

/// True inside a Hyprland session.
bool running();

/// Sends one request ("j/clients", "j/monitors", "j/getoption decoration:rounding") over Hyprland's
/// request socket and returns the answer. Falls back to running hyprctl. Empty when neither answers.
QByteArray request(const QByteArray &command);

struct Window {
    QString monitor; ///< Output name, as QScreen::name() gives it.
    QRect rect;      ///< Logical pixels, relative to that monitor's top-left corner.
    QString title;
    QString windowClass;
};

/// The windows on the workspaces currently shown on each monitor, topmost first. Pure, for tests.
QList<Window> parseWindows(const QByteArray &clientsJson, const QByteArray &monitorsJson);

/// parseWindows() on the live session. Empty outside Hyprland or when the IPC doesn't answer.
QList<Window> visibleWindows();

/// decoration:rounding in logical pixels, or 0 when unknown.
int windowRounding();

}
