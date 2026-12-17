#pragma once

#include <QString>
#include <functional>
#include <optional>

class QRect;
class QWindow;

namespace ic {
QString appDataDirectory();
QString platformSummary();
void notifyInterviewReminder();
bool layerShellLikely();
bool usesWayland();
using KeepAboveResult = std::function<void(std::optional<bool>, const QString &)>;
using PlacementResult = std::function<void(const QString &)>;
void placeOverlays(QWindow *question, QWindow *notes, const QString &screenName, PlacementResult done);
void requestWindowKeepAbove(QWindow *window, bool enabled, KeepAboveResult done);
bool requestWindowBlur(QWindow *window, bool enabled, const QRect &area, int cornerRadius);
}
