#pragma once

#include "app/Types.h"

/// Confirms a capture by disturbing the screen like the surface of a liquid around its border.
/// A GLSL port of the macOS Metal shader: it bends the frozen screen's real pixels, so nothing is
/// drawn on top, and flat areas are untouched. With reduced motion it falls back to a soft brightening.
namespace CaptureFlash {
/// How long to wait before opening a window, so the waves have cleared.
constexpr int settleTimeMs = 700;
void play(const Screenshot &shot);
void cancel();
}
