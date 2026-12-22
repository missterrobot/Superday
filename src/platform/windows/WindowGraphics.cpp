#include "platform/common/PlatformInfo.h"

#include <QGuiApplication>
#include <QQuickGraphicsDevice>
#include <QQuickWindow>

#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

namespace ic {

void configureMainWindowGraphics(QQuickWindow *window)
{
    // When the laptop panel and an external monitor have different GPUs,
    // presenting through the panel's device can stall Qt on the other screen.
    // Choose once, before the first frame. Never recreate a device mid-drag.
    if (!window || QQuickWindow::graphicsApi() != QSGRendererInterface::Direct3D11
        || QGuiApplication::screens().size() < 2 || GetSystemMetrics(SM_REMOTESESSION)
        || qEnvironmentVariableIsSet("QT_D3D_ADAPTER_INDEX")
        || qEnvironmentVariableIsSet("QSG_RHI_PREFER_SOFTWARE_RENDERER"))
        return;

    UINT32 pathCount = 0, modeCount = 0;
    if (GetDisplayConfigBufferSizes(QDC_ONLY_ACTIVE_PATHS, &pathCount, &modeCount) != ERROR_SUCCESS)
        return;
    QVector<DISPLAYCONFIG_PATH_INFO> paths(pathCount);
    QVector<DISPLAYCONFIG_MODE_INFO> modes(modeCount);
    if (QueryDisplayConfig(QDC_ONLY_ACTIVE_PATHS, &pathCount, paths.data(), &modeCount, modes.data(), nullptr)
        != ERROR_SUCCESS)
        return;

    std::optional<LUID> panel, external;
    const auto same = [](LUID a, LUID b) { return a.LowPart == b.LowPart && a.HighPart == b.HighPart; };
    for (UINT32 i = 0; i < pathCount; ++i) {
        const auto &target = paths[i].targetInfo;
        switch (target.outputTechnology) {
        case DISPLAYCONFIG_OUTPUT_TECHNOLOGY_INTERNAL:
        case DISPLAYCONFIG_OUTPUT_TECHNOLOGY_LVDS:
        case DISPLAYCONFIG_OUTPUT_TECHNOLOGY_DISPLAYPORT_EMBEDDED:
            panel = target.adapterId;
            break;
        case DISPLAYCONFIG_OUTPUT_TECHNOLOGY_HDMI:
        case DISPLAYCONFIG_OUTPUT_TECHNOLOGY_DVI:
        case DISPLAYCONFIG_OUTPUT_TECHNOLOGY_DISPLAYPORT_EXTERNAL:
            if (external && !same(*external, target.adapterId))
                return;
            external = target.adapterId;
            break;
        default:
            return;
        }
    }
    if (panel && external && !same(*panel, *external))
        window->setGraphicsDevice(QQuickGraphicsDevice::fromAdapter(external->LowPart, external->HighPart));
}

} // namespace ic
