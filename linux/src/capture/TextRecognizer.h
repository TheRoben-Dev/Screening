#pragma once

#include <QImage>
#include <QString>
#include <functional>

/// Capture Text: on-device OCR with Tesseract (optional dependency). Nothing leaves the machine.
namespace TextRecognizer {
bool isAvailable();
/// Calls back with the text, or an empty string and an error.
void recognize(const QImage &image, const std::function<void(QString text, QString error)> &done);
}
