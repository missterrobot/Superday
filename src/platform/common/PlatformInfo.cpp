#include "platform/common/AudioCapture.h"

#include <QGuiApplication>
#include <QString>

namespace ic {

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

}  // namespace ic
