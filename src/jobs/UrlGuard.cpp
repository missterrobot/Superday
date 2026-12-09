#include "jobs/UrlGuard.h"

#include <QHostAddress>

namespace ic {

bool UrlGuard::isPrivateAddress(const QString &address)
{
    QHostAddress host(address);
    if (host.isNull())
        return false;
    if (host.isLoopback() || host.isLinkLocal() || host.protocol() == QAbstractSocket::UnknownNetworkLayerProtocol)
        return true;
    const quint32 v4 = host.toIPv4Address();
    if (host.protocol() == QAbstractSocket::IPv4Protocol || v4 != 0) {
        const quint32 a = v4;
        if ((a & 0xff000000) == 0x0a000000)
            return true;
        if ((a & 0xfff00000) == 0xac100000)
            return true;
        if ((a & 0xffff0000) == 0xc0a80000)
            return true;
        if ((a & 0xffff0000) == 0xa9fe0000)
            return true;
        if ((a & 0xff000000) == 0x7f000000)
            return true;
        if (a == 0)
            return true;
    }
    if (host.protocol() == QAbstractSocket::IPv6Protocol) {
        const QString s = host.toString().toLower();
        if (s.startsWith(QStringLiteral("fc")) || s.startsWith(QStringLiteral("fd")) || s.startsWith(QStringLiteral("fe80")))
            return true;
    }
    return false;
}

UrlCheck UrlGuard::inspect(const QUrl &url)
{
    UrlCheck result;
    result.url = url;
    if (!url.isValid() || url.scheme().isEmpty()) {
        result.reason = QStringLiteral("Enter a complete http or https URL.");
        return result;
    }
    const QString scheme = url.scheme().toLower();
    if (scheme != QStringLiteral("http") && scheme != QStringLiteral("https")) {
        result.reason = QStringLiteral("Only http and https job links are fetched.");
        return result;
    }
    const QString host = url.host().toLower();
    if (host.isEmpty() || host == QStringLiteral("localhost") || host.endsWith(QStringLiteral(".local"))
        || host.endsWith(QStringLiteral(".localhost")) || host == QStringLiteral("0.0.0.0")) {
        result.reason = QStringLiteral("That host is not a public job posting.");
        return result;
    }
    if (isPrivateAddress(host)) {
        result.reason = QStringLiteral("Links to private network addresses are blocked.");
        return result;
    }
    result.allowed = true;
    return result;
}

}  // namespace ic
