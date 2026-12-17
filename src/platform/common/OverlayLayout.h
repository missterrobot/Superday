#pragma once

#include <QRect>

namespace ic {
struct OverlayLayout {
    QRect question;
    QRect notes;
};

// Both screens and windows use logical pixels. Give an odd remainder to Notes.
inline OverlayLayout overlayLayout(const QRect &area, int requestedWidth)
{
    const int width = qMin(requestedWidth, area.width());
    const int top = area.height() / 2;
    return {{area.x(), area.y(), width, top},
            {area.x(), area.y() + top, width, area.height() - top}};
}
}  // namespace ic
