#include "platform/common/PlatformInfo.h"

#include <QGuiApplication>
#include <QLibrary>
#include <QPainterPath>
#include <QRegion>
#include <QStandardPaths>
#include "platform/common/OverlayLayout.h"
#include <QScreen>
#include <QWindow>
#include <utility>

#if defined(Q_OS_WIN)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <shellapi.h>
#endif

namespace ic {

QString appDataDirectory()
{
    static const QString directory = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    return directory;
}

QString platformSummary()
{
#if defined(Q_OS_WIN)
    return QStringLiteral("Windows");
#elif defined(Q_OS_LINUX)
    const QString session = qEnvironmentVariable("XDG_SESSION_TYPE");
    const QString desktop = qEnvironmentVariable("XDG_CURRENT_DESKTOP");
    return QStringLiteral("Linux %1 %2").arg(desktop, session);
#else
    return QStringLiteral("Unknown");
#endif
}

bool layerShellLikely()
{
#if defined(Q_OS_LINUX)
    return qEnvironmentVariable("XDG_SESSION_TYPE") == QStringLiteral("wayland")
           && qEnvironmentVariable("XDG_CURRENT_DESKTOP").contains(QStringLiteral("KDE"), Qt::CaseInsensitive);
#else
    return false;
#endif
}

bool usesWayland()
{
    return QGuiApplication::platformName().startsWith(QStringLiteral("wayland"));
}

#if defined(IC_HAVE_KWIN_DBUS)
void requestKWinPlacement(QWindow *question, QWindow *notes, const QString &screenName, PlacementResult done);
void requestKWinKeepAbove(QWindow *window, bool enabled, KeepAboveResult done);
#endif

void placeOverlays(QWindow *question, QWindow *notes, const QString &screenName, PlacementResult done)
{
    QScreen *target = QGuiApplication::primaryScreen();
    for (auto *screen : QGuiApplication::screens()) {
        if (screen->name() == screenName) {
            target = screen;
            break;
        }
    }
    if (!question || !notes || !target) {
        done(QStringLiteral("Both overlays and a display are required."));
        return;
    }
    const auto layout = overlayLayout(target->availableGeometry(), question->width());
    const bool wayland = usesWayland();
    const auto showAt = [wayland, target, notes](QWindow *window, const QRect &bounds) {
        if (wayland) {
            // The compositor determines the global position of a Wayland toplevel.
            window->resize(bounds.size());
        } else {
            window->setScreen(target);
            window->setGeometry(bounds);
        }
        if (window == notes)
            window->setTransientParent(nullptr);
        if (!window->isVisible())
            window->show();
    };
    showAt(question, layout.question);
    showAt(notes, layout.notes);
    if (!wayland) {
        done({});
        return;
    }
#if defined(IC_HAVE_KWIN_DBUS)
    if (layerShellLikely()) {
        requestKWinPlacement(question, notes, target->name(), std::move(done));
        return;
    }
#endif
    done(QStringLiteral("This Wayland desktop controls placement. Drag each overlay by its top bar."));
}

void requestWindowKeepAbove(QWindow *window, bool enabled, KeepAboveResult done)
{
    if (!window || !window->isVisible()) {
        done(std::nullopt, QStringLiteral("Open the overlay before changing its stacking."));
        return;
    }
    if (!usesWayland()) {
        window->setFlag(Qt::WindowStaysOnTopHint, enabled);
#if defined(Q_OS_WIN)
        const auto hwnd = reinterpret_cast<HWND>(window->winId());
        if (hwnd) {
            SetWindowPos(hwnd, enabled ? HWND_TOPMOST : HWND_NOTOPMOST, 0, 0, 0, 0,
                         SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
        }
#endif
        done(enabled, {});
        return;
    }
#if defined(IC_HAVE_KWIN_DBUS)
    if (layerShellLikely()) {
        requestKWinKeepAbove(window, enabled, std::move(done));
        return;
    }
#endif
    done(std::nullopt, QStringLiteral("Use your window manager's keep-above control on this Wayland session."));
}

bool requestWindowBlur(QWindow *window, bool enabled, const QRect &area, int cornerRadius)
{
#if defined(Q_OS_LINUX) && defined(__GXX_ABI_VERSION)
    const auto platform = QGuiApplication::platformName();
    if (!window || !(platform.startsWith(QStringLiteral("wayland")) || platform == QStringLiteral("xcb")))
        return false;

    // Use the KF6 runtime when it is installed. Other desktops need no KDE
    // library to launch the app. These symbols implement the public KF6 API.
    enum class Effect { BlurBehind = 7 };
    using Available = bool (*)(Effect);
    using Enable = void (*)(QWindow *, bool, const QRegion &);
    static QLibrary windowSystem(QStringLiteral("KF6WindowSystem"), 6);
    static const auto available = reinterpret_cast<Available>(
        windowSystem.resolve("_ZN14KWindowEffects17isEffectAvailableENS_6EffectE"));
    static const auto enable = reinterpret_cast<Enable>(
        windowSystem.resolve("_ZN14KWindowEffects16enableBlurBehindEP7QWindowbRK7QRegion"));
    if (!available || !enable)
        return false;
    const QRect bounds = area.intersected(QRect(QPoint(0, 0), window->size()));
    if (!enabled || bounds.isEmpty() || !available(Effect::BlurBehind)) {
        enable(window, false, {});
        return false;
    }
    QPainterPath mask;
    mask.addRoundedRect(QRectF(bounds), cornerRadius, cornerRadius);
    const QRegion region(mask.toFillPolygon().toPolygon());
    enable(window, !region.isEmpty(), region);
    return !region.isEmpty();
#else
    Q_UNUSED(window);
    Q_UNUSED(enabled);
    Q_UNUSED(area);
    Q_UNUSED(cornerRadius);
    return false;
#endif
}

}  // namespace ic

#if defined(IC_HAVE_KWIN_DBUS)
#include <QDBusConnection>
#include <QDBusPendingCall>
#include <QDBusMessage>
#endif

void ic::notifyInterviewReminder()
{
#if defined(Q_OS_WIN)
    HWND hwnd = nullptr;
    if (auto *window = QGuiApplication::focusWindow())
        hwnd = reinterpret_cast<HWND>(window->winId());
    if (!hwnd) {
        const auto windows = QGuiApplication::topLevelWindows();
        if (!windows.isEmpty())
            hwnd = reinterpret_cast<HWND>(windows.first()->winId());
    }
    if (!hwnd)
        return;
    NOTIFYICONDATAW icon{};
    icon.cbSize = sizeof(icon);
    icon.hWnd = hwnd;
    icon.uID = 1;
    icon.uFlags = NIF_INFO | NIF_ICON | NIF_TIP;
    icon.dwInfoFlags = NIIF_INFO;
    icon.hIcon = LoadIconW(nullptr, IDI_INFORMATION);
    const auto title = QStringLiteral("Reminder due");
    const auto body = QStringLiteral("Open your dashboard to review it.");
    const auto tip = QStringLiteral("Superday");
    title.toWCharArray(icon.szInfoTitle);
    body.toWCharArray(icon.szInfo);
    tip.toWCharArray(icon.szTip);
    icon.szInfoTitle[title.size()] = L'\0';
    icon.szInfo[body.size()] = L'\0';
    icon.szTip[tip.size()] = L'\0';
    if (!Shell_NotifyIconW(NIM_MODIFY, &icon))
        Shell_NotifyIconW(NIM_ADD, &icon);
#elif defined(IC_HAVE_KWIN_DBUS)
    auto msg=QDBusMessage::createMethodCall("org.freedesktop.Notifications","/org/freedesktop/Notifications",
                                            "org.freedesktop.Notifications","Notify");
    msg << QString("Superday") << uint(0) << QString() << QString("Reminder due")
        << QString("Open your dashboard to review it.") << QStringList() << QVariantMap() << 8000;
    QDBusConnection::sessionBus().asyncCall(msg);
#endif
}
