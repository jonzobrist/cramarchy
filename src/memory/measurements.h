#pragma once

#include <QByteArray>
#include <QJsonObject>

// Diagnostic snapshots only. Missing fields stay null, including on kernels
// without PSI or swap accounting. No procfs text is passed through to callers.
namespace Measurements {
QJsonObject memoryPressure(const QByteArray &psi);
QJsonObject swapActivity(const QByteArray &vmstat);
}
