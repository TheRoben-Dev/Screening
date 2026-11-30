#pragma once

#include <QList>
#include <QPair>
#include <QString>

/// Capture sounds. "shutter" is the desktop sound theme's camera shutter; the other three are
/// Screening's own, synthesized by the scripts in ../scripts.
namespace Sound {
/// (id, title) pairs, in menu order.
QList<QPair<QString, QString>> choices();
void play(const QString &id);
}
