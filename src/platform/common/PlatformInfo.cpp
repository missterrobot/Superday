#include "platform/common/PlatformInfo.h"

#include <QGuiApplication>
#include <QDir>
#include <QFileInfo>
#include <QProcess>
#include <QLibrary>
#include <QPainterPath>
#include <QRegion>
#include <QStandardPaths>
#include "platform/common/OverlayLayout.h"
#include <QScreen>
#include <QWindow>
#include <utility>

#if defined(Q_OS_WIN)
#include <QAbstractNativeEventFilter>
#include <QTimer>
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <dwmapi.h>
#include <shellapi.h>
#endif

namespace ic {

#ifdef Q_OS_WIN
namespace {
class PowerEvents final : public QObject, public QAbstractNativeEventFilter {
public:
    PowerEvents(QObject *owner, std::function<void(bool)> notify)
        : QObject(owner), notify_(std::move(notify))
    {
        QCoreApplication::instance()->installNativeEventFilter(this);
        // A driver or Modern Standby transition can leave us without one
        // half of the broadcast pair. Compare uptime with awake time so a
        // busy GUI thread or wall-clock adjustment cannot look like sleep.
        slept_ = sleptMilliseconds();
        auto *check = new QTimer(this);
        connect(check, &QTimer::timeout, this, [this] {
            const auto now = sleptMilliseconds();
            const bool missed = slept_ && now && *now > *slept_ + 2000;
            slept_ = now;
            if (!queued_ && (missed || (asleep_ && GetTickCount64() - suspendedAt_ >= 5000))) {
                asleep_ = false;
                notify_(false);
            }
        });
        check->start(2500);
    }
    ~PowerEvents() override { QCoreApplication::instance()->removeNativeEventFilter(this); }
    bool nativeEventFilter(const QByteArray &type, void *message, qintptr *) override
    {
        if (type != "windows_generic_MSG") return false;
        const auto *m = static_cast<const MSG *>(message);
        if (m->message != WM_POWERBROADCAST) return false;
        // The same broadcast can reach the main window and both overlays.
        // Never destroy a window while Windows is dispatching to it.
        if (m->wParam == PBT_APMSUSPEND && !asleep_) {
            asleep_ = true;
            suspendedAt_ = GetTickCount64();
            notify_(true);
        } else if (m->wParam == PBT_APMRESUMEAUTOMATIC ||
                   (asleep_ && m->wParam == PBT_APMRESUMESUSPEND)) {
            asleep_ = false;
            if (!queued_) {
                queued_ = true;
                QTimer::singleShot(0, this, [this] {
                    queued_ = false;
                    slept_ = sleptMilliseconds();
                    if (!asleep_) notify_(false);
                });
            }
        }
        return false;
    }
private:
    static std::optional<qint64> sleptMilliseconds()
    {
        ULONGLONG awake = 0;
        if (!QueryUnbiasedInterruptTime(&awake)) return {};
        return qint64(GetTickCount64()) - qint64(awake / 10000);
    }
    std::function<void(bool)> notify_;
    std::optional<qint64> slept_;
    ULONGLONG suspendedAt_ = 0;
    bool asleep_ = false, queued_ = false;
};
} // namespace
#endif

void watchSystemSleep(QObject *owner, std::function<void(bool)> changed)
{
#ifdef Q_OS_WIN
    new PowerEvents(owner, std::move(changed));
#else
    Q_UNUSED(owner);
    Q_UNUSED(changed);
#endif
}

QString appDataDirectory()
{
    static const QString directory = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    return directory;
}

bool hasLocalOllama()
{
#ifdef Q_OS_WIN
    const QString local = qEnvironmentVariable("LOCALAPPDATA");
    const QString programs = qEnvironmentVariable("ProgramFiles");
    if ((!local.isEmpty() && QFileInfo(local + "/Programs/Ollama/ollama.exe").isExecutable())
        || (!programs.isEmpty() && QFileInfo(programs + "/Ollama/ollama.exe").isExecutable()))
        return true;
#endif
    return !QStandardPaths::findExecutable(QStringLiteral("ollama")).isEmpty();
}

void startPdfPreview(QProcess *process, const QString &path)
{
#ifdef Q_OS_WIN
    process->start(QCoreApplication::applicationDirPath() + QStringLiteral("/superday-pdf.exe"),
                   {QDir::toNativeSeparators(path)});
#else
    process->start(QStringLiteral("pdftocairo"), {QStringLiteral("-png"), QStringLiteral("-r"),
                                                 QStringLiteral("120"), path, QStringLiteral("page")});
#endif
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
        if (HWND hwnd = reinterpret_cast<HWND>(window->winId())) {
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

int overlayCornerRadius()
{
#if defined(Q_OS_WIN)
    return 8; // Match DWMWCP_ROUND in device-independent pixels.
#else
    return 12;
#endif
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
#elif defined(Q_OS_WIN)
    if (!window)
        return false;
    HWND hwnd = reinterpret_cast<HWND>(window->winId());
    if (!hwnd)
        return false;
    using SetComposition = BOOL(WINAPI *)(HWND, void *);
    const auto setComposition = reinterpret_cast<SetComposition>(
        GetProcAddress(GetModuleHandleW(L"user32.dll"), "SetWindowCompositionAttribute"));
    if (!setComposition)
        return false;
    struct AccentPolicy {
        int state;
        int flags;
        int color;
        int animation;
    };
    struct CompositionData {
        int attribute;
        void *data;
        SIZE_T size;
    };
    // A window region clips Qt's drawing but the compositor still blurs the
    // rectangle behind it. Ask DWM to round the backdrop itself. If it cannot,
    // keep just the translucent QML frame, as in the Notes window.
    const auto corners = [hwnd](DWM_WINDOW_CORNER_PREFERENCE preference) {
        return DwmSetWindowAttribute(hwnd, DWMWA_WINDOW_CORNER_PREFERENCE, &preference, sizeof(preference));
    };
    if (enabled && (window->visibility() == QWindow::Maximized || window->visibility() == QWindow::FullScreen
                    || FAILED(corners(DWMWCP_ROUND))))
        enabled = false;
    if (enabled) {
        const COLORREF border = DWMWA_COLOR_NONE; // QML draws the single outline.
        DwmSetWindowAttribute(hwnd, DWMWA_BORDER_COLOR, &border, sizeof(border));
    }
    AccentPolicy accent{};
    accent.state = enabled ? 3 : 0;
    accent.color = 0x20FFFFFF;
    CompositionData data{19, &accent, sizeof(accent)};
    Q_UNUSED(area);
    Q_UNUSED(cornerRadius);
    const bool active = setComposition(hwnd, &data) == TRUE && enabled;
    if (!active)
        corners(DWMWCP_DEFAULT);
    return active;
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
#elif defined(Q_OS_WIN)
    static HWND tray = nullptr;
    static QTimer *dismiss = nullptr;
    if (!tray) {
        tray = CreateWindowExW(0, L"STATIC", L"Superday", 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr, nullptr, nullptr);
    }
    if (!tray)
        return;
    if (!dismiss) {
        dismiss = new QTimer(qApp);
        dismiss->setSingleShot(true);
        const auto removeIcon = [] {
            NOTIFYICONDATAW icon{};
            icon.cbSize = sizeof(icon);
            icon.hWnd = tray;
            icon.uID = 1;
            Shell_NotifyIconW(NIM_DELETE, &icon);
        };
        QObject::connect(dismiss, &QTimer::timeout, qApp, removeIcon);
        QObject::connect(qApp, &QCoreApplication::aboutToQuit, qApp, [removeIcon] {
            dismiss->stop();
            removeIcon();
            DestroyWindow(tray);
            tray = nullptr;
            dismiss = nullptr;
        });
    }
    NOTIFYICONDATAW icon{};
    icon.cbSize = sizeof(icon);
    icon.hWnd = tray;
    icon.uID = 1;
    icon.uFlags = NIF_INFO | NIF_ICON | NIF_TIP;
    icon.dwInfoFlags = NIIF_INFO;
    icon.hIcon = LoadIconW(nullptr, IDI_INFORMATION);
    wcsncpy(icon.szTip, L"Superday", 63);
    wcsncpy(icon.szInfoTitle, L"Reminder due", 63);
    wcsncpy(icon.szInfo, L"Open your dashboard to review it.", 255);
    if ((dismiss->isActive() && Shell_NotifyIconW(NIM_MODIFY, &icon)) || Shell_NotifyIconW(NIM_ADD, &icon))
        dismiss->start(15000);
#endif
}
